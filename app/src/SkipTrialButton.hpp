// "Skip the trial and pay now" (owner 2026-12-23): the second button of every
// page that starts the yearly plan's free trial by card, with the line that
// names today's charge under it. A trial needs a card, so this is also the way
// for everyone who pays with something else. The click starts the same checkout
// without the trial (UpgradeSheet::StartCheckout).
//
// Whether it stands there is the sdk's rule (urnet::stripeSkipTrialButton, asked
// through SubscriptionBalanceStore::SkipTrialButtonFor). While its answer is on the
// way, and with the monthly plan or a coin chosen, its room stays empty, so
// nothing on the page moves.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>

#include <gtkmm.h>

#include "PricePresentation.hpp"

namespace urnw {

class SkipTrialButton : public Gtk::Box {
 public:
  SkipTrialButton();

  std::function<void()> on_click;

  // `button`: the sdk's answer. `offer` is the welcome offer as the page shows
  // it, whose first-year price is then today's charge.
  void Update(const std::string& button, const PriceTierView& tier, const OfferView& offer);
  // Held while a checkout opens, so two clicks open one.
  void SetHeld(bool held);

 private:
  void Apply();

  std::string button_;
  bool held_ = false;
  Gtk::Button* pay_ = nullptr;
  Gtk::Label* terms_ = nullptr;
};

}  // namespace urnw
