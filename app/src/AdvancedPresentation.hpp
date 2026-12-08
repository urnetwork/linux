// The Advanced row and editor as the user reads them (owner, 2026-12-07;
// design1207 Drawer.dc.html, AdvancedEditor.dc.html). The sdk decides every
// setting, the row's summary, the exit filter's status and the speed check's
// results (sdk b01066b9); this only says which words and figures show for
// them. The words themselves are the catalog's, looked up where they show
// (ConnectPage.cpp, AdvancedSheet.cpp), so the catalog test reads them there.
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
  return std::nullopt;
}

// The exit filter's status (the device's GetExitFilterStatus) as the editor's
// line under Exit type: residential exits need Pro (with the Get Pro flow),
// none are available here now, the carrier cannot be honored, no unique exit
// is available here now, or the network refuses a new unique exit for now
// (sdk e51de52c). The device reports one status, a unique IP's first.
enum class StatusLine {
  None,
  ResidentialRequiresPro,
  NoResidentialSupply,
  CarrierUnsupported,
  NoUniqueSupply,
  UniqueRateLimited,
};

inline StatusLine StatusLineFor(std::string_view status) {
  if (status == "upgrade_required") return StatusLine::ResidentialRequiresPro;
  if (status == "no_residential_supply") return StatusLine::NoResidentialSupply;
  if (status == "carrier_unsupported") return StatusLine::CarrierUnsupported;
  if (status == "no_unique_supply") return StatusLine::NoUniqueSupply;
  if (status == "unique_rate_limited") return StatusLine::UniqueRateLimited;
  return StatusLine::None;
}

// The line offers the Get Pro flow.
inline bool OffersGetPro(StatusLine line) { return line == StatusLine::ResidentialRequiresPro; }

// A speed check result's latency in whole milliseconds ("{ms} ms").
inline int64_t LatencyMs(double latencyMillis) {
  return latencyMillis <= 0 ? 0 : static_cast<int64_t>(std::llround(latencyMillis));
}

// A speed check result's speed in whole megabits per second ("{count} Mbps"):
// bytes per second x 8 / 1e6.
inline int64_t SpeedMbps(int64_t bytesPerSecond) {
  return bytesPerSecond <= 0 ? 0
                             : static_cast<int64_t>(std::llround(bytesPerSecond * 8.0 / 1e6));
}

// ---- the live speed check list (owner 2026-12-07; sdk 7118bd0a) -------------
// The sdk gives a row for every connected provider as soon as the controller
// opens, in a stable order, each in one of these states, its latency and
// speed filling in as they are measured.

// A row's state (ProviderSpeedResult.State): its test waits, measures the
// latency, measures the speed, is done, or the provider never answered. A
// word this app does not know yet reads as waiting.
enum class SpeedRowState { Waiting, TestingLatency, TestingSpeed, Done, NoAnswer };

inline SpeedRowState SpeedRowStateFor(std::string_view state) {
  if (state == "testing_latency") return SpeedRowState::TestingLatency;
  if (state == "testing_speed") return SpeedRowState::TestingSpeed;
  if (state == "done") return SpeedRowState::Done;
  if (state == "no_answer") return SpeedRowState::NoAnswer;
  return SpeedRowState::Waiting;
}

// A measurement's progress as its ring draws it: the sdk's 0 to 1
// (ProviderSpeedResult.LatencyProgress and SpeedProgress, sdk 3b1ddb37),
// held to 0..1, and 0 for a value that is not a number.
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

// The row's figures read as slow (the danger tone) only once its test is done.
inline bool ShowsSlow(SpeedRowState state, bool slow) { return state == SpeedRowState::Done && slow; }

// ---- a speed row (owner 2026-12-08: "the latency and speed should be
// combined into a single component with a single progress spinner. when any
// meausrement is in progress, show the spinner for that measurement. when
// there is no active measurement and a pending value, show the indefinite
// spinner. the spinner should be aligned to the right side of the row") -----
// Line 1 the place; line 2 one metrics line, "42 ms · 24 Mbps"; one indicator
// at the right edge in a box that is always there; then the remove icon.

