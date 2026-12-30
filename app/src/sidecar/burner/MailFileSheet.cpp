// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/MailFileSheet.hpp"

#include <utility>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/burner/BurnerParts.hpp"

namespace urnw::sidecar::burner {
namespace {

Gtk::Label* Told(const Glib::ustring& words, Tone tone) {
  auto* label = Gtk::make_managed<Gtk::Label>(words);
  label->add_css_class("ur-sc-body");
  label->set_xalign(0);
  WrapWhole(*label);
  SetTone(*label, tone);
  return label;
}

// Its name says one kind of file and its content is another.
std::string OtherKind(const urnet::SidecarMailFile& file) {
  if (!NamesBothKinds(file.format, file.name_format)) {
    return T_("burner_file_other_kind", "It’s not the kind of file its name says.");
  }
  return Format(T_("burner_file_name_says", "Its name says {0}, but it’s really {1}."),
                InSentence(file.name_format), InSentence(file.format));
}

}  // namespace

std::string MailFileDirectory() { return std::string(g_get_user_cache_dir()) + "/urnetwork/mail"; }

void ClearMailFiles(Host& host) {
  host.loops().worker([] { urnet::removeSidecarMailFiles(MailFileDirectory()); });
}

MailFileSheet::MailFileSheet(Gtk::Widget& over, const urnet::SidecarMailFile& file, Ways ways)
    : Sheet(over, file.name.empty() ? T_("burner_attachment", "Attachment") : TheirText(file.name)),
      file_(file),
      ways_(std::move(ways)) {
  auto* facts = MakeNote(JoinFacts({file.format, StoredSize(file.byte_count)}));
  facts->set_margin(0);
  column().append(*facts);
  if (file.disagrees) column().append(*Told(OtherKind(file), Tone::Danger));
  if (file.runs) {
    column().append(*Told(
        T_("burner_file_runs", "This file can run code. Save it only if you trust who sent it."),
        Tone::Danger));
  }
  said_ = MakeNote({});
  said_->set_margin(0);
  said_->set_visible(false);
  column().append(*said_);

  // saving is the way on where the file may not be opened, and no more than that where
  // something is wrong with it
  const bool plain = !file.can_open && !file.runs && !file.disagrees;
  save_ = MakeButton(plain ? ButtonKind::Primary : ButtonKind::Secondary,
                     {T_("save", "Save"), [this] { Save(); }});
  foot_.set_homogeneous(true);
  foot_.append(*save_);
  if (file.can_open) {
    open_ = MakeButton(ButtonKind::Primary, {T_("migration_bar_open", "Open"), [this] { Open(); }});
    foot_.append(*open_);
  }
  for (Gtk::Button* button : {save_, open_}) {
    if (!button) continue;
    button->set_hexpand(true);
    WrapButton(*button);
  }
  SetFoot(foot_);
}

MailFileSheet::~MailFileSheet() {
  // what is on its way is for nobody now
  if (reading_) ways_.drop();
}

void MailFileSheet::Say(Step step, const std::string& words) {
  step_ = step;
  const bool busy = step == Step::Reading;
  for (Gtk::Button* button : {save_, open_}) {
    if (button) button->set_sensitive(!busy);
  }
  ShowSaid(*said_, busy ? T_("burner_file_reading", "Getting the file…") : words);
}

void MailFileSheet::NotRead(const std::optional<urnet::SidecarMailFileCopy>& copy) {
  const std::string error = copy ? copy->error_id : std::string();
  if (error == urnet::SidecarMailFileCopyGone) {
    Say(Step::NotRead, T_("burner_gone", "This message isn’t here any more."));
  } else if (error == urnet::SidecarMailFileCopyOffline) {
    const std::string receiver = CalledText(copy->receiver);
    Say(Step::NotRead,
        Format(T_("burner_search_device_offline", "{} is offline"),
               receiver.empty() ? T_("burner_provider_other_device", "another device") : receiver));
  } else {
    Say(Step::NotRead, T_("burner_file_failed", "The file couldn’t be read. Try again."));
  }
}

// The dialog asks before it replaces a file.
void MailFileSheet::Save() {
  auto dialog = Gtk::FileDialog::create();
  dialog->set_title(T_("save", "Save"));
  dialog->set_initial_name(file_.name.empty() ? T_("burner_attachment", "Attachment") : file_.name);
  dialog->save(*this, [this, dialog, alive = std::weak_ptr<bool>(alive_)](
                          const Glib::RefPtr<Gio::AsyncResult>& result) {
    Glib::RefPtr<Gio::File> target;
    try {
      target = dialog->save_finish(result);
    } catch (const Glib::Error&) {
      return;  // closed without a choice
    }
    if (!alive.expired() && target) SaveTo(target);
  });
}

// The system copies it, so whatever it keeps with a file goes along.
void MailFileSheet::SaveTo(const Glib::RefPtr<Gio::File>& target) {
  Say(Step::Reading);
  reading_ = true;
  ways_.read([this, target,
              alive = std::weak_ptr<bool>(alive_)](std::optional<urnet::SidecarMailFileCopy> copy) {
    // the person closed the sheet meanwhile, and what it wrote is gone
    if (alive.expired()) return;
    reading_ = false;
    if (!copy || copy->path.empty()) {
      NotRead(copy);
      return;
    }
    const bool stood = target->query_exists();
    const auto source = Gio::File::create_for_path(copy->path);
    source->copy_async(
        target,
        // it ends whether or not the sheet is still open
        [this, source, target, stood, mark = ways_.mark,
         alive](const Glib::RefPtr<Gio::AsyncResult>& result) {
          bool saved = false;
          try {
            saved = source->copy_finish(result);
          } catch (const Glib::Error&) {
          }
          if (saved) {
            mark(target->get_path());
          } else if (!stood) {
            // no half of it stays where there was nothing
            try {
              target->remove();
            } catch (const Glib::Error&) {
            }
          }
          // with the sheet closed, the screen may have asked for another file by now: that, or
          // its end, lets this copy go
          if (alive.expired()) return;
          ways_.drop();
          Say(saved ? Step::Saved : Step::NotSaved,
              saved ? T_("burner_file_saved", "Saved")
                    : T_("burner_file_save_failed", "The file wasn’t saved. Try again."));
        },
        Gio::File::CopyFlags::OVERWRITE | Gio::File::CopyFlags::TARGET_DEFAULT_PERMS);
  });
}

// It stays until the page is left: the program that opens it reads it when it likes.
void MailFileSheet::Open() {
  Say(Step::Reading);
  reading_ = true;
  ways_.read(
      [this, alive = std::weak_ptr<bool>(alive_)](std::optional<urnet::SidecarMailFileCopy> copy) {
        if (alive.expired()) return;
        reading_ = false;
        if (!copy || copy->path.empty()) {
          NotRead(copy);
          return;
        }
        gchar* uri = g_filename_to_uri(copy->path.c_str(), nullptr, nullptr);
        // in a Flatpak the portal alone can
        const bool opened =
            uri && (ext_launch::OpenUri(uri) || ext_launch::OpenFile(copy->path));
        g_free(uri);
        Say(opened ? Step::None : Step::NotOpened,
            opened ? "" : T_("something_went_wrong", "Something went wrong."));
      });
}

}  // namespace urnw::sidecar::burner
