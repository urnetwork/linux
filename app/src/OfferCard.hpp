// The welcome offer's supporting lines (mmm/onboarding/PLAN.md "in-app offer
// screen"), shared by every surface that prints the offer — the onboarding
// welcome page under the plan picker, the final offer page, and the upgrade
// sheet — so the deadline, the trial timeline and the terms cannot drift:
//
//   Available until <local date, time>        (static: never a countdown)
//   Today     Free trial starts
//   Day 12    Reminder before the charge
//   Day 14    $30 for the year, cancel anytime before
//   14 days free, then $30 for your first year, then $40/year. Cancel anytime.
//
// The compact form (the upgrade sheet) is the deadline line and the terms
// only. All texts come from the store; the numbers from the offer and tier.
// With no trial, the terms are the first year and the renewal alone
// (plan_terms_first_year_billed_today), under no timeline:
//
//   $30 billed today for your first year, then $40/year. Cancel anytime.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include <gtkmm.h>

#include "PricePresentation.hpp"

namespace urnw {

// The plan cards' texts for a tier and (optionally) the offer, composed from
// the store's strings. One composer, so the picker and the offer page agree.
// The yearly card carries no saving badge (owner 2026-12-19: no "Save N%", no
// "Best value"): the billed price first, the per-month equivalent under it.
struct PlanCardTexts {
  std::string yearlyPrice;       // "$40/year" | "$30 for your first year"
  std::string yearlySecondary;   // "" | the offer's "then $40/year"
  // the secondary is the offer's renewal price ("then $40/year"), which a coin
  // never pays: hidden while one is selected (crypto_pay::YearlyCardLines)
  bool yearlySecondaryRenews = false;
  std::string yearlyEquivalent;  // "≈ $3.34/month · billed once a year" or ""
  std::string yearlyTrial;       // "Includes 14 day free trial", "" with no trial
  std::string trialNote;         // "The free trial needs a card. ...", "" for none
  std::string monthlyPrice;      // "$5/month"
  std::string monthlyLine;       // "Billed monthly · cancel anytime"
};
PlanCardTexts ComposePlanCardTexts(const PriceTierView& tier, const OfferView& offer);

// The terms of a yearly plan by card that is charged today, for the price a page
// shows (OfferPagePriceFor): with the welcome offer its first year, then the
// renewal.
std::string PaidTodayTerms(const OfferPagePrice& price);

// The offer's deadline as the store's sentence, in the user's locale.
std::string OfferDeadlineText(const OfferView& offer);
// Seconds until the offer expires (0 when unknown or past).
int64_t OfferExpiresInSeconds(const OfferView& offer);

class OfferCard : public Gtk::Box {
 public:
  explicit OfferCard(bool compact = false);
  // Reprints the card; the trial is the tier's (yearlyTrialDays, from the
  // server): with none, the timeline, which describes one, goes, and the
  // terms say the first year and the renewal alone. With no active offer
  // the card is the regular yearly plan's: no deadline, the tier's yearly
  // price in the timeline, and the plan's own terms (plan_terms_yearly, or
  // plan_terms_yearly_billed_today with no trial).
  void Update(const OfferView& offer, const PriceTierView& tier);
  // The trial timeline and the terms describe the card subscription (a trial,
  // then a charge, then renewals); a coin buys the first year once
  // (CryptoPay.hpp), so while one is chosen only the deadline stays.
  void SetCardTermsShown(bool shown);

 private:
  bool compact_;
  Gtk::Label* deadline_ = nullptr;
  Gtk::Box* timeline_ = nullptr;  // the full card only
  // the timeline's reminder row (only for a trial longer than the reminder's
  // lead) and its two day labels, which Update numbers from the trial
  Gtk::Box* reminderRow_ = nullptr;
  Gtk::Label* reminderDay_ = nullptr;
  Gtk::Label* chargeDay_ = nullptr;
  Gtk::Label* chargeLine_ = nullptr;
  Gtk::Label* terms_ = nullptr;
  bool cardTermsShown_ = true;  // SetCardTermsShown
  int64_t trialDays_ = 0;       // Update: the tier's yearly trial
};

}  // namespace urnw
