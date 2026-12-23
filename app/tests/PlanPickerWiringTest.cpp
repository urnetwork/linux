// The plan picker's two cards (PlanPicker.cpp) are a radio pair the keyboard
// and a screen reader can use. The yearly card was an overlay with a click
// gesture, which Tab never reached, so after picking the monthly plan the
// keyboard could not pick the yearly one back; and neither card had a name,
// since a card's content is a box. The cards need GTK, so this reads the
// picker's source and the onboarding css.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadPlanSource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

// From `start` to the first `end` after it; empty when either is gone.
std::string PlanSpan(const std::string& source, const std::string& start,
                     const std::string& end) {
  const size_t from = source.find(start);
  if (from == std::string::npos) return std::string();
  const size_t to = source.find(end, from + start.size());
  if (to == std::string::npos) return std::string();
  return source.substr(from, to - from);
}

bool PlanHas(const std::string& text, const std::string& needle) {
  if (text.find(needle) != std::string::npos) return true;
  UR_FAIL("missing: " + needle);
  return false;
}

}  // namespace

// The yearly card is in the tab order, a radio, and Enter or Space picks it.
UR_TEST(PlanPicker_TheYearlyCardTakesTheKeyboard) {
  const std::string card =
      PlanSpan(ReadPlanSource("PlanPicker.cpp"), "class GoldPlanCard", "\n};\n");
  UR_EXPECT_TRUE(!card.empty());
  PlanHas(card, "g_object_set(gobj(), \"accessible-role\", GTK_ACCESSIBLE_ROLE_RADIO, nullptr);");
  PlanHas(card, "set_focusable(true);");
  PlanHas(card, "Gtk::EventControllerKey::create()");
  const std::string keys = PlanSpan(card, "signal_key_pressed()", "add_controller(keys);");
  for (const char* key :
       {"GDK_KEY_Return", "GDK_KEY_KP_Enter", "GDK_KEY_space", "GDK_KEY_KP_Space"}) {
    PlanHas(keys, key);
  }
  PlanHas(keys, "if (on_select) on_select();");
  PlanHas(card, "SetPlanCardChecked(*this, selected);");
  PlanHas(card, "kit::SetAccessibleLabel(*this, PlanCardName(");
}

// The monthly card is a radio too, named by its lines and checked when it is
// the selection.
UR_TEST(PlanPicker_TheMonthlyCardIsANamedRadio) {
  const std::string source = ReadPlanSource("PlanPicker.cpp");
  PlanHas(source, "g_object_new(GTK_TYPE_BUTTON, \"accessible-role\", GTK_ACCESSIBLE_ROLE_RADIO");
  PlanHas(source,
          "kit::SetAccessibleLabel(*monthlyCard_, PlanCardName({texts.monthlyPrice, "
          "texts.monthlyLine}));");
  PlanHas(source, "SetPlanCardChecked(*monthlyCard_, !yearly_);");
  PlanHas(source, "GTK_ACCESSIBLE_STATE_CHECKED");
}

// The yearly card draws itself, so its focus ring comes from the css.
UR_TEST(PlanPicker_TheYearlyCardShowsFocus) {
  PlanHas(ReadPlanSource("PlanPicker.cpp"), "add_css_class(\"ur-onb-gold-card\");");
  PlanHas(ReadPlanSource("ReferralPanel.cpp"),
          ".ur-onb-gold-card:focus-visible { outline: 2px solid");
}

namespace {

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

}  // namespace

