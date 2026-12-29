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
  words.notSupported = "Speed test not supported";
  return words;
}

// What the sdk says of one row, as the sheet hands it on.
advanced::SpeedRowFacts Facts(bool noAnswer, bool hasLatency, bool hasSpeed, bool slow,
                              const std::string& stateWord) {
  advanced::SpeedRowFacts facts;
  facts.noAnswer = noAnswer;
  facts.hasLatency = hasLatency;
  facts.hasSpeed = hasSpeed;
  facts.slow = slow;
  facts.stateWord = stateWord;
  return facts;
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
  UR_EXPECT_TRUE(advanced::ChipFor(Item(advanced::kKindNearbyLocationsOff))->kind ==
                 advanced::ChipKind::NearbyLocationsOff);
  UR_EXPECT_TRUE(advanced::ChipFor(Item(advanced::kKindPostQuantumOff))->kind ==
                 advanced::ChipKind::PostQuantumOff);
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
  UR_EXPECT_TRUE(std::string(advanced::kKindNearbyLocationsOff) == "nearby_locations_off");
  UR_EXPECT_TRUE(std::string(advanced::kKindPostQuantumOff) == "post_quantum_off");
}

// The exit filter's status: residential needs Pro (with Get Pro), none are
// available here, the chosen place has no provider, the carrier is
// unsupported, or nothing to say.
UR_TEST(AdvancedPresentation_TheStatusLineFollowsTheExitFilter) {
  UR_EXPECT_TRUE(advanced::StatusLineFor("") == advanced::StatusLine::None);
  UR_EXPECT_TRUE(advanced::StatusLineFor("upgrade_required") ==
                 advanced::StatusLine::ResidentialRequiresPro);
  UR_EXPECT_TRUE(advanced::StatusLineFor("no_residential_supply") ==
                 advanced::StatusLine::NoResidentialSupply);
  UR_EXPECT_TRUE(advanced::StatusLineFor("no_location_supply") ==
                 advanced::StatusLine::NoLocationSupply);
  UR_EXPECT_FALSE(advanced::OffersGetPro(advanced::StatusLine::NoLocationSupply));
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

// The line under New address: a word of the app's for each note of the sdk's,
// a warning where the address was asked for and is still the old one, and
// nothing for a note this app does not know.
UR_TEST(AdvancedPresentation_TheNewAddressNotes) {
  struct Case {
    const char* note;
    advanced::NewAddressNote want;
    bool refused;
  };
  for (const Case& c : {Case{"", advanced::NewAddressNote::None, false},
                        Case{"not_connected", advanced::NewAddressNote::NotConnected, false},
                        Case{"changing", advanced::NewAddressNote::Changing, false},
                        Case{"changed", advanced::NewAddressNote::Changed, false},
                        Case{"unconfirmed", advanced::NewAddressNote::Unconfirmed, false},
                        Case{"rate_limited", advanced::NewAddressNote::RateLimited, true},
                        Case{"no_supply", advanced::NewAddressNote::NoSupply, true},
                        Case{"failed", advanced::NewAddressNote::Failed, true},
                        Case{"a_note_from_a_newer_sdk", advanced::NewAddressNote::None, false}}) {
    const advanced::NewAddressNote got = advanced::NewAddressNoteFor(c.note);
    UR_EXPECT_TRUE_MSG(c.note, got == c.want);
    UR_EXPECT_TRUE_MSG(c.note, advanced::NewAddressWasRefused(got) == c.refused);
  }
}

// A speed row's words (owner 2026-12-08): what the row shows and reads is the
// sdk's (AdvancedSettingsViewController: its indicator, tone and judgment),
// and these only put the app's words to it. Line 2 is both figures, a dash
// with its unit for one not in, " · Slow" when the sdk found it slow, or "No
// answer" in its place; the row reads the place, then its figures with their
// headings, slow, and the word for what its indicator shows.
UR_TEST(AdvancedPresentation_ASpeedRowsWordsFollowTheSdk) {
  const advanced::SpeedRowWords words = EnglishSpeedWords();
  const std::string place = "Berlin, Germany";
  // never measured
  const advanced::SpeedRowFacts none = Facts(false, false, false, false, "");
  UR_EXPECT_TRUE(advanced::SpeedMetricsLine(none, words) == "— ms · — Mbps");
  UR_EXPECT_TRUE(advanced::SpeedRowName(place, none, words) == "Berlin, Germany, Latency, —, Speed, —");
  // waiting by the spinner
  const advanced::SpeedRowFacts queued = Facts(false, false, false, false, "Waiting");
  UR_EXPECT_TRUE(advanced::SpeedMetricsLine(queued, words) == "— ms · — Mbps");
  UR_EXPECT_TRUE(advanced::SpeedRowName(place, queued, words) ==
                 "Berlin, Germany, Latency, —, Speed, —, Waiting");
  // its speed measured by the ring, its latency in
  const advanced::SpeedRowFacts measuring = Facts(false, true, false, false, "Testing speed…");
  UR_EXPECT_TRUE(advanced::SpeedMetricsLine(measuring, words) == "42 ms · — Mbps");
  UR_EXPECT_TRUE(advanced::SpeedRowName(place, measuring, words) ==
                 "Berlin, Germany, Latency, 42 ms, Speed, —, Testing speed…");
  // done, and done and slow
  const advanced::SpeedRowFacts done = Facts(false, true, true, false, "");
  UR_EXPECT_TRUE(advanced::SpeedMetricsLine(done, words) == "42 ms · 24 Mbps");
  UR_EXPECT_TRUE(advanced::SpeedRowName(place, done, words) ==
                 "Berlin, Germany, Latency, 42 ms, Speed, 24 Mbps");
  const advanced::SpeedRowFacts slow = Facts(false, true, true, true, "");
  UR_EXPECT_TRUE(advanced::SpeedMetricsLine(slow, words) == "42 ms · 24 Mbps · Slow");
  UR_EXPECT_TRUE(advanced::SpeedRowName(place, slow, words) ==
                 "Berlin, Germany, Latency, 42 ms, Speed, 24 Mbps, Slow");
  // no answer replaces the figures (the sdk counts it slow too)
  const advanced::SpeedRowFacts silent = Facts(true, false, false, true, "");
  UR_EXPECT_TRUE(advanced::SpeedMetricsLine(silent, words) == "No answer");
  UR_EXPECT_TRUE(advanced::SpeedRowName(place, silent, words) == "Berlin, Germany, No answer");
  // legacy (owner, 2026-12-09: "show them as speed test not supported"): its
  // latency, then the words in place of its speed, read the same
  advanced::SpeedRowFacts legacy = Facts(false, true, false, false, "");
  legacy.legacy = true;
  UR_EXPECT_TRUE(advanced::SpeedMetricsLine(legacy, words) == "42 ms · Speed test not supported");
  UR_EXPECT_TRUE(advanced::SpeedRowName(place, legacy, words) ==
                 "Berlin, Germany, Latency, 42 ms, Speed, Speed test not supported");
}

// The ring reads the sdk's progress (AdvancedSpeedRow.IndicatorProgress, 0 to
// 1): held to 0..1, 0 for a value that is not a number; its name the testing
// word and the percent done, a whole number, as the app writes a percent
// elsewhere.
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
