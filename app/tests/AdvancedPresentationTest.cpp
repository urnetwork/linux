// The Advanced row and editor's words and figures (AdvancedPresentation.hpp;
// owner, 2026-12-07): a chip for each of the sdk's summary items, the exit
// filter's status as the line under Exit type, and the speed check's
// milliseconds, megabits and places. The sdk decides each; this pins what
// shows for what it decided.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "AdvancedPresentation.hpp"
#include "TestHarness.hpp"

namespace {

namespace advanced = urnw::advanced;

advanced::SummaryItem Item(const char* kind) {
  advanced::SummaryItem item;
  item.kind = kind;
  return item;
}

}  // namespace

// A range of providers reads "3–6 providers"; one count of them the plural.
UR_TEST(AdvancedPresentation_ProvidersReadAsARangeOrACount) {
  advanced::SummaryItem range = Item(advanced::kKindProviders);
  range.minProviders = 3;
  range.maxProviders = 6;
  const auto rangeChip = advanced::ChipFor(range);
  UR_EXPECT_TRUE(rangeChip && rangeChip->kind == advanced::ChipKind::ProviderRange);
  UR_EXPECT_EQ(3, rangeChip->first);
  UR_EXPECT_EQ(6, rangeChip->second);

  advanced::SummaryItem count = Item(advanced::kKindProviders);
  count.minProviders = 4;
  count.maxProviders = 4;
  const auto countChip = advanced::ChipFor(count);
  UR_EXPECT_TRUE(countChip && countChip->kind == advanced::ChipKind::ProviderCount);
  UR_EXPECT_EQ(4, countChip->first);
}

// Every other kind has its chip, a carrier with its name and the excluded
// locations with their count; a kind this app does not know shows none.
UR_TEST(AdvancedPresentation_EachKindHasItsChip) {
  UR_EXPECT_TRUE(advanced::ChipFor(Item(advanced::kKindResidentialOnly))->kind ==
                 advanced::ChipKind::ResidentialOnly);
  UR_EXPECT_TRUE(advanced::ChipFor(Item(advanced::kKindUniqueIp))->kind ==
                 advanced::ChipKind::UniqueIp);
  UR_EXPECT_TRUE(advanced::ChipFor(Item(advanced::kKindFixedIpBackup))->kind ==
                 advanced::ChipKind::FixedIpBackup);
  advanced::SummaryItem carrier = Item(advanced::kKindCarrier);
  carrier.carrierName = "Example Mobile";
  const auto carrierChip = advanced::ChipFor(carrier);
  UR_EXPECT_TRUE(carrierChip && carrierChip->kind == advanced::ChipKind::Carrier);
  UR_EXPECT_TRUE(carrierChip->name == "Example Mobile");
  advanced::SummaryItem excluded = Item(advanced::kKindExcludedLocations);
  excluded.count = 2;
  const auto excludedChip = advanced::ChipFor(excluded);
  UR_EXPECT_TRUE(excludedChip && excludedChip->kind == advanced::ChipKind::ExcludedLocations);
  UR_EXPECT_EQ(2, excludedChip->first);
  UR_EXPECT_FALSE(advanced::ChipFor(Item("a_kind_from_a_newer_sdk")).has_value());
  // the kinds are the sdk's words
  UR_EXPECT_TRUE(std::string(advanced::kKindProviders) == "providers");
  UR_EXPECT_TRUE(std::string(advanced::kKindResidentialOnly) == "residential_only");
  UR_EXPECT_TRUE(std::string(advanced::kKindUniqueIp) == "unique_ip");
  UR_EXPECT_TRUE(std::string(advanced::kKindCarrier) == "carrier");
  UR_EXPECT_TRUE(std::string(advanced::kKindExcludedLocations) == "excluded_locations");
  UR_EXPECT_TRUE(std::string(advanced::kKindFixedIpBackup) == "fixed_ip_backup");
}

// The exit filter's status: residential needs Pro (with Get Pro), none are
// available here, the carrier is unsupported, or nothing to say.
UR_TEST(AdvancedPresentation_TheStatusLineFollowsTheExitFilter) {
  UR_EXPECT_TRUE(advanced::StatusLineFor("") == advanced::StatusLine::None);
  UR_EXPECT_TRUE(advanced::StatusLineFor("upgrade_required") ==
                 advanced::StatusLine::ResidentialRequiresPro);
  UR_EXPECT_TRUE(advanced::StatusLineFor("no_residential_supply") ==
                 advanced::StatusLine::NoResidentialSupply);
  UR_EXPECT_TRUE(advanced::StatusLineFor("carrier_unsupported") ==
                 advanced::StatusLine::CarrierUnsupported);
  // Unique IP's two (sdk e51de52c): no unique exit here, and an exit change
  // the network refuses for now
  UR_EXPECT_TRUE(advanced::StatusLineFor("no_unique_supply") == advanced::StatusLine::NoUniqueSupply);
  UR_EXPECT_TRUE(advanced::StatusLineFor("unique_rate_limited") ==
                 advanced::StatusLine::UniqueRateLimited);
  UR_EXPECT_FALSE(advanced::OffersGetPro(advanced::StatusLine::NoUniqueSupply));
  UR_EXPECT_FALSE(advanced::OffersGetPro(advanced::StatusLine::UniqueRateLimited));
  UR_EXPECT_TRUE(advanced::StatusLineFor("a_status_from_a_newer_sdk") ==
                 advanced::StatusLine::None);
  UR_EXPECT_TRUE(advanced::OffersGetPro(advanced::StatusLine::ResidentialRequiresPro));
  UR_EXPECT_FALSE(advanced::OffersGetPro(advanced::StatusLine::NoResidentialSupply));
  UR_EXPECT_FALSE(advanced::OffersGetPro(advanced::StatusLine::CarrierUnsupported));
  UR_EXPECT_FALSE(advanced::OffersGetPro(advanced::StatusLine::None));
}

// Latency in whole milliseconds, speed in whole megabits per second (bytes
// per second x 8 / 1e6); nothing measured is 0.
UR_TEST(AdvancedPresentation_TheSpeedCheckFigures) {
  UR_EXPECT_EQ(43, advanced::LatencyMs(42.6));
  UR_EXPECT_EQ(42, advanced::LatencyMs(42.4));
  UR_EXPECT_EQ(0, advanced::LatencyMs(0));
  UR_EXPECT_EQ(0, advanced::LatencyMs(-3));
  UR_EXPECT_EQ(100, advanced::SpeedMbps(12500000));
  UR_EXPECT_EQ(8, advanced::SpeedMbps(1000000));
  UR_EXPECT_EQ(1, advanced::SpeedMbps(70000));
  UR_EXPECT_EQ(0, advanced::SpeedMbps(0));
  UR_EXPECT_EQ(0, advanced::SpeedMbps(-1));
}

// Where a result's provider is: the city, else the region, with the country
// after it; the country alone; the code when there is nothing else.
UR_TEST(AdvancedPresentation_AResultSaysWhereItsProviderIs) {
  UR_EXPECT_TRUE(advanced::ResultPlace("Germany", "de", "Bavaria", "Munich") == "Munich, Germany");
  UR_EXPECT_TRUE(advanced::ResultPlace("Germany", "de", "Bavaria", "") == "Bavaria, Germany");
  UR_EXPECT_TRUE(advanced::ResultPlace("Germany", "de", "", "") == "Germany");
  UR_EXPECT_TRUE(advanced::ResultPlace("", "de", "", "") == "de");
  UR_EXPECT_TRUE(advanced::ResultPlace("", "de", "", "Munich") == "Munich");
}
