// The Advanced row and editor as the user reads them (owner, 2026-12-07;
// design1207 Drawer.dc.html, AdvancedEditor.dc.html). The sdk decides every
// setting, the row's summary, the exit filter's status and everything the
// speed check draws (the editor: the sdk's AdvancedSettingsViewController,
// sdk 9f44b02a; connect CODESTYLE, SDK). This holds no rule: only which of the
// app's words and figures show for what the sdk decided. The words
// themselves are the catalog's, looked up where they show (ConnectPage.cpp,
// AdvancedSheet.cpp), so the catalog test reads them there.
//
// Pure: no GTK and no SDK, so tests/AdvancedPresentationTest.cpp builds it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace urnw::advanced {

// The sdk's summary kinds (urnet::AdvancedSummaryKind*), in the editor's order.
inline constexpr const char* kKindProviders = "providers";
inline constexpr const char* kKindResidentialOnly = "residential_only";
inline constexpr const char* kKindUniqueIp = "unique_ip";
inline constexpr const char* kKindCarrier = "carrier";
inline constexpr const char* kKindExcludedLocations = "excluded_locations";
inline constexpr const char* kKindFixedIpBackup = "fixed_ip_backup";
inline constexpr const char* kKindNearbyLocationsOff = "nearby_locations_off";
inline constexpr const char* kKindPostQuantumOff = "post_quantum_off";

// One item of the sdk's summary (urnet::AdvancedSummaryItem), with what a chip
// reads from it.
struct SummaryItem {
  std::string kind;
  int64_t minProviders = 0;
  int64_t maxProviders = 0;
  int64_t count = 0;
  std::string carrierName;
};

// What a chip says. A range of providers is "3–6 providers"
// (advanced_chip_providers, not a plural key), one count of them the
// widget's plural (widget_provider_count); a carrier names it; the excluded
// locations count them (advanced_chip_excluded_locations, a plural).
enum class ChipKind {
  ProviderRange,
  ProviderCount,
  ResidentialOnly,
  UniqueIp,
  Carrier,
  ExcludedLocations,
  FixedIpBackup,
  NearbyLocationsOff,
  PostQuantumOff,
};

struct Chip {
  ChipKind kind = ChipKind::ProviderRange;
  int64_t first = 0;   // the range's fewest, a count
  int64_t second = 0;  // the range's most
  std::string name;    // a carrier's
};

// The chip of one summary item; none for a kind this app does not know yet, so
// a newer sdk's item shows nothing rather than something wrong.
inline std::optional<Chip> ChipFor(const SummaryItem& item) {
  Chip chip;
  if (item.kind == kKindProviders) {
    if (item.minProviders == item.maxProviders) {
      chip.kind = ChipKind::ProviderCount;
      chip.first = item.maxProviders;
    } else {
      chip.kind = ChipKind::ProviderRange;
      chip.first = item.minProviders;
      chip.second = item.maxProviders;
    }
    return chip;
  }
  if (item.kind == kKindResidentialOnly) {
    chip.kind = ChipKind::ResidentialOnly;
    return chip;
  }
  if (item.kind == kKindUniqueIp) {
    chip.kind = ChipKind::UniqueIp;
    return chip;
  }
  if (item.kind == kKindCarrier) {
    chip.kind = ChipKind::Carrier;
    chip.name = item.carrierName;
    return chip;
  }
  if (item.kind == kKindExcludedLocations) {
    chip.kind = ChipKind::ExcludedLocations;
    chip.first = item.count;
    return chip;
  }
  if (item.kind == kKindFixedIpBackup) {
    chip.kind = ChipKind::FixedIpBackup;
    return chip;
  }
  if (item.kind == kKindNearbyLocationsOff) {
    chip.kind = ChipKind::NearbyLocationsOff;
    return chip;
  }
  if (item.kind == kKindPostQuantumOff) {
    chip.kind = ChipKind::PostQuantumOff;
    return chip;
  }
  return std::nullopt;
}

// The exit filter's status (the device's GetExitFilterStatus) as the editor's
// line under Exit type: residential exits need Pro (with the Get Pro flow),
// none are available here now, the carrier cannot be honored, no unique exit
// is available here now, or the network refuses a new unique exit for now
// (sdk e51de52c). With nearby locations off, that the chosen place has no
// provider now stands under that switch and on the Advanced row instead. The
// device reports one status, a unique IP's first.
enum class StatusLine {
  None,
  ResidentialRequiresPro,
  NoResidentialSupply,
  NoLocationSupply,
  CarrierUnsupported,
  NoUniqueSupply,
  UniqueRateLimited,
};

inline StatusLine StatusLineFor(std::string_view status) {
  if (status == "upgrade_required") return StatusLine::ResidentialRequiresPro;
  if (status == "no_residential_supply") return StatusLine::NoResidentialSupply;
  if (status == "no_location_supply") return StatusLine::NoLocationSupply;
  if (status == "carrier_unsupported") return StatusLine::CarrierUnsupported;
  if (status == "no_unique_supply") return StatusLine::NoUniqueSupply;
  if (status == "unique_rate_limited") return StatusLine::UniqueRateLimited;
  return StatusLine::None;
}

// The line offers the Get Pro flow.
inline bool OffersGetPro(StatusLine line) { return line == StatusLine::ResidentialRequiresPro; }

// ---- New address (sdk AdvancedSettingsViewController) ------------------------
// The button under Unique IP asks for another exit address. Whether it can be
// pressed and the one line under it are the sdk's (NewAddressEnabled,
// NewAddressNote); left here is which of the app's words the line is, and its
// tone.

// The line under New address; None for a note this app does not know yet.
enum class NewAddressNote {
  None,
  NotConnected,
  Changing,
  Changed,
  RateLimited,
  NoSupply,
  Unconfirmed,
  Failed,
};

