// What the upgrade sheet and Manage subscription say when the server refuses
// to start a checkout, refuses a finished card payment, or refuses to open
// the billing portal (UpgradeSheet.cpp RequestSession and ReportCardPayment,
// AccountPage.cpp OpenCustomerPortal; ur.io src/lib/paymentFailure.js
// parity).
//
// The server refuses with a stable error.code beside its English message
// (server PurchaseErrorCode* for POST /stripe/create-checkout-session and the
// card payment report, POST /subscription/verify-stripe-checkout;
// SubscriptionErrorCode* for POST /stripe/customer-portal). The rule is
// ur.io's:
//   - a code with a line of its own reads as that line alone:
//     already_subscribed, plan_unavailable and checkout_unavailable from the
//     checkout session, incorrect_cvc and card_declined from the card payment
//     report (a yearly trial whose card failed the CVC check, or whose bank
//     declined the trial's card check, a temporary authorization released at
//     once: no Pro, the trial did not start), no_customer and
//     store_unavailable from the billing portal;
//   - a yearly trial that didn't start (trial_used, trial_needs_card) reads as
//     its own line (CardReportRefusalTextFor), where the sheet can't ask whether to
//     subscribe now (TrialQuestion.hpp);
//   - invalid_request and start_failed read as the screen's own line alone (a
//     request this app got wrong, or a start that did not happen and can be
//     tried again);
//   - any other code, or none (a server from before the codes), reads as the
//     screen's own line with the server's words on the line under it.
// guest_sign_in_required never gets here: the upgrade sheet opens the add
// sign-in flow first (GuestConversion.hpp PurchaseRefusalFor), and the billing
// portal does not send it. Codes compare exactly, as the server spells them.
//
// A call that failed before any answer is passed with the sdk's kind of its
// error as its code (ApiFailureText.hpp api_error; the crypto invoice
// controller's errorCode is that kind too), and never shows a text (owner
// decision 5): the screen's "couldn't confirm" line for outcome_unknown and
// in_progress, busy for retry_shortly, sign in again for not_sent, the
// screen's line alone for failed. The call's text (a 503's "...Retry shortly
// with the same idempotency key...", Go's words) is for the log only.
//
// Dependency-free so tests/ServerRefusalTextTest.cpp runs it without GTK or
// the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <string_view>

#include "ApiFailureText.hpp"

