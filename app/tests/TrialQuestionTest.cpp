// The question after a free trial that didn't start (TrialQuestion.hpp; owner,
// 2026-12-22: one free trial per card and per account). A yearly checkout whose
// trial didn't start showed "We couldn't tell whether your payment went through"
// above the server's words; the upgrade sheet now asks whether to subscribe now.
// Which words and buttons each of the sdk's states has, when the bank's page
// opens, what closing the sheet means and what follows when the question ends.
// The amounts, the payment and what happened to it are the sdk's
// (TrialQuestionViewController), tested there. The sheet and the store need GTK
// and the SDK, so their wiring is read as source.
// SPDX-License-Identifier: MPL-2.0
#include <cctype>
#include <chrono>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "TestHarness.hpp"
#include "TrialQuestion.hpp"
#include "WiringSource.hpp"

using namespace urnw::trial_question;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

namespace {

TrialQuestionView QuestionAt(std::string_view phase) {
  TrialQuestionView view;
  view.phase = std::string(phase);
  view.titleKey = "trial_used_title";
  view.textKey = "trial_used_card_body";
  view.termsKey = kYearTerms.key;
  view.amountDue = Amount{40000000, "USD"};
  view.renewPrice = Amount{40000000, "USD"};
  return view;
}

bool Says(const Copy* copy, const char* english) {
  return copy != nullptr && std::string(copy->english) == english;
}

std::string QuestionCompact(const std::string& text) {
  std::string out;
  for (const char c : text) {
    if (std::isspace(static_cast<unsigned char>(c)) == 0) out += c;
  }
  return out;
}

// Each needle occurs in `text`, whitespace aside, in this order.
void QuestionInOrder(const std::string& text, std::initializer_list<const char*> needles) {
  const std::string compact = QuestionCompact(text);
  size_t at = 0;
  for (const char* needle : needles) {
    const size_t found = compact.find(QuestionCompact(needle), at);
    UR_EXPECT_TRUE_MSG(needle, found != std::string::npos);
    if (found == std::string::npos) return;
    at = found + 1;
  }
}

}  // namespace

// Why the trial didn't start, in the owner's words, and never a key without words.
UR_TEST(TrialQuestion_SaysWhyTheTrialDidNotStart) {
  TrialQuestionView view = QuestionAt(kPhaseAsking);
  UR_EXPECT_TRUE(Says(TitleFor(view), "Free trial already used"));
  UR_EXPECT_TRUE(Says(&TextFor(view),
                      "This card already had a free trial, so we didn't start a new one. Nothing was "
                      "charged. Do you want to subscribe now?"));
  view.textKey = "trial_used_account_body";
  UR_EXPECT_TRUE(Says(&TextFor(view),
                      "This account already had a free trial, so we didn't start a new one. Nothing was "
                      "charged. Do you want to subscribe now?"));
  view.titleKey = "trial_needs_card_title";
  view.textKey = "trial_needs_card_body";
  UR_EXPECT_TRUE(Says(TitleFor(view), "Free trials need a card"));
  UR_EXPECT_TRUE(Says(&TextFor(view),
                      "This isn't a card, so we didn't start a free trial. Nothing was charged. Do you "
                      "want to subscribe now?"));
  view.titleKey = "a_later_title";
  view.textKey = "a_later_text";
  UR_EXPECT_TRUE(TitleFor(view) == nullptr);
  UR_EXPECT_TRUE(std::string(TextFor(view).key) == "payment_outcome_unknown");
  view.textKey = "payment_failed_not_charged";
  UR_EXPECT_TRUE(std::string(TextFor(view).key) == "payment_failed_not_charged");
  UR_EXPECT_TRUE(std::string(TextFor(QuestionAt(kPhaseConfirm)).key) == "plan_change_bank_confirm");
  TrialQuestionView closed = QuestionAt(kPhaseClosed);
  closed.textKey = "trial_question_not_now_notice";
  UR_EXPECT_TRUE(Says(&TextFor(closed), "Nothing was charged. You're on the free plan."));
}

// What is paid today, then what each later year costs; no line without amounts.
UR_TEST(TrialQuestion_TermsNameTheServersAmounts) {
  TrialQuestionView view = QuestionAt(kPhaseAsking);
  std::optional<Terms> terms = TermsFor(view);
  UR_EXPECT_TRUE(terms && std::string(terms->copy.key) == kYearTerms.key &&
                 terms->amounts == std::vector<Amount>{*view.renewPrice});
  view.termsKey = kFirstYearTerms.key;
  view.amountDue = Amount{30000000, "USD"};
  terms = TermsFor(view);
  UR_EXPECT_TRUE(terms && std::string(terms->copy.key) == kFirstYearTerms.key &&
                 terms->amounts == (std::vector<Amount>{*view.amountDue, *view.renewPrice}));
  view.renewPrice.reset();
  UR_EXPECT_TRUE(!TermsFor(view));
  UR_EXPECT_TRUE(!TermsFor(TrialQuestionView{}));
}