// The row's one indicator: the ring at the latency's progress while the
// latency is measured, at the speed's while the speed is, the indeterminate
// spinner while a test runs with a value still to come and none measured,
// else nothing (its box stays).
enum class SpeedIndicator { None, Spinner, LatencyRing, SpeedRing };

// The metrics line's tone: secondary text; the faint role for a row never
// tested with no test running; the danger tone, " · Slow" after it, for one
// done and slow.
enum class SpeedLineTone { Secondary, Faint, Slow };

struct SpeedRowView {
  SpeedIndicator indicator = SpeedIndicator::None;
  SpeedLineTone tone = SpeedLineTone::Secondary;
  bool noAnswer = false;  // "No answer" in place of the line
  bool hasLatency = false;
  bool hasSpeed = false;
  // a value the running test will still measure: the one measured now, and
  // one after it while the test runs
  bool latencyPending = false;
  bool speedPending = false;
  bool slow = false;  // done and slow
};

// A row by its state, whether a test runs (GetRunning), the figures it has
// and the sdk's slow. Between its latency and its speed the sdk's row waits
// again with its latency in: its speed is still to come, so the spinner.
inline SpeedRowView SpeedRowViewFor(SpeedRowState state, bool running, bool hasLatency,
                                    bool hasSpeed, bool slow) {
  SpeedRowView view;
  view.hasLatency = hasLatency;
  view.hasSpeed = hasSpeed;
  view.noAnswer = state == SpeedRowState::NoAnswer;
  view.slow = ShowsSlow(state, slow);
  switch (state) {
    case SpeedRowState::Waiting:
      view.latencyPending = running && !hasLatency;
      view.speedPending = running && !hasSpeed;
      break;
    case SpeedRowState::TestingLatency:
      view.latencyPending = true;
      view.speedPending = running && !hasSpeed;
      view.indicator = SpeedIndicator::LatencyRing;
      break;
    case SpeedRowState::TestingSpeed:
      view.speedPending = true;
      view.indicator = SpeedIndicator::SpeedRing;
      break;
    case SpeedRowState::Done:
    case SpeedRowState::NoAnswer:
      break;
  }
  if (view.indicator == SpeedIndicator::None && running &&
      (view.latencyPending || view.speedPending)) {
    view.indicator = SpeedIndicator::Spinner;
  }
  if (view.slow) {
    view.tone = SpeedLineTone::Slow;
  } else if (state == SpeedRowState::Waiting && !running && !hasLatency && !hasSpeed) {
    view.tone = SpeedLineTone::Faint;
  }
  return view;
}

// The app's own words a row is made of, translated and formatted by the
// caller (the existing strings, no new key).
struct SpeedRowWords {
  std::string latency;      // the latency figure, "42 ms" (dns_lookup_latency)
  std::string latencyNone;  // a dash with its unit kept, "— ms" (adv_na in it)
  std::string speed;        // the speed figure, "24 Mbps" (provide_share_speed_mbps)
  std::string speedNone;    // "— Mbps"
  std::string dash;         // adv_na, "—"
  std::string latencyHeading;  // advanced_latency
  std::string speedHeading;    // advanced_speed
  std::string slow;            // advanced_speed_slow
  std::string noAnswer;        // advanced_speed_no_answer
  std::string waiting;         // advanced_speed_waiting
  std::string testingLatency;  // advanced_speed_testing_latency
  std::string testingSpeed;    // advanced_speed_testing_speed
};

// The separator of the metrics line's parts.
inline constexpr const char* kSpeedLineSeparator = " · ";

// Line 2: "42 ms · 24 Mbps", a dash with its unit kept for a value not in,
// " · Slow" after it once done and slow; "No answer" in its place.
inline std::string SpeedMetricsLine(const SpeedRowView& view, const SpeedRowWords& words) {
  if (view.noAnswer) return words.noAnswer;
  std::string line = (view.hasLatency ? words.latency : words.latencyNone) + kSpeedLineSeparator +
                     (view.hasSpeed ? words.speed : words.speedNone);
  if (view.slow) line += kSpeedLineSeparator + words.slow;
  return line;
}

