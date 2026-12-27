// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/git/KeyForm.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/git/GitWords.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr size_t kMost = urnet::SidecarGitKeyFileMaxByteCount;

using Controller = urnet::SidecarGitViewController;

constexpr const char* kMake = "make";
constexpr const char* kBring = "bring";
// what the sdk calls a key that has no name: a product's name, the same in every language
constexpr const char* kDefaultName = "URnetwork";

}  // namespace

KeyForm::KeyForm(const std::string& name, std::function<void()> changed)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 16), changed_(std::move(changed)) {
  choice_ = Gtk::make_managed<Choice>(
      T_("git_key", "SSH key"),
      std::vector<Option>{{kMake, T_("git_key_make", "Make a key")},
                          {kBring, T_("git_key_bring", "Use my key")}},
      [this](const std::string& id) { SetBrings(id == kBring); });
  append(*choice_);
  note_ = MakeNote({});
  append(*note_);

  own_.append(*MakeActions({{T_("choose_file", "Choose file"), [this] { ChooseFile(); }},
                            {T_("top200_sign_paste", "Paste"), [this] { Paste(); }}}));
  own_.append(said_);
  auto* lines = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  auto* label = Gtk::make_managed<Gtk::Label>(T_("git_passphrase", "Passphrase"));
  label->add_css_class("ur-sc-detail");
  label->set_xalign(0);
  label->set_wrap(true);
  lines->append(*label);
  passphrase_ = account::MakeSecretEntry(T_("git_passphrase", "Passphrase"));
  lines->append(*passphrase_);
  passphraseNote_ = MakeNote({});
  lines->append(*passphraseNote_);
  own_.append(*lines);
  append(own_);

  name_ = Gtk::make_managed<account::LineField>(T_("git_key_name", "Name for this key"));
  name_->SetPlaceholder(kDefaultName);
  name_->Fill(name);
  append(*name_);
  ShowRefusal({});
  choice_->Set(kMake);
  SetBrings(false);
}

KeyForm::~KeyForm() {
  reading_->cancel();
  // GTK's password buffer overwrites what it drops
  gtk_editable_set_text(GTK_EDITABLE(passphrase_->gobj()), "");
}

void KeyForm::SetBrings(bool brings) {
  brings_ = brings;
  own_.set_visible(brings);
  SetWords(*note_,
           brings ? T_("git_key_bring_note", "A private key of your own, as a file or copied text.")
                  : T_("git_key_make_note",
                       "This device makes a new key. You then add its public half at the host."));
  if (!brings) Forget();
  changed_();
}

// What was picked or typed for a key of their own isn't kept for one that is made.
void KeyForm::Forget() {
  reading_->cancel();
  reading_ = Gio::Cancellable::create();
  brought_.reset();
  said_.Show("");
  gtk_editable_set_text(GTK_EDITABLE(passphrase_->gobj()), "");
}

// The system's own dialog, where the system opens it.
void KeyForm::ChooseFile() {
  auto* window = dynamic_cast<Gtk::Window*>(get_root());
  if (!window) return;
  const auto dialog = Gtk::FileDialog::create();
  dialog->set_title(T_("git_key_bring", "Use my key"));
  dialog->open(
      *window,
      [this, dialog, reading = reading_](const Glib::RefPtr<Gio::AsyncResult>& result) {
        Glib::RefPtr<Gio::File> file;
        try {
          file = dialog->open_finish(result);
        } catch (const Glib::Error&) {
          return;  // closed without a choice
        }
        if (file && !reading->is_cancelled()) Read(file);
      },
      reading_);
}

