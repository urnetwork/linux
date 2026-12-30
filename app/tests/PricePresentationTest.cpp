// The plan cards' price rules: the billed amount is the number, the
// per-month equivalent is a sub-line only on the standard tier, the regional
// tier prints none, and the welcome offer's first year comes off the tier's
// yearly price.
//
// SPDX-License-Identifier: MPL-2.0
#include "PricePresentation.hpp"
#include "TestHarness.hpp"

namespace {

using namespace urnw;

UR_TEST(moneyPrintsWholeAmountsWithoutDecimals) {
  UR_EXPECT_TRUE(FormatMoney(40.0, "USD") == "$40");
  UR_EXPECT_TRUE(FormatMoney(4.0, "USD") == "$4");
  UR_EXPECT_TRUE(FormatMoney(30.0, "") == "$30");
}

UR_TEST(moneyPrintsCentsWhenThereAreAny) {
  UR_EXPECT_TRUE(FormatMoney(3.34, "USD") == "$3.34");
  UR_EXPECT_TRUE(FormatMoney(0.5, "USD") == "$0.50");
  UR_EXPECT_TRUE(FormatMoney(39.99, "USD") == "$39.99");
  // half a cent rounds to the cent, never truncates
  UR_EXPECT_TRUE(FormatMoney(3.335, "USD") == "$3.34");
}

UR_TEST(moneyPrintsOtherCurrenciesAfterTheAmount) {
  UR_EXPECT_TRUE(FormatMoney(4.0, "EUR") == "4 EUR");
}

UR_TEST(standardTierShowsTheEquivalentOnlyWhenTheSdkSaysSo) {
  PriceTierView standard;  // $40 / $5
  PriceEquivalentView eq;
  eq.monthlyEquivalent = 3.34;
  eq.showEquivalent = true;
  UR_EXPECT_TRUE(ShowMonthlyEquivalent(standard, eq));
  eq.showEquivalent = false;
  UR_EXPECT_FALSE(ShowMonthlyEquivalent(standard, eq));
}

UR_TEST(regionalTierNeverShowsTheEquivalent) {
  PriceTierView regional;
  regional.name = kPriceTierRegional;
  regional.yearly = 4.0;
  regional.monthly = 0.5;
  PriceEquivalentView eq;
  eq.monthlyEquivalent = 0.34;
  eq.showEquivalent = true;  // even if the SDK would show one
  UR_EXPECT_FALSE(ShowMonthlyEquivalent(regional, eq));
  UR_EXPECT_TRUE(FormatMoney(regional.yearly, regional.currency) == "$4");
  UR_EXPECT_TRUE(FormatMoney(regional.monthly, regional.currency) == "$0.50");
}

UR_TEST(offerFirstYearIsPercentOffTheYearlyPrice) {
  UR_EXPECT_NEAR(30.0, OfferFirstYear(40.0, 25), 1e-9);
  UR_EXPECT_NEAR(3.0, OfferFirstYear(4.0, 25), 1e-9);
  UR_EXPECT_NEAR(29.99, OfferFirstYear(39.99, 25), 0.005);
}

// The welcome offer's numbers are the server's alone: an offer view carries
// none of its own (it said 25%, $30 and $40 before any offer came), so the
// final onboarding page could print an offer the network did not have.
UR_TEST(offerViewCarriesNoNumbersOfItsOwn) {
  const OfferView none;
  UR_EXPECT_FALSE(none.active);
  UR_EXPECT_EQ(int64_t{0}, none.percentOff);
  UR_EXPECT_EQ(int64_t{0}, none.monthsFree);
  UR_EXPECT_NEAR(0.0, none.firstYear, 1e-9);
  UR_EXPECT_NEAR(0.0, none.regularYear, 1e-9);
}

// No active offer (never issued, "not available" for IR, CU, KP, SY or an
// unknown country, expired or redeemed): the final page prices the regular
// yearly plan, whatever numbers an old offer left (owner 2026-12-21).
UR_TEST(offerPageWithNoOfferPricesTheRegularYear) {
  PriceTierView standard;  // $40 / $5
  standard.yearlyTrialDays = 14;
  for (const bool pageShowsOffer : {true, false}) {
    const OfferPagePrice none = OfferPagePriceFor(pageShowsOffer, standard, OfferView{});
    UR_EXPECT_FALSE(none.offer);
    UR_EXPECT_EQ(int64_t{0}, none.percentOff);
    UR_EXPECT_NEAR(40.0, none.yearPrice, 1e-9);
    UR_EXPECT_NEAR(40.0, none.renewal, 1e-9);
    UR_EXPECT_TRUE(none.currency == "USD");
    UR_EXPECT_TRUE(FormatMoney(none.yearPrice, none.currency) == "$40");
  }
  // an offer that is no longer active keeps its numbers in the store, and
  // none of them reaches the page
  OfferView expired;
  expired.active = false;
  expired.percentOff = 25;
  expired.firstYear = 30.0;
  expired.regularYear = 40.0;
  expired.expiresAt = "2026-12-01T00:00:00Z";
  const OfferPagePrice gone = OfferPagePriceFor(true, standard, expired);
  UR_EXPECT_FALSE(gone.offer);
  UR_EXPECT_EQ(int64_t{0}, gone.percentOff);
  UR_EXPECT_NEAR(40.0, gone.yearPrice, 1e-9);
  // the regional tier's own yearly price, with no offer
  PriceTierView regional;
  regional.name = kPriceTierRegional;
  regional.yearly = 4.0;
  regional.monthly = 0.5;
  UR_EXPECT_TRUE(FormatMoney(OfferPagePriceFor(true, regional, OfferView{}).yearPrice, "USD") == "$4");
}

// An active offer the server answered with is what the page prices, while the
// page shows it (the holdout's never does).
UR_TEST(offerPageWithAnActiveOfferPricesTheOffer) {
  PriceTierView standard;
  OfferView offer;
  offer.active = true;
  offer.percentOff = 25;
  offer.firstYear = 30.0;
  offer.regularYear = 40.0;
  const OfferPagePrice shown = OfferPagePriceFor(true, standard, offer);
  UR_EXPECT_TRUE(shown.offer);
  UR_EXPECT_EQ(int64_t{25}, shown.percentOff);
  UR_EXPECT_NEAR(30.0, shown.yearPrice, 1e-9);
  UR_EXPECT_NEAR(40.0, shown.renewal, 1e-9);
  // the renewal the server left out is the tier's
  offer.regularYear = 0;
  UR_EXPECT_NEAR(40.0, OfferPagePriceFor(true, standard, offer).renewal, 1e-9);
  UR_EXPECT_FALSE(OfferPagePriceFor(false, standard, offer).offer);
}

// urnet::StripePayNowQuestion's price, as the sheet asks for it.
struct PayNowQuestion {
  double price_usd = 0;
  double renewal_usd = 0;
  bool first_year = false;
};

std::optional<PayNowQuestion> PayNowAt(const PriceTierView& tier, const OfferView& offer) {
  const OfferPagePrice price = OfferPagePriceFor(true, tier, offer);
  return PayNowQuestion{price.yearPrice, price.renewal, price.yearPrice < price.renewal};
}

// A yes to the question before a year paid without its refused trial is for the price and
// the offer it named.
UR_TEST(aYesToPayNowIsForItsOwnPriceAndOffer) {
  PriceTierView standard;  // $40
  PriceTierView regional;
  regional.yearly = 4.0;
  OfferView offer;
  offer.active = true;
  offer.firstYear = 30.0;
  offer.regularYear = 40.0;
  OfferView dearer = offer;
  dearer.regularYear = 45.0;
  const auto regular = PayNowAt(standard, OfferView{});
  const auto offered = PayNowAt(standard, offer);
  UR_EXPECT_TRUE(PayNowYesCounts(regular, regular));
  UR_EXPECT_TRUE(PayNowYesCounts(offered, offered));
  UR_EXPECT_FALSE(PayNowYesCounts(offered, regular));
  UR_EXPECT_FALSE(PayNowYesCounts(regular, offered));
  UR_EXPECT_FALSE(PayNowYesCounts(regular, PayNowAt(regional, OfferView{})));
  UR_EXPECT_FALSE(PayNowYesCounts(offered, PayNowAt(standard, dearer)));
  // nothing to ask any more, and no question
  const std::optional<PayNowQuestion> none;
  UR_EXPECT_FALSE(PayNowYesCounts(regular, none));
  UR_EXPECT_FALSE(PayNowYesCounts(none, regular));
}

UR_TEST(planVocabularyFollowsTheSelection) {
  UR_EXPECT_TRUE(std::string(PlanName(true)) == "yearly");
  UR_EXPECT_TRUE(std::string(PlanName(false)) == "monthly");
  UR_EXPECT_TRUE(std::string(PlanProduct(true)) == "pro_yearly");
  UR_EXPECT_TRUE(std::string(PlanProduct(false)) == "pro_monthly");
}

}  // namespace