// The row to assistive tech, a group named by it: the place, then its values
// or its state, the kit's "Label, value" ("Berlin, Latency, 42 ms, Speed,
// 24 Mbps"). A value in reads with its heading; one the running test will
// still measure is left to the state ("Berlin, Latency, 42 ms, Testing
// speed…"); one no test will measure now reads as the dash.
inline std::string SpeedRowName(const std::string& place, const SpeedRowView& view,
                                const SpeedRowWords& words) {
  std::string name = place;
  const auto add = [&name](const std::string& part) { name += ", " + part; };
  if (view.noAnswer) {
    add(words.noAnswer);
    return name;
  }
  if (view.hasLatency || !view.latencyPending) {
    add(words.latencyHeading);
    add(view.hasLatency ? words.latency : words.dash);
  }
  if (view.hasSpeed || !view.speedPending) {
    add(words.speedHeading);
    add(view.hasSpeed ? words.speed : words.dash);
  }
  if (view.slow) add(words.slow);
  switch (view.indicator) {
    case SpeedIndicator::None:
      break;
    case SpeedIndicator::Spinner:
      add(words.waiting);
      break;
    case SpeedIndicator::LatencyRing:
      add(words.testingLatency);
      break;
    case SpeedIndicator::SpeedRing:
      add(words.testingSpeed);
      break;
  }
  return name;
}

// The Fixed IP backup row (owner 2026-12-08: the section shows in every
// mode, not only with Fixed IP on): it picks a backup only while Fixed IP is
// on (the switch's reading, SdkHost::IsFixedIpProfile) and Unique IP is off,
// which makes the sdk ignore the backup; otherwise it is there, greyed, with
// the backup or None and its notes ("Works with Fixed IP on.", and Unique
// IP's own).
inline bool BackupRowEnabled(bool fixedIp, bool uniqueIp) { return fixedIp && !uniqueIp; }

// What the section shows in place of the list while there is none: nothing
// (the list shows), "Connect to test your providers." while not connected
// (advanced_speed_connect_first), or "Finding providers…" while connected with
// no row yet (conn_finding_providers).
enum class SpeedCheckEmpty { None, ConnectFirst, FindingProviders };

// The section's button (owner 2026-12-08: ""speed check" testing button
// needs to turn into a "stop testing" when testing is running. There needs
// to be a way to stop testing."): Test while no test runs, which starts one;
// Stop testing while one runs, which stops it (ProviderSpeedCheckViewController
// StopTest). The same button in the same place and size.
enum class SpeedTestAction { Test, Stop };

struct SpeedCheckView {
  bool showList = false;
  SpeedCheckEmpty empty = SpeedCheckEmpty::ConnectFirst;
  bool testEnabled = false;  // Test would start a test
  SpeedTestAction action = SpeedTestAction::Test;
  bool actionEnabled = false;  // the button is on
};

// The section by the sdk's reading (ProviderSpeedCheckViewController
// GetConnected, GetRunning and its rows, sdk b4eaf673): Test starts only
// while connected, with rows, and no test runs, off otherwise as before;
// while a test runs the button is Stop testing, and on, so a running test
// can always be stopped.
inline SpeedCheckView SpeedCheckViewFor(bool connected, bool running, size_t rows) {
  SpeedCheckView view;
  if (!connected) {
    view.empty = SpeedCheckEmpty::ConnectFirst;
  } else if (rows == 0) {
    view.empty = SpeedCheckEmpty::FindingProviders;
  } else {
    view.showList = true;
    view.empty = SpeedCheckEmpty::None;
    view.testEnabled = !running;
  }
  view.action = running ? SpeedTestAction::Stop : SpeedTestAction::Test;
  view.actionEnabled = running || view.testEnabled;
  return view;
}

}  // namespace urnw::advanced
