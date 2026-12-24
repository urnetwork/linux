// The free trial the plan cards promise (owner 2026-12-08: "Fix now, through
// the SDK"). The app printed kFreeTrialDays, a 14 of its own, on the yearly
// card, the Start free trial buttons, the offer timeline and the terms, while
// Apple's direct download, reading the same server, promised none: for any
// account one of them was wrong. The server states the trial in GET
// /subscription/stripe/prices (yearly_trial_days) and the SDK reads it
// (urnet::stripeYearlyTrialDays, 0 meaning no trial words). The balance store
// asks for it and carries it on the price tier; every surface draws the
// tier's trial, with no trial line, a plain Subscribe and no timeline or terms
// while it is 0. The screens need GTK and the SDK, so this reads their sources.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <initializer_list>
#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

namespace {

// Each needle occurs in `text`, in this order.
bool InOrder(const std::string& text, std::initializer_list<const char*> needles) {
  size_t at = 0;
  for (const char* needle : needles) {
    const size_t found = text.find(needle, at);
    if (found == std::string::npos) {
      UR_FAIL(std::string("missing or out of order: ") + needle);
      return false;
    }
    at = found + 1;
  }
  return true;
}

}  // namespace

// No source keeps a trial number of its own.
UR_TEST(StripeTrialDaysWiring_NoTrialDaysOfTheAppsOwn) {
  for (const char* file : {"PlanPicker.hpp", "PlanPicker.cpp", "OfferCard.cpp", "Onboarding.cpp",
                           "UpgradeSheet.cpp"}) {
    UR_EXPECT_TRUE_MSG(file, !Contains(ReadCode(file), "kFreeTrialDays"));
  }
}

// The balance store reads the server's trial through the SDK, with each
// balance read until the server answered, and emits it on the tier.
UR_TEST(StripeTrialDaysWiring_TheBalanceStoreReadsTheServersTrial) {
  const std::string store = ReadCode("SubscriptionBalance.cpp");
  InOrder(FunctionBody(store, "void SubscriptionBalanceStore::FetchStripeTrial() {"),
          {"if (trialRead_ || trialLoading_) return;", "const uint64_t read = ++trialSerial_;",
           "host_.api().stripePrices(", "if (*epoch != issued || read != trialSerial_) return;",
           "trialRead_ = true;",
           "tier_.yearlyTrialDays = urnet::stripeYearlyTrialDays(result);", "Emit();"});
  InOrder(FunctionBody(store, "void SubscriptionBalanceStore::FetchSubscriptionBalance() {"),
          {"if (read == 0) return;", "FetchStripeTrial();",
           "host_.api().subscriptionBalanceForStorefront(", "ReadTrialAgainAfterAPayment(result->paid_time_end);",
           "FinishRead(ok);"});
  // A payment changes the server's answer: a card year bought while time
  // already paid for runs is charged today. The balance's paid_time_end says
  // that there was one, and the prices are read again; the app never works the
  // trial out itself, and an answer from before it is dropped.
  InOrder(FunctionBody(store, "void SubscriptionBalanceStore::ReadTrialAgainAfterAPayment("),
          {"const bool changed = paidTimeEnd_ && *paidTimeEnd_ != end;", "paidTimeEnd_ = end;",
           "if (changed) ReadTrialAgain();"});
  InOrder(FunctionBody(store, "void SubscriptionBalanceStore::ReadTrialAgain() {"),
          {"++trialSerial_;", "trialLoading_ = false;", "trialRead_ = false;",
           "FetchStripeTrial();"});
  for (const char* signature :
       {"void SubscriptionBalanceStore::Start() {", "void SubscriptionBalanceStore::Stop() {"}) {
    InOrder(FunctionBody(store, signature), {"trialLoading_ = false;", "trialRead_ = false;", "paidTimeEnd_.reset();"});
  }
}

