// SPDX-License-Identifier: MPL-2.0
#include "ServiceSetup.hpp"

#include <utility>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ServiceWords.hpp"
#include "Ui.hpp"
#include "UrTheme.hpp"

namespace urnw {
namespace {

constexpr int kDialogWidth = 400;  // the web app's
constexpr int kLookMillis = 1000;  // while the dialog waits for the service

Glib::ustring Shown(const service_words::Text& text) {
  return text ? Glib::ustring(T_(text.key, text.english)) : Glib::ustring();
}

Gtk::Label* MakeWords(const char* cssClass, float align) {
  auto* label = Gtk::make_managed<Gtk::Label>();
  label->add_css_class(cssClass);
  label->set_xalign(align);
  label->set_justify(align == 0 ? Gtk::Justification::LEFT : Gtk::Justification::CENTER);
  label->set_wrap(true);
  label->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  label->set_visible(false);
  return label;
}

Gtk::Image* MakeWarning(int pixels) {
  auto* icon = Gtk::make_managed<Gtk::Image>();
  icon->set_from_icon_name("dialog-warning-symbolic");
  icon->set_pixel_size(pixels);
  icon->add_css_class("ur-key-icon-danger");
  kit::MarkDecorative(*icon);
  return icon;
}

// What the control session found, by the sdk's names for it.
const char* SessionId(const SdkHost::ServiceSession& session) {
  switch (session.state) {
    case DaemonSessionState::Ok:
      return urnet::LinuxServiceSessionOk;
    case DaemonSessionState::DaemonTooOld:
      return urnet::LinuxServiceSessionServiceOlder;
    case DaemonSessionState::ClientTooOld:
      return urnet::LinuxServiceSessionAppOlder;
    case DaemonSessionState::SdkMismatch:
      return urnet::LinuxServiceSessionDiffers;
    case DaemonSessionState::Error:
      return urnet::LinuxServiceSessionOther;
    case DaemonSessionState::Unreachable:
      break;
  }
  switch (session.unreachableReason) {
    case DaemonUnreachableReason::SocketMissing:
      return urnet::LinuxServiceSessionMissing;
    case DaemonUnreachableReason::PermissionDenied:
      return urnet::LinuxServiceSessionRefused;
    case DaemonUnreachableReason::StaleSandboxMount:
      return urnet::LinuxServiceSessionStale;
    case DaemonUnreachableReason::None:
    case DaemonUnreachableReason::Other:
      break;
  }
  return urnet::LinuxServiceSessionOther;
}

}  // namespace

// ---- the banner --------------------------------------------------------------------

class ServiceSetup::Banner : public Gtk::Box {
 public:
  Banner(ServiceSetup& setup, std::string need)
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, 12), setup_(setup), need_(std::move(need)) {
    g_object_set(gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_ALERT, nullptr);
    add_css_class("ur-service-banner");
    auto* icon = MakeWarning(18);
    icon->set_valign(Gtk::Align::START);
    append(*icon);
    auto* column = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
    column->set_hexpand(true);
    title_ = MakeWords("ur-service-title", 0);
    body_ = MakeWords("ur-service-body", 0);
    // a wrapping label's natural width is its whole text
    for (Gtk::Label* label : {title_, body_}) label->set_max_width_chars(24);
    action_ = Gtk::make_managed<Gtk::Button>();
    action_->add_css_class("ur-pane-primary");
    action_->set_halign(Gtk::Align::START);
    action_->signal_clicked().connect([this] { setup_.Press(need_); });
    column->append(*title_);
    column->append(*body_);
    column->append(*action_);
    append(*column);
    setup_.signal_changed().connect(sigc::mem_fun(*this, &Banner::Render));
    Render();
  }

 private:
  void Render() {
    const bool shows = setup_.Shows(need_);
    if (shows) {
      const service_words::Words words = service_words::Banner(setup_.snapshot(), need_);
      kit::SetTextOrCollapse(*title_, Shown(words.title));
      kit::SetTextOrCollapse(*body_, Shown(words.body));
      action_->set_label(Shown(words.action));
      action_->set_visible(static_cast<bool>(words.action));
    }
    set_visible(shows);
  }

  ServiceSetup& setup_;
  const std::string need_;
  Gtk::Label* title_ = nullptr;
  Gtk::Label* body_ = nullptr;
  Gtk::Button* action_ = nullptr;
};

// ---- the dialog --------------------------------------------------------------------

