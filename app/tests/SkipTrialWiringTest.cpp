// The yearly plan by card can be paid at once, without its free trial (owner
// 2026-12-23: "if a user wants to pay and skip the trial, we should support
// that"). Until then every yearly card purchase got the free days, so nobody who
// could get a trial could pay. Each page that starts the trial has a second
// button; its checkouts, the payment sheet first and then the sessions behind it,
// ask the server to leave the trial out, and no other checkout does. Whether the
// button stands there is the sdk's rule (sdk/stripe_skip_trial_test.go). The pages
// need GTK and the SDK, so this reads their sources.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <initializer_list>
#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

namespace {

// Each needle occurs in `text`, in this order.
void SkipInOrder(const std::string& text, std::initializer_list<const char*> needles) {
  size_t at = 0;
  for (const char* needle : needles) {
    const size_t found = text.find(needle, at);
    if (found == std::string::npos) {
      UR_FAIL(std::string("missing or out of order: ") + needle);
      return;
    }
    at = found + 1;
  }
}

size_t Count(const std::string& text, const std::string& needle) {
  size_t count = 0;
  for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1)) ++count;
  return count;
}

}  // namespace

// Every checkout of an attempt carries its choice, and only the second button's (or
// the trial question's other way) is one without the trial.
UR_TEST(SkipTrialWiring_EveryCheckoutOfTheAttemptAsksForIt) {
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  SkipInOrder(FunctionBody(sheet, "void UpgradeSheet::StartCheckout(bool skipTrial, bool payNowAgreed) {"),
              {"skipTrial_ = skipTrial;", "withoutTrial_ = skipTrial;", "EmitPurchase(\"started\");"});
  SkipInOrder(FunctionBody(sheet, "void UpgradeSheet::RequestPaymentSheet() {"),
              {"if (skipTrial_) args.skip_trial = true;", "host_.api().stripePaymentSheet("});
  SkipInOrder(FunctionBody(sheet, "void UpgradeSheet::RequestSession(bool embedded) {"),
              {"if (skipTrial_) args.skip_trial = true;", "host_.api().createStripeCheckoutSession("});
  // no other place asks a server for a card plan
  UR_EXPECT_TRUE(Count(sheet, ".stripePaymentSheet(") == 1 && Count(sheet, ".createStripeCheckoutSession(") == 1);
  UR_EXPECT_TRUE(Count(sheet, "skipTrial_ = ") == 1);
  SkipInOrder(sheet, {"joinBtn_->signal_clicked()", "StartCheckout();",
                      "skipTrialButton_->on_click = [this] { StartCheckout(", "true); };"});
}

// After a free trial that the server refused, the button asks first, with the price
// that is charged today (owner 2026-12-29). Only the dialog's "pay" goes on, and whether
// to ask is the sdk's rule (sdk/stripe_refused_start_test.go).
UR_TEST(SkipTrialWiring_AfterARefusedTrialPayingWithoutItAsksFirst) {
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  SkipInOrder(FunctionBody(sheet, "void UpgradeSheet::StartCheckout(bool skipTrial, bool payNowAgreed) {"),
              {"if (skipTrial && !payNowAgreed && AskPayNow()) return;", "SetState(State::Launching);",
               "EmitPurchase(\"started\");", "RequestPaymentSheet();", "RequestSession("});
  const std::string ask = FunctionBody(sheet, "bool UpgradeSheet::AskPayNow() {");
  SkipInOrder(ask, {"question = PayNowQuestionNow();", "if (!question) return false;",
                    "FormatMoney(question->price_usd, price.currency)", "retry_time_unix_millis", "\"trial_refused_pay_time\"",
                    "question->first_year", "\"trial_refused_pay_charge_offer\"",
                    "today, FormatMoney(question->renewal_usd, price.currency))", "\"trial_refused_pay_charge\"", "today);",
                    "\"trial_refused_pay_title\"", "today);", "\"trial_refused_pay_now\"", "today);",
                    "if (g_strcmp0(response, \"pay\") == 0) ctx->self->AnswerPayNow(ctx->asked);", "new Ctx{this, question}"});
  UR_EXPECT_TRUE(Count(ask, "StartCheckout(") == 0);
  UR_EXPECT_TRUE(ask.find("set_close_response(ADW_MESSAGE_DIALOG(dialog), \"wait\")") != std::string::npos);
  SkipInOrder(FunctionBody(sheet, "std::optional<urnet::StripePayNowQuestion> UpgradeSheet::PayNowQuestionNow() {"),
              {"OfferPagePriceFor(true, balance_.Tier(), balance_.Offer())",
               "return host_.api().stripePayNowQuestion(price.yearPrice, price.renewal);"});
}

// A yes to today's charge counts for one press, one price and one offer. The start gets
// it as an argument: one that doesn't happen (a checkout runs already, the sign-in ended)
// keeps none for the next press. And the question goes with its sheet.
UR_TEST(SkipTrialWiring_AYesCountsForOneStart) {
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  UR_EXPECT_TRUE((sheet + ReadCode("UpgradeSheet.hpp")).find("payNowAgreed_") == std::string::npos);
  const std::string answer = FunctionBody(
      sheet, "void UpgradeSheet::AnswerPayNow(const std::optional<urnet::StripePayNowQuestion>& asked) {");
  SkipInOrder(answer, {"TakePayNowDialog();", "if (PayNowYesCounts(asked, PayNowQuestionNow())) {", "StartCheckout(",
                       "true, ", "true);", "} else {", "AskPayNow();"});
  UR_EXPECT_TRUE(Count(sheet, "AnswerPayNow(") == 2);
  UR_EXPECT_TRUE(Count(answer, "StartCheckout(") == 1);
  SkipInOrder(FunctionBody(sheet, "void UpgradeSheet::ClosePayNowDialog() {"),
              {"= TakePayNowDialog()", "gtk_window_destroy(GTK_WINDOW(dialog));"});
  SkipInOrder(sheet, {"UpgradeSheet::~UpgradeSheet() {", "ClosePayNowDialog();", "void UpgradeSheet::BuildUi() {",
                      "signal_hide().connect([this] { ClosePayNowDialog(); });"});
  SkipInOrder(FunctionBody(sheet, "void UpgradeSheet::SetState(State state) {"),
              {"if (state != state_) ClosePayNowDialog();", "state_ = state;"});
}