// Only its button pays, once; the bank's page opens again and never pays twice.
UR_TEST(TrialQuestion_ButtonsPayOnce) {
  UR_EXPECT_TRUE(CommandFor(QuestionAt(kPhaseAsking)) == Command::Subscribe && ButtonsEnabled(QuestionAt(kPhaseAsking)));
  UR_EXPECT_TRUE(CommandFor(QuestionAt(kPhaseAnswering)) == Command::Subscribe && !ButtonsEnabled(QuestionAt(kPhaseAnswering)));
  UR_EXPECT_TRUE(CommandFor(QuestionAt(kPhaseConfirm)) == Command::Confirm && ButtonsEnabled(QuestionAt(kPhaseConfirm)));
  for (const std::string_view phase : {kPhaseNone, kPhaseSubscribed, kPhaseOtherPlan, kPhaseClosed}) {
    UR_EXPECT_TRUE_MSG(std::string(phase), CommandFor(QuestionAt(phase)) == Command::None && !ButtonsEnabled(QuestionAt(phase)));
  }
  TrialQuestionView noAmount = QuestionAt(kPhaseAsking);
  noAmount.amountDue.reset();
  UR_EXPECT_TRUE(CommandFor(noAmount) == Command::None);
}

// No answer is a no; an answer on its way, or a payment at the bank, isn't taken
// back.
UR_TEST(TrialQuestion_ClosingAndEnding) {
  UR_EXPECT_TRUE(ClosingSaysNo(QuestionAt(kPhaseAsking)));
  for (const std::string_view phase :
       {kPhaseNone, kPhaseAnswering, kPhaseConfirm, kPhaseSubscribed, kPhaseOtherPlan, kPhaseClosed, kPhaseCheckout}) {
    UR_EXPECT_TRUE_MSG(std::string(phase), !ClosingSaysNo(QuestionAt(phase)));
  }
  UR_EXPECT_TRUE(EndFor(QuestionAt(kPhaseSubscribed)) == End::Subscribed);
  UR_EXPECT_TRUE(EndFor(QuestionAt(kPhaseOtherPlan)) == End::OtherPlan);
  UR_EXPECT_TRUE(EndFor(QuestionAt(kPhaseCheckout)) == End::Checkout);
  for (const std::string_view phase : {kPhaseNone, kPhaseAsking, kPhaseAnswering, kPhaseConfirm, kPhaseClosed}) {
    UR_EXPECT_TRUE_MSG(std::string(phase), EndFor(QuestionAt(phase)) == End::Stay);
  }
}

// A click outside while a yes was on its way closed the sheet, and nobody heard
// that the card was declined: the sheet waits for the answer, a minute at most.
UR_TEST(TrialQuestion_TheSheetWaitsForTheAnswer) {
  using namespace std::chrono_literals;
  UR_EXPECT_TRUE(HoldsSheet(QuestionAt(kPhaseAnswering), 0s) && HoldsSheet(QuestionAt(kPhaseAnswering), 59999ms));
  UR_EXPECT_TRUE(!HoldsSheet(QuestionAt(kPhaseAnswering), 60s) && !HoldsSheet(QuestionAt(kPhaseAnswering), 1h));
  for (const std::string_view phase :
       {kPhaseNone, kPhaseAsking, kPhaseConfirm, kPhaseSubscribed, kPhaseOtherPlan, kPhaseClosed, kPhaseCheckout}) {
    UR_EXPECT_TRUE_MSG(std::string(phase), !HoldsSheet(QuestionAt(phase), 0s));
  }
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  QuestionInOrder(sheet, {"dismissal.allowed = [this] {",
                          "!(state_ == State::TrialQuestion && trial_question::HoldsSheet(trialView_, "
                          "std::chrono::steady_clock::now() - answeringSince_));",
                          "CloseOnDismiss(*this, std::move(dismissal));"});
  QuestionInOrder(FunctionBody(sheet, "void UpgradeSheet::ApplyTrialQuestion("),
                  {"if (trial_question::Answering(view) != trial_question::Answering(trialView_)) {",
                   "SetTrialAnswering(trial_question::Answering(view));", "trialView_ = std::move(view);"});
  // and says after a while that it is still working; no timer outlives the question
  QuestionInOrder(FunctionBody(sheet, "void UpgradeSheet::SetTrialAnswering("),
                  {"trialSlow_.disconnect();", "trialStillWorking_->set_visible(false);", "if (!answering) return;",
                   "answeringSince_ = std::chrono::steady_clock::now();", "trialStillWorking_->set_visible(true);",
                   "keyed::DefaultSettings().slowNoticeMs"});
  QuestionInOrder(FunctionBody(sheet, "void UpgradeSheet::EndTrialQuestion() {"), {"trialSlow_.disconnect();"});
}