// Every surface draws the tier's trial, and nothing of a trial while it is 0;
// the open surfaces reprint it when it lands.
UR_TEST(StripeTrialDaysWiring_TheSurfacesDrawTheTiersTrial) {
  const std::string picker = ReadCode("PlanPicker.cpp");
  InOrder(FunctionBody(picker, "std::string PlanPicker::CtaLabel(bool yearly, int64_t trialDays) {"),
          {"yearly && 0 < trialDays ? T_(\"start_free_trial\", \"Start free trial\")",
           ": T_(\"subscribe\", \"Subscribe\")"});
  InOrder(FunctionBody(picker, "void PlanPicker::SetPrices("),
          {"SetTexts(ComposePlanCardTexts(tier, offer));"});

  const std::string offer = ReadCode("OfferCard.cpp");
  InOrder(FunctionBody(offer, "PlanCardTexts ComposePlanCardTexts("),
          {"0 < tier.yearlyTrialDays", "T_(\"includes_free_trial_days\", \"Includes {} day free trial\"), tier.yearlyTrialDays)"});
  InOrder(FunctionBody(offer, "void OfferCard::Update(const OfferView& offer, const PriceTierView& tier) {"),
          {"const int64_t trialDays = tier.yearlyTrialDays;", "trialDays_ = trialDays;",
           "trialDays - kReminderDaysBeforeCharge", "reminderRow_->set_visible(kReminderDaysBeforeCharge < trialDays);",
           "chargeDay_->set_text(Format(T_(\"offer_timeline_day\", \"Day {}\"), trialDays));",
           "0 < trialDays", "TN_(\"offer_terms_first_year\"", ": PaidTodayTerms(price));",
           "SetCardTermsShown(cardTermsShown_);"});

  const std::string onboarding = ReadCode("Onboarding.cpp");
  InOrder(FunctionBody(onboarding, "void OnboardingWindow::ApplyPrices() {"),
          {"welcomeOffer_->Update(offer, tier);", "0 < tier.yearlyTrialDays",
           "offerTrial_->set_visible(!crypto_pay::IsCoin(method_) && 0 < tier.yearlyTrialDays);",
           "offerCard_->Update(offer, tier);", "startButton_->set_label(StartLabel());"});
  InOrder(FunctionBody(onboarding, "Glib::ustring OnboardingWindow::OfferCtaLabel() const {"),
          {"if (balance_.Tier().yearlyTrialDays <= 0) return T_(\"subscribe\", \"Subscribe\");",
           "offer_cta_start_trial_percent_off"});
  InOrder(FunctionBody(onboarding, "Glib::ustring OnboardingWindow::StartLabel() const {"),
          {"PlanPicker::CtaLabel(yearly_, balance_.Tier().yearlyTrialDays)"});
  InOrder(FunctionBody(onboarding, "void OnboardingWindow::OnBalanceChanged() {"),
          {"ApplyPrices();", "checkout_->OnBalanceChanged();"});

  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  InOrder(FunctionBody(sheet, "void UpgradeSheet::ApplyPrices() {"),
          {"offerLine_->Update(offer, tier);"});
  InOrder(FunctionBody(sheet, "void UpgradeSheet::OnBalanceChanged() {"),
          {"if (state_ == State::Options) {", "ApplyPrices();", "joinLabel_->set_text(JoinLabel());"});
}

// With no trial the offer keeps its terms line: the first year, billed today,
// then the renewal (plan_terms_first_year_billed_today, as the mobile apps' plan
// picker says it), without the trial's timeline; a coin's card still shows neither.
// Before, the line was emptied and hidden whenever the trial was 0, so a card
// offer stated no renewal price at all.
UR_TEST(StripeTrialDaysWiring_TheOfferKeepsItsTermsWithoutATrial) {
  const std::string offer = ReadCode("OfferCard.cpp");
  InOrder(FunctionBody(offer, "void OfferCard::Update(const OfferView& offer, const PriceTierView& tier) {"),
          {"0 < trialDays", "TN_(\"offer_terms_first_year\"",
           ": PaidTodayTerms(price));"});
  InOrder(FunctionBody(offer, "std::string PaidTodayTerms(const OfferPagePrice& price) {"),
          {"if (!price.offer) {", "\"{} billed today, then every year. Cancel anytime.\"),",
           "\"{0} billed today for your first year, then {1}/year. Cancel anytime.\"),", "price.renewal"});
  InOrder(FunctionBody(offer, "void OfferCard::SetCardTermsShown(bool shown) {"),
          {"const bool visible = cardTermsShown_;",
           "const bool timelineVisible = cardTermsShown_ && 0 < trialDays_;",
           "timeline_->set_visible(timelineVisible);", "terms_->set_visible(visible);"});
}