inline NewAddressNote NewAddressNoteFor(std::string_view note) {
  if (note == "not_connected") return NewAddressNote::NotConnected;
  if (note == "changing") return NewAddressNote::Changing;
  if (note == "changed") return NewAddressNote::Changed;
  if (note == "rate_limited") return NewAddressNote::RateLimited;
  if (note == "no_supply") return NewAddressNote::NoSupply;
  if (note == "unconfirmed") return NewAddressNote::Unconfirmed;
  if (note == "failed") return NewAddressNote::Failed;
  return NewAddressNote::None;
}

// The address was asked for and is still the old one: the line is a warning.
inline bool NewAddressWasRefused(NewAddressNote note) {
  return note == NewAddressNote::RateLimited || note == NewAddressNote::NoSupply ||
         note == NewAddressNote::Failed;
}

// ---- the speed check (sdk AdvancedSettingsViewController) -------------------
// The sdk draws each row: its indicator (none, the ring at IndicatorProgress,
// the spinner, a dash), its second line's tone (normal, faint, warning) and
// the button (test, stop, disabled). What is left here is the app's words.

// A measurement's progress as its ring draws it: the sdk's 0 to 1
// (AdvancedSpeedRow.IndicatorProgress), held to 0..1, and 0 for a value that
// is not a number.
inline double SpeedRingFraction(double progress) {
  if (!(progress > 0)) return 0;  // NaN too
  return progress < 1 ? progress : 1;
}

// The percent done a ring's name reads, a whole number from 0 to 100 (the
// sdk holds a running measurement under 1, so a ring reads 99% at most
// before its figure takes its place).
inline int SpeedRingPercent(double progress) {
  return static_cast<int>(std::lround(SpeedRingFraction(progress) * 100.0));
}

// A ring's name, the kit's "Label, value": the testing word
// (advanced_speed_testing_latency or advanced_speed_testing_speed) and the
// percent done, as the app writes a percent elsewhere ("Testing latency…,
// 40%").
inline std::string SpeedRingName(const std::string& testing, double progress) {
  return testing + ", " + std::to_string(SpeedRingPercent(progress)) + "%";
}

// The app's own words a row is made of, translated and formatted by the
// caller.
struct SpeedRowWords {
  std::string latency;      // the latency figure, "42 ms" (dns_lookup_latency)
  std::string latencyNone;  // a dash with its unit kept, "— ms" (adv_na in it)
  std::string speed;        // the speed figure, "24 Mbps" (provide_share_speed_mbps), or
                            // "10 Mbps or more" (advanced_speed_at_least)
  std::string speedNone;    // "— Mbps"
  std::string dash;         // adv_na, "—"
  std::string latencyHeading;  // advanced_latency
  std::string speedHeading;    // advanced_speed
  std::string slow;            // advanced_speed_slow
  std::string noAnswer;        // advanced_speed_no_answer
  std::string notSupported;    // advanced_speed_not_supported, a legacy provider's speed
};

// The separator of the metrics line's parts.
inline constexpr const char* kSpeedLineSeparator = " · ";

// What the sdk says of one row (urnet::AdvancedSpeedRow) that its words read:
// it answered no ping (State no_answer), its figures as measured, slow (once
// its test is done, the sdk's judgment), and the word for what its indicator
// shows ("Testing latency…" by the ring while State is testing_latency,
// "Testing speed…" while testing_speed, "Waiting" by the spinner; none
// otherwise), looked up by the caller.
struct SpeedRowFacts {
  bool noAnswer = false;
  bool hasLatency = false;
  bool hasSpeed = false;
  bool slow = false;
  // too old to answer the speed test (the sdk's Legacy): "Speed test not
  // supported" in place of its speed
  bool legacy = false;
  std::string stateWord;
};

// The speed's part of the row: its figure, a dash with its unit kept while
// not in, or "Speed test not supported" for a legacy provider (owner,
// 2026-12-09: "show them as speed test not supported").
inline std::string SpeedFigure(const SpeedRowFacts& row, const SpeedRowWords& words, const std::string& none) {
  if (row.legacy) return words.notSupported;
  return row.hasSpeed ? words.speed : none;
}

// Line 2: "42 ms · 24 Mbps", a dash with its unit kept for a figure not in,
// "Speed test not supported" in place of a legacy provider's speed, " · Slow"
// after it when the sdk found it slow; "No answer" in its place.
inline std::string SpeedMetricsLine(const SpeedRowFacts& row, const SpeedRowWords& words) {
  if (row.noAnswer) return words.noAnswer;
  std::string line = (row.hasLatency ? words.latency : words.latencyNone) + kSpeedLineSeparator +
                     SpeedFigure(row, words, words.speedNone);
  if (row.slow) line += kSpeedLineSeparator + words.slow;
  return line;
}

// The row to assistive tech, a group named by it: the place, then its
// figures with their headings (the dash for one not in), slow, and the word
// for what its indicator shows, the kit's "Label, value" ("Berlin, Latency,
// 42 ms, Speed, —, Testing speed…"); "No answer" in place of the figures.
inline std::string SpeedRowName(const std::string& place, const SpeedRowFacts& row,
                                const SpeedRowWords& words) {
  std::string name = place;
  const auto add = [&name](const std::string& part) { name += ", " + part; };
  if (row.noAnswer) {
    add(words.noAnswer);
    return name;
  }
  add(words.latencyHeading);
  add(row.hasLatency ? words.latency : words.dash);
  add(words.speedHeading);
  add(SpeedFigure(row, words, words.dash));
  if (row.slow) add(words.slow);
  if (!row.stateWord.empty()) add(row.stateWord);
  return name;
}

}  // namespace urnw::advanced