namespace urnw {

// The card payment report's refusal codes, by the sdk's text
// (urnet::PurchaseErrorCodeIncorrectCvc and PurchaseErrorCodeCardDeclined,
// asserted in UpgradeSheet.cpp).
inline constexpr const char* kPurchaseErrorIncorrectCvc = "incorrect_cvc";
inline constexpr const char* kPurchaseErrorCardDeclined = "card_declined";
// ...and a yearly trial's that didn't start: its card or its account already had
// one, or the way to pay is no card (owner 2026-12-22). Nothing was charged, and
// the same card can subscribe without the free days.
inline constexpr const char* kPurchaseErrorTrialUsed = "trial_used";
inline constexpr const char* kPurchaseErrorTrialNeedsCard = "trial_needs_card";

// A line a screen shows: a store key and its English (the gettext msgid).
struct RefusalLine {
  const char* key;
  const char* english;
};

// The upgrade sheet's own lines say whether money moved (owner 2026-12-22).
// This one is for a checkout that did not start, or failed before there was
// anything to pay: nothing was charged.
inline constexpr RefusalLine kUpgradeSheetRefusalLine{
    "payment_failed_not_charged",
    "Your payment didn't go through, and nothing was charged. Try again, or pay another way."};

// A checkout or invoice start without an answer: nothing was shown to pay, so
// nothing was charged, and a new start is safe.
inline constexpr RefusalLine kCheckoutStartUnknownLine{
    "site_payment_error_outcome_unknown",
    "We couldn't confirm checkout started. Nothing was charged, so you can try again."};

// The payment was made or sent, and no answer says how it ended: money may
// have moved, so the line asks to look at the plan before paying again.
inline constexpr RefusalLine kPaymentOutcomeUnknownLine{
    "payment_outcome_unknown",
    "We couldn't tell whether your payment went through. Check your plan in a few minutes before "
    "you pay again."};

// Manage subscription's own line for a billing portal that did not open.
inline constexpr RefusalLine kManageSubscriptionRefusalLine{"something_went_wrong",
                                                            "Something went wrong."};

// A crypto invoice whose start may have opened it: starting again with the
// same asset and item returns the open invoice.
inline constexpr RefusalLine kCryptoInvoiceUnconfirmedLine{
    "crypto_invoice_outcome_unknown",
    "We couldn't confirm the invoice opened. Start again: if it opened, you'll see it."};

// The words for a refusal: the line, and the server's words to show under it
// ("" when the line stands alone). A line with no key is none: the server's
// words stand alone.
struct ServerRefusalText {
  RefusalLine line;
  std::string detail;
};

// `screenLine` is the refusing screen's own line, for the codes without a line
// of their own; `unconfirmedLine` its "couldn't confirm" line for a call
// whose outcome is unknown.
inline ServerRefusalText ServerRefusalTextFor(std::string_view code,
                                              const std::string& serverMessage,
                                              const RefusalLine& screenLine,
                                              const RefusalLine& unconfirmedLine) {
  // a call that failed: its kind's line, never its text
  if (api_error::Unconfirmed(code)) return {unconfirmedLine, std::string()};
  if (code == api_error::kRetryShortly) return {{kApiBusy.key, kApiBusy.english}, std::string()};
  if (code == api_error::kNotSent) {
    return {{kApiSignInAgain.key, kApiSignInAgain.english}, std::string()};
  }
  if (code == api_error::kFailed) return {screenLine, std::string()};
  if (code == "already_subscribed") {
    return {{"site_payment_error_already_subscribed",
             "You already have Pro, so nothing was charged. Manage your subscription from your "
             "account."},
            std::string()};
  }
  if (code == "plan_unavailable") {
    return {{"site_payment_error_plan_unavailable",
             "This plan is not available right now. Try again later."},
            std::string()};
  }
  if (code == "checkout_unavailable") {
    return {{"checkout_error_unavailable",
             "Checkout isn't available right now. Please try again later."},
            std::string()};
  }
  if (code == kPurchaseErrorIncorrectCvc) {
    return {{"checkout_error_incorrect_cvc",
             "Your card's security code (CVC) didn't match. Check the card details and try "
             "again."},
            std::string()};
  }
  if (code == kPurchaseErrorCardDeclined) {
    return {{"checkout_error_card_declined",
             "Your card was declined when we checked it with your bank, so the free trial didn't "
             "start. Try another card."},
            std::string()};
  }
  if (code == "no_customer") {
    return {{"site_subscription_error_no_customer",
             "This network has no Stripe billing details."},
            std::string()};
  }
  if (code == "store_unavailable") {
    return {{"site_subscription_error_store_unavailable",
             "Stripe could not be reached just now. Try again in a moment."},
            std::string()};
  }
  if (code == "invalid_request" || code == "start_failed") return {screenLine, std::string()};
  return {screenLine, serverMessage};
}

// The same, where the screen has no "couldn't confirm" line of its own: its
// line alone.
inline ServerRefusalText ServerRefusalTextFor(std::string_view code,
                                              const std::string& serverMessage,
                                              const RefusalLine& screenLine) {
  return ServerRefusalTextFor(code, serverMessage, screenLine, screenLine);
}

// A trial's refusal lines where the sheet can't ask: the sdk's
// urnet::stripeTrialRefusalKey names one.
inline constexpr RefusalLine kTrialRefusalLines[] = {
    {"checkout_error_trial_used_card",
     "This card already had a free trial, so nothing was charged. Try again to subscribe without the "
     "free days."},
    {"checkout_error_trial_used_account",
     "This account already had a free trial, so nothing was charged. Try again to subscribe without "
     "the free days."},
};

// The words for a card payment report's refusal. A trial that didn't start took
// no money, so it never reads the line of a payment whose end is unknown: its
// own line (`trialKey`, "" for none), else the server's words alone, which say so
// too, else that nothing was charged.
inline ServerRefusalText CardReportRefusalTextFor(std::string_view code,
                                                  const std::string& serverMessage,
                                                  std::string_view trialKey) {
  for (const RefusalLine& line : kTrialRefusalLines) {
    if (trialKey == line.key) return {line, std::string()};
  }
  if (code == kPurchaseErrorTrialUsed || code == kPurchaseErrorTrialNeedsCard) {
    if (serverMessage.empty()) return {kUpgradeSheetRefusalLine, std::string()};
    return {{"", ""}, serverMessage};
  }
  return ServerRefusalTextFor(code, serverMessage, kPaymentOutcomeUnknownLine);
}

// The words for a crypto invoice whose start did not go through, from the
// controller's errorCode and errorMessage: an answer that could not be read
// has no code, and its message is the call's text.
inline ServerRefusalText CryptoStartFailureTextFor(std::string_view code,
                                                   const std::string& message) {
  if (code.empty() || code == api_error::kFailed) return {kCheckoutStartUnknownLine, std::string()};
  return ServerRefusalTextFor(code, message, kUpgradeSheetRefusalLine,
                              kCryptoInvoiceUnconfirmedLine);
}

// What the screen shows: `translatedLine` (gettext's answer for text.line)
// with the server's words, when there are any, on the line under it.
inline std::string ServerRefusalDisplay(const std::string& translatedLine,
                                        const ServerRefusalText& text) {
  if (text.detail.empty()) return translatedLine;
  return translatedLine + "\n" + text.detail;
}

}  // namespace urnw
