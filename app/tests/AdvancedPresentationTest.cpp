// The Advanced row and editor's words and figures (AdvancedPresentation.hpp;
// owner, 2026-12-07): a chip for each of the sdk's summary items, the exit
// filter's status as the line under Exit type, and the speed check's
// milliseconds, megabits and places. The sdk decides each; this pins what
// shows for what it decided.
// SPDX-License-Identifier: MPL-2.0
#include <cmath>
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

// The live list's rows (owner 2026-12-07; sdk 7118bd0a): the sdk's five
// state words, and a word this app does not know yet reads as waiting.
UR_TEST(AdvancedPresentation_ASpeedRowReadsTheSdksState) {
  using advanced::SpeedRowState;
  UR_EXPECT_TRUE(advanced::SpeedRowStateFor("waiting") == SpeedRowState::Waiting);
  UR_EXPECT_TRUE(advanced::SpeedRowStateFor("testing_latency") == SpeedRowState::TestingLatency);
  UR_EXPECT_TRUE(advanced::SpeedRowStateFor("testing_speed") == SpeedRowState::TestingSpeed);
  UR_EXPECT_TRUE(advanced::SpeedRowStateFor("done") == SpeedRowState::Done);
  UR_EXPECT_TRUE(advanced::SpeedRowStateFor("no_answer") == SpeedRowState::NoAnswer);
  UR_EXPECT_TRUE(advanced::SpeedRowStateFor("") == SpeedRowState::Waiting);
  UR_EXPECT_TRUE(advanced::SpeedRowStateFor("a_state_from_a_newer_sdk") == SpeedRowState::Waiting);
}

// A row's two cells as its test runs, as the app stores show downloads
// (owner 2026-12-07: "When the test is not running, instead of showing
// "waiting", just show an indefinite spinner. When the test is running, show
// the progress spinner"): a cell the running test has yet to reach is queued
// (the spinner), the cell being measured shows its progress (the ring), each
// figure shows as soon as it is measured, and a cell no test will measure now
// shows a dash; a provider that never answered says so; slow only once done.
UR_TEST(AdvancedPresentation_ASpeedRowUpdatesAsItsTestRuns) {
  using advanced::SpeedCell;
  using advanced::SpeedRowState;
  const auto cells = [](SpeedRowState state, bool running, bool hasLatency, bool hasSpeed) {
    return advanced::SpeedRowCellsFor(state, running, hasLatency, hasSpeed);
  };
  // the test running: a row it has not reached is queued in both cells
  UR_EXPECT_TRUE(cells(SpeedRowState::Waiting, true, false, false).latency == SpeedCell::Queued);
  UR_EXPECT_TRUE(cells(SpeedRowState::Waiting, true, false, false).speed == SpeedCell::Queued);
  // its latency measured, the speed queued
  UR_EXPECT_TRUE(cells(SpeedRowState::TestingLatency, true, false, false).latency == SpeedCell::Measuring);
  UR_EXPECT_TRUE(cells(SpeedRowState::TestingLatency, true, false, false).speed == SpeedCell::Queued);
  // between the two the sdk's row waits again with its latency in: the
  // figure, and the speed still queued
  UR_EXPECT_TRUE(cells(SpeedRowState::Waiting, true, true, false).latency == SpeedCell::Figure);
  UR_EXPECT_TRUE(cells(SpeedRowState::Waiting, true, true, false).speed == SpeedCell::Queued);
  // the latency shows while the speed is measured
  UR_EXPECT_TRUE(cells(SpeedRowState::TestingSpeed, true, true, false).latency == SpeedCell::Figure);
  UR_EXPECT_TRUE(cells(SpeedRowState::TestingSpeed, true, true, false).speed == SpeedCell::Measuring);
  UR_EXPECT_TRUE(cells(SpeedRowState::TestingSpeed, true, false, false).latency == SpeedCell::Dash);
  // done: the figures, and a dash for one never measured, whether or not
  // the test still runs for other rows
  for (const bool running : {true, false}) {
    UR_EXPECT_TRUE(cells(SpeedRowState::Done, running, true, true).latency == SpeedCell::Figure);
    UR_EXPECT_TRUE(cells(SpeedRowState::Done, running, true, true).speed == SpeedCell::Figure);
    UR_EXPECT_TRUE(cells(SpeedRowState::Done, running, true, false).speed == SpeedCell::Dash);
    UR_EXPECT_TRUE(cells(SpeedRowState::Done, running, false, false).latency == SpeedCell::Dash);
    // "No answer" as before
    UR_EXPECT_TRUE(cells(SpeedRowState::NoAnswer, running, false, false).latency == SpeedCell::NoAnswer);
    UR_EXPECT_TRUE(cells(SpeedRowState::NoAnswer, running, false, false).speed == SpeedCell::Empty);
  }
  UR_EXPECT_TRUE(advanced::ShowsSlow(SpeedRowState::Done, true));
  UR_EXPECT_FALSE(advanced::ShowsSlow(SpeedRowState::TestingSpeed, true));
  UR_EXPECT_FALSE(advanced::ShowsSlow(SpeedRowState::Done, false));
}

