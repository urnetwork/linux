// SPDX-License-Identifier: MPL-2.0
#include "SkipTrialButton.hpp"

#include <urnetwork_sdk.hpp>

#include "I18n.hpp"
#include "OfferCard.hpp"  // PaidTodayTerms

namespace urnw {

SkipTrialButton::SkipTrialButton()
    : Gtk::Box(Gtk::Orientation::VERTICAL, 6), button_(urnet::StripeSkipTrialButtonRoom) {
  // outlined: the page keeps its one filled button
  pay_ = Gtk::make_managed<Gtk::Button>(T_("plan_skip_trial_pay_now", "Skip the trial and pay now"));
  pay_->add_css_class("pill");
  pay_->signal_clicked().connect([this] {
    if (on_click) on_click();
  });
  append(*pay_);
  terms_ = Gtk::make_managed<Gtk::Label>();
  terms_->add_css_class("dim-label");
  terms_->add_css_class("caption");
  terms_->set_wrap(true);
  terms_->set_justify(Gtk::Justification::CENTER);
  append(*terms_);
  Apply();
}

void SkipTrialButton::Update(const std::string& button, const PriceTierView& tier, const OfferView& offer) {
  button_ = button;
  terms_->set_text(PaidTodayTerms(OfferPagePriceFor(true, tier, offer)));
  Apply();
}

void SkipTrialButton::SetHeld(bool held) {
  held_ = held;
  Apply();
}

void SkipTrialButton::Apply() {
  const bool shown = button_ == urnet::StripeSkipTrialButtonShown;
  set_visible(button_ != urnet::StripeSkipTrialButtonNone);
  // the room alone is seen, reached and read aloud by nobody
  set_opacity(shown ? 1.0 : 0.0);
  set_can_target(shown);
  set_can_focus(shown);
  gtk_accessible_update_state(GTK_ACCESSIBLE(gobj()), GTK_ACCESSIBLE_STATE_HIDDEN, shown ? FALSE : TRUE, -1);
  pay_->set_sensitive(shown && !held_);
}

}  // namespace urnw
