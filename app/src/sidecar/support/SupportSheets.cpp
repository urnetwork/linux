// SPDX-License-Identifier: MPL-2.0
#include "sidecar/support/SupportSheets.hpp"

#include <algorithm>
#include <thread>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/support/SupportWords.hpp"

namespace urnw::sidecar::support {
namespace {

constexpr int kThumbnail = 72;
constexpr int kBundleHeight = 280;

void MakeError(Gtk::Label& label) {
  label.add_css_class("ur-sc-error");
  label.set_xalign(0);
  label.set_wrap(true);
  label.set_visible(false);
}

void SetLine(Gtk::Label& label, const std::string& text) {
  label.set_text(text);
  label.set_visible(!text.empty());
}

FootButton CloseButton(Gtk::Window& sheet) {
  return {ButtonKind::Secondary, {T_("close", "Close"), [&sheet] { sheet.close(); }}};
}

// Draws the picture at `path` in `into`, decoded off the main loop, its longest side
// `edge` at most.
void LoadPicture(const std::string& path, int edge, const Glib::RefPtr<Gtk::Picture>& into,
                 const std::shared_ptr<bool>& alive) {
  struct Loaded {
    std::weak_ptr<bool> alive;
    Glib::RefPtr<Gtk::Picture> into;
    GBytes* bytes = nullptr;
    int width = 0;
    int height = 0;
    int stride = 0;
    bool alpha = false;
  };
  auto loaded = std::make_shared<Loaded>();
  loaded->alive = alive;
  loaded->into = into;
  std::thread([loaded, path, edge] {
    if (GdkPixbuf* image =
            gdk_pixbuf_new_from_file_at_scale(path.c_str(), edge, edge, TRUE, nullptr)) {
      loaded->bytes = gdk_pixbuf_read_pixel_bytes(image);
      loaded->width = gdk_pixbuf_get_width(image);
      loaded->height = gdk_pixbuf_get_height(image);
      loaded->stride = gdk_pixbuf_get_rowstride(image);
      loaded->alpha = gdk_pixbuf_get_has_alpha(image);
      g_object_unref(image);
    }
    // the picture is the main loop's: it is only touched, and let go, there
    auto* back = new std::shared_ptr<Loaded>(std::move(loaded));
    g_idle_add_once(
        [](gpointer data) {
          const std::unique_ptr<std::shared_ptr<Loaded>> held(
              static_cast<std::shared_ptr<Loaded>*>(data));
          Loaded& loaded = **held;
          if (!loaded.bytes) return;
          if (!loaded.alive.expired()) {
            GdkTexture* texture = gdk_memory_texture_new(
                loaded.width, loaded.height, loaded.alpha ? GDK_MEMORY_R8G8B8A8 : GDK_MEMORY_R8G8B8,
                loaded.bytes, static_cast<gsize>(loaded.stride));
            gtk_picture_set_paintable(loaded.into->gobj(), GDK_PAINTABLE(texture));
            g_object_unref(texture);
          }
          g_bytes_unref(loaded.bytes);
        },
        back);
  }).detach();
}

}  // namespace

// ---- the notice (S3) -----------------------------------------------------------

NoticeSheet::NoticeSheet(Gtk::Widget& over, Asks ask, bool asksFirst, std::function<void()> left)
    : LiveSheet(over,
                asksFirst ? T_("support_first_title", "Before your first message")
                          : T_("support_urnetwork", "URnetwork support"),
                std::move(left)),
      ask_(std::move(ask)) {
  MakeError(error_);
  column().append(error_);
  column().append(text_);
  SetFoot(foot_);
}

void NoticeSheet::Show(const Snapshot& snapshot) {
  if (!snapshot.notice) return;
  const auto& notice = *snapshot.notice;
  const auto edition = [version = notice.text_version, revision = notice.text_revision,
                        locale = notice.locale](auto act) {
    return [version, revision, locale, act](const Controller& c) {
      (c.*act)(version, revision, locale);
    };
  };
  // exactly the text on screen is the one that is seen, and agreed to
  const std::string shown = std::to_string(notice.text_version) + "/" +
                            std::to_string(notice.text_revision) + "/" + notice.locale;
  if (opened_ != shown) {
    opened_ = shown;
    ask_(edition(&Controller::openedNotice));
  }
  std::string error;
  if (snapshot.notice_error_id == urnet::SidecarSupportNoticeErrorChanged) {
    error = T_("support_notice_changed", "Support’s notice has changed");
  } else if (!snapshot.notice_error_id.empty()) {
    error = T_("support_not_saved", "That wasn’t saved");
  }
  SetLine(error_, error);
  text_.Show(notice);
  if (notice.acknowledged) {
    // it only shows the text: nothing waits for its end
    if (foot_.primary()) SetAccept(*foot_.primary(), "", false);
    foot_.Show({CloseButton(*this)});
    return;
  }
  foot_.Show(
      {{ButtonKind::Secondary, {T_("not_now", "Not now"), [this] { close(); }}},
       {ButtonKind::Primary,
        {T_("support_understand", "I understand"),
         [this, acknowledge = edition(&Controller::acknowledgeNotice)] {
           if (isRead()) ask_(acknowledge);
         }},
        snapshot.notice_busy}});
  SetAccept(*foot_.primary(), shown, !snapshot.notice_busy);
}

// ---- what to add (S2) ----------------------------------------------------------

AttachSheet::AttachSheet(Gtk::Widget& over, Asks ask, std::function<void()> pick,
                         std::function<void()> left)
    : LiveSheet(over, T_("support_attach_title", "Add to your message"), std::move(left)),
      ask_(std::move(ask)),
      pick_(std::move(pick)) {
  column().append(screenshot_);
  pictures_.set_selection_mode(Gtk::SelectionMode::NONE);
  pictures_.set_column_spacing(8);
  pictures_.set_row_spacing(8);
  pictures_.set_halign(Gtk::Align::START);
  pictures_.set_visible(false);
  column().append(pictures_);
  more_ = MakeButton(ButtonKind::Text, {T_("choose_photo", "Choose photo"), [this] { pick_(); }});
  more_->set_halign(Gtk::Align::START);
  more_->set_visible(false);
  column().append(*more_);
  refused_ = MakeNote({});
  refused_->set_visible(false);
  column().append(*refused_);
  column().append(bundle_);
  // none is taken here yet
  logs_.Show({"logs"}, [](Row& row, size_t) {
    row.SetTitle(T_("support_attach_device_logs_computer", "This computer’s logs"));
    row.SetNote(T_("coming_soon", "Coming soon"));
    row.set_sensitive(false);
  });
  column().append(logs_);
  column().append(*MakeNote(
      T_("support_attach_note",
         "Preview what you add before you send it. Nothing is attached unless you check it.")));
  SetFoot(foot_);
}

void AttachSheet::Show(const Snapshot& snapshot, bool picking, bool failed) {
  static const urnet::SidecarSupportAttachments nothing;
  const auto& selection = snapshot.selection ? *snapshot.selection : nothing;
  const auto& files = ValuesOf(selection.files);
  const bool busy = picking || snapshot.selection_busy;
  // an action is made anew each time it is set, so the row is another one without
  const std::string kind = busy ? "busy" : files.empty() ? "none" : "some";
  screenshot_.Show({kind}, [&](Row& row, size_t) {
    row.SetTitle(T_("support_attach_screenshot", "Screenshot"));
    const auto count = static_cast<int64_t>(files.size());
    row.SetNote(
        count ? Format(TN_("support_screenshots", "{} screenshot", "{} screenshots", count), count)
              : std::string());
    if (busy) {
      row.SetBusy(true);
    } else if (files.empty()) {
      row.SetAction({T_("choose_photo", "Choose photo"), [this] { pick_(); }});
    } else {
      row.SetSwitch(selection.files_checked, [this](bool on) {
        ask_([on](const Controller& c) { c.setFilesChecked(on); });
      });
    }
  });
  ShowPictures(files, static_cast<int64_t>(files.size()) < snapshot.file_max_count && !busy);
  std::string refused;
  if (snapshot.selection_error_id == urnet::SidecarSupportFileErrorLimit) {
    refused = Format(TN_("support_image_limit", "At most {} screenshot in one message",
                         "At most {} screenshots in one message", snapshot.file_max_count),
                     snapshot.file_max_count);
  } else if (failed || snapshot.selection_error_id == urnet::SidecarSupportFileErrorRefused) {
    refused = T_("support_image_refused", "A screenshot couldn’t be attached");
  }
  SetLine(*refused_, refused);

  bundle_.Show({"attach", "preview"}, [&](Row& row, size_t index) {
    if (index == 0) {
      row.SetTitle(T_("support_attach_bundle", "Support bundle"));
      row.SetNote(T_("support_attach_bundle_line",
                     "What the app did lately: codes, counts and times, never content"));
      row.SetSwitch(selection.bundle_checked, [this](bool on) {
        ask_([on](const Controller& c) { c.setBundleChecked(on); });
      });
      return;
    }
    row.SetTitle(T_("support_preview", "Preview"));
    row.SetGo();
    row.OnPress([this] { ask_([](const Controller& c) { c.readBundle(); }); });
  });

  const int64_t count = selection.checked_count;
  foot_.Show({{ButtonKind::Primary,
               {count == 0 ? std::string(T_("done", "Done"))
                           : Format(TN_("support_attach_add", "Add {} item", "Add {} items", count),
                                    count),
                [this] { ask_([](const Controller& c) { c.attach(); }); }, false, !busy}}});
}

// Each picture as it will be sent, small: a press shows it whole.
void AttachSheet::ShowPictures(const std::vector<urnet::SidecarSupportFile>& files, bool canAdd) {
  more_->set_visible(!files.empty() && canAdd);
  pictures_.set_visible(!files.empty());
  std::vector<std::string> keys;
  for (const auto& file : files) keys.push_back(file.key);
  if (keys == pictureKeys_) return;
  pictureKeys_ = keys;
  while (auto* child = pictures_.get_first_child()) pictures_.remove(*child);
  for (const auto& file : files) {
    auto picture = Glib::make_refptr_for_instance(new Gtk::Picture());
    picture->set_content_fit(Gtk::ContentFit::COVER);
    picture->set_size_request(kThumbnail, kThumbnail);
    picture->set_can_shrink(true);
    kit::MarkDecorative(*picture);
    LoadPicture(file.path, 2 * kThumbnail, picture, alive_);
    auto* open = Gtk::make_managed<Gtk::Button>();
    open->set_child(*picture);
    open->add_css_class("ur-sc-iconbutton");
    open->set_overflow(Gtk::Overflow::HIDDEN);
    kit::SetAccessibleLabel(*open, JoinFacts({T_("support_preview", "Preview"), file.name}));
    open->signal_clicked().connect([this, file] { OpenPicture(file); });
    auto* cell = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
    cell->append(*open);
    auto* remove = MakeIconButton(
        "window-close-symbolic", JoinFacts({T_("remove", "Remove"), file.name}),
        [this, key = file.key] { ask_([key](const Controller& c) { c.removeFile(key); }); });
    remove->set_halign(Gtk::Align::CENTER);
    cell->append(*remove);
    pictures_.append(*cell);
  }
}

void AttachSheet::OpenPicture(const urnet::SidecarSupportFile& file) {
  auto* sheet = new Sheet(*this, T_("support_preview", "Preview"));
  auto picture = Glib::make_refptr_for_instance(new Gtk::Picture());
  picture->set_content_fit(Gtk::ContentFit::SCALE_DOWN);
  picture->set_can_shrink(true);
  gtk_picture_set_alternative_text(picture->gobj(), file.name.c_str());
  sheet->column().append(*picture);
  LoadPicture(file.path, 1600, picture, alive_);
  sheet->signal_hide().connect([sheet] { delete sheet; });
  sheet->present();
}

// ---- the support bundle ----------------------------------------------------------

BundleSheet::BundleSheet(Gtk::Widget& over, Asks ask, std::function<void()> left)
    : LiveSheet(over, T_("support_attach_bundle", "Support bundle"), std::move(left)) {
  count_ = MakeParagraph({});
  omitted_ = MakeNote({});
  // under a paragraph and not under a card, so it starts where that does
  omitted_->set_margin_start(0);
  content_.append(*count_);
  content_.append(*omitted_);
  // its own scroller: a bundle holds hundreds of lines
  lines_.set_editable(false);
  lines_.set_cursor_visible(false);
  lines_.set_monospace(true);
  lines_.set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
  lines_.set_margin(8);
  lines_.add_css_class("ur-sc-code");
  kit::SetAccessibleLabel(lines_, T_("support_attach_bundle", "Support bundle"));
  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_propagate_natural_height(true);
  scroller->set_min_content_height(kBundleHeight);
  scroller->set_max_content_height(kBundleHeight);
  scroller->set_child(lines_);
  scroller->add_css_class("ur-sc-field");
  content_.append(*scroller);
  read_.OnRetry([ask = std::move(ask)] { ask([](const Controller& c) { c.readBundle(); }); });
  column().append(read_);
  SetFoot(foot_);
  foot_.Show({CloseButton(*this)});
}

void BundleSheet::Show(const urnet::SidecarSupportBundle& bundle) {
  const std::string events =
      Format(TN_("support_bundle_events", "{} event", "{} events", bundle.event_count),
             bundle.event_count);
  const ReadWords words{events,
                        T_("load_failed", "Couldn't load. Check your connection and try again.")};
  read_.Show(bundle.read ? ReadViewOf(*bundle.read, words)
                         : UnavailableView(words));
  count_->set_text(events);
  SetLine(*omitted_, bundle.omitted_count > 0
                         ? Format(TN_("support_bundle_omitted", "{} older event left out",
                                      "{} older events left out", bundle.omitted_count),
                                  bundle.omitted_count)
                         : std::string());
  if (lines_.get_buffer()->get_text().raw() != bundle.text)
    lines_.get_buffer()->set_text(bundle.text);
}

// ---- agents ----------------------------------------------------------------------

AgentsSheet::AgentsSheet(Gtk::Widget& over, Asks ask, std::function<void()> left)
    : LiveSheet(over, T_("support_agents", "Your agents"), std::move(left)), ask_(std::move(ask)) {
  MakeError(error_);
  column().append(error_);
  column().append(may_);
  SetFoot(foot_);
  foot_.Show({CloseButton(*this)});
}

void AgentsSheet::Show(const Snapshot& snapshot) {
  if (!snapshot.agents) return;
  const urnet::SidecarSupportAgents agents = *snapshot.agents;
  SetLine(error_, snapshot.failed_act_id == urnet::SidecarSupportActAgents
                      ? T_("support_not_saved", "That wasn’t saved")
                      : "");
  may_.Show({"write", "attach"}, [&](Row& row, size_t index) {
    const bool write = index == 0;
    const bool off = write ? agents.network_write_off : agents.network_attach_off;
    row.SetTitle(write ? T_("support_agents_write", "Can write to support")
                       : T_("support_agents_logs", "Can attach the support bundle"));
    row.ShowWhole();
    row.SetNote(off ? T_("support_agents_policy", "Your network’s policy keeps this off.") : "");
    row.SetSwitch(write ? agents.may_write : agents.may_attach, [this, write, agents](bool on) {
      ask_([write, agents, on](const Controller& c) {
        c.setAgents(write ? on : agents.may_write, write ? agents.may_attach : on);
      });
    });
    row.set_sensitive(!agents.busy && !agents.network_write_off &&
                      (write || (agents.may_write && !agents.network_attach_off)));
  });
}

// ---- the person's own record -------------------------------------------------------

ErasureSheet::ErasureSheet(Gtk::Widget& over, Asks ask, std::function<void()> left)
    : LiveSheet(over, T_("support_erase_title", "Erase your record too?"), std::move(left)),
      ask_(std::move(ask)) {
  words_ = MakeParagraph({});
  column().append(*words_);
  team_ = MakeNote(T_("support_erase_team",
                      "Your team’s record keeps a line about it until an admin erases it."));
  team_->set_margin_start(0);
  column().append(*team_);
  SetFoot(foot_);
}

void ErasureSheet::Show(const urnet::SidecarSupportErasure& erasure) {
  const bool offered = erasure.state_id == urnet::SidecarSupportErasureOffered;
  const bool failed = erasure.state_id == urnet::SidecarSupportErasureFailed;
  std::string words;
  if (offered) {
    words = Format(T_("support_erase_text",
                      "Support deleted its copy of #{}. Your vault still holds your own record of "
                      "it. Erasing can’t be undone."),
                   erasure.entry);
  } else if (erasure.state_id == urnet::SidecarSupportErasureRuns) {
    words = Format(T_("support_erase_runs", "Erasing your record of #{}…"), erasure.entry);
  } else if (erasure.state_id == urnet::SidecarSupportErasureDone) {
    words = Format(T_("support_erase_done", "Your record of #{} is erased."), erasure.entry);
  } else {
    words =
        Format(T_("support_erase_failed", "Your record of #{} couldn’t be erased."), erasure.entry);
  }
  words_->set_text(words);
  team_->set_visible(erasure.team_keeps_row);
  if (!offered && !failed) {
    foot_.Show({CloseButton(*this)});
    return;
  }
  foot_.Show({{ButtonKind::Secondary, {T_("not_now", "Not now"), [this] { close(); }}},
              {ButtonKind::Primary,
               {failed ? T_("retry", "Retry") : T_("support_erase", "Erase my record"),
                // the item this question names, and no other
                [this, entry = erasure.entry] {
                  ask_([entry](const Controller& c) { c.eraseRecord(entry); });
                },
                true}}});
}

}  // namespace urnw::sidecar::support