class ServiceSetup::Dialog : public Gtk::Window {
 public:
  explicit Dialog(ServiceSetup& setup) : setup_(setup) {
    set_transient_for(setup.parent_);
    set_modal(true);
    set_default_size(kDialogWidth, -1);
    set_resizable(false);
    set_hide_on_close(true);
    add_css_class("ur-sheet");
    add_css_class("ur-service-dialog");
    AddEscapeToClose(*this);
    hides_ = signal_hide().connect([this] { setup_.Dismiss(); });

    auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
    box->set_margin(24);
    icon_ = MakeWarning(28);
    icon_->add_css_class("ur-service-round");
    icon_->set_halign(Gtk::Align::CENTER);
    box->append(*icon_);
    title_ = MakeWords("ur-service-title", 0.5);
    g_object_set(title_->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
    error_ = MakeWords("ur-service-error", 0.5);
    body_ = MakeWords("ur-service-body", 0.5);
    more_ = MakeWords("ur-service-body", 0.5);
    progress_.set_visible(false);
    // a command reads from the left in every language
    command_ = MakeWords("ur-service-command", 0);
    command_->set_direction(Gtk::TextDirection::LTR);
    command_->set_selectable(true);
    waiting_ = MakeWords("ur-service-body", 0.5);
    for (Gtk::Widget* widget : std::initializer_list<Gtk::Widget*>{
             title_, error_, body_, more_, &progress_, command_, waiting_}) {
      box->append(*widget);
    }
    primary_ = Gtk::make_managed<Gtk::Button>();
    primary_->add_css_class("ur-pane-primary");
    primary_->signal_clicked().connect([this] { Primary(); });
    copy_ = Gtk::make_managed<Gtk::Button>(T_("linux_service_copy_command", "Copy command"));
    copy_->add_css_class("ur-pane-secondary");
    copy_->signal_clicked().connect([this] { Copy(); });
    close_ = Gtk::make_managed<Gtk::Button>();
    close_->add_css_class("ur-pane-secondary");
    close_->signal_clicked().connect([this] { set_visible(false); });
    for (Gtk::Button* button : {primary_, copy_, close_}) box->append(*button);
    set_child(*box);
  }

  void Render() {
    const urnet::LinuxServiceSnapshot& now = setup_.snapshot();
    const service_words::Words words = service_words::Step(now);
    const bool changed = now.step != step_ || now.error_id != errorId_;
    const bool person =  // the person finishes it themselves
        now.step == urnet::LinuxServiceStepPackage || now.step == urnet::LinuxServiceStepCommand;
    const bool runs = now.step == urnet::LinuxServiceStepDownloading ||
                      now.step == urnet::LinuxServiceStepInstalling;
    const bool done = now.step == urnet::LinuxServiceStepDone;

    set_title(Shown(words.title));
    icon_->set_from_icon_name(done ? "object-select-symbolic" : "dialog-warning-symbolic");
    icon_->set_visible(done || now.step == urnet::LinuxServiceStepAbout);
    kit::SetTextOrCollapse(*title_, Shown(words.title));
    kit::SetTextOrCollapse(*error_, Shown(service_words::Error(now.error_id)));
    kit::SetTextOrCollapse(*body_, Shown(words.body));
    kit::SetTextOrCollapse(*more_, now.step == urnet::LinuxServiceStepAbout
                                       ? Shown(service_words::AboutMore(now))
                                       : Glib::ustring());
    kit::SetTextOrCollapse(*command_, person ? Glib::ustring(now.command) : Glib::ustring());
    kit::SetTextOrCollapse(*waiting_,
                           person ? Glib::ustring(T_("linux_service_waiting",
                                                     "This goes on by itself once the service is "
                                                     "there."))
                                  : Glib::ustring());
    progress_.set_visible(runs);
    pulse_.disconnect();
    if (now.step == urnet::LinuxServiceStepDownloading && 0 <= now.percent) {
      progress_.set_fraction(static_cast<double>(now.percent) / 100);
    } else if (runs) {
      pulse_ = Glib::signal_timeout().connect([this] { return progress_.pulse(), true; }, 120);
    }

    primary_->set_label(Shown(words.action));
    primary_->set_visible(static_cast<bool>(words.action));
    copy_->set_visible(now.step == urnet::LinuxServiceStepPackage);
    close_->set_label(now.step == urnet::LinuxServiceStepDownloading ? T_("cancel", "Cancel")
                                                                     : T_("close", "Close"));
    close_->set_visible(!done);
    if (!changed) return;
    step_ = now.step;
    errorId_ = now.error_id;
    copied_.disconnect();
    // the keyboard goes on at the step's button, and a screen reader with its name
    set_focus(words.action ? *primary_ : *close_);
  }

  ~Dialog() override {
    hides_.disconnect();
    pulse_.disconnect();
    copied_.disconnect();
  }

 private:
  void Primary() {
    const urnet::LinuxServiceSnapshot now = setup_.snapshot();
    if (now.step == urnet::LinuxServiceStepCommand) {
      Copy();
    } else if (now.step == urnet::LinuxServiceStepPackage) {
      ext_launch::OpenFile(now.package_path);
    } else {
      setup_.Act();
    }
  }

  // The button says that it was copied, and then its own words again.
  void Copy() {
    get_clipboard()->set_text(setup_.snapshot().command);
    Gtk::Button* button =
        setup_.snapshot().step == urnet::LinuxServiceStepCommand ? primary_ : copy_;
    button->set_label(T_("copied", "Copied!"));
    copied_.disconnect();
    copied_ = Glib::signal_timeout().connect(
        [button] {
          button->set_label(T_("linux_service_copy_command", "Copy command"));
          return false;
        },
        2000);
  }

  ServiceSetup& setup_;
  std::string step_;
  std::string errorId_;
  Gtk::Image* icon_ = nullptr;
  Gtk::Label* title_ = nullptr;
  Gtk::Label* error_ = nullptr;
  Gtk::Label* body_ = nullptr;
  Gtk::Label* more_ = nullptr;
  Gtk::ProgressBar progress_;
  Gtk::Label* command_ = nullptr;
  Gtk::Label* waiting_ = nullptr;
  Gtk::Button* primary_ = nullptr;
  Gtk::Button* copy_ = nullptr;
  Gtk::Button* close_ = nullptr;
  sigc::connection hides_;
  sigc::connection pulse_;
  sigc::connection copied_;
};

// ---- the two of them ---------------------------------------------------------------

ServiceSetup::ServiceSetup(Gtk::Window& parent, const std::string& appVersion, Window window)
    : parent_(parent),
      window_(std::move(window)),
      service_(urnet::openLinuxServiceViewController(appVersion)) {
  sub_ = service_.addListener([this, alive = alive_] {
    PostToMain([this, alive] {
      if (*alive) Read();
    });
  });
  service_.start();
  Read();
}

ServiceSetup::~ServiceSetup() {
  *alive_ = false;
  looks_.disconnect();
  sub_.close();
  service_.close();
}

void ServiceSetup::NoteSession(const SdkHost::ServiceSession& session) {
  service_.setSession(SessionId(session), session.version);
}

bool ServiceSetup::Require(const std::string& need) {
  if (sample_) return !Shows(need);
  const bool goesOn = service_.require(need);
  if (!goesOn) Read();
  return goesOn;
}

Gtk::Widget* ServiceSetup::MakeBanner(const std::string& need) {
  return Gtk::make_managed<Banner>(*this, need);
}

bool ServiceSetup::Shows(const std::string& need) const {
  return need == urnet::LinuxServiceNeedUnlock ? snapshot_.unlock_banner : snapshot_.connect_banner;
}

void ServiceSetup::Press(const std::string& need) {
  // these two are the app's own to do, and have no dialog to go through
  if (snapshot_.action == urnet::LinuxServiceActionUpdateApp ||
      snapshot_.action == urnet::LinuxServiceActionReopen) {
    Act();
    return;
  }
  if (!sample_) service_.open(need);
}

void ServiceSetup::Act() {
  if (snapshot_.step == urnet::LinuxServiceStepAbout &&
      snapshot_.action == urnet::LinuxServiceActionUpdateApp) {
    Dismiss();
    if (window_.updateApp) window_.updateApp();
  } else if (snapshot_.step == urnet::LinuxServiceStepAbout &&
             snapshot_.action == urnet::LinuxServiceActionReopen) {
    if (window_.quit) window_.quit();
  } else if (!sample_) {
    service_.act();
  }
}

void ServiceSetup::Dismiss() {
  if (!sample_ && snapshot_.open) service_.dismiss();
}

void ServiceSetup::Read() {
  if (sample_) return;
  if (const auto snapshot = service_.getSnapshot()) snapshot_ = *snapshot;
  Show();
}

void ServiceSetup::Show() {
  changed_.emit();
  if (!snapshot_.open) {
    looks_.disconnect();
    if (dialog_ && dialog_->get_visible()) dialog_->set_visible(false);
    return;
  }
  if (!dialog_) dialog_ = std::make_unique<Dialog>(*this);
  dialog_->Render();
  if (!dialog_->get_visible()) {
    // the tray's Connect can be pressed while the window is hidden
    if (!parent_.get_visible()) parent_.present();
    dialog_->present();
  }
  if (!looks_.connected()) {
    looks_ = Glib::signal_timeout().connect(
        [this] {
          if (window_.look) window_.look();
          return true;
        },
        kLookMillis);
  }
}

#ifdef UR_DEVELOPER_SHELL
void ServiceSetup::ShowSample(const urnet::LinuxServiceSnapshot& snapshot) {
  sample_ = true;
  snapshot_ = snapshot;
  Show();
}
#endif

}  // namespace urnw
