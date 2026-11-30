// The subscription state the apps show beside the plan (owner, 2026-11-30:
// "Card check + Radar" and "Emails + in-app status + reminder"), in this app's
// words: the payment failed notice, the free trial's status line, and the
// trial reminder's title and body.
//
// The sdk decides all of it (urnet::SubscriptionStateTracker, sdk
// subscription_state.go): whether each shows, what each offers, and the
// localizations key each reads as. Here: each key's catalog entry, whose
// English is the gettext msgid, and {price} printed the way the plan cards
// print a price (PricePresentation.hpp FormatMoney). The screens look an entry
// up with T_ and fill it with Format (I18n.hpp), {date} first and {price}
// second: the store lowers one placeholder to {} and two to {0} and {1}.
// {date} is the trial's end in this machine's locale, as the app prints a date
// (Formatters.hpp LocalDate).
//
// A key this app does not know (an sdk newer than its catalog) reads as the
// renewal's notice, and as the reminder body without a price; a status line
// this app does not know is not shown.
//
// Pure: no GTK, no glib and no SDK (tests/SubscriptionStateTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "PricePresentation.hpp"

namespace urnw::subscription_state {

// A catalog entry: the store key and its English (the msgid).
struct Copy {
  const char* key;
  const char* english;
};

// ---- the payment failed notice (urnet::PaymentFailedMessage*) ----------------

// a free trial's first charge did not go through
inline constexpr Copy kFirstChargeNotice{
    "payment_failed_trial_notice",
    "Your free trial has ended, but the first payment didn't go through. Retry the payment to "
    "keep Pro."};
// a renewal did not go through
inline constexpr Copy kRenewalNotice{
    "payment_past_due_notice",
    "Your UR Pro payment didn't go through. Update your payment method to keep Pro."};

// The notice's words by its key.
constexpr const Copy& NoticeCopyFor(std::string_view messageKey) {
  return messageKey == kFirstChargeNotice.key ? kFirstChargeNotice : kRenewalNotice;
}

// ---- the free trial's status line (urnet::TrialStatusMessage*) ----------------

inline constexpr Copy kTrialStatusCopies[] = {
    // renews at a known price, per year or per month: {date}, then {price}
    {"trial_status_then_yearly", "Free trial ends {0}. Then {1} per year."},
    {"trial_status_then_monthly", "Free trial ends {0}. Then {1} per month."},
    // renews at a price the store did not give: {date}
    {"trial_status_renews", "Free trial ends {}. Your plan renews then."},
    // renewal is off, so nothing is charged: {date}
    {"trial_status_no_renew", "Free trial ends {}. It won't renew, so you won't be charged."},
};

// The status line's words by its key, nullptr for none.
constexpr const Copy* TrialStatusCopyFor(std::string_view messageKey) {
  for (const Copy& copy : kTrialStatusCopies) {
    if (messageKey == copy.key) return &copy;
  }
  return nullptr;
}

// ---- the trial reminder (urnet::TrialReminderTitle, TrialReminderBody*) -------

// the one title: {date}
inline constexpr Copy kReminderTitle{"trial_reminder_title", "Your free trial ends {}"};

inline constexpr Copy kReminderBodyCopies[] = {
    // the price per year or per month: {price}
    {"trial_reminder_body_yearly",
     "UR Pro then renews at {} per year. You can cancel anytime before then."},
    {"trial_reminder_body_monthly",
     "UR Pro then renews at {} per month. You can cancel anytime before then."},
    // no price
    {"trial_reminder_body", "UR Pro renews then. You can cancel anytime before then."},
};

// The reminder body's words by its key; the body without a price for a key
// this app does not know.
constexpr const Copy& ReminderBodyCopyFor(std::string_view bodyKey) {
  for (const Copy& copy : kReminderBodyCopies) {
    if (bodyKey == copy.key) return copy;
  }
  return kReminderBodyCopies[2];
}

// ---- {price} --------------------------------------------------------------------

// What the store charges, amountMicros millionths of `currency` (ISO 4217), as
// the plan cards print a price ("$39.99", "39.99 EUR"); "" without a price.
inline std::string PriceText(bool hasPrice, int64_t amountMicros, const std::string& currency) {
  if (!hasPrice) return std::string();
  return FormatMoney(static_cast<double>(amountMicros) / 1000000.0, currency);
}

}  // namespace urnw::subscription_state
