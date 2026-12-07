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

// Where a result's provider is: its city, else its region, else its country,
// with the country after a city or region; the country code when nothing else.
inline std::string ResultPlace(const std::string& country, const std::string& countryCode,
                               const std::string& region, const std::string& city) {
  const std::string& local = !city.empty() ? city : region;
  if (!local.empty()) return country.empty() ? local : local + ", " + country;
  if (!country.empty()) return country;
  return countryCode;
}

}  // namespace urnw::advanced