// All of it or nothing. The file stays where it is, and its bytes go into one buffer.
void KeyForm::Read(const Glib::RefPtr<Gio::File>& file) {
  reading_->cancel();
  const auto reading = reading_ = Gio::Cancellable::create();
  const std::string name = file->get_basename();
  file->read_async(
      [this, file, name, reading](Glib::RefPtr<Gio::AsyncResult>& opened) {
        Glib::RefPtr<Gio::FileInputStream> stream;
        try {
          stream = file->read_finish(opened);
        } catch (const Glib::Error&) {
          // it can't be read: said as what it isn't
        }
        if (reading->is_cancelled()) return;
        if (!stream) {
          Take(nullptr, {});
          return;
        }
        const std::shared_ptr<KeyBytes> room = KeyBytes::Room(kMost);
        stream->read_all_async(
            room->data(), room->room(),
            [this, stream, room, name, reading](Glib::RefPtr<Gio::AsyncResult>& read) {
              gsize count = 0;
              bool whole = false;
              try {
                whole = stream->read_all_finish(read, count);
              } catch (const Glib::Error&) {
                // it ended early
              }
              if (reading->is_cancelled()) return;
              Take(whole && room->Took(count) ? room : nullptr, name);
            },
            reading);
      },
      reading);
}

// The clipboard is read on the press alone. GTK's own copy of the text is overwritten too.
void KeyForm::Paste() {
  reading_->cancel();
  const auto reading = reading_ = Gio::Cancellable::create();
  const auto clipboard = get_clipboard();
  clipboard->read_text_async(
      [this, clipboard, reading](Glib::RefPtr<Gio::AsyncResult>& result) {
        char* text = gdk_clipboard_read_text_finish(clipboard->gobj(), result->gobj(), nullptr);
        std::shared_ptr<KeyBytes> key = KeyBytes::Of(text, kMost);
        if (text) explicit_bzero(text, strlen(text));
        g_free(text);
        if (reading->is_cancelled()) return;
        if (key && key->size() == 0) key.reset();
        Take(key, T_("git_key_pasted", "Copied text"));
      },
      reading);
}

void KeyForm::Take(const std::shared_ptr<KeyBytes>& key, const std::string& name) {
  brought_ = key;
  said_.Show(key ? Format(T_("git_key_chosen", "Ready: {}"),
                          InSentence(SanitizeExternalDisplayText(name)))
                 : GitRefusalWords(urnet::SidecarGitRefusedKeyNotPrivate));
  changed_();
}

bool KeyForm::ShowRefusal(const std::string& refusal) {
  const bool about = brings_ && (refusal == urnet::SidecarGitRefusedKeyPassphrase ||
                                 refusal == urnet::SidecarGitRefusedWrongPassphrase);
  if (about) {
    passphrase_->add_css_class("error");
  } else {
    passphrase_->remove_css_class("error");
  }
  gtk_accessible_update_state(GTK_ACCESSIBLE(passphrase_->gobj()), GTK_ACCESSIBLE_STATE_INVALID,
                              about ? GTK_ACCESSIBLE_INVALID_TRUE : GTK_ACCESSIBLE_INVALID_FALSE,
                              -1);
  SetWords(*passphraseNote_, about ? GitRefusalWords(refusal)
                                   : T_("git_passphrase_note",
                                        "Only if your key has one. It isn’t kept."));
  return about;
}

// Copies go to the controller, which clears them: another try has the key still. Where the
// page has gone meanwhile nobody takes them, and they are overwritten as they go.
void KeyForm::Send(const std::string& replaces, const GitAct& act) {
  if (!canSend()) return;
  const std::string name = name_->text();
  if (!brings_) {
    act([replaces, name](const Controller& c) { c.makeKey(replaces, name); });
    return;
  }
  const std::shared_ptr<KeyBytes> passphrase =
      KeyBytes::Of(gtk_editable_get_text(GTK_EDITABLE(passphrase_->gobj())), kMost);
  if (!passphrase) return;
  act([replaces, name, key = brought_->Copy(), passphrase](const Controller& c) {
    c.bringKey(replaces, name, key->data(), key->size(), passphrase->data(), passphrase->size());
  });
}

#ifdef UR_DEVELOPER_SHELL
void KeyForm::ShowBrought(const std::string& name) {
  choice_->Set(kBring);
  SetBrings(true);
  const std::shared_ptr<KeyBytes> nothing = KeyBytes::Room(kMost);
  nothing->Took(1);
  Take(nothing, name);
}
#endif

}  // namespace urnw::sidecar::bot
