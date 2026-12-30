// SPDX-License-Identifier: MPL-2.0
#include "TeamSignInPart.hpp"

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "TeamSignInHost.hpp"
#include "sidecar/KitRules.hpp"

namespace urnw {

namespace team = team_sign_in;

TeamSignInPart::TeamSignInPart(Place place)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), place_(place) {
  const auto add = [this](Gtk::Label& label, const char* style) {
    label.add_css_class(style);
    label.set_wrap(true);
    label.set_xalign(0);
    append(label);
  };
  add(title_, "ur-step-heading");
  if (place == Place::Under) {
    open_ = Gtk::make_managed<Gtk::Button>();
    open_->add_css_class("ur-btn");
    open_->add_css_class("ur-btn-secondary");
    auto* words = Gtk::make_managed<Gtk::Label>(
        T_("team_sso_continue", "Continue with your Team’s sign-in"));
    words->set_wrap(true);
    words->set_justify(Gtk::Justification::CENTER);
    open_->set_child(*words);
    open_->signal_clicked().connect([this] {
      if (onOpen) onOpen();
    });
    append(*open_);
    busy_.set_halign(Gtk::Align::CENTER);
    busy_.set_valign(Gtk::Align::CENTER);
    append(busy_);
  }
  add(text_, "dim-label");
  add(error_, "ur-error-text");
  cancel_ = Gtk::make_managed<Gtk::Button>(T_("cancel", "Cancel"));
  cancel_->add_css_class("flat");
  cancel_->set_halign(Gtk::Align::START);
  cancel_->signal_clicked().connect([this] {
    if (onCancel) onCancel();
  });
  append(*cancel_);
  Show(std::nullopt);
}

void TeamSignInPart::Show(const std::optional<team::Shown>& now) {
  const std::string state = now ? now->stateId : std::string();
  const auto put = [](Gtk::Label& label, const Glib::ustring& text) {
    if (label.get_text() != text) label.set_text(text);
    label.set_visible(!text.empty());
  };
  if (place_ == Place::Over) {
    const bool links = state == team::kLink || state == team::kLinking;
    put(title_, links ? Format(T_("team_sso_link_title", "{} confirmed your work account"),
                               sidecar::InSentence(SanitizeExternalDisplayText(now->networkName)))
                      : std::string());
    put(text_, links ? T_("team_sso_link_text",
                          "Now sign in to your URnetwork account, or create one. You do this once. "
                          "After that, your Team’s sign-in is enough.")
                     : "");
    put(error_, {});
    cancel_->set_visible(links);
    // the person's own sign-in is on its way with it
    cancel_->set_sensitive(state == team::kLink);
    set_visible(links);
    return;
  }
  const bool browser = state == team::kBrowser;
  const bool busy = state == team::kOpening || state == team::kFinishing;
  const bool offered = state == team::kOffered || state == team::kFailed || busy;
  put(title_, {});
  open_->set_visible(offered);
  open_->set_sensitive(!busy);
  busy_.set_visible(busy);
  busy_.set_spinning(busy);
  put(text_, browser ? T_("team_sso_finish_in_browser", "Finish signing in in your browser.") : "");
  put(error_, state == team::kFailed ? team::ErrorWords(now->errorId) : std::string());
  cancel_->set_visible(browser);
  set_visible(browser || offered);
}

}  // namespace urnw