// No saving badge on any plan picker or Get Pro sheet (owner 2026-12-19):
// neither "Save N%" (plan_save_percent) nor "Best value" (best_value). The
// yearly card says the billed price first and the per-month equivalent under
// it; without the welcome offer nothing else sits between them.
UR_TEST(PlanPicker_NoSavingBadge) {
  for (const char* file : {"PlanPicker.cpp", "OfferCard.cpp", "UpgradeSheet.cpp", "Onboarding.cpp",
                           "PricePresentation.hpp", "CryptoPay.hpp"}) {
    const std::string code = ReadCode(file);
    UR_EXPECT_TRUE_MSG(std::string(file) + " looks up plan_save_percent",
                       !Contains(code, "plan_save_percent"));
    UR_EXPECT_TRUE_MSG(std::string(file) + " looks up best_value", !Contains(code, "best_value"));
    UR_EXPECT_TRUE_MSG(std::string(file) + " reads the saving percent",
                       !Contains(code, "saving_percent") && !Contains(code, "savingPercent"));
  }
  UR_EXPECT_TRUE(!Contains(ReadCode("PlanPicker.cpp"), "ur-onb-pill-gold"));
  UR_EXPECT_TRUE(!Contains(ReadCode("ReferralPanel.cpp"), ".ur-onb-pill-gold"));
  const std::string compose =
      FunctionBody(ReadCode("OfferCard.cpp"), "PlanCardTexts ComposePlanCardTexts(");
  UR_EXPECT_TRUE(!compose.empty());
  // the only secondary line is the offer's renewal price
  UR_EXPECT_EQ(size_t{1}, urnw::testing::wiring::CountOf(compose, "texts.yearlySecondary ="));
  UR_EXPECT_TRUE(Before(compose, "if (offer.active) {", "texts.yearlySecondary ="));
  UR_EXPECT_TRUE(Before(compose, "texts.yearlySecondary =", "} else {"));
  // the billed price first, the equivalent after it
  UR_EXPECT_TRUE(Before(compose, "T_(\"plan_price_per_year\", \"{}/year\")",
                        "T_(\"plan_monthly_equivalent_line\""));
}

// Every Get Pro sheet says what UR Pro adds, under its title, on every
// opening (owner 2026-12-21), in the benefits sentence every Get Pro sheet
// uses (pro_benefits_tooltip, "Longer, with hosted proxies", until the server
// reports hosted proxies as part of Pro: ProBenefits); the out-of-data
// alert keeps its own approved line (out_of_data_free_body).
UR_TEST(PlanPicker_TheGetProSheetSaysWhatProAdds) {
  const std::string notice = ReadCode("InsufficientBalanceNotice.hpp");
  UR_EXPECT_TRUE(
      Contains(notice, "inline constexpr Text kProBenefits{\n    \"pro_benefits_tooltip\","));
  const std::string alertBody = FunctionBody(notice, "inline Text AlertBody(const Signals& s) {");
  UR_EXPECT_TRUE(Contains(alertBody, "return {\"out_of_data_free_body\","));
  UR_EXPECT_TRUE(!Contains(alertBody, "kProBenefits"));
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  UR_EXPECT_TRUE(!Contains(sheet, "out_of_data_free_body"));
  const std::string build = FunctionBody(sheet, "void UpgradeSheet::BuildUi() {");
  UR_EXPECT_TRUE(Before(build, "T_(\"get_pro\", \"Get Pro\")", "ApplyBenefits();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void UpgradeSheet::ApplyBenefits() {"),
                          "balance_notice::ProBenefits("));
  UR_EXPECT_TRUE(Before(build, "optionsBox_->append(*benefits_);",
                        "optionsBox_->append(*freeRefreshBox_);"));
  UR_EXPECT_TRUE(Before(build, "optionsBox_->append(*benefits_);", "optionsBox_->append(*plans_);"));
  // shown on every opening: nothing hides it
  UR_EXPECT_TRUE(!Contains(sheet, "benefits_->set_visible("));
}

