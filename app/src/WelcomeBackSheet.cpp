// SPDX-License-Identifier: MPL-2.0
#include "WelcomeBackSheet.hpp"

#include "I18n.hpp"
#include "Ui.hpp"
#include "UrTheme.hpp"

namespace urnw {
namespace {

constexpr int kSheetWidth = 480;  // the sheets' width (ReleaseNotesSheet)
constexpr int kInset = 24;        // the sheets' content margin (LicensesSheet)

Gtk::Label* MakeText(const Glib::ustring& text, const char* cssClass) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class(cssClass);
  label->set_xalign(0);
  label->set_wrap(true);
  label->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  return label;
}

// The words for one change (urnet::ReengageHighlight*), the lapsed email's
// "what changed" items; empty for an id this app has none for.
std::string ChangeText(const std::string& highlight) {
  if (highlight == urnet::ReengageHighlightConnectionFixes) {
    return T_("email_re_highlight_connection_fixes",
              "Steadier connections. The new version of the app fixes many of the drops and "
              "reconnects people wrote to us about.");
  }
  if (highlight == urnet::ReengageHighlightConnectionRegion) {
    return T_("email_re_highlight_connection_region",
              "A Connection region setting for people in mainland China. Choose China, and the app "
              "finds our servers through local resolvers when the usual ones are blocked.");
  }
  if (highlight == urnet::ReengageHighlightPostQuantum) {
    return T_("email_re_highlight_post_quantum",
              "Post Quantum Encryption is in the app. Turn it on in the connection options on the "
              "Connect screen to seal your session between your device and the provider.");
  }
  return std::string();
}

// The words for one answer (urnet::ReengageReason*), the R2 email's buttons;
// empty for an id this app has none for.
std::string AnswerText(const std::string& reason) {
  if (reason == urnet::ReengageReasonStopped) {
    return T_("email_re_reason_stopped", "It stopped working");
  }
  if (reason == urnet::ReengageReasonSlow) return T_("email_re_reason_slow", "It was too slow");
  if (reason == urnet::ReengageReasonNotNeeded) {
    return T_("email_re_reason_not_needed", "I don't need a VPN right now");
  }
  if (reason == urnet::ReengageReasonSwitched) {
    return T_("email_re_reason_switched", "I switched to another VPN");
  }
  if (reason == urnet::ReengageReasonOther) return T_("email_re_reason_other", "Something else");
  return std::string();
}

}  // namespace

WelcomeBackSheet::WelcomeBackSheet(Gtk::Window& parent) {
  EnsureBrandCss();  // .ur-sheet / .ur-step-heading / .ur-body / .ur-caption / .ur-btn
  set_transient_for(parent);
  set_modal(true);
  set_title(T_("reengage_welcome_back_title", "Welcome back"));
  set_default_size(kSheetWidth, -1);
  set_resizable(false);
  set_hide_on_close(true);
  add_css_class("ur-sheet");
  AddEscapeToClose(*this);

  auto* root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 16);
  root->set_margin(kInset);
  root->append(*MakeText(T_("reengage_welcome_back_title", "Welcome back"), "ur-step-heading"));

  // what changed, or that the connection is ready (Open shows one of them)
  changes_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  root->append(*changes_);
  ready_ = MakeText(
      T_("reengage_welcome_back_ready", "Your connection is ready. One tap connects you."),
      "ur-body");
  root->append(*ready_);

  auto* connect = Gtk::make_managed<Gtk::Button>(T_("connect", "Connect"));
  connect->add_css_class("ur-btn");
  connect->add_css_class("ur-btn-primary");
  connect->signal_clicked().connect([this] {
    settled_ = true;
    set_visible(false);
    if (on_connect) on_connect();
  });
  root->append(*connect);

  root->append(*Gtk::make_managed<Gtk::Separator>(Gtk::Orientation::HORIZONTAL));

  root->append(
      *MakeText(T_("reengage_welcome_back_reasons_title", "Why did you stop?"), "heading"));
  root->append(*MakeText(T_("reengage_welcome_back_reasons_hint", "Optional. One tap is enough."),
                         "ur-caption"));
  answers_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  root->append(*answers_);
  thanks_ = MakeText(T_("reengage_welcome_back_thanks", "Thanks for telling us."), "ur-body");
  root->append(*thanks_);

  auto* notNow = Gtk::make_managed<Gtk::Button>(T_("not_now", "Not now"));
  notNow->set_halign(Gtk::Align::END);
  notNow->signal_clicked().connect([this] { set_visible(false); });
  root->append(*notNow);
  set_child(*root);

  // every close but Connect's and a quiet one: Not now, Escape, the title
  // bar's close, Something else
  signal_hide().connect([this] {
    if (settled_) return;
    settled_ = true;
    if (on_dismissed) on_dismissed();
  });
}

void WelcomeBackSheet::Open(const urnet::ReengageWelcomeBack& welcomeBack,
                            const std::vector<std::string>& reasons) {
  // the changes in the sdk's order, under the lapsed email's heading
  RemoveAllChildren(*changes_);
  bool changed = false;
  if (welcomeBack.highlights) {
    for (const std::string& highlight : *welcomeBack.highlights) {
      const std::string text = ChangeText(highlight);
      if (text.empty()) continue;
      if (!changed) {
        changes_->append(*MakeText(
            T_("email_re_r1_subject", "What changed since you last connected"), "heading"));
        changed = true;
      }
      changes_->append(*MakeText(text, "ur-body"));
    }
  }
  changes_->set_visible(changed);
  ready_->set_visible(!changed);

  RemoveAllChildren(*answers_);
  for (const std::string& reason : reasons) {
    const std::string text = AnswerText(reason);
    if (text.empty()) continue;
    auto* answer = Gtk::make_managed<Gtk::Button>(text);
    answer->signal_clicked().connect([this, reason] { Answer(reason); });
    answers_->append(*answer);
  }
  answers_->set_visible(true);
  thanks_->set_visible(false);

  settled_ = false;
  present();
}

void WelcomeBackSheet::CloseQuietly() {
  settled_ = true;
  set_visible(false);
}

void WelcomeBackSheet::Answer(const std::string& reason) {
  if (on_reason) on_reason(reason);
  if (reason == urnet::ReengageReasonOther) {
    // the details go to the feedback form, once the sheet is down
    set_visible(false);
    if (on_open_feedback) on_open_feedback();
    return;
  }
  // one answer per sheet
  answers_->set_visible(false);
  thanks_->set_visible(true);
}

}  // namespace urnw