// A trial, or any card purchase, that was started too often says when it can start again,
// at the first leg that is refused: every later one would be too.
UR_TEST(SkipTrialWiring_ATrialStartedTooOftenSaysWhenItCanStartAgain) {
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  SkipInOrder(FunctionBody(sheet, "void UpgradeSheet::RequestPaymentSheet() {"),
              {"FailStartLimit(urnet::stripePaymentSheetRefusedStart(", "return;", "RequestSession("});
  SkipInOrder(FunctionBody(sheet, "void UpgradeSheet::RequestSession(bool embedded) {"),
              {"FailStartLimit(urnet::stripeCheckoutRefusedStart(", "return;", "RequestSession("});
  SkipInOrder(FunctionBody(sheet, "bool UpgradeSheet::FailStartLimit("),
              {"if (!refused) return false;", "trial = refused->line == urnet::StripeRefusedStartLineTrial;",
               "if (!trial && refused->line != urnet::StripeRefusedStartLineGeneral) return false;",
               "SetState(State::Options);", "LocalDateTime(refused->retry_time_unix_millis / 1000)", "trial ? ",
               "\"trial_refused_try_after\"", "\"purchase_refused_try_after\"", "return true;"});
}

// The button follows the plan, the method and the server's prices on every page.
UR_TEST(SkipTrialWiring_TheButtonFollowsThePage) {
  const std::string balance = ReadCode("SubscriptionBalance.cpp");
  SkipInOrder(FunctionBody(balance, "void SubscriptionBalanceStore::FetchStripeTrial() {"),
              {"stripePrices_ = std::move(result);", "Emit();"});
  SkipInOrder(FunctionBody(balance, "std::string SubscriptionBalanceStore::SkipTrialButtonFor("),
              {"return urnet::stripeSkipTrialButton(stripePrices_, PlanName(yearly), card);"});
  for (const char* signature :
       {"void SubscriptionBalanceStore::Start() {", "void SubscriptionBalanceStore::Stop() {"}) {
    SkipInOrder(FunctionBody(balance, signature), {"stripePrices_.reset();"});
  }

  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  SkipInOrder(FunctionBody(sheet, "void UpgradeSheet::ApplySkipTrial() {"),
              {"balance_.SkipTrialButtonFor(plans_->Yearly(), !crypto_pay::IsCoin(method_))"});
  for (const char* signature : {"void UpgradeSheet::ApplyPrices() {", "void UpgradeSheet::ApplyMethod() {",
                                "void UpgradeSheet::OpenCheckout(bool yearly, bool skipTrial) {"}) {
    SkipInOrder(FunctionBody(sheet, signature), {"ApplySkipTrial();"});
  }
  SkipInOrder(FunctionBody(sheet, "void UpgradeSheet::SetState(State state) {"), {"skipTrialButton_->SetHeld(launching);"});

  const std::string onboarding = ReadCode("Onboarding.cpp");
  SkipInOrder(FunctionBody(onboarding, "void OnboardingWindow::ApplySkipTrial() {"),
              {"offer.active = ShowsOffer();", "balance_.SkipTrialButtonFor(yearly_, card)",
               "balance_.SkipTrialButtonFor(true, card)"});
  for (const char* signature : {"void OnboardingWindow::ApplyPrices() {", "void OnboardingWindow::SelectPlan(bool yearly) {",
                                "void OnboardingWindow::ApplyMethod() {"}) {
    SkipInOrder(FunctionBody(onboarding, signature), {"ApplySkipTrial();"});
  }
  SkipInOrder(FunctionBody(onboarding, "void OnboardingWindow::StartCheckout(bool yearly, const char* surface, bool skipTrial) {"),
              {"checkout_->OpenCheckout(yearly, skipTrial);"});
  SkipInOrder(onboarding, {"welcomeSkipTrial_->on_click = [this] { StartCheckout(true, \"intro_step\",", "true); };",
                           "offerSkipTrial_->on_click = [this] { StartCheckout(true, \"final_screen\",", "true); };"});
}

// Without the button its room stays, invisible to everyone; with no trial to skip
// there is none. The line under it is today's charge.
UR_TEST(SkipTrialWiring_TheRoomStaysEmpty) {
  const std::string button = ReadCode("SkipTrialButton.cpp");
  SkipInOrder(FunctionBody(button, "void SkipTrialButton::Apply() {"),
              {"const bool shown = button_ == urnet::StripeSkipTrialButtonShown;",
               "set_visible(button_ != urnet::StripeSkipTrialButtonNone);", "set_opacity(shown ? 1.0 : 0.0);",
               "GTK_ACCESSIBLE_STATE_HIDDEN", "pay_->set_sensitive(shown && !held_);"});
  SkipInOrder(FunctionBody(button, "void SkipTrialButton::Update("), {"PaidTodayTerms(OfferPagePriceFor(true, tier, offer))"});
}