// The last onboarding page with no active offer (owner 2026-12-21, "Fix
// desktop first"): it showed "Welcome offer", "25% off your first year", "$30
// for your first year" and "Start free trial with 25% off" from numbers of
// its own while the purchase charged the regular $40. Now the offer's
// eyebrow, headline, price, deadline, terms and button text show only while
// the server answered with an active offer (OfferPagePriceFor); otherwise the
// page is the regular yearly plan in existing strings: Get Pro, the billed
// price first with the per-month equivalent under it, the regular trial
// button and the plan's terms.
UR_TEST(OfferPage_NoOfferShowsTheRegularYearlyPlan) {
  const std::string onboarding = ReadCode("Onboarding.cpp");
  const std::string prices = FunctionBody(onboarding, "void OnboardingWindow::ApplyPrices() {");
  UR_EXPECT_TRUE(!prices.empty());
  UR_EXPECT_TRUE(Before(prices, "OfferPagePriceFor(ShowsOffer(), tier, offer);",
                        "offerEyebrow_->set_visible(page.offer);"));
  UR_EXPECT_TRUE(Before(prices, "page.offer",
                        "T_(\"offer_percent_off_first_year\", \"{}% off your first year\")"));
  UR_EXPECT_TRUE(Before(prices, "T_(\"offer_percent_off_first_year\"", ": T_(\"get_pro\", \"Get Pro\")"));
  UR_EXPECT_TRUE(Before(prices, "T_(\"offer_first_year_price\"", ": Format(T_(\"plan_price_per_year\", \"{}/year\"),"));
  UR_EXPECT_TRUE(Contains(prices, "FormatMoney(page.yearPrice, page.currency)"));
  UR_EXPECT_TRUE(Contains(prices, ": ComposePlanCardTexts(tier, OfferView{}).yearlyEquivalent);"));
  // nothing on the page reads the offer's amounts but through the page price;
  // only the welcome page's offer event does, and only while it shows the offer
  UR_EXPECT_TRUE(!Contains(prices, "offer.regularYear"));
  UR_EXPECT_EQ(size_t{1}, urnw::testing::wiring::CountOf(prices, "offer.firstYear"));
  UR_EXPECT_TRUE(Before(prices, "if (showOffer && step_ == kOnboardingStepWelcome", "offer.firstYear"));
  const std::string cta = FunctionBody(onboarding, "Glib::ustring OnboardingWindow::OfferCtaLabel() const {");
  UR_EXPECT_TRUE(Before(cta,
                        "if (!ShowsOffer()) return PlanPicker::CtaLabel(true, balance_.Tier().yearlyTrialDays);",
                        "offer_cta_start_trial_percent_off"));
  // the offer screen's event names the price the page shows
  UR_EXPECT_TRUE(Contains(onboarding, "balance_.Tier().name, page.yearPrice, page.currency,"));
  UR_EXPECT_TRUE(Contains(onboarding, "page.offer ? OfferExpiresInSeconds(offer) : 0);"));

  // the card under it: no deadline, the tier's price in the timeline, and the
  // regular plan's terms with no offer
  const std::string card = ReadCode("OfferCard.cpp");
  const std::string update =
      FunctionBody(card, "void OfferCard::Update(const OfferView& offer, const PriceTierView& tier) {");
  UR_EXPECT_TRUE(Before(update, "const OfferPagePrice price = OfferPagePriceFor(true, tier, offer);",
                        "price.offer ? OfferDeadlineText(offer) : std::string();"));
  UR_EXPECT_TRUE(Before(update, "if (!price.offer) {", "TN_(\"plan_terms_yearly\""));
  UR_EXPECT_TRUE(Before(update, "TN_(\"plan_terms_yearly\"", "T_(\"plan_terms_yearly_billed_today\""));
  UR_EXPECT_TRUE(Before(update, "T_(\"plan_terms_yearly_billed_today\"", "TN_(\"offer_terms_first_year\""));
  UR_EXPECT_TRUE(!Contains(update, "offer.firstYear"));

  // the store keeps no offer numbers of its own: the renewal it was not sent
  // is the tier's
  const std::string store = ReadCode("SubscriptionBalance.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(store, "void SubscriptionBalanceStore::SetOffer("),
                          "if (offer_.regularYear <= 0) offer_.regularYear = tier_.yearly;"));
  const std::string presentation = ReadCode("PricePresentation.hpp");
  for (const char* fallback : {"percentOff = 25", "monthsFree = 3", "firstYear = 30", "regularYear = 40"}) {
    UR_EXPECT_TRUE_MSG(fallback, !Contains(presentation, fallback));
  }
}

// Under the button that buys a plan: it starts when the time already paid for
// ends. The sdk decides by the plan and the method (BuyProPlanNoteFor), so the
// line follows a tap on either, and a payment made since.
UR_TEST(PlanPicker_TheLineUnderTheButtonFollowsPlanAndMethod) {
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  const std::string note = FunctionBody(sheet, "void UpgradeSheet::ApplyPlanNote() {");
  UR_EXPECT_TRUE(Contains(note, "balance_.PlanNote(plans_->Yearly(), !crypto_pay::IsCoin(method_))"));
  UR_EXPECT_TRUE(Before(note, "BuyProNoteCopyFor(", "planNote_->set_visible(note != nullptr);"));
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void UpgradeSheet::ApplyPrices() {"), "ApplyPlanNote();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void UpgradeSheet::ApplyMethod() {"), "ApplyPlanNote();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void UpgradeSheet::OpenCheckout("), "ApplyPlanNote();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "plans_->on_select = [this](bool)"), "ApplyPlanNote();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(ReadCode("SubscriptionBalance.cpp"),
                                       "std::string SubscriptionBalanceStore::PlanNote("),
                          "stateTracker_->getPlanNote(yearly, card);"));
}
