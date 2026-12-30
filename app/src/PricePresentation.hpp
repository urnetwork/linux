// Price presentation rules (mmm/onboarding/PLAN.md "price presentation"):
// what the plan cards print from the server's price tier, the SDK's price
// equivalent and the network's welcome offer. Pure: no GTK, no SDK, no
// catalog — the callers pass the SDK's numbers in and wrap the results in
// the store's strings, and the unit tests pin the rules.
//
//   * the billed amount is the number ("$40/year"); the per-month equivalent
//     is a sub-line only, ceiling-rounded by the SDK, and only when the SDK
//     says so and the tier is the standard one — the regional $4 tier never
//     shows one
//   * no saving badge: neither "Save N%" nor "Best value" (owner 2026-12-19)
//   * the welcome offer: the first year at percent_off, then the regular
//     price; the deadline is a static local date and time, never a countdown
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>

namespace urnw {

inline constexpr const char* kPriceTierStandard = "standard";
inline constexpr const char* kPriceTierRegional = "regional";

// The server's price tier, as the plan cards need it (SubscriptionBalance
// price_tier). Defaults are the standard tier so the cards never print
// nothing before the first fetch.
struct PriceTierView {
  std::string name = kPriceTierStandard;
  double yearly = 40.0;
  double monthly = 5.0;
  std::string currency = "USD";
  // The free trial the yearly plan starts with, in days: the server's, from
  // the Stripe prices as the sdk reads them (urnet::stripeYearlyTrialDays).
  // 0, no trial and no trial words, until they answer and when they state
  // none: the app keeps no trial number of its own.
  int64_t yearlyTrialDays = 0;
  // The line about that trial, a store key (urnet::stripeTrialNoteKey): one per
  // account and per card, or that this account already had its one. "" for none.
  std::string trialNoteKey;
};

// urnet_compute_price_equivalent's answer, as the cards need it (its saving
// percent is not: the cards show no saving badge).
struct PriceEquivalentView {
  double monthlyEquivalent = 0;
  bool showEquivalent = false;
};

// The network's welcome offer, as the cards need it (SubscriptionBalance
// onboarding_offer / POST /onboarding/offer/issue). Its numbers are the
// server's alone: none until the plan response or the issue call returns an
// offer, so no surface can print an offer the network does not have (owner
// 2026-12-21, "Fix desktop first": the last onboarding page showed 25%, $30
// and $40 with no offer, and the purchase charged the regular price).
struct OfferView {
  bool active = false;
  int64_t percentOff = 0;
  int64_t monthsFree = 0;
  double firstYear = 0;
  double regularYear = 0;
  std::string currency = "USD";
  std::string expiresAt;  // RFC 3339, as the server sent it
};

// What the final offer page prices (Onboarding.cpp), as android and ur.io
// /app do: the welcome offer only while the server answered with an active
// one (the plan response or the issue call) and the page shows it; otherwise
// the regular yearly plan, its billed price first, under the Get Pro headline
// with the regular trial button. "Not available" (the issue call's 200 with
// no offer: IR, CU, KP and SY, and an unknown country) is the regular plan.
struct OfferPagePrice {
  bool offer = false;      // the eyebrow, the percent-off headline and CTA, the deadline
  int64_t percentOff = 0;  // the offer's; 0 without one
  double yearPrice = 0;    // the first year: the offer's price, else the tier's yearly
  double renewal = 0;      // what the year renews at
  std::string currency;
};

inline OfferPagePrice OfferPagePriceFor(bool pageShowsOffer, const PriceTierView& tier,
                                        const OfferView& offer) {
  OfferPagePrice price;
  price.offer = pageShowsOffer && offer.active;
  if (price.offer) {
    price.percentOff = offer.percentOff;
    price.yearPrice = offer.firstYear;
    price.renewal = 0 < offer.regularYear ? offer.regularYear : tier.yearly;
    price.currency = offer.currency.empty() ? tier.currency : offer.currency;
  } else {
    price.yearPrice = tier.yearly;
    price.renewal = tier.yearly;
    price.currency = tier.currency;
  }
  return price;
}

// Whether the yes to the question before a year paid without its refused trial
// (urnet::StripePayNowQuestion) still counts: `asked` is the question it was given to,
// `now` the same one at the price the page has by then. No yes to one price, or to one
// offer, is a yes to another.
template <typename Question>
bool PayNowYesCounts(const std::optional<Question>& asked, const std::optional<Question>& now) {
  return asked && now && asked->price_usd == now->price_usd &&
         asked->renewal_usd == now->renewal_usd && asked->first_year == now->first_year;
}

// A money amount in the tier's currency: whole amounts without decimals
// ("$40"), anything else with two ("$3.34", "$0.50"). USD is the default
// presentation everywhere (Stripe charges in USD; the store apps let the
// stores convert), so only the dollar sign is special-cased; any other code
// prints after the amount ("4 EUR").
inline std::string FormatMoney(double amount, const std::string& currency) {
  const double rounded = std::round(amount * 100.0) / 100.0;
  char buf[64];
  const bool whole = std::fabs(rounded - std::round(rounded)) < 0.005;
  if (whole) {
    std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(std::llround(rounded)));
  } else {
    std::snprintf(buf, sizeof(buf), "%.2f", rounded);
  }
  if (currency.empty() || currency == "USD") return std::string("$") + buf;
  return std::string(buf) + " " + currency;
}

// The per-month sub-line under the yearly price is shown only when the SDK
// computed one worth showing and the tier is the standard one.
inline bool ShowMonthlyEquivalent(const PriceTierView& tier, const PriceEquivalentView& eq) {
  return eq.showEquivalent && tier.name != kPriceTierRegional && 0 < eq.monthlyEquivalent;
}

// The offer's first-year amount from the tier when the server did not send
// one (the picker before the issue call answers): percent_off of the yearly
// price, to the cent.
inline double OfferFirstYear(double yearly, int64_t percentOff) {
  return std::round(yearly * (100.0 - static_cast<double>(percentOff))) / 100.0;
}

// The store's plan ids and the event vocabulary for a picker selection.
inline const char* PlanName(bool yearly) { return yearly ? "yearly" : "monthly"; }
inline const char* PlanProduct(bool yearly) { return yearly ? "pro_yearly" : "pro_monthly"; }

}  // namespace urnw