// Someone whose way to pay was no card can still have the trial, with a card, and
// someone whose saved way to pay couldn't be charged can pay another way: both are a
// new purchase by card, the yearly plan's. The question had only the same payment
// again and Not now.
UR_TEST(TrialQuestion_TheOtherWayIsANewPurchase) {
  TrialQuestionView view = QuestionAt(kPhaseAsking);
  UR_EXPECT_TRUE(OtherWayFor(view) == nullptr);
  view.otherWayKey = "trial_start_with_card";
  UR_EXPECT_TRUE(Says(OtherWayFor(view), "Start the free trial with a card"));
  view.otherWayKey = "crypto_invoice_pay_another_way";
  UR_EXPECT_TRUE(Says(OtherWayFor(view), "Pay another way"));
  view.phase = kPhaseAnswering;
  UR_EXPECT_TRUE(OtherWayFor(view) == nullptr);
  view.phase = kPhaseAsking;
  view.otherWayKey = "a_later_way";
  UR_EXPECT_TRUE(OtherWayFor(view) == nullptr);

  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  QuestionInOrder(sheet, {"trial_question::OtherWayFor(trialView_)) trialQuestion_->takeOtherWay();"});
  QuestionInOrder(FunctionBody(sheet, "void UpgradeSheet::ApplyTrialQuestion("),
                  {"case trial_question::End::Checkout:", "const bool skipTrial = trialView_.skipTrial;",
                   "EndTrialQuestion();", "SetState(State::Options);", "SelectMethod(crypto_pay::kMethodCard);",
                   "plans_->Select(true);", "StartCheckout(skipTrial);", "return;"});
}

// The bank's page opens once by itself, not at every state the sdk reports.
UR_TEST(TrialQuestion_TheBanksPageOpensOnce) {
  TrialQuestionView confirm = QuestionAt(kPhaseConfirm);
  confirm.confirmUrl = "https://bank.example/confirm";
  UR_EXPECT_TRUE(OpensConfirmation(QuestionAt(kPhaseAnswering), confirm));
  UR_EXPECT_TRUE(!OpensConfirmation(confirm, confirm));
  UR_EXPECT_TRUE(!OpensConfirmation(QuestionAt(kPhaseAnswering), QuestionAt(kPhaseConfirm)));
}

// The line about the trial on the plan cards.
UR_TEST(TrialQuestion_TheRuleOnThePlanCards) {
  UR_EXPECT_TRUE(Says(NoteFor("trial_rule_note"), "The free trial needs a card. One free trial per account and per card."));
  UR_EXPECT_TRUE(Says(NoteFor("trial_used_account_note"), "This account already had its free trial."));
  UR_EXPECT_TRUE(NoteFor("") == nullptr && NoteFor("a_later_note") == nullptr);
  QuestionInOrder(FunctionBody(ReadCode("SubscriptionBalance.cpp"), "void SubscriptionBalanceStore::FetchStripeTrial() {"),
                  {"tier_.trialNoteKey = urnet::stripeTrialNoteKey(result);", "Emit();"});
  QuestionInOrder(FunctionBody(ReadCode("OfferCard.cpp"), "PlanCardTexts ComposePlanCardTexts("),
                  {"trial_question::NoteFor(tier.trialNoteKey);", "texts.trialNote = note ? T_(note->key, note->english) : \"\";"});
  // under the yearly plan alone, never beside a coin
  const std::string picker = ReadCode("PlanPicker.cpp");
  QuestionInOrder(FunctionBody(picker, "void PlanPicker::Paint() {"),
                  {"trialNote_->set_visible(yearly_ && cardTerms_ && !trialNote_->get_text().empty());"});
  QuestionInOrder(FunctionBody(picker, "void PlanPicker::SetTexts("), {"trialNote_->set_text(texts.trialNote);", "Paint();"});
  QuestionInOrder(FunctionBody(picker, "void PlanPicker::SetCardTermsShown("), {"cardTerms_ = shown;", "Paint();"});
  QuestionInOrder(FunctionBody(ReadCode("Onboarding.cpp"), "void OnboardingWindow::ApplyPrices() {"),
                  {"trial_question::NoteFor(tier.trialNoteKey);",
                   "offerTrialNote_->set_visible(!crypto_pay::IsCoin(method_) && note != nullptr);"});
}

