// The question after a free trial that didn't start, as the upgrade sheet draws
// it (owner, 2026-12-22: one free trial per card and per account, then the app
// asks whether to subscribe now). The sdk decides all of it
// (urnet::TrialQuestionViewController): what was shown is what a yes charges,
// only a yes charges, a bank's confirmation is followed until the plan is there,
// and after a failure it says whether money moved. This is only which words and
// buttons the page has for a state, and what follows when it ends.
//
// Pure: no GTK, no glib and no SDK (tests/TrialQuestionTest.cpp); UpgradeSheet
// reads the sdk's state into it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "PlanChange.hpp"  // Copy, Amount, and the words of a payment and its bank page
#include "ServerRefusalText.hpp"

namespace urnw::trial_question {

using plan_change::Amount;
using plan_change::Copy;

// The sdk's phases (urnet::TrialQuestionPhase*).
inline constexpr std::string_view kPhaseNone = "none";
inline constexpr std::string_view kPhaseAsking = "asking";
inline constexpr std::string_view kPhaseAnswering = "answering";
inline constexpr std::string_view kPhaseConfirm = "confirm";
inline constexpr std::string_view kPhaseSubscribed = "subscribed";
inline constexpr std::string_view kPhaseOtherPlan = "other_plan";
inline constexpr std::string_view kPhaseClosed = "closed";
inline constexpr std::string_view kPhaseCheckout = "checkout";

inline constexpr Copy kNotNow{"not_now", "Not now"};

// The button between the payment's and Not now: a new purchase by card.
inline constexpr Copy kOtherWayCopies[] = {
    // for a way to pay that was no card
    {"trial_start_with_card", "Start the free trial with a card"},
    // once the saved way to pay couldn't be charged
    {"crypto_invoice_pay_another_way", "Pay another way"},
};

inline constexpr Copy kTitleCopies[] = {
    {"trial_used_title", "Free trial already used"},
    {"trial_needs_card_title", "Free trials need a card"},
};

// The question, how it ended, and what happened to a yes that wasn't paid.
inline constexpr Copy kTextCopies[] = {
    {"trial_used_card_body",
     "This card already had a free trial, so we didn't start a new one. Nothing was charged. Do you "
     "want to subscribe now?"},
    {"trial_used_account_body",
     "This account already had a free trial, so we didn't start a new one. Nothing was charged. Do "
     "you want to subscribe now?"},
    {"trial_needs_card_body",
     "This isn't a card, so we didn't start a free trial. Nothing was charged. Do you want to "
     "subscribe now?"},
    {"trial_question_not_now_notice", "Nothing was charged. You're on the free plan."},
    {kUpgradeSheetRefusalLine.key, kUpgradeSheetRefusalLine.english},
};
inline constexpr Copy kOutcomeUnknown{kPaymentOutcomeUnknownLine.key, kPaymentOutcomeUnknownLine.english};

// What is paid today and what each later year costs, as the plan cards say it.
inline constexpr Copy kYearTerms{"plan_terms_yearly_billed_today",
                                 "{} billed today, then every year. Cancel anytime."};
inline constexpr Copy kFirstYearTerms{
    "plan_terms_first_year_billed_today",
    "{0} billed today for your first year, then {1}/year. Cancel anytime."};

// The line about the trial on the plan cards (urnet::stripeTrialNoteKey).
inline constexpr Copy kNoteCopies[] = {
    {"trial_rule_note", "The free trial needs a card. One free trial per account and per card."},
    {"trial_used_account_note", "This account already had its free trial."},
};

// nullptr for no line, and for a key this version has no words for.
inline const Copy* NoteFor(std::string_view key) {
  for (const Copy& copy : kNoteCopies) {
    if (key == copy.key) return &copy;
  }
  return nullptr;
}

// urnet::TrialQuestionState. The keys are the store's, "" for no text.
struct TrialQuestionView {
  std::string phase = std::string(kPhaseNone);
  std::string titleKey;
  // the question, what happened to the last try, or how it ended
  std::string textKey;
  std::string termsKey;
  // what a yes charges now
  std::optional<Amount> amountDue;
  // what each later year costs
  std::optional<Amount> renewPrice;
  std::string otherWayKey;
  // the page of the bank's confirmation
  std::string confirmUrl;
  // of the new purchase (kPhaseCheckout): it is paid at once, without the trial
  bool skipTrial = false;
};

// nullptr once the question is over.
inline const Copy* TitleFor(const TrialQuestionView& view) {
  for (const Copy& copy : kTitleCopies) {
    if (view.titleKey == copy.key) return &copy;
  }
  return nullptr;
}

// What is asked, what happened to the last try, or what the bank asks for. A key
// this version has no words for never leaves the money unmentioned.
inline const Copy& TextFor(const TrialQuestionView& view) {
  if (view.phase == kPhaseConfirm) return plan_change::kBankConfirm;
  for (const Copy& copy : kTextCopies) {
    if (view.textKey == copy.key) return copy;
  }
  return kOutcomeUnknown;
}

struct Terms {
  Copy copy;
  std::vector<Amount> amounts;  // as its words take them
};

inline std::optional<Terms> TermsFor(const TrialQuestionView& view) {
  if (!view.amountDue || !view.renewPrice) return std::nullopt;
  if (view.termsKey == kFirstYearTerms.key) return Terms{kFirstYearTerms, {*view.amountDue, *view.renewPrice}};
  if (view.termsKey == kYearTerms.key) return Terms{kYearTerms, {*view.renewPrice}};
  return std::nullopt;
}

// The question is asked, answered or at the bank: its two buttons show.
inline bool Open(const TrialQuestionView& view) {
  return view.phase == kPhaseAsking || view.phase == kPhaseAnswering || view.phase == kPhaseConfirm;
}

// An answer is on its way.
inline bool Answering(const TrialQuestionView& view) { return view.phase == kPhaseAnswering; }

// The button with the amount in its label.
enum class Command {
  None,
  // charges that amount (urnet::TrialQuestionViewController::subscribe)
  Subscribe,
  // opens the bank's page again; its label stays the payment's
  Confirm,
};

inline Command CommandFor(const TrialQuestionView& view) {
  if (!Open(view) || !view.amountDue) return Command::None;
  return view.phase == kPhaseConfirm ? Command::Confirm : Command::Subscribe;
}

// Both buttons wait while an answer is on its way, so one click pays once.
inline bool ButtonsEnabled(const TrialQuestionView& view) { return Open(view) && !Answering(view); }

// nullptr for no button: the state names none, or an answer is on its way.
inline const Copy* OtherWayFor(const TrialQuestionView& view) {
  if (view.phase != kPhaseAsking) return nullptr;
  for (const Copy& copy : kOtherWayCopies) {
    if (view.otherWayKey == copy.key) return &copy;
  }
  return nullptr;
}

// The sheet closed without a button: no answer is a no. An answer on its way, or
// a payment at the bank, isn't taken back.
inline bool ClosingSaysNo(const TrialQuestionView& view) { return view.phase == kPhaseAsking; }

// How long Escape and a click outside wait for an answer on its way.
inline constexpr std::chrono::seconds kAnswerHold{60};

// Whether they wait: only the sheet shows that answer, so a stray click would
// lose a declined card. `answering` is how long it has been on its way.
inline bool HoldsSheet(const TrialQuestionView& view, std::chrono::steady_clock::duration answering) {
  return Answering(view) && answering < kAnswerHold;
}

// What follows when the question ends by itself.
enum class End {
  Stay,
  // paid: the purchase is confirmed as any other
  Subscribed,
  // another plan pays for the account by now, and nothing was charged
  OtherPlan,
  // the question was left for a new purchase by card
  Checkout,
};

inline End EndFor(const TrialQuestionView& view) {
  if (view.phase == kPhaseSubscribed) return End::Subscribed;
  if (view.phase == kPhaseOtherPlan) return End::OtherPlan;
  if (view.phase == kPhaseCheckout) return End::Checkout;
  return End::Stay;
}

// The bank's page opens by itself once, as the phase begins with it; the button
// opens it again.
inline bool OpensConfirmation(const TrialQuestionView& before, const TrialQuestionView& after) {
  return after.phase == kPhaseConfirm && !after.confirmUrl.empty() &&
         (before.phase != kPhaseConfirm || before.confirmUrl != after.confirmUrl);
}

}  // namespace urnw::trial_question
