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

// A speed row's words as the app writes them in English.
advanced::SpeedRowWords EnglishSpeedWords() {
  advanced::SpeedRowWords words;
  words.latency = "42 ms";
  words.latencyNone = "— ms";
  words.speed = "24 Mbps";
  words.speedNone = "— Mbps";
  words.dash = "—";
  words.latencyHeading = "Latency";
  words.speedHeading = "Speed";
  words.slow = "Slow";
  words.noAnswer = "No answer";
  words.waiting = "Waiting";
  words.testingLatency = "Testing latency…";
  words.testingSpeed = "Testing speed…";
  return words;
}

// What a speed row shows and reads for one reading of the sdk.
struct SpeedRowShown {
  advanced::SpeedIndicator indicator = advanced::SpeedIndicator::None;
  advanced::SpeedLineTone tone = advanced::SpeedLineTone::Secondary;
  std::string line;
  std::string name;
};

SpeedRowShown Shown(advanced::SpeedRowState state, bool running, bool hasLatency, bool hasSpeed,
                    bool slow) {
  const advanced::SpeedRowView view =
      advanced::SpeedRowViewFor(state, running, hasLatency, hasSpeed, slow);
  const advanced::SpeedRowWords words = EnglishSpeedWords();
  return {view.indicator, view.tone, advanced::SpeedMetricsLine(view, words),
          advanced::SpeedRowName("Berlin, Germany", view, words)};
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

// The speed row as one component (owner 2026-12-08: "the latency and speed
// should be combined into a single component with a single progress spinner.
// when any meausrement is in progress, show the spinner for that measurement.
// when there is no active measurement and a pending value, show the
// indefinite spinner"): the place over one metrics line, one indicator.
// Never tested with no test running: both figures a dash with its unit, in
// the faint role, and no indicator; it reads the dashes.
UR_TEST(AdvancedPresentation_ASpeedRowNeverTestedIsFaintDashes) {
  using advanced::SpeedRowState;
  const SpeedRowShown row = Shown(SpeedRowState::Waiting, false, false, false, false);
  UR_EXPECT_TRUE(row.indicator == advanced::SpeedIndicator::None);
  UR_EXPECT_TRUE(row.tone == advanced::SpeedLineTone::Faint);
  UR_EXPECT_TRUE(row.line == "— ms · — Mbps");
  UR_EXPECT_TRUE(row.name == "Berlin, Germany, Latency, —, Speed, —");
}

// A test runs and has yet to reach the row: a value pending and none
// measured, the indeterminate spinner; the dashes in secondary text.
UR_TEST(AdvancedPresentation_AQueuedSpeedRowSpins) {
  using advanced::SpeedRowState;
  const SpeedRowShown row = Shown(SpeedRowState::Waiting, true, false, false, false);
  UR_EXPECT_TRUE(row.indicator == advanced::SpeedIndicator::Spinner);
  UR_EXPECT_TRUE(row.tone == advanced::SpeedLineTone::Secondary);
  UR_EXPECT_TRUE(row.line == "— ms · — Mbps");
  UR_EXPECT_TRUE(row.name == "Berlin, Germany, Waiting");
}

// testing_latency: the ring at the latency's progress.
UR_TEST(AdvancedPresentation_ASpeedRowMeasuringItsLatencyShowsTheLatencyRing) {
  using advanced::SpeedRowState;
  const SpeedRowShown row = Shown(SpeedRowState::TestingLatency, true, false, false, false);
  UR_EXPECT_TRUE(row.indicator == advanced::SpeedIndicator::LatencyRing);
  UR_EXPECT_TRUE(row.tone == advanced::SpeedLineTone::Secondary);
  UR_EXPECT_TRUE(row.line == "— ms · — Mbps");
  UR_EXPECT_TRUE(row.name == "Berlin, Germany, Testing latency…");
}

// Between its latency and its speed the sdk's row waits again with its
// latency in: the figure, and the speed pending with none measured, the
// spinner.
UR_TEST(AdvancedPresentation_ASpeedRowBetweenItsMeasurementsSpins) {
  using advanced::SpeedRowState;
  const SpeedRowShown row = Shown(SpeedRowState::Waiting, true, true, false, false);
  UR_EXPECT_TRUE(row.indicator == advanced::SpeedIndicator::Spinner);
  UR_EXPECT_TRUE(row.line == "42 ms · — Mbps");
  UR_EXPECT_TRUE(row.name == "Berlin, Germany, Latency, 42 ms, Waiting");
}

// testing_speed: the ring at the speed's progress, the latency's figure in.
UR_TEST(AdvancedPresentation_ASpeedRowMeasuringItsSpeedShowsTheSpeedRing) {
  using advanced::SpeedRowState;
  const SpeedRowShown row = Shown(SpeedRowState::TestingSpeed, true, true, false, false);
  UR_EXPECT_TRUE(row.indicator == advanced::SpeedIndicator::SpeedRing);
  UR_EXPECT_TRUE(row.tone == advanced::SpeedLineTone::Secondary);
  UR_EXPECT_TRUE(row.line == "42 ms · — Mbps");
  UR_EXPECT_TRUE(row.name == "Berlin, Germany, Latency, 42 ms, Testing speed…");
}

// Done: both figures and no indicator, while the test still runs for other
// rows too.
UR_TEST(AdvancedPresentation_ADoneSpeedRowShowsBothFigures) {
  using advanced::SpeedRowState;
  for (const bool running : {true, false}) {
    const SpeedRowShown row = Shown(SpeedRowState::Done, running, true, true, false);
    UR_EXPECT_TRUE(row.indicator == advanced::SpeedIndicator::None);
    UR_EXPECT_TRUE(row.tone == advanced::SpeedLineTone::Secondary);
    UR_EXPECT_TRUE(row.line == "42 ms · 24 Mbps");
    UR_EXPECT_TRUE(row.name == "Berlin, Germany, Latency, 42 ms, Speed, 24 Mbps");
  }
}

// Done and slow: the whole line in the danger tone with " · Slow"; a speed
// test that did not work (slow, sdk 5db36a68) keeps its dash. Slow before the
// row is done shows nothing of it.
UR_TEST(AdvancedPresentation_ASlowSpeedRowSaysSoInItsLine) {
  using advanced::SpeedRowState;
  const SpeedRowShown slow = Shown(SpeedRowState::Done, false, true, true, true);
  UR_EXPECT_TRUE(slow.indicator == advanced::SpeedIndicator::None);
  UR_EXPECT_TRUE(slow.tone == advanced::SpeedLineTone::Slow);
  UR_EXPECT_TRUE(slow.line == "42 ms · 24 Mbps · Slow");
  UR_EXPECT_TRUE(slow.name == "Berlin, Germany, Latency, 42 ms, Speed, 24 Mbps, Slow");
  const SpeedRowShown failed = Shown(SpeedRowState::Done, true, true, false, true);
  UR_EXPECT_TRUE(failed.indicator == advanced::SpeedIndicator::None);
  UR_EXPECT_TRUE(failed.tone == advanced::SpeedLineTone::Slow);
  UR_EXPECT_TRUE(failed.line == "42 ms · — Mbps · Slow");
  UR_EXPECT_TRUE(failed.name == "Berlin, Germany, Latency, 42 ms, Speed, —, Slow");
  const SpeedRowShown early = Shown(SpeedRowState::TestingSpeed, true, true, false, true);
  UR_EXPECT_TRUE(early.tone == advanced::SpeedLineTone::Secondary);
  UR_EXPECT_TRUE(early.line == "42 ms · — Mbps");
}

// No answer: "No answer" in place of the line, in secondary text, and no
// indicator (the sdk counts it slow; it says no answer, not slow).
UR_TEST(AdvancedPresentation_ASpeedRowWithNoAnswerSaysSo) {
  using advanced::SpeedRowState;
  for (const bool running : {true, false}) {
    const SpeedRowShown row = Shown(SpeedRowState::NoAnswer, running, false, false, true);
    UR_EXPECT_TRUE(row.indicator == advanced::SpeedIndicator::None);
    UR_EXPECT_TRUE(row.tone == advanced::SpeedLineTone::Secondary);
    UR_EXPECT_TRUE(row.line == "No answer");
    UR_EXPECT_TRUE(row.name == "Berlin, Germany, No answer");
  }
}

// One indicator at most, by the rules alone: the ring only while a value is
// measured, the spinner only while a test runs, nothing spinning with no
// test running and nothing for a row with every value in.
UR_TEST(AdvancedPresentation_ASpeedRowHasOneIndicatorByTheRules) {
  using advanced::SpeedIndicator;
  using advanced::SpeedRowState;
  for (const SpeedRowState state : {SpeedRowState::Waiting, SpeedRowState::TestingLatency,
                                    SpeedRowState::TestingSpeed, SpeedRowState::Done,
                                    SpeedRowState::NoAnswer}) {
    for (const bool running : {false, true}) {
      for (const bool hasLatency : {false, true}) {
        for (const bool hasSpeed : {false, true}) {
          const SpeedIndicator indicator =
              advanced::SpeedRowViewFor(state, running, hasLatency, hasSpeed, false).indicator;
          UR_EXPECT_TRUE((indicator == SpeedIndicator::LatencyRing) ==
                         (state == SpeedRowState::TestingLatency));
          UR_EXPECT_TRUE((indicator == SpeedIndicator::SpeedRing) ==
                         (state == SpeedRowState::TestingSpeed));
          if (!running) UR_EXPECT_TRUE(indicator != SpeedIndicator::Spinner);
          if (state == SpeedRowState::Waiting && hasLatency && hasSpeed) {
            UR_EXPECT_TRUE(indicator == SpeedIndicator::None);
          }
          if (state == SpeedRowState::Done || state == SpeedRowState::NoAnswer) {
            UR_EXPECT_TRUE(indicator == SpeedIndicator::None);
          }
        }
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

// The Fixed IP backup row (owner 2026-12-08: "always show the Fixed IP backup
// section in the Advanced editor, in every mode, not only when Fixed IP is
// on"): it picks a backup only with Fixed IP on and Unique IP off, and is
// there, greyed, otherwise.
UR_TEST(AdvancedPresentation_TheBackupRowPicksOnlyWithFixedIpOn) {
  UR_EXPECT_TRUE(advanced::BackupRowEnabled(true, false));
  UR_EXPECT_FALSE(advanced::BackupRowEnabled(false, false));
  UR_EXPECT_FALSE(advanced::BackupRowEnabled(true, true));
  UR_EXPECT_FALSE(advanced::BackupRowEnabled(false, true));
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

// The section's button (owner 2026-12-08: ""speed check" testing button needs
// to turn into a "stop testing" when testing is running. There needs to be a
// way to stop testing."): Test while no test runs, on only while connected
// with rows, as before; Stop testing while one runs, and on, so a running
// test can always be stopped, even one the sdk still reports after a
// disconnect.
UR_TEST(AdvancedPresentation_TheTestButtonStopsARunningTest) {
  using advanced::SpeedTestAction;
  const advanced::SpeedCheckView idle = advanced::SpeedCheckViewFor(true, false, 3);
  UR_EXPECT_TRUE(idle.action == SpeedTestAction::Test);
  UR_EXPECT_TRUE(idle.actionEnabled);
  const advanced::SpeedCheckView running = advanced::SpeedCheckViewFor(true, true, 3);
  UR_EXPECT_TRUE(running.action == SpeedTestAction::Stop);
  UR_EXPECT_TRUE(running.actionEnabled);
  UR_EXPECT_FALSE(running.testEnabled);
  // the disabled states as they were: not connected, or no row yet
  for (const advanced::SpeedCheckView off :
       {advanced::SpeedCheckViewFor(false, false, 0), advanced::SpeedCheckViewFor(false, false, 3),
        advanced::SpeedCheckViewFor(true, false, 0)}) {
    UR_EXPECT_TRUE(off.action == SpeedTestAction::Test);
    UR_EXPECT_FALSE(off.actionEnabled);
  }
  for (const advanced::SpeedCheckView stopping :
       {advanced::SpeedCheckViewFor(false, true, 3), advanced::SpeedCheckViewFor(true, true, 0)}) {
    UR_EXPECT_TRUE(stopping.action == SpeedTestAction::Stop);
    UR_EXPECT_TRUE(stopping.actionEnabled);
  }
}