// The refused report is what the sdk asks from: only marshalled, closed with the
// sheet, and only its button pays. A report without a question keeps the
// refusal's line and Try again.
UR_TEST(TrialQuestion_TheSheetAsksThroughTheSdk) {
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  QuestionInOrder(FunctionBody(sheet, "void UpgradeSheet::OnCardPaymentRefused("),
                  {"refusalReport_ = std::move(report);", "refusalAtOpen_ = true;", "return;", "ShowCardRefusal();",
                   "AskTrialQuestion();"});
  QuestionInOrder(FunctionBody(sheet, "void UpgradeSheet::Open(bool freeRefresh) {"),
                  {"if (get_visible() && state_ == State::TrialQuestion) { present(); return; }", "++*epoch_;",
                   "if (showRefusal) {", "ShowCardRefusal();", "AskTrialQuestion();", "present();"});
  QuestionInOrder(FunctionBody(sheet, "bool UpgradeSheet::AskTrialQuestion() {"),
                  {"if (!report || !host_.IsLoggedIn()) return false;",
                   "trialQuestion_.emplace(urnet::newTrialQuestionViewController(host_.api()));",
                   "trialQuestion_->addTrialQuestionListener(", "PostToMain(",
                   "if (*epoch != issued || !trialQuestion_) return;",
                   "if (!trialQuestion_->open(report)) { EndTrialQuestion(); return false; }"});
  QuestionInOrder(FunctionBody(sheet, "void UpgradeSheet::EndTrialQuestion() {"),
                  {"++*trialEpoch_;", "trialQuestionSub_.reset();", "trialQuestion_->close();", "trialQuestion_.reset();"});
  QuestionInOrder(FunctionBody(sheet, "void UpgradeSheet::LeaveTrialQuestion() {"),
                  {"trial_question::ClosingSaysNo(trialView_)) trialQuestion_->notNow();", "EndTrialQuestion();",
                   "SetState(State::Options);"});
  QuestionInOrder(FunctionBody(sheet, "UpgradeSheet::~UpgradeSheet() {"), {"EndTrialQuestion();"});
  QuestionInOrder(sheet, {"if (state_ == State::TrialQuestion) LeaveTrialQuestion();"});
  QuestionInOrder(FunctionBody(sheet, "void UpgradeSheet::RunTrialCommand() {"),
                  {"if (!trialQuestion_ || !trial_question::ButtonsEnabled(trialView_)) return;",
                   "case trial_question::Command::Subscribe: trialQuestion_->subscribe(); return;",
                   "case trial_question::Command::Confirm: OpenTrialConfirmation(); return;"});
  const std::string compact = QuestionCompact(sheet);
  const size_t yes = compact.find("->subscribe()");
  UR_EXPECT_TRUE(yes != std::string::npos && compact.find("->subscribe()", yes + 1) == std::string::npos);
}

// A yes that is paid waits for its plan like a finished checkout, as a purchase
// without free days; another plan says that nothing was charged.
UR_TEST(TrialQuestion_WhatFollows) {
  const std::string apply = FunctionBody(ReadCode("UpgradeSheet.cpp"), "void UpgradeSheet::ApplyTrialQuestion(");
  QuestionInOrder(apply, {"case trial_question::End::Subscribed:", "EndTrialQuestion();", "++attempt_;",
                          "cardCredited_ = true;", "withoutTrial_ = true;", "purchaseEmitted_ = false;",
                          "EmitPurchase(\"started\");", "balance_.StartConfirmationPolling(proBeforeAttempt_);",
                          "SetState(State::Waiting);", "case trial_question::End::OtherPlan:", "EndTrialQuestion();",
                          "\"already_subscribed\"", "SetState(State::TrialQuestion);", "RenderTrialQuestion();",
                          "if (confirm) OpenTrialConfirmation();"});
  QuestionInOrder(FunctionBody(ReadCode("UpgradeSheet.cpp"), "void UpgradeSheet::StartCheckout(bool skipTrial, bool payNowAgreed) {"),
                  {"skipTrial_ = skipTrial;", "withoutTrial_ = skipTrial;"});
}
