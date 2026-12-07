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

// What one of a row's two cells, latency and speed, says: nothing, a status
// word (advanced_speed_waiting, advanced_speed_testing_latency,
// advanced_speed_testing_speed, advanced_speed_no_answer), or the figure
// measured ("{} ms", "{} Mbps").
enum class SpeedCell { Empty, Waiting, TestingLatency, TestingSpeed, NoAnswer, Figure };

struct SpeedRowCells {
  SpeedCell latency = SpeedCell::Empty;
  SpeedCell speed = SpeedCell::Empty;
};

// A row's cells: the state word in the cell being measured, each figure as
// soon as it is measured, and both figures when the test is done.
inline SpeedRowCells SpeedRowCellsFor(SpeedRowState state, bool hasLatency, bool hasSpeed) {
  switch (state) {
    case SpeedRowState::Waiting: return {SpeedCell::Waiting, SpeedCell::Empty};
    case SpeedRowState::TestingLatency: return {SpeedCell::TestingLatency, SpeedCell::Empty};
    case SpeedRowState::TestingSpeed:
      return {hasLatency ? SpeedCell::Figure : SpeedCell::Empty, SpeedCell::TestingSpeed};
    case SpeedRowState::Done:
      return {hasLatency ? SpeedCell::Figure : SpeedCell::Empty,
              hasSpeed ? SpeedCell::Figure : SpeedCell::Empty};
    case SpeedRowState::NoAnswer: return {SpeedCell::NoAnswer, SpeedCell::Empty};
  }
  return {};
}

// The row's figures read as slow (the danger tone) only once its test is done.
inline bool ShowsSlow(SpeedRowState state, bool slow) { return state == SpeedRowState::Done && slow; }

// What the section shows in place of the list while there is none: nothing
// (the list shows), "Connect to test your providers." while not connected
// (advanced_speed_connect_first), or "Finding providers…" while connected with
// no row yet (conn_finding_providers).
enum class SpeedCheckEmpty { None, ConnectFirst, FindingProviders };

struct SpeedCheckView {
  bool showList = false;
  SpeedCheckEmpty empty = SpeedCheckEmpty::ConnectFirst;
  bool testEnabled = false;
};

// The section by the sdk's reading (ProviderSpeedCheckViewController
// GetConnected, GetRunning and its rows, sdk b4eaf673): Test starts only
// while connected, with rows, and no test runs.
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
  return view;
}

}  // namespace urnw::advanced