// No test running, nothing spins: a row never measured shows a dash in both
// cells, never the old "Waiting", and a figure it has stays.
UR_TEST(AdvancedPresentation_ASpeedRowWithNoTestRunningShowsADash) {
  using advanced::SpeedCell;
  using advanced::SpeedRowState;
  const advanced::SpeedRowCells idle = advanced::SpeedRowCellsFor(SpeedRowState::Waiting, false, false, false);
  UR_EXPECT_TRUE(idle.latency == SpeedCell::Dash);
  UR_EXPECT_TRUE(idle.speed == SpeedCell::Dash);
  const advanced::SpeedRowCells kept = advanced::SpeedRowCellsFor(SpeedRowState::Waiting, false, true, false);
  UR_EXPECT_TRUE(kept.latency == SpeedCell::Figure);
  UR_EXPECT_TRUE(kept.speed == SpeedCell::Dash);
  // a row read as measuring a moment before the test is read as running
  // still shows its ring; the cell after it has nothing to wait for
  const advanced::SpeedRowCells early = advanced::SpeedRowCellsFor(SpeedRowState::TestingLatency, false, false, false);
  UR_EXPECT_TRUE(early.latency == SpeedCell::Measuring);
  UR_EXPECT_TRUE(early.speed == SpeedCell::Dash);
  // no state ever spins with no test running
  for (const SpeedRowState state : {SpeedRowState::Waiting, SpeedRowState::TestingLatency, SpeedRowState::TestingSpeed,
                                    SpeedRowState::Done, SpeedRowState::NoAnswer}) {
    for (const bool hasLatency : {false, true}) {
      for (const bool hasSpeed : {false, true}) {
        const advanced::SpeedRowCells cells = advanced::SpeedRowCellsFor(state, false, hasLatency, hasSpeed);
        UR_EXPECT_TRUE(cells.latency != SpeedCell::Queued && cells.speed != SpeedCell::Queued);
      }
    }
  }
}

// The ring reads the sdk's progress (ProviderSpeedResult.LatencyProgress and
// SpeedProgress, 0 to 1, sdk 3b1ddb37): held to 0..1, 0 for a value that is
// not a number; its name the testing word and the percent done, a whole
// number, as the app writes a percent elsewhere.
UR_TEST(AdvancedPresentation_TheSpeedRingReadsTheSdksProgress) {
  UR_EXPECT_NEAR(0.0, advanced::SpeedRingFraction(0.0), 1e-12);
  UR_EXPECT_NEAR(0.4, advanced::SpeedRingFraction(0.4), 1e-12);
  UR_EXPECT_NEAR(1.0, advanced::SpeedRingFraction(1.0), 1e-12);
  UR_EXPECT_NEAR(0.0, advanced::SpeedRingFraction(-0.2), 1e-12);
  UR_EXPECT_NEAR(1.0, advanced::SpeedRingFraction(1.7), 1e-12);
  UR_EXPECT_NEAR(0.0, advanced::SpeedRingFraction(std::nan("")), 1e-12);
  UR_EXPECT_EQ(0, advanced::SpeedRingPercent(0.0));
  UR_EXPECT_EQ(40, advanced::SpeedRingPercent(0.404));
  UR_EXPECT_EQ(41, advanced::SpeedRingPercent(0.405));
  // the sdk holds a running measurement at 0.99 at most
  UR_EXPECT_EQ(99, advanced::SpeedRingPercent(0.99));
  UR_EXPECT_EQ(100, advanced::SpeedRingPercent(1.0));
  UR_EXPECT_EQ(100, advanced::SpeedRingPercent(3.0));
  UR_EXPECT_EQ(0, advanced::SpeedRingPercent(std::nan("")));
  UR_EXPECT_TRUE(advanced::SpeedRingName("Testing latency…", 0.4) == "Testing latency…, 40%");
  UR_EXPECT_TRUE(advanced::SpeedRingName("Testing speed…", 0.0) == "Testing speed…, 0%");
  UR_EXPECT_TRUE(advanced::SpeedRingName("Testing speed…", 0.99) == "Testing speed…, 99%");
}

// The section (sdk b4eaf673): not connected shows "Connect to test your
// providers." in place of the list and Test is off; connected with no row yet
// shows "Finding providers…" and Test is off; with rows the list shows, and
// Test is on while no test runs.
UR_TEST(AdvancedPresentation_TheSpeedCheckSectionFollowsTheConnection) {
  using advanced::SpeedCheckEmpty;
  const advanced::SpeedCheckView offline = advanced::SpeedCheckViewFor(false, false, 0);
  UR_EXPECT_FALSE(offline.showList);
  UR_EXPECT_TRUE(offline.empty == SpeedCheckEmpty::ConnectFirst);
  UR_EXPECT_FALSE(offline.testEnabled);
  // a disconnect ends the list even with rows still read
  UR_EXPECT_TRUE(advanced::SpeedCheckViewFor(false, false, 3).empty == SpeedCheckEmpty::ConnectFirst);
  UR_EXPECT_FALSE(advanced::SpeedCheckViewFor(false, false, 3).showList);
  const advanced::SpeedCheckView finding = advanced::SpeedCheckViewFor(true, false, 0);
  UR_EXPECT_FALSE(finding.showList);
  UR_EXPECT_TRUE(finding.empty == SpeedCheckEmpty::FindingProviders);
  UR_EXPECT_FALSE(finding.testEnabled);
  const advanced::SpeedCheckView listed = advanced::SpeedCheckViewFor(true, false, 3);
  UR_EXPECT_TRUE(listed.showList);
  UR_EXPECT_TRUE(listed.empty == SpeedCheckEmpty::None);
  UR_EXPECT_TRUE(listed.testEnabled);
  UR_EXPECT_FALSE(advanced::SpeedCheckViewFor(true, true, 3).testEnabled);
  UR_EXPECT_TRUE(advanced::SpeedCheckViewFor(true, true, 3).showList);
}
