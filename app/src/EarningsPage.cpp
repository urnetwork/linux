// SPDX-License-Identifier: MPL-2.0
#include "ProvideModeGlyph.hpp"
#include "PaneKit.hpp"
#include "ExternalLaunch.hpp"
#include "LogText.hpp"
#include "EarningsPage.hpp"

#include <adwaita.h>
#include <gio/gio.h>
#include <glib.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <utility>

#include "AccountCodeText.hpp"
#include "ApiFailureText.hpp"
#include "ClaimNowFailure.hpp"
#include "WalletDisconnectFlow.hpp"
#include "BittensorConvertScreen.hpp"
#include "BittensorKeyScreen.hpp"
#include "BittensorKeyStore.hpp"
#include "BittensorKeyText.hpp"
#include "BittensorWalletChooser.hpp"
#include "BittensorWalletFlow.hpp"
#include "ConnectionRegionSheet.hpp"
#include "DisplayText.hpp"
#include "EmojiKeyboard.hpp"
#include "EmojiTagSheet.hpp"
#include "ExtenderProvideRowPaint.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "LeaderboardIndicator.hpp"
#include "SnFleetClaimScreen.hpp"
#include "SnFleetClaimWords.hpp"
#include "Top200SignSheet.hpp"
#include "UrTheme.hpp"
#include "WalletBridgeRoute.hpp"
#include "sidecar/Kit.hpp"

namespace urnw {
// Claim now's codes for a call whose outcome is unknown, or that ran nothing,
// are the api's kinds, which ClaimNowFailure.hpp words.
static_assert(std::string_view(urnet::SnErrorCodeOutcomeUnknown) == api_error::kOutcomeUnknown &&
                  std::string_view(urnet::SnErrorCodeInProgress) == api_error::kInProgress &&
                  std::string_view(urnet::SnErrorCodeNotSent) == api_error::kNotSent &&
                  std::string_view(urnet::SnErrorCodeRetryShortly) == api_error::kRetryShortly,
              "Claim now's codes are the api's kinds");
// The re-check outcomes WalletDisconnectFlow reads are the sdk's.
static_assert(std::string_view(urnet::RecheckOutcomeDone) == wallet_disconnect::kRecheckDone &&
                  std::string_view(urnet::RecheckOutcomeUnknown) == wallet_disconnect::kRecheckUnknown,
              "the re-check outcomes are the sdk's");

namespace {

// ---- the numbers the destination is built from ------------------------------
constexpr int kPaneAWidth = 360;
constexpr int kPaneCWidth = 380;
constexpr int kThreePaneDip = 1500;  // earnings | history | network
constexpr int kTwoPaneDip = 900;     // earnings | history
constexpr int kApiTimeoutMs = 20000;      // plain api calls; a keyed call has none (KeyedFlow.hpp)
constexpr int kValidateDebounceMs = 300;
constexpr int kSheetMinWidth = 560;
constexpr int kClaimSheetMaxHeight = 560;
constexpr int kReliabilityChartHeight = 110;
// the provider and extender statistics' chart rows (EXTENDER.md O8): the
// pane's 132 px chart rows, and the Blocked chart at half that
constexpr int kStatsChartHeight = 132;
constexpr int kBlockedChartHeight = 66;
constexpr int kCopiedResetMs = 1800;
constexpr double kMultiplierHighlight = 2.0;   // a country multiplier goes lime at >= 2.0
// The one untranslatable string on this surface (store key sn_alpha_symbol,
// translatable: false, so it is not in the catalog).
constexpr const char* kAlphaSymbol = "SN25α";
constexpr const char* kUrXyzUrl = "https://ur.xyz";
// The explorer used until the SDK's chain settings carry one.
constexpr const char* kExplorerTxUrlFallback = "https://evm.taostats.io/tx/";
// The preview sample's coldkey: base58-shaped (no 0/O/I/l), 48 characters,
// short form "5F3s…kQ9v" as in the design review. Obviously synthetic.
constexpr const char* kSampleColdkey = "5F3sSAMPLEsampeSAMPLEsampeSAMPLEsampeSAMPLE1kQ9v";

// ---- presentation helpers ----------------------------------------------------

// Integer when it rounds clean, else two decimals; then hand-inserted thousands
// separators — locale-independent by design (the store owns the words, not the
// digits), leading '-' safe.
std::string FormatPointsValue(double value) {
  char buffer[64];
  if (std::fabs(value - std::round(value)) < 0.005) {
    std::snprintf(buffer, sizeof(buffer), "%.0f", value);
  } else {
    std::snprintf(buffer, sizeof(buffer), "%.2f", value);
  }
  std::string text = buffer;
  const size_t start = (!text.empty() && text[0] == '-') ? 1u : 0u;
  size_t end = text.find('.');
  if (end == std::string::npos) end = text.size();
  for (size_t insertAt = end; insertAt > start + 3;) {
    insertAt -= 3;
    text.insert(insertAt, ",");
  }
  return text;
}

// The SDK owns the render rules (parity across every app): "3.2410 SN25α"
// from rao ("0.00004 SN25α" under 0.0001 α: a nonzero amount never reads as
// zero), "0.71%" from basis points, "5F3s…kQ9v" for an ss58 address.
std::string FormatAlphaRao(int64_t rao) { return urnet::formatAlpha(rao); }

std::string FormatShareBps(int64_t shareBps) { return urnet::formatShareBps(shareBps); }

// An epoch's share for the history: "0.71%"; "<0.01%" for a share under one
// basis point that paid an amount, which the server rounds to 0 basis points
// beside it; "0%" for no share, so a true zero reads apart from a tiny one.
std::string FormatEpochShare(int64_t shareBps, int64_t amountRao) {
  return urnet::formatEpochShare(shareBps, amountRao);
}

std::string ShortSs58(const std::string& address) { return urnet::shortSs58(address); }

std::string FormatTao(double tao) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%.4f", tao);
  return buffer;
}

// "0x9a1c…e07f" for the EVM gas key.
std::string ShortHex(const std::string& address) {
  if (address.size() <= 12) return address;
  return address.substr(0, 6) + "…" + address.substr(address.size() - 4);
}

std::string FormatMiB(double mibCount) {
  return FormatByteCountCompact(static_cast<int64_t>(mibCount * 1024.0 * 1024.0));
}

std::string Lowercase(std::string text) {
  for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return text;
}

// ---- the SDK's stable error codes ------------------------------------------
// A coded failure arrives as "code" or "code: detail". The known codes map to
// the store's words; anything else is shown verbatim (often the only
// diagnostic).
std::string SnErrorCode(const std::string& text) {
  const size_t colon = text.find(':');
  std::string code = colon == std::string::npos ? text : text.substr(0, colon);
  while (!code.empty() && code.back() == ' ') code.pop_back();
  for (const char c : code) {
    if (!(std::islower(static_cast<unsigned char>(c)) || c == '_')) return {};
  }
  return code;
}

// A failed v1 claims read's line: the store's words for the sdk's kind of its
// error (urnet::snClaimsReadErrorKind; owner, 2026-12-08: "Fix now, through
// the SDK"), or the error's own words. `err` is the SDK's "code: message", or a
// transport's words with no code.
Glib::ustring ClaimsReadFailureText(const std::string& err) {
  const std::string code = SnErrorCode(err);
  std::string detail = err;
  if (!code.empty()) {
    const size_t start = err.find_first_not_of(": ", code.size());
    detail = start == std::string::npos ? std::string() : err.substr(start);
  }
  const std::string kind = urnet::snClaimsReadErrorKind(code, detail);
  if (kind == urnet::SnClaimsReadErrorKindUnreachable) {
    return T_("chain_rpc_unreachable", "The chain RPC is unreachable. Try again.");
  }
  if (kind == urnet::SnClaimsReadErrorKindConnectWallet) {
    return T_("connect_wallet_first", "Connect a Bittensor wallet first.");
  }
  return detail;
}

Glib::ustring SnErrorMessage(const std::string& text, const Glib::ustring& fallback) {
  const std::string code = SnErrorCode(text);
  if (code == "invalid_ss58_address") {
    return T_("invalid_ss58_address", "That is not a valid Bittensor address.");
  }
  if (code == "wallet_blocked") {
    return T_("wallet_blocked", "This wallet can't be used with URnetwork.");
  }
  if (code == "connect_wallet_first") {
    return T_("connect_wallet_first", "Connect a Bittensor wallet first.");
  }
  if (code == "chain_rpc_unreachable" || code == "chain_rpc_error") {
    return T_("chain_rpc_unreachable", "The chain RPC is unreachable. Try again.");
  }
  if (code == "needs_gas") return T_("add_tao_for_gas", "Add TAO for gas");
  if (text.empty()) return fallback;
  if (!code.empty()) {
    // a code the store has no words for: the detail, or the fallback
    const size_t colon = text.find(':');
    if (colon == std::string::npos || colon + 1 >= text.size()) return fallback;
    std::string detail = text.substr(colon + 1);
    while (!detail.empty() && detail.front() == ' ') detail.erase(detail.begin());
    return detail.empty() ? fallback : Glib::ustring(detail);
  }
  return Glib::ustring(text);
}

// ---- small typography factories --------------------------------------------

// A right-aligned body-face figure at an explicit size + SemiBold.
Gtk::Label* MakeStrongValue(int sizePx) {
  auto* label = Gtk::make_managed<Gtk::Label>();
  label->add_css_class("ur-value");
  label->set_xalign(1.f);
  label->set_valign(Gtk::Align::CENTER);
  label->set_ellipsize(Pango::EllipsizeMode::END);
  Pango::AttrList attrs;
  auto size = Pango::Attribute::create_attr_size_absolute(sizePx * PANGO_SCALE);
  attrs.insert(size);
  auto weight = Pango::Attribute::create_attr_weight(Pango::Weight::SEMIBOLD);
  attrs.insert(weight);
  label->set_attributes(attrs);
  return label;
}

// The condensed metric face (.ur-stat-value) at an explicit size.
Gtk::Label* MakeCondensedValue(const Glib::ustring& text, int sizePx, float xalign = 0.f) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class("ur-stat-value");
  label->set_xalign(xalign);
  Pango::AttrList attrs;
  auto size = Pango::Attribute::create_attr_size_absolute(sizePx * PANGO_SCALE);
  attrs.insert(size);
  label->set_attributes(attrs);
  return label;
}

// A muted label at an explicit class that WRAPS (the note blocks on this
// surface wrap, unlike the kit's trimmed row note).
Gtk::Label* MakeWrappedNote(const Glib::ustring& text, const char* cssClass) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class(cssClass);
  label->set_xalign(0);
  label->set_wrap(true);
  label->set_ellipsize(Pango::EllipsizeMode::NONE);
  return label;
}

// A body-face line at an explicit size (sheet headings and values).
Gtk::Label* MakeSizedLabel(const Glib::ustring& text, int sizePx, const char* cssClass) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class(cssClass);
  label->set_xalign(0);
  label->set_wrap(true);
  Pango::AttrList attrs;
  auto size = Pango::Attribute::create_attr_size_absolute(sizePx * PANGO_SCALE);
  attrs.insert(size);
  label->set_attributes(attrs);
  return label;
}

// A label in the referral gold (a pango attribute, not a CSS class, so it
// outranks the value classes' own colour). Condensed = the metric face.
Gtk::Label* MakeGoldLabel(const Glib::ustring& text, int sizePx, bool condensed = false,
                          float xalign = 0.f) {
  auto* label = Gtk::make_managed<Gtk::Label>();
  if (condensed) label->add_css_class("ur-stat-value");
  label->set_markup("<span foreground='" + HexForMarkup(kProGold) + "' size='" +
                    std::to_string(sizePx * PANGO_SCALE) + "'>" +
                    Glib::Markup::escape_text(text) + "</span>");
  label->set_xalign(xalign);
  label->set_wrap(!condensed);
  return label;
}

// A 12sp muted caption over a condensed-22 value.
Gtk::Box* MakeStatCell(const Glib::ustring& label, const Glib::ustring& value) {
  auto* cell = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  cell->set_hexpand(true);
  auto* caption = Gtk::make_managed<Gtk::Label>(label);
  caption->add_css_class("ur-caption");
  caption->set_xalign(0);
  caption->set_ellipsize(Pango::EllipsizeMode::END);
  cell->append(*caption);
  cell->append(*MakeCondensedValue(value, 22));
  return cell;
}

// A pane row whose height is its CONTENT (padding 12,N).
struct PaddedRow {
  Gtk::Box* root = nullptr;
  Gtk::Box* content = nullptr;
};
PaddedRow MakePaddedRow(int padY) {
  PaddedRow out;
  out.root = kit::MakePaneRow(0);
  out.content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  out.content->set_hexpand(true);
  out.content->set_margin_top(padY);
  out.content->set_margin_bottom(padY);
  if (auto* inner = dynamic_cast<Gtk::Box*>(out.root->get_first_child())) {
    inner->append(*out.content);
  }
  return out;
}

// The gold tile (unclaimed SN25α, Top 200): a rounded faint-gold fill with a
// gold hairline, laid out as a column.
Gtk::Box* MakeGoldTile() {
  auto* tile = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  tile->add_css_class("ur-earn-gold-tile");
  tile->set_hexpand(true);
  return tile;
}

Gtk::Button* MakeGoldButton(const Glib::ustring& text) {
  auto* button = Gtk::make_managed<Gtk::Button>(text);
  button->add_css_class("ur-earn-gold-button");
  button->set_halign(Gtk::Align::START);
  return button;
}

// The user's zone's offset from UTC at `millis`, in minutes, by GLib's rules
// for that date (daylight time included); 0 when GLib cannot say.
int32_t LocalUtcOffsetMinutes(int64_t millis) {
  GDateTime* local = g_date_time_new_from_unix_local(millis / 1000);
  if (local == nullptr) return 0;
  const GTimeSpan offset = g_date_time_get_utc_offset(local);
  g_date_time_unref(local);
  return static_cast<int32_t>(offset / G_TIME_SPAN_MINUTE);
}

// A status chip on a history row / claim row: "unclaimed", "Claimed", ...
Gtk::Label* MakeStatusChip(const Glib::ustring& text) {
  auto* chip = Gtk::make_managed<Gtk::Label>(text);
  chip->add_css_class("ur-earn-tag");
  chip->set_valign(Gtk::Align::CENTER);
  return chip;
}

// A country's name in the reader's language, as the app's country lists name
// it (iso-codes), else its code in capitals: the won slot's line names the
// country bare, as the store's strings expect.
std::string CountryNameOrCode(const std::string& countryCode) {
  const std::string name = CountryDisplayName(countryCode);
  if (!name.empty()) return name;
  std::string upper = countryCode;
  std::transform(upper.begin(), upper.end(), upper.begin(),
                 [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  return upper;
}

// The provide control mode's label; the mode strings are the store keys of
// their labels.
Glib::ustring ProvideModeValueText(const std::string& mode) {
  if (mode == "auto") return T_("auto", "Auto");
  if (mode == "always") return T_("always", "Always");
  if (mode == "network") return T_("network", "Network");
  return T_("never", "Never");
}

// A fixed-height pane row holding a transfer chart in its inset, the way
// ConnectPage::BuildPaneC adds its charts.
Gtk::Box* MakeChartRow(int height, TransferChart* chart) {
  auto* row = kit::MakePaneRow(height);
  chart->set_hexpand(true);
  chart->set_vexpand(true);
  if (auto* inner = dynamic_cast<Gtk::Box*>(row->get_first_child())) inner->append(*chart);
  return row;
}

// ---- the provider status's words (support part P008) --------------------------

static_assert(providerstatus::kProvideModePublic == urnet::ProvideModePublic,
              "the idle reason compares the live provide mode with the SDK's public mode");
static_assert(std::string_view(providerstatus::kProvidedPayoutUnpaid) ==
                  std::string_view(urnet::ProviderStatusProvidedUnpaid),
              "the not-paid line reads the SDK's unpaid payout");

Glib::ustring IdleReasonText(providerstatus::ProviderIdleReason reason) {
  switch (reason) {
    case providerstatus::ProviderIdleReason::None:
      return {};
    case providerstatus::ProviderIdleReason::AutoNotConnected:
      return T_("provider_idle_auto_not_connected",
                "Auto shares with everyone only while you're connected. Choose Always to earn "
                "while idle.");
    case providerstatus::ProviderIdleReason::NetworkOnly:
      return T_("provider_idle_network_only",
                "Shared only with your own devices. Choose Always to share with everyone.");
    case providerstatus::ProviderIdleReason::PausedWifiOnly:
      return T_("provider_idle_paused_wifi_only",
                "Paused: providing is set to Wi-Fi only, and this device isn't on Wi-Fi.");
    case providerstatus::ProviderIdleReason::PausedNoNetwork:
      return T_("provider_idle_paused_no_network",
                "Paused: this device can't provide on its current network.");
    case providerstatus::ProviderIdleReason::NoTrafficYet:
      return T_("provider_idle_no_traffic_yet",
                "New providers need several hours of steady uptime and a speed test before "
                "clients are sent to them. Traffic also depends on demand in your region.");
  }
  return {};
}

// provider_status_reason_<code>, for every code the server sends
Glib::ustring ServerReasonText(providerstatus::ServerReason reason) {
  switch (reason) {
    case providerstatus::ServerReason::Unknown:
      return {};
    case providerstatus::ServerReason::NotProviding:
      return T_("provider_status_reason_not_providing",
                "This device isn't set to share its connection.");
    case providerstatus::ServerReason::NotConnected:
      return T_("provider_status_reason_not_connected",
                "This device isn't connected right now. Clients are offered only connected "
                "devices.");
    case providerstatus::ServerReason::LocationInvalid:
      return T_("provider_status_reason_location_invalid",
                "This device is connecting from more than one address, or its location is "
                "unknown. Clients are offered only devices with one address and a known "
                "location.");
    case providerstatus::ServerReason::NetworkOnly:
      return T_("provider_status_reason_network_only",
                "This device provides only to your own devices. Choose Always to share with "
                "everyone.");
    case providerstatus::ServerReason::ReliabilityWarmingUp:
      return T_("provider_status_reason_reliability_warming_up",
                "Building reliability. This device has been steady for the last hour; clients "
                "are offered it once its 12-hour reliability reaches the minimum, about 8 hours "
                "after a fresh start.");
    case providerstatus::ServerReason::ReliabilityLow:
      return T_("provider_status_reason_reliability_low",
                "Reliability over the last hour is below what clients need. It rises with every "
                "minute this device stays connected; disconnects lower it.");
    case providerstatus::ServerReason::NotEligible:
      return T_("provider_status_reason_not_eligible",
                "This connection isn't eligible to provide right now.");
    case providerstatus::ServerReason::EgressUnprobed:
      return T_("provider_status_reason_egress_unprobed",
                "The network check hasn't run on this connection yet. Until it passes, clients "
                "are offered this device only when checked providers run out.");
    case providerstatus::ServerReason::EgressFailing:
      return T_("provider_status_reason_egress_failing",
                "Too many test sites failed to load through this connection in the last 8 "
                "hours. Clients are offered this device only when checked providers run out.");
    case providerstatus::ServerReason::SpeedTestMissing:
      return T_("provider_status_reason_speed_test_missing",
                "No speed test yet. Until one completes, clients are offered this device much "
                "less often.");
    case providerstatus::ServerReason::Slow:
      return T_("provider_status_reason_slow",
                "This connection measured slower than clients need, so it is offered much less "
                "often.");
    case providerstatus::ServerReason::None:
      return T_("provider_status_reason_none",
                "Everything checks out. How often clients are offered this device depends on "
                "demand in its region and on how it ranks against nearby providers.");
  }
  return {};
}

Glib::ustring NumberLabelText(providerstatus::NumberLabel label) {
  switch (label) {
    case providerstatus::NumberLabel::Reliability5m:
      return T_("provider_status_number_reliability_5m", "Reliability, last 5 minutes");
    case providerstatus::NumberLabel::Reliability1h:
      return T_("provider_status_number_reliability_1h", "Reliability, last hour");
    case providerstatus::NumberLabel::Reliability12h:
      return T_("provider_status_number_reliability_12h", "Reliability, last 12 hours");
    case providerstatus::NumberLabel::ReliabilityOther:
      return T_("reliability", "Reliability");
    case providerstatus::NumberLabel::UrlChecks:
      return T_("provider_status_number_url_checks", "Network checks");
    case providerstatus::NumberLabel::SpeedTest:
      return T_("provider_status_number_speed_test", "Speed test");
    case providerstatus::NumberLabel::Latency:
      return T_("provider_status_number_latency", "Delay");
    case providerstatus::NumberLabel::WeightQuality:
      return T_("provider_status_number_weight_quality", "Selection weight (quality)");
    case providerstatus::NumberLabel::WeightSpeed:
      return T_("provider_status_number_weight_speed", "Selection weight (speed)");
    case providerstatus::NumberLabel::TierQuality:
      return T_("provider_status_number_tier_quality", "Tier (quality)");
    case providerstatus::NumberLabel::TierSpeed:
      return T_("provider_status_number_tier_speed", "Tier (speed)");
    case providerstatus::NumberLabel::Country:
      return T_("country", "Country");
  }
  return {};
}

Glib::ustring NumberHelpText(providerstatus::NumberLabel label) {
  switch (label) {
    case providerstatus::NumberLabel::Reliability5m:
      return T_("provider_status_help_reliability_5m",
                "How steadily this device stayed connected over the last 5 minutes. It scales "
                "how often clients are offered this device; staying connected raises it.");
    case providerstatus::NumberLabel::Reliability1h:
      return T_("provider_status_help_reliability_1h",
                "How steadily this device stayed connected over the last hour. It must reach "
                "the minimum to be offered to clients; disconnects lower it and steady uptime "
                "raises it.");
    case providerstatus::NumberLabel::Reliability12h:
      return T_("provider_status_help_reliability_12h",
                "How steadily this device stayed connected over the last 12 hours. It must "
                "reach the minimum to be offered to clients; from a fresh start this takes "
                "about 8 hours of steady uptime.");
    case providerstatus::NumberLabel::ReliabilityOther:
      return T_("provider_status_help_reliability_other",
                "How steadily this device stayed connected over a longer window. It must reach "
                "the minimum to be offered to clients.");
    case providerstatus::NumberLabel::UrlChecks:
      return T_("provider_status_help_url_checks",
                "Test sites that loaded through this connection in the last 8 hours. Most must "
                "load; filtering by your internet provider lowers it.");
    case providerstatus::NumberLabel::SpeedTest:
      return T_("provider_status_help_speed_test",
                "Speed measured through this device. Faster connections are offered more "
                "often.");
    case providerstatus::NumberLabel::Latency:
      return T_("provider_status_help_latency",
                "Delay measured above what is expected for this location. Lower delay is "
                "offered more often.");
    case providerstatus::NumberLabel::WeightQuality:
    case providerstatus::NumberLabel::WeightSpeed:
      return T_("provider_status_help_weight",
                "Combines reliability, speed and passed network checks. Clients are offered "
                "providers with a higher weight more often.");
    case providerstatus::NumberLabel::TierQuality:
    case providerstatus::NumberLabel::TierSpeed:
      return T_("provider_status_help_tier",
                "Clients try lower tiers first. 0 is best; 3 means past the speed or delay "
                "cutoff.");
    case providerstatus::NumberLabel::Country:
      return T_("provider_status_help_country",
                "Clients who choose this country can be offered this device.");
  }
  return {};
}

// The store's value templates and the app's byte rate, for NumberRowsFor.
providerstatus::NumberWords ProviderStatusNumberWords() {
  providerstatus::NumberWords words;
  words.withMinimum = [](const std::string& value, const std::string& minimum) {
    return Format(T_("provider_status_value_with_minimum", "{0} (needs {1})"), value, minimum);
  };
  words.withMaximum = [](const std::string& value, const std::string& maximum) {
    return Format(T_("provider_status_value_with_maximum", "{0} (at most {1})"), value,
                  maximum);
  };
  words.countOfTotal = [](int64_t count, int64_t total) {
    return Format(T_("provider_status_value_count_of_total", "{0} of {1} loaded"), count, total);
  };
  words.rate = [](double bytesPerSecond) {
    return FormatByteRate(static_cast<int64_t>(std::llround(bytesPerSecond)));
  };
  words.reasonLineTcp = [](int64_t count) {
    return Format(TN_("provider_status_reason_line_tcp",
                      "{} of these checks failed only over HTTP/3 (UDP), so this device is "
                      "offered for TCP traffic only. Some app builds and some networks do not "
                      "route UDP.",
                      "{} of these checks failed only over HTTP/3 (UDP), so this device is "
                      "offered for TCP traffic only. Some app builds and some networks do not "
                      "route UDP.",
                      static_cast<unsigned long>(count)),
                  count);
  };
  words.reasonLineIpv4 = [](int64_t count) {
    return Format(TN_("provider_status_reason_line_ipv4",
                      "{} of these checks failed only over IPv6, so this device is offered for "
                      "IPv4 traffic only.",
                      "{} of these checks failed only over IPv6, so this device is offered for "
                      "IPv4 traffic only.",
                      static_cast<unsigned long>(count)),
                  count);
  };
  words.notYet = T_("provider_status_value_not_yet", "Not yet");
  words.noHistory = T_("provider_status_value_no_history", "No history yet");
  words.notInPool = T_("provider_status_value_not_in_pool", "Not in this pool");
  return words;
}

// The controller's reading in the presentation's terms.
providerstatus::Poll ProviderStatusPollOf(const SdkHost::ProviderStatusSnapshot& snapshot) {
  providerstatus::Poll poll;
  poll.open = snapshot.open;
  poll.loaded = snapshot.loaded;
  poll.lastFetchError = snapshot.lastFetchError;
  // the network's unpaid data provided does not need this device's status
  poll.unpaidEpoch = snapshot.providedEpoch;
  poll.unpaidByteCount = snapshot.unpaidByteCount;
  // What the demand area shows, and whether "Why?" follows it: the sdk's rule
  // over the controller's readings (ProviderDemandViewFor, which the
  // controller's GetDemandView applies too), so it holds as well for the
  // readings the daemon's controller sends while disconnected. A poll with no
  // status for this device is unavailable, as on every app.
  if (const auto demand = urnet::providerDemandViewFor(
          snapshot.loaded, !snapshot.lastFetchError.empty(), snapshot.status)) {
    if (demand->Area == urnet::ProviderDemandAreaLoading) {
      poll.demandChart = providerstatus::ChartState::Loading;
    } else if (demand->Area == urnet::ProviderDemandAreaEmpty) {
      poll.demandChart = providerstatus::ChartState::Empty;
    } else if (demand->Area == urnet::ProviderDemandAreaBars) {
      poll.demandChart = providerstatus::ChartState::Bars;
    } else {
      // ProviderDemandAreaUnavailable, or an area this build does not know
      poll.demandChart = providerstatus::ChartState::Unavailable;
    }
    poll.demandShowsWhy = demand->ShowsWhy;
  }
  if (!snapshot.status) return poll;
  const urnet::ProviderStatus& status = *snapshot.status;
  poll.hasStatus = true;
  poll.reason = status.reason;
  poll.reasonText = status.reason_text;
  if (status.provided) {
    poll.providedEpoch = status.provided->epoch;
    poll.providedByteCount = status.provided->usage_byte_count;
    poll.providedPayout = status.provided->payout;
  }
  if (status.appearances) {
    poll.hasAppearances = true;
    poll.appearancesPerMinute =
        status.appearances->appearances_per_minute.value_or(urnet::Int64List());
  }
  if (status.ranking) {
    for (const urnet::ProviderRankingNumber& number : *status.ranking) {
      providerstatus::RankingNumber out;
      out.name = number.name;
      out.hasValue = number.has_value;
      out.value = number.value;
      out.hasMinimum = number.has_minimum;
      out.minimum = number.minimum;
      out.hasMaximum = number.has_maximum;
      out.maximum = number.maximum;
      out.passes = number.passes;
      out.count = number.count;
      out.total = number.total;
      if (number.reason_lines) {
        for (const urnet::ProviderStatusReasonLine& line : *number.reason_lines) {
          out.reasonLines.push_back({line.label, line.count.value_or(0), line.text.value_or("")});
        }
      }
      poll.ranking.push_back(out);
    }
  }
  if (status.country) {
    poll.country = providerstatus::Country{status.country->country_code, status.country->country};
  }
  return poll;
}

// A label whose text is a link: the whole line opens `url` in the browser.
Gtk::Label* MakeLinkLabel(const Glib::ustring& text, const std::string& url,
                          std::function<void(const std::string&)> open) {
  auto* label = Gtk::make_managed<Gtk::Label>();
  label->set_markup("<a href=\"" + Glib::Markup::escape_text(url) + "\">" +
                    Glib::Markup::escape_text(text) + "</a>");
  label->set_xalign(0);
  label->set_wrap(true);
  label->add_css_class("ur-key");
  label->signal_activate_link().connect(
      [open](const Glib::ustring& uri) -> bool {
        if (open) open(uri.raw());
        return true;  // handled; GTK must not launch a second time
      },
      false);
  return label;
}

// ---- points -----------------------------------------------------------------

// The points headline: the net figure over "net points earned", then the
// Providing / Referral / Reliability cells, then the Seeker multiplier row
// when one is earning — its points 2x never touches the alpha.
Gtk::Widget* BuildPointsBreakdown(const urnet::AccountPointsSnapshot& points) {
  auto* column = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);

  auto* total = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  total->append(*MakeCondensedValue(FormatPointsValue(points.net), 38));
  auto* caption = Gtk::make_managed<Gtk::Label>(T_("net_points_earned", "net points earned"));
  caption->add_css_class("ur-caption");
  caption->set_xalign(0);
  total->append(*caption);
  column->append(*total);

  auto* cells = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 16);
  cells->set_homogeneous(true);
  cells->set_margin_top(12);
  cells->append(*MakeStatCell(T_("providing", "Providing"), FormatPointsValue(points.payout)));
  cells->append(
      *MakeStatCell(T_("referral", "Referral"), FormatPointsValue(points.linked_account)));
  cells->append(
      *MakeStatCell(T_("reliability", "Reliability"), FormatPointsValue(points.reliability)));
  column->append(*cells);

  if (points.multiplier > 0) {
    auto* rule = kit::MakeDivider();
    rule->set_margin_top(8);
    rule->set_margin_bottom(8);
    column->append(*rule);
    // GREEN, not gold — gold is the protocol's colour on this page
    auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
    auto* text = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    text->set_hexpand(true);
    auto* verified =
        MakeSizedLabel(T_("seeker_token_verified", "Seeker Token Verified!"), 14, "ur-value");
    verified->add_css_class("ur-value-on");
    text->append(*verified);
    text->append(*MakeSizedLabel(T_("you_re_earning_2x_points", "You're earning 2x points"),
                                 12, "ur-caption"));
    // points AND the free daily and referral data grants (server pro.yml
    // seeker.data_multiplier, subsidy seeker_holder_multiplier); never Pro
    text->append(*MakeSizedLabel(
        T_("seeker_multiplier_benefit",
           "Doubles your points, free daily data and referral data."),
        12, "ur-caption"));
    row->append(*text);
    auto* bonus = MakeCondensedValue(
        Format(T_("plus_amount", "+{}"), FormatPointsValue(points.multiplier)), 22, 1.f);
    bonus->set_valign(Gtk::Align::CENTER);
    row->append(*bonus);
    column->append(*row);
  }
  return column;
}

// ---- the reliability chart ---------------------------------------------------
// A stretch of a reliability chart's buckets (urnet::ReliabilityChartRun): the
// first bucket and the one after the last.
using ChartRun = std::pair<size_t, size_t>;

std::vector<ChartRun> ChartRuns(const std::optional<urnet::ReliabilityChartRunList>& runs) {
  std::vector<ChartRun> ranges;
  if (!runs) return ranges;
  for (const urnet::ReliabilityChartRun& run : *runs) {
    if (run.start_index < 0 || run.end_index <= run.start_index) continue;
    ranges.emplace_back(static_cast<size_t>(run.start_index), static_cast<size_t>(run.end_index));
  }
  return ranges;
}

// The narrowest band over an excused stretch, in px: it shows even when the
// buckets are a fraction of a pixel apart.
constexpr double kExcusedBandMinWidth = 3.0;

// Three polylines on one canvas with INDEPENDENT scales: weights and the mean
// normalize against max(mean, max(weights)); clients against max(clients). The
// series are captured BY VALUE.
//
// The weights and clients draw over the sdk's draw runs (urnet::ReliabilityChart):
// an excused bucket, a network-wide event that counts against no one, is a gap
// in both, never a point, and a run of one bucket is a dot. Behind the gap is a
// band in the hairline colour, from the last drawn bucket before it to the
// first after it, and at least kExcusedBandMinWidth wide; the legend explains
// it. The mean does not break.
Gtk::Widget* MakeReliabilityChart(std::vector<double> weights, std::vector<double> clients,
                                  double mean, std::vector<ChartRun> drawRuns,
                                  std::vector<ChartRun> excusedRuns) {
  auto* area = Gtk::make_managed<Gtk::DrawingArea>();
  area->set_content_height(kReliabilityChartHeight);
  area->set_hexpand(true);
  kit::MarkDecorative(*area);  // the legend beside it carries the words
  area->set_draw_func([weights, clients, mean, drawRuns, excusedRuns](
                          const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    const double w = static_cast<double>(width);
    const double h = static_cast<double>(height);
    double weightMax = mean;
    for (const double value : weights) weightMax = std::max(weightMax, value);
    double clientMax = 0.0;
    for (const double value : clients) clientMax = std::max(clientMax, value);

    const size_t bucketCount = std::max(weights.size(), clients.size());
    if (bucketCount >= 2 && !excusedRuns.empty()) {
      const double step = w / static_cast<double>(bucketCount - 1);
      const Rgba band = kUrBorderBase;
      cr->save();
      cr->set_source_rgba(band.r, band.g, band.b, band.a);
      for (const auto& [first, end] : excusedRuns) {
        const double gapStart = static_cast<double>(0 < first ? first - 1 : 0) * step;
        const double gapEnd = static_cast<double>(std::min(end, bucketCount - 1)) * step;
        const double bandWidth = std::min(std::max(gapEnd - gapStart, kExcusedBandMinWidth), w);
        const double bandStart =
            std::clamp((gapStart + gapEnd - bandWidth) / 2, 0.0, std::max(w - bandWidth, 0.0));
        cr->rectangle(bandStart, 0.0, bandWidth, h);
      }
      cr->fill();
      cr->restore();
    }

    auto plot = [&](const std::vector<double>& series, double scale, const Rgba& color,
                    double lineWidth, bool dashed, const std::vector<ChartRun>& runs) {
      if (series.size() < 2 || scale <= 0.0) return;
      cr->save();
      cr->set_line_width(lineWidth);
      // round caps draw the zero-length segment of a run of one bucket as a dot
      if (!dashed) cr->set_line_cap(Cairo::Context::LineCap::ROUND);
      cr->set_source_rgba(color.r, color.g, color.b, color.a);
      if (dashed) cr->set_dash(std::vector<double>{5.0, 3.0}, 0.0);
      const double step = w / static_cast<double>(series.size() - 1);
      auto x = [&](size_t index) { return step * static_cast<double>(index); };
      auto y = [&](size_t index) {
        return h - std::min(1.0, std::max(0.0, series[index] / scale)) * h;
      };
      for (const auto& [first, end] : runs) {
        if (series.size() <= first) continue;
        const size_t last = std::min(end, series.size()) - 1;
        cr->move_to(x(first), y(first));
        if (last == first) cr->line_to(x(first), y(first));
        for (size_t index = first + 1; index <= last; ++index) cr->line_to(x(index), y(index));
      }
      cr->stroke();
      cr->restore();
    };

    if (weightMax > 0.0 && weights.size() >= 2) {
      plot(std::vector<double>(weights.size(), mean), weightMax, kUrTextMuted, 1.5, true,
           {ChartRun{0, weights.size()}});
    }
    plot(clients, clientMax, kUrGreen, 2.0, false, drawRuns);
    plot(weights, weightMax, kUrPink, 2.0, false, drawRuns);
  });
  return area;
}

// The band's legend entry: an 8px swatch painted in the hairline colour where
// it draws, since a span's colour cannot carry the hairline's alpha, beside its
// 12sp words.
Gtk::Widget* MakeChartBandLegendEntry(const Glib::ustring& label) {
  auto* entry = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  auto* swatch = Gtk::make_managed<Gtk::DrawingArea>();
  swatch->set_content_width(8);
  swatch->set_content_height(8);
  swatch->set_valign(Gtk::Align::CENTER);
  kit::MarkDecorative(*swatch);
  swatch->set_draw_func([](const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    const Rgba band = kUrBorderBase;
    cr->set_source_rgba(band.r, band.g, band.b, band.a);
    cr->arc(width / 2.0, height / 2.0, std::min(width, height) / 2.0, 0.0, 2 * M_PI);
    cr->fill();
  });
  entry->append(*swatch);
  auto* text = Gtk::make_managed<Gtk::Label>(label);
  text->add_css_class("ur-caption");
  entry->append(*text);
  return entry;
}

// One legend entry: an 8px dot in the series colour beside its 12sp word.
Gtk::Widget* MakeChartLegendEntry(const Rgba& color, const Glib::ustring& label) {
  auto* entry = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  auto* dot = Gtk::make_managed<Gtk::Label>();
  dot->set_markup("<span size='" + std::to_string(8 * PANGO_SCALE) + "' foreground='" +
                  HexForMarkup(color) + "'>●</span>");
  dot->set_valign(Gtk::Align::CENTER);
  kit::MarkDecorative(*dot);
  entry->append(*dot);
  auto* text = Gtk::make_managed<Gtk::Label>(label);
  text->add_css_class("ur-caption");
  entry->append(*text);
  return entry;
}

// ---- the SDK earnings surface ------------------------------------------------
// Every call the points history, the wallet and the subnet layer make goes
// through these thin functions, so the page reads the same whichever host
// object answers: the Api (server-backed: epochs, the wallet setting, the
// head-spot estimate, the unauthenticated validate call) or the device (the
// SDK's sn state in THIS process: the gas key, the vault reads, the claim
// transaction). Callbacks may land on any thread; the page marshals them with
// PostToMain and drops them when its epoch moved.
namespace sn {

// The device (its gas key and vault client) exists once the tunnel has been
// started in this session; before that the subnet layer can read the wallet
// but cannot claim.
constexpr const char* kNoDevice = "no device";

bool ValidateSs58(const std::string& address) { return urnet::validateSs58(address); }

std::string ExplorerTxUrl(SdkHost& host, const std::string& txHash) {
  if (txHash.empty()) return {};
  std::string pattern;
  std::optional<urnet::SnChainSettings> settings;
  if (host.DeviceSteady()) settings = host.device().getSnChainSettings();
  if (!settings) settings = urnet::defaultSnChainSettings();
  if (settings) pattern = settings->explorer_tx_url;
  const size_t at = pattern.find("%s");
  if (pattern.empty() || at == std::string::npos) {
    return std::string(kExplorerTxUrlFallback) + txHash;
  }
  return pattern.substr(0, at) + txHash + pattern.substr(at + 2);
}

bool ClaimsAvailable(SdkHost& host) { return host.hasDevice(); }

// "code: detail" for a coded SnError (the page and the claim sheet map the
// stable codes to the store's words), else the transport error, else fallback.
std::string ErrorText(const std::optional<urnet::SnError>& error, const std::optional<std::string>& err,
                      const char* fallback) {
  if (error) {
    const std::string code = error->code.value_or(std::string());
    if (!code.empty()) return error->message.empty() ? code : code + ": " + error->message;
    if (!error->message.empty()) return error->message;
  }
  if (err && !err->empty()) return *err;
  return fallback;
}

using EpochsDone =
    std::function<void(std::optional<std::vector<AccountEpochRow>> epochs, std::string err)>;
void FetchEpochs(SdkHost& host, EpochsDone done) {
  host.api().accountEpochs([done](std::optional<urnet::AccountEpochsResult> result,
                                  std::optional<std::string> err) {
    if (err || !result || result->error) {
      done(std::nullopt, ErrorText(result ? result->error : std::nullopt, err, "no result"));
      return;
    }
    std::vector<AccountEpochRow> rows;
    if (result->epochs) {
      for (const auto& epoch : *result->epochs) {
        AccountEpochRow row;
        row.epoch = epoch.epoch;
        row.startMillis = epoch.start_millis;
        row.endMillis = epoch.end_millis;
        row.points = epoch.points;
        row.shareBps = epoch.share_bps;
        row.amountRao = epoch.amount_rao;
        rows.push_back(row);
      }
    }
    done(std::move(rows), std::string());
  });
}

SnWalletInfo ToWalletInfo(const urnet::SnWallet& wallet) {
  SnWalletInfo out;
  out.coldkeySs58 = wallet.coldkey_ss58;
  out.clientId = wallet.client_id.value_or(std::string());
  out.setAtMillis = wallet.set_at_millis;
  return out;
}

// The wallet that counts for THIS device: the one attached to its provider
// client, else the network-level one, and what the network's wallets allow
// (the sdk's SnGetWalletResult.Disconnectable and HasWallet over the same
// answer). ok=false is a transport/server failure; ok=true with no wallet is
// the definite answer "none attached".
using WalletDone = std::function<void(bool ok, std::optional<SnWalletInfo> wallet,
                                      SnWalletPayout payout, std::string err)>;
void FetchWallet(SdkHost& host, const std::string& clientId, WalletDone done) {
  host.api().snGetWallet([done, clientId](std::optional<urnet::SnGetWalletResult> result,
                                          std::optional<std::string> err) {
    if (err || !result || result->error) {
      done(false, std::nullopt, SnWalletPayout{},
           ErrorText(result ? result->error : std::nullopt, err, "no result"));
      return;
    }
    SnWalletPayout payout;
    payout.disconnectable = urnet::snWalletDisconnectable(result);
    payout.hasWallet = urnet::snWalletHasWallet(result);
    std::optional<SnWalletInfo> chosen;
    if (!clientId.empty() && result->wallets) {
      for (const auto& wallet : *result->wallets) {
        if (wallet.client_id.value_or(std::string()) == clientId && !wallet.coldkey_ss58.empty()) {
          chosen = ToWalletInfo(wallet);
          break;
        }
      }
    }
    if (!chosen && result->wallet && !result->wallet->coldkey_ss58.empty()) {
      chosen = ToWalletInfo(*result->wallet);
    }
    done(true, std::move(chosen), payout, std::string());
  });
}

// The vault's view of this network's epochs, read by the SDK in this process
// (eth_call + the published payout artifact), after the wallet cache is
// synced from the server so the scan starts at the wallet's first epoch.
// The claims come with the current epoch's schedule (the coordinator's policy)
// when the SDK could read it.
using ClaimsDone = std::function<void(std::optional<std::vector<SnClaimRow>> claims,
                                      int64_t totalClaimableRao, std::string err,
                                      std::optional<snpayout::EpochSchedule> schedule)>;
void FetchClaims(SdkHost& host, ClaimsDone done) {
  if (!host.DeviceSteady()) {
    done(std::nullopt, 0, kNoDevice, std::nullopt);
    return;
  }
  urnet::DeviceRemote& device = host.device();
  // The vault / coordinator addresses are not in any repo: the SDK's defaults
  // ship them EMPTY and SnClaims answers chain_not_configured until the chain
  // settings were synced from GET /sn/epoch once. Then the wallet cache (the
  // scan starts at the wallet's first epoch), then the vault read.
  device.syncSnChainSettings([&device, done](std::optional<urnet::SnEpochResult> epoch,
                                             std::optional<std::string> epochErr) {
    if (epochErr || !epoch) {
      g_message("earnings: sn chain settings sync failed: %s",
                logtext::WithoutAddresses(epochErr ? *epochErr : "(no result)").c_str());
    }
    device.syncSnWallet([&device, done](std::optional<urnet::SnGetWalletResult> synced,
                                        std::optional<std::string> syncErr) {
      (void)synced;
      (void)syncErr;  // a stale cache still scans; the server answer is best effort
      device.snClaims([done](std::optional<urnet::SnClaimsResult> result,
                             std::optional<std::string> err) {
      if (err || !result || result->error) {
        done(std::nullopt, 0, ErrorText(result ? result->error : std::nullopt, err, "no result"),
             std::nullopt);
        return;
      }
      std::vector<SnClaimRow> rows;
      if (result->claims) {
        for (const auto& claim : *result->claims) {
          SnClaimRow row;
          row.epoch = claim.epoch;
          row.shareBps = claim.share_bps;
          row.amountRao = claim.amount_rao;
          row.status = claim.status;
          row.claimOpenBlock = claim.claim_open_block;
          row.expiryBlock = claim.expiry_block;
          row.txHash = claim.tx_hash.value_or(std::string());
          row.message = claim.message.value_or(std::string());
          rows.push_back(row);
        }
      }
      std::optional<snpayout::EpochSchedule> schedule;
      if (result->schedule) {
        snpayout::EpochSchedule s;
        s.epoch = result->schedule->epoch;
        s.endMillis = result->schedule->end_millis;
        s.claimOpenMillis = result->schedule->claim_open_millis;
        s.expiryMillis = result->schedule->expiry_millis;
        s.epochBlocks = result->schedule->epoch_blocks;
        schedule = s;
      }
      done(std::move(rows), result->total_claimable_rao, std::string(), schedule);
      });
    });
  });
}

using GasDone = std::function<void(std::optional<SnGasInfo> gas, std::string err)>;
void FetchGas(SdkHost& host, GasDone done) {
  if (!host.DeviceSteady()) {
    done(std::nullopt, kNoDevice);
    return;
  }
  urnet::DeviceRemote& device = host.device();
  auto key = device.getSnGasKey();  // creates the key on first use
  if (!key || key->address.empty()) {
    done(std::nullopt, "no gas key");
    return;
  }
  SnGasInfo gas;
  gas.address = key->address;
  gas.mirrorSs58 = key->mirror_ss58;
  device.snGasBalance([done, gas](std::optional<urnet::SnGasBalanceResult> result,
                                  std::optional<std::string> err) mutable {
    if (!err && result && !result->error) {
      gas.balanceKnown = true;
      gas.tao = result->tao;
    }
    // the key is still useful without a balance: the mirror address funds it
    done(std::move(gas), err.value_or(std::string()));
  });
}

// POST /sn/wallet/validate — unauthenticated; the address goes nowhere else.
using CheckDone = std::function<void(std::optional<SnWalletCheck> check, std::string err)>;
void CheckWallet(SdkHost& host, const std::string& address, CheckDone done) {
  host.api().snValidateWallet(
      address, [done](std::optional<urnet::SnValidateWalletResult> result,
                      std::optional<std::string> err) {
        if (err || !result || result->error) {
          done(std::nullopt, ErrorText(result ? result->error : std::nullopt, err, "no result"));
          return;
        }
        SnWalletCheck check;
        check.validSyntax = result->valid_syntax;
        check.existsOnChain = result->exists_on_chain;
        check.banned = result->banned;
        check.message = result->message.value_or(std::string());
        done(std::move(check), std::string());
      });
}

// Attach the coldkey: through the device when one is bound (the SDK sets it
// with this device's client id, then caches and notifies), else the plain
// network-level set through the Api.
using SetWalletDone = std::function<void(bool ok, std::string err)>;
void SetWallet(SdkHost& host, const std::string& address, const std::string& clientId,
               const std::string& signature, const std::string& message, SetWalletDone done) {
  if (host.DeviceSteady() && !clientId.empty()) {
    host.device().connectSnWallet(
        address, signature, message,
        [done](std::optional<urnet::SnConnectWalletResult> result,
               std::optional<std::string> err) {
          if (err || !result || result->error) {
            done(false, ErrorText(result ? result->error : std::nullopt, err, "no result"));
            return;
          }
          done(true, std::string());
        });
    return;
  }
  urnet::SnSetWalletArgs args;
  args.coldkey_ss58 = address;
  if (!clientId.empty()) args.client_id = clientId;
  args.signature = signature;
  args.message = message;
  host.api().snSetWallet(args, [done](std::optional<urnet::SnSetWalletResult> result,
                                      std::optional<std::string> err) {
    if (err || !result || result->error) {
      std::string detail = err.value_or(std::string());
      if (detail.empty() && result && result->error) {
        // "code: message" for a coded refusal, as ErrorText reads the device's
        const std::string code = result->error->code.value_or(std::string());
        detail = code.empty() ? result->error->message : code + ": " + result->error->message;
      }
      done(false, detail.empty() ? std::string("no result") : detail);
      return;
    }
    done(true, std::string());
  });
}

struct ClaimEvents {
  std::function<void(int64_t epoch, std::string txHash)> sent;
  std::function<void(int64_t epoch, std::string txHash, int64_t amountRao)> confirmed;
  std::function<void(int64_t epoch, std::string message)> failed;
  std::function<void()> done;
};
// The claim itself: the SDK builds claim(epoch, noId, coldkey, shareBps, proof),
// signs with the gas key and sends it to the vault; the events arrive as the
// receipts do.
void Claim(SdkHost& host, const std::vector<int64_t>& epochs, ClaimEvents events) {
  if (!host.DeviceSteady()) {
    for (const int64_t epoch : epochs) {
      if (events.failed) events.failed(epoch, kNoDevice);
    }
    if (events.done) events.done();
    return;
  }
  urnet::SnClaimCallback callback;
  callback.sent = events.sent;
  callback.confirmed = events.confirmed;
  callback.failed = events.failed;
  callback.done = events.done;
  host.device().snClaim(urnet::Int64List(epochs.begin(), epochs.end()), callback);
}

// Settlement v2: the coldkey's accounts, read by the SDK in this process from
// the operator's ledger (GET /sn/ledger/account) once the wallet cache is
// synced, as for the v1 claims: the read is the cached coldkey's. The chain
// settings say whether the release configures v2 claims: the v2 vault's
// address, which the release pins and no server sets. Any failure is the
// ledger unavailable: the page shows no balance rather than a zero. Each
// account comes with its pool's kind (the operator's pool, or its capture the
// flag pool), and an answer may leave out a pool the server could not read
// just now (the SDK asks with partial=true): that pool is unavailable, and the
// other accounts are read as usual.
using LedgerDone = std::function<void(std::optional<std::vector<snledger::Account>> accounts,
                                      std::vector<snledger::UnavailablePool> unavailable,
                                      bool claimConfigured, std::string err)>;
void FetchLedger(SdkHost& host, LedgerDone done) {
  if (!host.DeviceSteady()) {
    done(std::nullopt, {}, false, kNoDevice);
    return;
  }
  urnet::DeviceRemote& device = host.device();
  device.syncSnWallet([&device, done](std::optional<urnet::SnGetWalletResult> synced,
                                      std::optional<std::string> syncErr) {
    (void)synced;
    (void)syncErr;  // a stale cache still reads
    device.snLedgerAccounts([&device, done](std::optional<urnet::SnLedgerAccountsResult> result,
                                            std::optional<std::string> err) {
      const std::optional<urnet::SnChainSettings> settings = device.getSnChainSettings();
      const bool configured = settings && !settings->vault2_address.empty();
      // a result without its list is as unreadable as an error: never a zero
      if (err || !result || result->error || !result->accounts) {
        done(std::nullopt, {}, configured,
             ErrorText(result ? result->error : std::nullopt, err, "no accounts"));
        return;
      }
      std::vector<snledger::Account> accounts;
      for (const auto& account : *result->accounts) {
        snledger::Account row;
        row.vault = account.vault;
        row.noId = account.no_id;
        row.kind = account.kind;
        row.index = account.index;
        row.finalizedRao = account.finalized_rao;
        row.claimableRao = account.claimable_rao;
        row.paidRao = account.paid_rao;
        row.pending = account.pending;
        row.pendingRao = account.pending_rao;
        accounts.push_back(row);
      }
      done(std::move(accounts), UnavailablePoolsOf(result->unavailable_pools), configured,
           std::string());
    });
  });
}

// The v2 claim: the SDK claims every finalized v2 account of the coldkey whose
// claimable it verified against the v2 vault, its pool's and its capture the
// flag account alike, signed with the gas key: one transaction for one account,
// one STClaimBatcher transaction for two or more. It reports each account as
// the receipts arrive (every account of a batch with the batch's transaction),
// then Done.
void LedgerClaim(SdkHost& host, urnet::SnLedgerClaimCallback callback) {
  if (!host.DeviceSteady()) {
    if (callback.done) callback.done();
    return;
  }
  host.device().snLedgerClaim(std::move(callback));
}

// URnetwork's claim relay (sdk sn_claim_relay.go), through the device like the
// claims: what it says of the network's settlement v2 balance, and Claim now.
// The status carries its own error (the balances unavailable, never zero); a
// call that could not run answers nullopt, as with no device yet.
using ClaimStatusDone = std::function<void(std::optional<urnet::SnClaimStatusResult> status)>;
void FetchClaimStatus(SdkHost& host, ClaimStatusDone done) {
  if (!host.DeviceSteady()) {
    done(std::nullopt);
    return;
  }
  host.device().snClaimStatus([done](std::optional<urnet::SnClaimStatusResult> result,
                                     std::optional<std::string> err) {
    if (err || !result) {
      done(std::nullopt);
      return;
    }
    done(std::move(result));
  });
}

using ClaimNowDone = std::function<void(ClaimNowOutcome outcome)>;
void ClaimNow(SdkHost& host, const std::string& coldkeySs58, ClaimNowDone done) {
  ClaimNowOutcome outcome;
  if (!host.DeviceSteady()) {
    outcome.kind = ClaimNowOutcome::Kind::Failed;
    outcome.message = kNoDevice;
    done(std::move(outcome));
    return;
  }
  host.device().snClaimNow(coldkeySs58, [done](std::optional<urnet::SnClaimNowResult> result,
                                               std::optional<std::string> err) {
    ClaimNowOutcome outcome;
    if (err || !result || result->error) {
      outcome.kind = ClaimNowOutcome::Kind::Failed;
      outcome.message = ErrorText(result ? result->error : std::nullopt, err, "no result");
      // the SnError's code, or the sdk's kind of a call that failed before
      // any answer, read here, on the sdk's thread
      outcome.code = result && result->error ? result->error->code.value_or(std::string())
                                             : ApiFailureOf(err).kind;
      outcome.detail = result && result->error ? result->error->message
                       : err                   ? *err
                                               : std::string("no result");
    } else if (result->requested) {
      outcome.kind = ClaimNowOutcome::Kind::Requested;
    } else {
      outcome.kind = ClaimNowOutcome::Kind::Refused;
      outcome.reason = result->reason.value_or(std::string());
      outcome.nextAtMillis = result->next_at_millis.value_or(0);
    }
    done(std::move(outcome));
  });
}

// The capture the flag wins whose awards are not claimed yet (GET
// /sn/ctf/client, read by the SDK in the daemon with the network's credential,
// and with the device's client token when that read fails, as ur.io reads
// them; no answer of the route signs anyone out): each the role that won one
// of a country's slots in an epoch's auction, and the country, newest first,
// of all of the network's clients, or of this client alone when the answer is
// the client token's (its ClientId set). nullopt for a read that failed
// (ctf_unavailable among others), an answer that could not be read, or no read
// at all (no steady device to ask): never "no wins", so the lines the last
// answer drew stay (snledger::WinsLines, where a network's answer also beats a
// client's).
using CtfWinsDone = std::function<void(std::optional<snledger::WinsAnswer> answer)>;
void FetchCtfWins(SdkHost& host, CtfWinsDone done) {
  if (!host.DeviceSteady()) {
    done(std::nullopt);
    return;
  }
  host.device().snCtfClient([done](std::optional<urnet::SnCtfClientResult> result,
                                   std::optional<std::string> err) {
    if (err || !result || result->error || !result->unclaimed_wins) {
      done(std::nullopt);
      return;
    }
    snledger::WinsAnswer answer;
    // "" for the network's answer, the client's id for the client token's
    answer.clientId = result->client_id;
    for (const urnet::SnCtfWin& unclaimed : *result->unclaimed_wins) {
      snledger::Win win;
      win.role = unclaimed.role;
      win.country = unclaimed.country;
      win.epoch = unclaimed.epoch;
      win.claimState = unclaimed.claim_state;
      answer.wins.push_back(std::move(win));
    }
    done(std::move(answer));
  });
}

// The network payout consent (NetworkConsent.hpp, CONSENT.md §9): the Api's
// three consent calls, which send the network credential (the challenge and the
// submit refuse "network_owner_only: ..." without one). Every error keeps the
// SDK's "code: message" form, a refused submit's code included, so the flow
// reads network_owner_only, challenge_expired and signature_mismatch.
using ConsentStatusDone =
    std::function<void(std::optional<consent::Status> status, std::string err)>;
void FetchConsentStatus(SdkHost& host, ConsentStatusDone done) {
  host.api().snNetworkConsentStatus([done](std::optional<urnet::SnNetworkConsentStatus> result,
                                           std::optional<std::string> err) {
    if (err || !result) {
      done(std::nullopt, err.value_or(std::string("no status")));
      return;
    }
    consent::Status status;
    status.active = result->active;
    status.coldkeySs58 = result->coldkey_ss58;
    status.fromEpoch = result->from_epoch;
    status.throughEpoch = result->through_epoch;
    done(std::move(status), std::string());
  });
}

using ConsentChallengeDone =
    std::function<void(std::optional<consent::Challenge> challenge, std::string err)>;
void RequestConsentChallenge(SdkHost& host, const std::string& coldkeySs58,
                             ConsentChallengeDone done) {
  host.api().snNetworkConsentChallenge(
      coldkeySs58, [done](std::optional<urnet::SnNetworkConsentChallengeResult> result,
                          std::optional<std::string> err) {
        if (err || !result || result->message.empty()) {
          done(std::nullopt, err.value_or(std::string("no challenge")));
          return;
        }
        consent::Challenge challenge;
        challenge.message = result->message;
        challenge.coldkeySs58 = result->coldkey_ss58;
        challenge.fromEpoch = result->from_epoch;
        challenge.throughEpoch = result->through_epoch;
        challenge.expiresAt = result->expires_at;
        done(std::move(challenge), std::string());
      });
}

// The challenge back as the SDK's own, every field as it came, for the
// consent session.
urnet::SnNetworkConsentChallengeResult ToSdkChallenge(const consent::Challenge& challenge) {
  urnet::SnNetworkConsentChallengeResult result;
  result.message = challenge.message;
  result.coldkey_ss58 = challenge.coldkeySs58;
  result.from_epoch = challenge.fromEpoch;
  result.through_epoch = challenge.throughEpoch;
  result.expires_at = challenge.expiresAt;
  return result;
}

using ConsentSubmitDone = std::function<void(bool ok, std::string err)>;
void SubmitConsent(SdkHost& host, const std::string& coldkeySs58, const std::string& message,
                   const std::string& signature, ConsentSubmitDone done) {
  host.api().snNetworkConsentSubmit(
      coldkeySs58, message, signature,
      [done](std::optional<urnet::SnSetWalletResult> result, std::optional<std::string> err) {
        if (err || !result || result->error) {
          std::string detail = err.value_or(std::string());
          if (detail.empty() && result && result->error) {
            // signature_mismatch: a signature that does not verify for the coldkey
            const std::string code = result->error->code.value_or(std::string());
            detail = code.empty() ? result->error->message : code + ": " + result->error->message;
          }
          done(false, detail.empty() ? std::string("no result") : detail);
          return;
        }
        done(true, std::string());
      });
}

}  // namespace sn

// The claim dialogs' gas key and, when it cannot pay a claim, the top-up: the
// address to send about `suggestedTao` TAO to, with Copy. The panel is rebuilt
// with its button, so a pending "Copied!" reset goes with the old one.
void BuildGasPanel(Gtk::Box& panel, Gtk::Window& sheet, const std::optional<SnGasInfo>& gas,
                   bool needsGas, double suggestedTao, sigc::connection& copiedReset) {
  copiedReset.disconnect();
  RemoveAllChildren(panel);
  auto* keyLine = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  auto* key = MakeSizedLabel(T_("gas_key", "Gas key"), 12, "ur-caption");
  key->set_hexpand(true);
  keyLine->append(*key);
  Glib::ustring value = "-";
  if (gas) {
    value = ShortHex(gas->address);
    if (gas->balanceKnown) {
      value += Glib::ustring(" · ") +
               Format(T_("tao_amount_linux", "{} TAO"), FormatTao(gas->tao));
    }
  }
  auto* valueLabel = MakeSizedLabel(value, 13, "ur-value");
  valueLabel->set_wrap(false);
  if (gas) valueLabel->set_tooltip_text(gas->address);
  keyLine->append(*valueLabel);
  panel.append(*keyLine);

  if (!needsGas) return;
  // the needs-gas state: the mirror address is what the user must fund
  auto* box = MakeGoldTile();
  box->append(*MakeGoldLabel(T_("add_tao_for_gas", "Add TAO for gas"), 14));
  const std::string mirror = gas ? gas->mirrorSs58 : std::string();
  box->append(*MakeWrappedNote(
      Format(T_("send_tao_to_mirror", "Send about {0} TAO to {1} to cover gas."),
             FormatTao(suggestedTao), mirror.empty() ? std::string("-") : mirror),
      "ur-key"));
  if (!mirror.empty()) {
    auto* copy = Gtk::make_managed<Gtk::Button>(T_("copy", "Copy"));
    copy->add_css_class("flat");
    copy->set_halign(Gtk::Align::START);
    copy->signal_clicked().connect([&sheet, &copiedReset, copy, mirror] {
      sheet.get_clipboard()->set_text(mirror);
      copy->set_label(T_("copied", "Copied!"));
      copiedReset.disconnect();
      copiedReset = Glib::signal_timeout().connect(
          [copy]() -> bool {
            copy->set_label(T_("copy", "Copy"));
            return false;
          },
          kCopiedResetMs);
    });
    box->append(*copy);
  }
  panel.append(*box);
}

}  // namespace

namespace {

// The claims of `epochs` among `claims`: a v1 claim's own rows.
std::vector<SnClaimRow> ClaimRowsOf(const std::vector<SnClaimRow>& claims, const std::vector<int64_t>& epochs) {
  std::vector<SnClaimRow> out;
  for (const SnClaimRow& claim : claims) {
    if (std::find(epochs.begin(), epochs.end(), claim.epoch) != epochs.end()) out.push_back(claim);
  }
  return out;
}

}  // namespace

// ---- ClaimAlphaSheet ---------------------------------------------------------
// The claim dialog. It OPENS AND READS with no session (the preview harness
// needs that); the one action is the claim, which the page gates. Every
// failure renders ON THE SHEET: a snackbar behind a modal is unreadable.
//
// States: claimable (the button carries the total) / needs gas (the gas key's
// mirror address with the suggested top-up, the button disabled) / sending /
// sent (the tx hash is the explorer link) / claimed / expired / failed.
class ClaimAlphaSheet : public Gtk::Window {
 public:
  ClaimAlphaSheet(Gtk::Window& parent, std::string coldkey, std::vector<SnClaimRow> claims,
                  std::optional<SnGasInfo> gas, bool claimsAvailable);
  ~ClaimAlphaSheet() override;

  std::function<void(std::vector<int64_t> epochs)> on_claim;  // page: StartClaim
  std::function<void(const std::string& url)> on_open_link;
  std::function<std::string(const std::string& txHash)> explorer_url;  // page: the chain settings

  // page: Claim waits, while a v2 claim is in flight or the claims are read
  // again after a claim's end (the page redraws the sheet as either ends)
  std::function<bool()> claim_held;

  // the claims of `epochs` as this sheet lists them: what its press claims
  std::vector<SnClaimRow> ClaimsOf(const std::vector<int64_t>& epochs) const;
  void SetGas(std::optional<SnGasInfo> gas);
  // the page's state moved (a claim of the other kind ended): draw again
  void Redraw();
  void OnSending(const std::vector<int64_t>& epochs);
  void OnSent(int64_t epoch, const std::string& txHash);
  void OnConfirmed(int64_t epoch, const std::string& txHash, int64_t amountRao);
  void OnFailed(int64_t epoch, const std::string& message);
  void OnDone();
  void ShowError(const Glib::ustring& message);

 private:
  // NoPayout: the SDK's not-finalized, an epoch the vault finalized with nothing to claim
  enum class Phase {
    Open, Claimable, Sending, Sent, Confirmed, Failed, Expired, Claimed, NoPayout
  };
  struct Row {
    SnClaimRow claim;
    Phase phase = Phase::Open;
    std::string txHash;
    Glib::ustring message;
  };
  static Phase PhaseForStatus(const std::string& status);
  Row* FindRow(int64_t epoch);
  std::vector<int64_t> ClaimableEpochs() const;
  int64_t ClaimableRao() const;
  bool NeedsGas() const;
  void RebuildRows();
  void RebuildGas();
  void RebuildAction();
  void OnClaimPressed();

  std::string coldkey_;
  std::vector<Row> rows_;
  std::optional<SnGasInfo> gas_;
  bool claimsAvailable_ = false;
  bool busy_ = false;
  // its claim ended (its Done, or the page's give-up): the sheet shows the
  // outcome and offers no Claim from its rows, which are the read from before
  // the claim; what is left is claimed from a sheet opened again, on the read
  // since (owner, 2026-11-12, as Apple's sheets end in Done)
  bool ended_ = false;
  // what the claim in flight is moving: the epochs it sends and their amount,
  // the figure while it runs (every app, 2026-11-12)
  int64_t movingRao_ = 0;
  size_t movingCount_ = 0;
  bool gasFailure_ = false;  // a claim came back "needs gas"
  sigc::connection copiedReset_;
  Gtk::Label* totalValue_ = nullptr;
  Gtk::Label* totalCaption_ = nullptr;
  Gtk::Box* rowsPanel_ = nullptr;
  Gtk::Label* openNote_ = nullptr;
  Gtk::Box* gasPanel_ = nullptr;
  Gtk::Label* errorText_ = nullptr;
  Gtk::Button* claimButton_ = nullptr;
  Gtk::Button* closeButton_ = nullptr;
};

ClaimAlphaSheet::ClaimAlphaSheet(Gtk::Window& parent, std::string coldkey,
                                 std::vector<SnClaimRow> claims, std::optional<SnGasInfo> gas,
                                 bool claimsAvailable)
    : coldkey_(std::move(coldkey)), gas_(std::move(gas)), claimsAvailable_(claimsAvailable) {
  set_transient_for(parent);
  set_modal(true);
  set_title(T_("claim_alpha_title", "Claim SN25α"));
  set_default_size(kSheetMinWidth, -1);
  add_css_class("ur-sheet");

  for (auto& claim : claims) {
    Row row;
    row.claim = claim;
    row.phase = PhaseForStatus(claim.status);
    row.txHash = claim.txHash;
    if (row.phase == Phase::Open || row.phase == Phase::Expired) row.message = claim.message;
    rows_.push_back(std::move(row));
  }
  std::stable_sort(rows_.begin(), rows_.end(),
                   [](const Row& a, const Row& b) { return a.claim.epoch > b.claim.epoch; });

  auto* column = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  column->set_margin(24);
  column->set_size_request(kSheetMinWidth, -1);

  // 1. the total, in gold, over the epoch count
  totalValue_ = MakeGoldLabel({}, 36, /*condensed=*/true);
  column->append(*totalValue_);
  totalCaption_ = MakeSizedLabel({}, 12, "ur-caption");
  column->append(*totalCaption_);

  // 2. one row per epoch
  rowsPanel_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  rowsPanel_->set_margin_top(8);
  column->append(*rowsPanel_);
  openNote_ = MakeSizedLabel(
      T_("claims_open_after_finalization",
         "Each epoch's claims open after its payout list is finalized and stay open until "
         "they expire."),
      12, "ur-caption");
  column->append(*openNote_);

  column->append(*kit::MakeDivider());

  // 3. where it lands and what pays for it
  auto* to = MakeSizedLabel(Format(T_("claim_to_address_linux", "To {}"), ShortSs58(coldkey_)),
                            13, "ur-value");
  to->set_tooltip_text(coldkey_);
  column->append(*to);
  gasPanel_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  column->append(*gasPanel_);

  errorText_ = MakeSizedLabel({}, 12, "ur-danger-text");
  errorText_->set_visible(false);
  column->append(*errorText_);

  column->append(*kit::MakeDivider());

  // 4. the action and the plain statement of what it does
  claimButton_ = MakeGoldButton({});
  claimButton_->signal_clicked().connect([this] { OnClaimPressed(); });
  column->append(*claimButton_);
  column->append(*MakeSizedLabel(
      T_("claim_sends_from_device",
         "Your device sends the claim to the vault contract. Gas is paid in TAO from your "
         "gas key. Alpha lands on your coldkey."),
      12, "ur-caption"));

  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_propagate_natural_height(true);
  scroller->set_max_content_height(kClaimSheetMaxHeight);
  scroller->set_child(*column);

  auto* root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  root->append(*scroller);
  closeButton_ = Gtk::make_managed<Gtk::Button>(T_("close", "Close"));
  closeButton_->set_halign(Gtk::Align::END);
  closeButton_->set_margin(16);
  closeButton_->signal_clicked().connect([this] { set_visible(false); });
  root->append(*closeButton_);
  set_child(*root);

  RebuildRows();
  RebuildGas();
  RebuildAction();
  if (!claimsAvailable_) {
    ShowError(T_("claim_unavailable_linux", "Claiming is not available on this device yet."));
  }
}

ClaimAlphaSheet::~ClaimAlphaSheet() { copiedReset_.disconnect(); }

ClaimAlphaSheet::Phase ClaimAlphaSheet::PhaseForStatus(const std::string& status) {
  switch (snpayout::ClaimStatusWordFor(status)) {
    case snpayout::ClaimStatusWord::Unclaimed:
      return Phase::Claimable;
    case snpayout::ClaimStatusWord::Claimed:
      return Phase::Claimed;
    case snpayout::ClaimStatusWord::Expired:
      return Phase::Expired;
    case snpayout::ClaimStatusWord::NoPayoutPublished:
      return Phase::NoPayout;
    case snpayout::ClaimStatusWord::Pending:
      break;
  }
  return Phase::Open;
}

ClaimAlphaSheet::Row* ClaimAlphaSheet::FindRow(int64_t epoch) {
  for (auto& row : rows_) {
    if (row.claim.epoch == epoch) return &row;
  }
  return nullptr;
}

std::vector<int64_t> ClaimAlphaSheet::ClaimableEpochs() const {
  std::vector<int64_t> out;
  for (const auto& row : rows_) {
    // a failed claim is left unclaimed, as the figure counts it after the
    // claim; this sheet claims none of it again (ended_)
    if (row.phase == Phase::Claimable || row.phase == Phase::Failed) out.push_back(row.claim.epoch);
  }
  return out;
}

int64_t ClaimAlphaSheet::ClaimableRao() const {
  int64_t total = 0;
  for (const auto& row : rows_) {
    if (row.phase == Phase::Claimable || row.phase == Phase::Failed) total += row.claim.amountRao;
  }
  return total;
}

// The sdk's rule (owner, 2026-12-08: "Hold only if one claim can't be paid"):
// a claim came back needs_gas, or a known balance pays for no claim; a balance
// that could not be read holds nothing, and the sdk's preflight decides.
bool ClaimAlphaSheet::NeedsGas() const {
  return urnet::snClaimNeedsGas(gasFailure_, gas_ && gas_->balanceKnown, gas_ ? gas_->tao : 0.0);
}

void ClaimAlphaSheet::RebuildRows() {
  RemoveAllChildren(*rowsPanel_);
  bool anyOpen = false;
  for (const auto& row : rows_) {
    if (row.phase == Phase::Open) anyOpen = true;
    auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
    line->set_margin_top(8);
    line->set_margin_bottom(8);
    auto* left = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    left->set_hexpand(true);
    left->append(*MakeSizedLabel(
        Glib::ustring(Format(T_("epoch_row_title", "Epoch {}"), row.claim.epoch)) + " · " +
            Format(T_("epoch_share_of_block", "{} of block"), FormatShareBps(row.claim.shareBps)),
        13, "ur-value"));
    if (!row.message.empty()) {
      left->append(*MakeSizedLabel(row.message, 12,
                                   row.phase == Phase::Failed ? "ur-danger-text" : "ur-caption"));
    }
    if (!row.txHash.empty()) {
      const std::string url = explorer_url ? explorer_url(row.txHash) : std::string();
      if (!url.empty() && g_uri_is_valid(url.c_str(), G_URI_FLAGS_NONE, nullptr)) {
        auto* link = MakeLinkLabel(ShortHex(row.txHash), url, on_open_link);
        link->add_css_class("ur-caption");
        left->append(*link);
      } else {
        auto* hash = MakeSizedLabel(ShortHex(row.txHash), 12, "ur-caption");
        hash->set_tooltip_text(row.txHash);
        left->append(*hash);
      }
    }
    line->append(*left);
    auto* amount = MakeSizedLabel(FormatAlphaRao(row.claim.amountRao), 13, "ur-value");
    amount->set_valign(Gtk::Align::CENTER);
    amount->set_wrap(false);
    line->append(*amount);
    Glib::ustring chipText;
    const char* chipClass = nullptr;
    switch (row.phase) {
      case Phase::Open:
        chipText = T_("pending_data_key", "Pending");
        break;
      case Phase::Claimable:
        chipText = T_("unclaimed", "Unclaimed");
        break;
      case Phase::NoPayout:
        chipText = T_("sn_status_not_finalized", "No payout published");
        break;
      case Phase::Sending:
        chipText = T_("claim_sending_linux", "Sending…");
        break;
      case Phase::Sent:
        chipText = T_("claim_sent", "Sent");
        break;
      case Phase::Confirmed:
      case Phase::Claimed:
        chipText = T_("claim_confirmed", "Claimed");
        chipClass = "ur-value-on";
        break;
      case Phase::Failed:
        chipText = T_("claim_failed", "Failed");
        chipClass = "ur-danger-text";
        break;
      case Phase::Expired:
        chipText = T_("claim_expired", "Expired");
        break;
    }
    auto* chip = MakeStatusChip(chipText);
    if (chipClass != nullptr) chip->add_css_class(chipClass);
    line->append(*chip);
    rowsPanel_->append(*line);
  }
  openNote_->set_visible(anyOpen);
  // the figure: while a claim runs, what it is moving, the epochs it sends, as
  // Claim named them (every app, 2026-11-12), never a zero; between claims,
  // what Claim would claim, and none while an epoch the claim sent has no
  // outcome yet (its watchdog gave up): never a 0 for what may still land
  bool unsettled = false;
  for (const auto& row : rows_) {
    if (row.phase == Phase::Sending || row.phase == Phase::Sent) unsettled = true;
  }
  const int64_t figure = busy_ ? movingRao_ : ClaimableRao();
  const bool shown = busy_ ? 0 < movingRao_ : !unsettled;
  totalValue_->set_visible(shown);
  totalCaption_->set_visible(shown);
  totalValue_->set_markup("<span foreground='" + HexForMarkup(kProGold) + "' size='" +
                          std::to_string(24 * PANGO_SCALE) + "'>" +
                          Glib::Markup::escape_text(FormatAlphaRao(figure)) + "</span>");
  const size_t count = busy_ ? movingCount_ : ClaimableEpochs().size();
  totalCaption_->set_text(
      Format(T_("claim_across_epochs", "Claimable epochs: {}"), static_cast<int64_t>(count)));
}

void ClaimAlphaSheet::RebuildGas() {
  // the sdk's top-up: one claim's gas for each epoch still to send
  BuildGasPanel(*gasPanel_, *this, gas_, NeedsGas(),
                urnet::snClaimGasTopUpTao(static_cast<int64_t>(ClaimableEpochs().size())),
                copiedReset_);
}

void ClaimAlphaSheet::RebuildAction() {
  // what a press of this sheet claims: nothing once its claim ended
  const int64_t rao = ended_ ? 0 : ClaimableRao();
  // with nothing Claim would claim (a claim out or ended, or nothing left) it
  // names no amount, never "Claim 0"
  claimButton_->set_label(0 < rao ? Glib::ustring(Format(T_("claim_amount_button", "Claim {}"),
                                                         FormatAlphaRao(rao)))
                                  : Glib::ustring(T_("claim", "Claim")));
  claimButton_->set_sensitive(claimsAvailable_ && !busy_ && rao > 0 && !NeedsGas() &&
                              !(claim_held && claim_held()));
  bool anyConfirmed = false;
  for (const auto& row : rows_) {
    if (row.phase == Phase::Confirmed) anyConfirmed = true;
  }
  closeButton_->set_label(anyConfirmed && !busy_ ? T_("done", "Done") : T_("close", "Close"));
}

void ClaimAlphaSheet::OnClaimPressed() {
  if (busy_ || ended_) return;
  const std::vector<int64_t> epochs = ClaimableEpochs();
  if (epochs.empty()) return;
  ShowError({});
  if (!on_claim) {
    ShowError(T_("something_went_wrong", "Something went wrong."));
    return;
  }
  on_claim(epochs);
}

std::vector<SnClaimRow> ClaimAlphaSheet::ClaimsOf(const std::vector<int64_t>& epochs) const {
  std::vector<SnClaimRow> out;
  for (const auto& row : rows_) {
    if (std::find(epochs.begin(), epochs.end(), row.claim.epoch) != epochs.end()) out.push_back(row.claim);
  }
  return out;
}

void ClaimAlphaSheet::SetGas(std::optional<SnGasInfo> gas) {
  gas_ = std::move(gas);
  RebuildRows();  // the explorer resolver may have been wired after construction
  RebuildGas();
  RebuildAction();
}

void ClaimAlphaSheet::Redraw() {
  RebuildRows();
  RebuildGas();
  RebuildAction();
}

void ClaimAlphaSheet::OnSending(const std::vector<int64_t>& epochs) {
  busy_ = true;
  gasFailure_ = false;
  movingRao_ = 0;
  movingCount_ = 0;
  for (const int64_t epoch : epochs) {
    if (Row* row = FindRow(epoch)) {
      row->phase = Phase::Sending;
      row->message.clear();
      movingRao_ += row->claim.amountRao;
      ++movingCount_;
    }
  }
  RebuildRows();
  RebuildGas();
  RebuildAction();
}

void ClaimAlphaSheet::OnSent(int64_t epoch, const std::string& txHash) {
  if (Row* row = FindRow(epoch)) {
    row->phase = Phase::Sent;
    row->txHash = txHash;
  }
  RebuildRows();
}

void ClaimAlphaSheet::OnConfirmed(int64_t epoch, const std::string& txHash, int64_t amountRao) {
  if (Row* row = FindRow(epoch)) {
    row->phase = Phase::Confirmed;
    if (!txHash.empty()) row->txHash = txHash;
    if (amountRao > 0) row->claim.amountRao = amountRao;
  }
  RebuildRows();
  RebuildAction();
}

void ClaimAlphaSheet::OnFailed(int64_t epoch, const std::string& message) {
  // the SDK's messages start with one of its stable codes ("code: detail")
  const std::string code = SnErrorCode(message);
  const std::string lower = Lowercase(message);
  Row* row = FindRow(epoch);
  if (row != nullptr) {
    row->phase = Phase::Failed;
    if (code == "needs_gas" || (code.empty() && lower.find("gas") != std::string::npos)) {
      gasFailure_ = true;
      row->message = T_("add_tao_for_gas", "Add TAO for gas");
    } else if (code == "claims_for_epoch_expired" ||
               (code.empty() && lower.find("expired") != std::string::npos)) {
      row->phase = Phase::Expired;
      row->message = Format(T_("claims_for_epoch_expired", "Claims for epoch {} have expired."),
                            epoch);
    } else if (code == "already_claimed") {
      row->phase = Phase::Confirmed;  // the chain already holds it: nothing to retry
      row->message.clear();
    } else if (code == "chain_rpc_unreachable" || code == "chain_rpc_error" ||
               (code.empty() && (lower.find("rpc") != std::string::npos ||
                                 lower.find("unreachable") != std::string::npos))) {
      row->message = T_("chain_rpc_unreachable", "The chain RPC is unreachable. Try again.");
    } else {
      row->message = SnErrorMessage(message, T_("claim_failed", "Failed"));
    }
  } else if (!message.empty()) {
    ShowError(SnErrorMessage(message, T_("something_went_wrong", "Something went wrong.")));
  }
  RebuildRows();
  RebuildGas();
  RebuildAction();
}

void ClaimAlphaSheet::OnDone() {
  busy_ = false;
  // The claim's outcome: the figure is what it left unclaimed, and Claim stays
  // off. A failed epoch may be a claim that landed (claim_failed after its
  // transaction went through), which a resend from a node behind its block
  // would revert; a sheet opened again lists the claims as read since.
  ended_ = true;
  RebuildRows();
  RebuildAction();
}

void ClaimAlphaSheet::ShowError(const Glib::ustring& message) {
  if (!errorText_) return;
  kit::SetTextOrCollapse(*errorText_, message);
}

// ---- LedgerClaimSheet --------------------------------------------------------
// The settlement v2 claim dialog, drawn like the v1 one: the total in gold, one
// row per account (its pool, the amount, the progress and, once sent, the
// transaction's explorer link), where the alpha lands, the gas key with the
// needs-gas top-up, and the one action, which claims every claimable account
// (SnLedgerClaim). What the rows say is snledger::ClaimProgress's: beside a
// capture the flag account, Capture the flag and Provider pool, and Claim both
// while the press claims both; a row below the claim minimum, alone or not; an
// account the gas key could not pay for, still claimable under the top-up; a
// pool that could not be read is a row of its own, without an amount. Like the
// v1 dialog it opens and reads with no session, and every failure renders ON
// THE SHEET.
class LedgerClaimSheet : public Gtk::Window {
 public:
  // `progress`: the rows the sheet draws, the page's. A sheet opened between
  // claims gets rows of the accounts as the page last read them; one opened
  // during a claim gets the claim in flight's (snledger::ClaimInFlight), which
  // the claim's answers move whatever the page loaded since.
  LedgerClaimSheet(Gtk::Window& parent, std::string coldkey,
                   std::shared_ptr<snledger::ClaimProgress> progress,
                   std::optional<SnGasInfo> gas, bool claimsAvailable);
  ~LedgerClaimSheet() override;

  std::function<void()> on_claim;  // page: StartLedgerClaim
  std::function<void(const std::string& url)> on_open_link;
  std::function<std::string(const std::string& txHash)> explorer_url;  // page: the chain settings
  // page: Claim waits, while a v1 claim is in flight or the accounts are read
  // again after a claim's end (the page redraws the sheet as either ends)
  std::function<bool()> claim_held;

  // the rows it draws, which the page's claim takes when Claim is pressed
  const std::shared_ptr<snledger::ClaimProgress>& Progress() const { return progress_; }
  void SetGas(std::optional<SnGasInfo> gas);
  // the page moved the rows: draw them again
  void Redraw();
  void ShowError(const Glib::ustring& message);

 private:
  bool NeedsGas() const;
  void Rebuild();

  std::string coldkey_;
  std::shared_ptr<snledger::ClaimProgress> progress_;
  std::optional<SnGasInfo> gas_;
  bool claimsAvailable_ = false;
  sigc::connection copiedReset_;
  Gtk::Label* totalValue_ = nullptr;
  Gtk::Box* rowsPanel_ = nullptr;
  Gtk::Box* gasPanel_ = nullptr;
  Gtk::Label* errorText_ = nullptr;
  Gtk::Button* claimButton_ = nullptr;
  Gtk::Button* closeButton_ = nullptr;
};

LedgerClaimSheet::LedgerClaimSheet(Gtk::Window& parent, std::string coldkey,
                                   std::shared_ptr<snledger::ClaimProgress> progress,
                                   std::optional<SnGasInfo> gas, bool claimsAvailable)
    : coldkey_(std::move(coldkey)),
      progress_(std::move(progress)),
      gas_(std::move(gas)),
      claimsAvailable_(claimsAvailable) {
  set_transient_for(parent);
  set_modal(true);
  set_title(T_("claim_alpha_title", "Claim SN25α"));
  set_default_size(kSheetMinWidth, -1);
  add_css_class("ur-sheet");

  auto* column = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  column->set_margin(24);
  column->set_size_request(kSheetMinWidth, -1);

  // 1. the total, in gold, over which settlement pays it
  totalValue_ = MakeGoldLabel({}, 36, /*condensed=*/true);
  column->append(*totalValue_);
  column->append(*MakeSizedLabel(T_("sn_ledger_title", "Settlement v2"), 12, "ur-caption"));

  // 2. one row per account
  rowsPanel_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  rowsPanel_->set_margin_top(8);
  column->append(*rowsPanel_);

  column->append(*kit::MakeDivider());

  // 3. where it lands and what pays for it
  auto* to = MakeSizedLabel(Format(T_("claim_to_address_linux", "To {}"), ShortSs58(coldkey_)),
                            13, "ur-value");
  to->set_tooltip_text(coldkey_);
  column->append(*to);
  gasPanel_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  column->append(*gasPanel_);

  errorText_ = MakeSizedLabel({}, 12, "ur-danger-text");
  errorText_->set_visible(false);
  column->append(*errorText_);

  column->append(*kit::MakeDivider());

  // 4. the action and the plain statement of what it does
  claimButton_ = MakeGoldButton({});
  claimButton_->signal_clicked().connect([this] {
    if (progress_->Busy() || progress_->Ended() || progress_->ClaimableRao() <= 0) return;
    ShowError({});
    if (!on_claim) {
      ShowError(T_("something_went_wrong", "Something went wrong."));
      return;
    }
    on_claim();
  });
  column->append(*claimButton_);
  column->append(*MakeSizedLabel(
      T_("claim_sends_from_device",
         "Your device sends the claim to the vault contract. Gas is paid in TAO from your "
         "gas key. Alpha lands on your coldkey."),
      12, "ur-caption"));

  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_propagate_natural_height(true);
  scroller->set_max_content_height(kClaimSheetMaxHeight);
  scroller->set_child(*column);

  auto* root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  root->append(*scroller);
  closeButton_ = Gtk::make_managed<Gtk::Button>(T_("close", "Close"));
  closeButton_->set_halign(Gtk::Align::END);
  closeButton_->set_margin(16);
  closeButton_->signal_clicked().connect([this] { set_visible(false); });
  root->append(*closeButton_);
  set_child(*root);

  Rebuild();
  if (!claimsAvailable_) {
    ShowError(T_("claim_unavailable_linux", "Claiming is not available on this device yet."));
  } else if (!progress_->FailureMessage().empty()) {
    // opened on a claim that failed about no account: why nothing moved
    ShowError(SnErrorMessage(progress_->FailureMessage(),
                             T_("something_went_wrong", "Something went wrong.")));
  }
}

LedgerClaimSheet::~LedgerClaimSheet() { copiedReset_.disconnect(); }

// The sdk's rule, as the v1 sheet's: a claim came back needs_gas, or a known
// balance pays for no claim.
bool LedgerClaimSheet::NeedsGas() const {
  return urnet::snClaimNeedsGas(progress_->NeedsGas(), gas_ && gas_->balanceKnown,
                                gas_ ? gas_->tao : 0.0);
}

void LedgerClaimSheet::Rebuild() {
  RemoveAllChildren(*rowsPanel_);
  for (const snledger::ClaimRow& row : progress_->Rows()) {
    auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
    line->set_margin_top(8);
    line->set_margin_bottom(8);
    auto* left = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    left->set_hexpand(true);
    left->append(*MakeSizedLabel(LedgerPoolName(progress_->NameOf(row), row.noId), 13, "ur-value"));
    if (row.phase == snledger::Phase::Failed) {
      // needs_gas reads "Add TAO for gas", with the top-up below
      left->append(*MakeSizedLabel(SnErrorMessage(row.message, T_("claim_failed", "Failed")), 12,
                                   "ur-danger-text"));
    }
    if (!row.txHash.empty()) {
      const std::string url = explorer_url ? explorer_url(row.txHash) : std::string();
      if (!url.empty() && g_uri_is_valid(url.c_str(), G_URI_FLAGS_NONE, nullptr)) {
        auto* link = MakeLinkLabel(ShortHex(row.txHash), url, on_open_link);
        link->add_css_class("ur-caption");
        left->append(*link);
      } else {
        auto* hash = MakeSizedLabel(ShortHex(row.txHash), 12, "ur-caption");
        hash->set_tooltip_text(row.txHash);
        left->append(*hash);
      }
    }
    line->append(*left);
    // a pool that could not be read has no amount, nor has an account the SDK
    // claims before its amount is known: never a zero
    if (row.phase != snledger::Phase::Unavailable && 0 < row.amountRao) {
      auto* amount = MakeSizedLabel(FormatAlphaRao(row.amountRao), 13, "ur-value");
      amount->set_valign(Gtk::Align::CENTER);
      amount->set_wrap(false);
      line->append(*amount);
    }
    Glib::ustring chipText;
    const char* chipClass = nullptr;
    switch (row.phase) {
      case snledger::Phase::Claimable:
        chipText = T_("unclaimed", "Unclaimed");
        break;
      case snledger::Phase::UnderFloor:
        chipText = T_("sn_ledger_pool_under_floor", "Below the claim minimum");
        break;
      case snledger::Phase::Unavailable:
        chipText = T_("sn_ledger_pool_unavailable", "Unavailable right now");
        break;
      case snledger::Phase::Sending:
        chipText = T_("claim_sending_linux", "Sending…");
        break;
      case snledger::Phase::Sent:
        chipText = T_("claim_sent", "Sent");
        break;
      case snledger::Phase::Claimed:
        chipText = T_("claim_confirmed", "Claimed");
        chipClass = "ur-value-on";
        break;
      case snledger::Phase::Failed:
        chipText = T_("claim_failed", "Failed");
        chipClass = "ur-danger-text";
        break;
    }
    auto* chip = MakeStatusChip(chipText);
    if (chipClass != nullptr) chip->add_css_class(chipClass);
    line->append(*chip);
    rowsPanel_->append(*line);
  }
  // what a press of these rows claims: nothing once their claim ended
  // (ClaimProgress::Ended). The sheet then shows the outcome, and Claim, naming
  // nothing, stays off: the rows are the read from before the claim, and what is
  // left is claimed from a sheet opened again, on the read since.
  const bool ended = progress_->Ended();
  const int64_t rao = ended ? 0 : progress_->ClaimableRao();
  // the figure, as on the other apps' sheets: while a press is out, what it is
  // moving, the amount Claim named; between presses, what a press claims (once
  // the claim ended, what it left), or a true zero once nothing is left; none
  // while the rows left are below the claim minimum, unavailable or of an
  // amount not known yet, which say what they are, never a zero
  // (snledger::ClaimProgress::Figure)
  const std::optional<int64_t> figure = progress_->Figure();
  totalValue_->set_visible(figure.has_value());
  if (figure) {
    totalValue_->set_markup("<span foreground='" + HexForMarkup(kProGold) + "' size='" +
                            std::to_string(24 * PANGO_SCALE) + "'>" +
                            Glib::Markup::escape_text(FormatAlphaRao(*figure)) + "</span>");
  }
  // the sdk's top-up: one claim's gas for each account a press claims, as a
  // gas key that cannot pay for their batch claims them one at a time
  BuildGasPanel(*gasPanel_, *this, gas_, NeedsGas(),
                urnet::snClaimGasTopUpTao(static_cast<int64_t>(progress_->ClaimCount())),
                copiedReset_);
  // the pool's account and the capture the flag account in one transaction;
  // with nothing a press claims, Claim names no amount, never "Claim 0"
  claimButton_->set_label(progress_->ClaimsBoth() && !ended
                              ? Glib::ustring(T_("sn_ledger_claim_both", "Claim both"))
                          : 0 < rao ? Glib::ustring(Format(T_("claim_amount_button", "Claim {}"),
                                                           FormatAlphaRao(rao)))
                                    : Glib::ustring(T_("claim", "Claim")));
  claimButton_->set_sensitive(claimsAvailable_ && !progress_->Busy() && rao > 0 && !NeedsGas() &&
                              !(claim_held && claim_held()));
  closeButton_->set_label(progress_->AnyClaimed() && !progress_->Busy() ? T_("done", "Done")
                                                                         : T_("close", "Close"));
}

void LedgerClaimSheet::SetGas(std::optional<SnGasInfo> gas) {
  gas_ = std::move(gas);
  Rebuild();
}

void LedgerClaimSheet::Redraw() { Rebuild(); }

void LedgerClaimSheet::ShowError(const Glib::ustring& message) {
  if (!errorText_) return;
  kit::SetTextOrCollapse(*errorText_, message);
}

// ---- WalletDisconnectSheet ---------------------------------------------------
// Disconnect wallet's dialog (sdk api_sn_wallet_disconnect.go): what having no
// payout wallet means, then the code the server emails to the account's
// sign-in addresses, which disconnects the wallet. Two steps: the
// confirmation, whose Email me a code asks the page for a code, and the code,
// whose Disconnect wallet sends it. The page makes the calls and answers here;
// every refusal renders on the sheet (a snackbar behind a modal is
// unreadable). Enter never disconnects: the code field submits nothing.
class WalletDisconnectSheet : public Gtk::Window {
 public:
  explicit WalletDisconnectSheet(Gtk::Window& parent);

  std::function<void()> on_send_code;                          // page: SendWalletDisconnectCode
  std::function<void(const std::string& code)> on_disconnect;  // page: DisconnectWallet

  // a call went out: the actions wait for its answer
  void SetBusy();
  // the keyed call out has run past keyed::Settings::slowNoticeMs: the step
  // says it is still working, and the actions still wait
  void ShowStillWorking();
  // a code request whose outcome is unknown: the code step with `notice` in
  // place of the addresses (a code may be on its way)
  void ShowCodeUnconfirmed(const Glib::ustring& notice);
  // the actions wait for a hold (WalletDisconnectFlow's): a code that may be
  // on its way, a first copy that may still run, a busy server
  void SetHeld(bool held);
  // the code went to `sentTo` (the masked sign-in addresses, joined): the code
  // step
  void ShowCodeSent(const std::string& sentTo);
  // a refusal, on the step it came from; with `askNewCode` the code ended and
  // the confirmation asks for a new one
  void ShowError(const Glib::ustring& message, bool askNewCode = false);

 private:
  void Render();

  bool busy_ = false;
  bool slow_ = false;
  bool held_ = false;
  bool codeStep_ = false;
  Glib::ustring error_;
  Gtk::Stack stack_;
  Gtk::Label* confirmError_ = nullptr;
  Gtk::Button* sendCode_ = nullptr;
  Gtk::Label* codeSent_ = nullptr;
  Gtk::Entry* code_ = nullptr;
  Gtk::Label* codeError_ = nullptr;
  Gtk::Button* disconnect_ = nullptr;
};

WalletDisconnectSheet::WalletDisconnectSheet(Gtk::Window& parent) {
  set_transient_for(parent);
  set_modal(true);
  set_title(T_("wallet_disconnect_title", "Disconnect your payout wallet?"));
  set_default_size(kSheetMinWidth, -1);
  add_css_class("ur-sheet");

  // 1. what it means, and Email me a code
  auto* confirm = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  confirm->set_margin(24);
  confirm->set_size_request(kSheetMinWidth, -1);
  confirm->append(*MakeWrappedNote(
      T_("wallet_disconnect_title", "Disconnect your payout wallet?"), "ur-step-heading"));
  confirm->append(*MakeWrappedNote(
      T_("wallet_disconnect_body",
         "With no payout wallet, your earnings can't be paid out. Earnings already paid stay "
         "claimable by the wallet they were paid to. To confirm, we'll email a code to your "
         "account."),
      "ur-body"));
  confirmError_ = MakeSizedLabel({}, 12, "ur-danger-text");
  confirmError_->set_visible(false);
  confirm->append(*confirmError_);
  auto* confirmActions = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  confirmActions->set_halign(Gtk::Align::END);
  auto* confirmCancel = Gtk::make_managed<Gtk::Button>(T_("cancel", "Cancel"));
  confirmCancel->add_css_class("flat");
  confirmCancel->signal_clicked().connect([this] { set_visible(false); });
  confirmActions->append(*confirmCancel);
  sendCode_ =
      Gtk::make_managed<Gtk::Button>(T_("wallet_disconnect_send_code", "Email me a code"));
  sendCode_->add_css_class("ur-pane-primary");
  sendCode_->signal_clicked().connect([this] {
    if (!busy_ && on_send_code) on_send_code();
  });
  confirmActions->append(*sendCode_);
  confirm->append(*confirmActions);
  stack_.add(*confirm, "confirm");

  // 2. where the code went, the code, and Disconnect wallet
  auto* code = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  code->set_margin(24);
  code->set_size_request(kSheetMinWidth, -1);
  code->append(*MakeWrappedNote(
      T_("wallet_disconnect_title", "Disconnect your payout wallet?"), "ur-step-heading"));
  codeSent_ = MakeWrappedNote({}, "ur-body");
  code->append(*codeSent_);
  auto* codeLabel = Gtk::make_managed<Gtk::Label>(T_("code", "Code"));
  codeLabel->add_css_class("ur-input-label");
  codeLabel->set_xalign(0);
  code->append(*codeLabel);
  code_ = Gtk::make_managed<Gtk::Entry>();
  code_->add_css_class("ur-otp");
  code_->set_input_purpose(Gtk::InputPurpose::DIGITS);
  kit::SetAccessibleLabel(*code_, T_("code", "Code"));
  code_->signal_changed().connect([this] {
    error_.clear();
    Render();
  });
  code->append(*code_);
  codeError_ = MakeSizedLabel({}, 12, "ur-danger-text");
  codeError_->set_visible(false);
  code->append(*codeError_);
  auto* codeActions = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  codeActions->set_halign(Gtk::Align::END);
  auto* codeCancel = Gtk::make_managed<Gtk::Button>(T_("cancel", "Cancel"));
  codeCancel->add_css_class("flat");
  codeCancel->signal_clicked().connect([this] { set_visible(false); });
  codeActions->append(*codeCancel);
  disconnect_ = Gtk::make_managed<Gtk::Button>(T_("wallet_disconnect", "Disconnect wallet"));
  disconnect_->add_css_class("destructive-action");  // red is the confirmation context
  disconnect_->signal_clicked().connect([this] {
    const std::string typed = TrimWhitespace(code_->get_text().raw());
    if (!busy_ && !typed.empty() && on_disconnect) on_disconnect(typed);
  });
  codeActions->append(*disconnect_);
  code->append(*codeActions);
  stack_.add(*code, "code");

  stack_.set_vhomogeneous(false);
  set_child(stack_);
  Render();
}

void WalletDisconnectSheet::SetBusy() {
  busy_ = true;
  slow_ = false;
  error_.clear();
  Render();
}

void WalletDisconnectSheet::ShowStillWorking() {
  if (!busy_) return;
  slow_ = true;
  Render();
}

void WalletDisconnectSheet::ShowCodeSent(const std::string& sentTo) {
  busy_ = false;
  slow_ = false;
  codeStep_ = true;
  codeSent_->set_text(Format(
      T_("wallet_disconnect_code_sent", "We sent a code to {}. Enter it to disconnect the wallet."),
      sentTo));
  code_->set_text("");
  error_.clear();
  Render();
  code_->grab_focus();
}

void WalletDisconnectSheet::ShowCodeUnconfirmed(const Glib::ustring& notice) {
  busy_ = false;
  slow_ = false;
  codeStep_ = true;
  codeSent_->set_text(notice);
  code_->set_text("");
  error_.clear();
  Render();
  code_->grab_focus();
}

void WalletDisconnectSheet::SetHeld(bool held) {
  held_ = held;
  Render();
}

void WalletDisconnectSheet::ShowError(const Glib::ustring& message, bool askNewCode) {
  busy_ = false;
  slow_ = false;
  if (askNewCode) {
    codeStep_ = false;
    code_->set_text("");
  }
  error_ = message;
  Render();
}

void WalletDisconnectSheet::Render() {
  stack_.set_visible_child(codeStep_ ? "code" : "confirm");
  // a slow keyed call reads as still working, in the plain caption color
  const Glib::ustring line =
      busy_ && slow_ ? Glib::ustring(T_(kStillWorking.key, kStillWorking.english)) : error_;
  for (Gtk::Label* label : {confirmError_, codeError_}) {
    if (busy_ && slow_) {
      label->remove_css_class("ur-danger-text");
      label->add_css_class("ur-caption");
    } else {
      label->remove_css_class("ur-caption");
      label->add_css_class("ur-danger-text");
    }
  }
  kit::SetTextOrCollapse(*confirmError_, codeStep_ ? Glib::ustring() : line);
  kit::SetTextOrCollapse(*codeError_, codeStep_ ? line : Glib::ustring());
  sendCode_->set_sensitive(!busy_ && !held_);
  code_->set_sensitive(!busy_);
  disconnect_->set_sensitive(!busy_ && !held_ &&
                             !TrimWhitespace(code_->get_text().raw()).empty());
}

// ---- EarningsPage ------------------------------------------------------------

EarningsPage::EarningsPage(SdkHost& host)
    : Gtk::Box(Gtk::Orientation::HORIZONTAL, 0),
      host_(host),
      consent_(ConsentPorts()),
      winsAfterClaim_(WinsAfterClaimPorts()) {
  EnsureBrandCss();
  EnsureDrawerCss();
  // the one-tap Bittensor key: its flow's mirror draws the payout card, the
  // banner, the wallet card, the payout line, the claim tiles and the Key
  // screen, and a consent it got accepted reads everything again
  keys_ = std::make_unique<BittensorKeyHost>();
  keys_->on_changed = [this] { OnKeysChanged(); };
  // the one-tap Top 200 spot: its mirror draws the tile and the Top 200 screen
  spot_ = std::make_unique<SnFleetClaimHost>(host_);
  spot_->on_changed = [this] { OnSpotChanged(); };
  {
    auto alive = alive_;
    keys_->on_linked = [this, alive] {
      PostToMain([this, alive] {
        if (*alive) Load();
      });
    };
  }
  // the consent section redraws with the wallet block, whose bridge it shares
  // (RebuildWalletBlock), after the key's flow reads the same status; a
  // failure it does not word itself is the snackbar's
  consent_.on_changed = [this] { OnConsentChanged(); };
  consent_.on_error = [this](const std::string& error) {
    Notify(SnErrorMessage(error, T_("something_went_wrong", "Something went wrong.")),
           kit::Snackbar::Severity::Error);
  };
  // the Protocol board, before the panes that hold its two halves
  protocol_ = std::make_unique<ProtocolBoard>(host_);
  protocol_->can_call_api = [this] { return CanCallApi(); };
  protocol_->on_claim = [this] { OnProtocolClaim(); };
  protocol_->on_public = [this](bool requested) { RequestPointsPublic(requested); };
  protocol_->on_mine_changed = [this] {
    RebuildTop200();
    // deleting the key gives up one-tap Top 200 only until a fleet is bound
    keys_->SetTop200Registered(Top200Registered());
  };
  protocol_->on_list_changed = [this] {
    if (paneB_.meta != nullptr) ApplyLedgerMeta();
  };
  protocol_->sheet_busy = [this] { return sheet_ != nullptr || (sheet_open && sheet_open()); };
  protocol_->present_sheet = [this](const std::shared_ptr<Gtk::Window>& sheet) {
    PresentSheet(sheet);
  };
  BuildEarningsPane();
  append(*paneA_.root);
  ruleB_ = kit::MakePaneVRule();
  append(*ruleB_);

  BuildLedgerPane();
  protocol_->SetScroller(paneB_.scroller);
  // the points board's position indicator floats over the pane's scroller
  paneBOverlay_ = Gtk::make_managed<Gtk::Overlay>();
  paneBOverlay_->set_hexpand(true);
  paneBOverlay_->set_child(*paneB_.root);
  BuildPointsIndicator();
  // ...and the Protocol board's, over its positions 1 to 400
  protocol_->AttachIndicator(*paneBOverlay_);
  protocol_->on_indicator_changed = [this] { ApplyPaneBScrollPolicy(); };
  append(*paneBOverlay_);
  ruleC_ = kit::MakePaneVRule();
  append(*ruleC_);

  BuildNetworkPane();
  append(*paneC_.root);
  OnBoardTabChanged();  // the default board's halves in pane B and pane C
  // the statistics groups settle on what the host has now (nothing before a
  // session); the drawer feed keeps them current from there
  ApplyExtenderProvideState(host_.ProviderExtenderProvideStatus());
  PullProviderThroughput(/*forced=*/true);
  ApplyStatsSections();
  ApplyProviderStatus();
  // The provider status polls while this destination is on screen: the
  // mapped stack child of a presented window (ConnectPage's rule for its
  // clock). Hidden, the controller stops and keeps its last snapshot.
  signal_map().connect([this] { host_.SetProviderStatusPolling(true); });
  signal_unmap().connect([this] { host_.SetProviderStatusPolling(false); });

  // every panel opens on its LOADING state and the stat values on the faint
  // dash: an unloaded blank destination would read "there is nothing"
  SetStatValue(netProvidedValue_, T_("net_provided", "Net Provided"), {}, false);
  SetStatValue(rankValue_, T_("current_ranking", "Current Ranking"), {}, false);
  RebuildWalletBlock();
  RebuildUnclaimedTile();
  RebuildLedgerTile();
  RebuildTop200();
  RenderPointsHeader();
  RenderPointsFooter();
}

EarningsPage::~EarningsPage() {
  ++*epoch_;        // orphan every in-flight completion
  ++*keyedEpoch_;   // ...the keyed calls' too
  *alive_ = false;  // ... and every marshaled cleanup
  checkDebounce_.disconnect();
  connectFlow_.timer.disconnect();
  setWalletFlow_.timer.disconnect();
  claimFlow_.timer.disconnect();
  ledgerClaimFlow_.timer.disconnect();
  pointsScrollConn_.disconnect();
  // controller only: by now the window's teardown may have disposed the
  // page's widgets, so nothing here may touch them (issue #13: rebuilding
  // the rows on a disposed Gtk::Box segfaulted every quit)
  ReleasePointsBoard();
  if (protocol_) protocol_->Release();
  rankingFlow_.timer.disconnect();
  consentStep_.timer.disconnect();
  walletDisconnectFlow_.Abandon();
  walletDisconnectHoldTimer_.disconnect();
  consent_.on_changed = nullptr;
  consent_.on_error = nullptr;
  // the key's flow ends with the page: nothing of it may reach a widget now
  keys_->on_changed = nullptr;
  keys_->on_linked = nullptr;
  keyScreen_.reset();
  // ...and so does the claim's: its screen goes before the host it draws
  spotSignFlow_.timer.disconnect();
  spot_->on_changed = nullptr;
  sheet_.reset();
}

// ---- flows -------------------------------------------------------------------

uint32_t EarningsPage::BeginFlow(Flow& flow, int timeoutMs, std::function<void()> onTimeout) {
  flow.timer.disconnect();
  ++flow.generation;
  const uint32_t generation = flow.generation;
  flow.timer = Glib::signal_timeout().connect(
      [&flow, generation, onTimeout = std::move(onTimeout)]() -> bool {
        if (flow.generation != generation) return false;  // already settled
        // bump AGAIN so the give-up is final: a late answer must not undo what
        // the user was already told
        ++flow.generation;
        g_warning("earnings: a request never answered - giving up on it");
        if (onTimeout) onTimeout();
        return false;
      },
      timeoutMs);
  return generation;
}

bool EarningsPage::SettleFlow(Flow& flow, uint32_t generation, const char* what) {
  if (flow.generation != generation) {
    g_message("earnings: dropping a result for an abandoned %s", what);
    return false;
  }
  flow.timer.disconnect();
  return true;
}

// ---- gating + messaging ------------------------------------------------------

bool EarningsPage::CanCallApi() {
  // the preview gate is first for a reason: preview-mode actions once reached
  // production authenticated
  return !previewMode_ && host_.IsLoggedIn();
}

void EarningsPage::RefuseNoSession() {
  g_warning("earnings: refusing an action with no session");
  Notify(T_("please_login_to_urnetwork", "Please login to URnetwork"),
         kit::Snackbar::Severity::Error);
}

void EarningsPage::Notify(const Glib::ustring& message, kit::Snackbar::Severity severity) {
  const bool error = severity == kit::Snackbar::Severity::Error ||
                     severity == kit::Snackbar::Severity::Warning;
  // the message must land beside content the user is looking at
  const bool leaderboardShowing = leaderboardHost_ != nullptr && leaderboardHost_->get_visible();
  if (leaderboardShowing && paneC_.root != nullptr && paneC_.root->get_visible()) {
    leaderboardInfo_.Show(message, severity);
    return;
  }
  if (paneA_.root != nullptr && paneA_.root->get_visible()) {
    walletInfo_.Show(message, severity);
    return;
  }
  if (on_snackbar) {
    on_snackbar(message, error);
    return;
  }
  g_warning("earnings: no visible snackbar surface; dropping message: %s",
            logtext::WithoutAddresses(message.raw()).c_str());
}

void EarningsPage::SetStatValue(Gtk::Label* value, const Glib::ustring& key,
                                const Glib::ustring& text, bool loaded) {
  if (value == nullptr) return;
  const Glib::ustring shown = loaded ? text : Glib::ustring("-");
  value->set_text(shown);
  if (loaded) {
    value->remove_css_class("ur-label-faint");
  } else {
    value->add_css_class("ur-label-faint");
  }
  kit::SetAccessibleLabel(*value, key + ", " + shown);
}

std::string EarningsPage::ProviderClientId() {
  return host_.hasDevice() ? host_.ClientId() : std::string();
}

void EarningsPage::OpenLink(const std::string& url) {
  // outside the app's own scope (ExternalLaunch.hpp)
  if (!ext_launch::OpenUri(url)) {
    Notify(T_("something_went_wrong", "Something went wrong."), kit::Snackbar::Severity::Error);
  }
}

// ---- lifecycle ---------------------------------------------------------------

void EarningsPage::Load() {
  ++*epoch_;  // drop every completion armed for the previous session
  // a Claim now still out is a keyed call: it stays out, and its answer lands
  // (owner decision 8); only the last one's outcome goes
  if (!claimingNow_) claimNowOutcome_ = ClaimNowOutcome{};
  if (samplePinned_) return;
  LoadEarnings();
  // the leaderboard is a one-shot per LOOK, never per PROCESS
  protocol_->ForgetList();
  if (leaderboardTab_ != nullptr && leaderboardTab_->get_active()) {
    leaderboardRequested_ = true;
    LoadLeaderboard();
    // both boards show the "Show my network name" switch, whose one source
    // is the points controller
    if (pointsBoardShowing_ || protocolBoardShowing_) EnsurePointsBoard();
    if (protocolBoardShowing_) protocol_->LoadList();
  } else {
    leaderboardRequested_ = false;
  }
}

void EarningsPage::ResetForSignOut() {
  // the keyed calls in flight were the departed account's: no answer of one
  // lands now (the disconnect's flow is abandoned below)
  ++*keyedEpoch_;
  claimingNow_ = false;
  claimNowOutcome_ = ClaimNowOutcome{};
  // what marks the own row on the boards; the next load reads it from the jwt
  ownNetworkId_.clear();
  // the departed account's wins are not read again after its claim, its lines
  // go, and no answer of a read from before shows
  winsAfterClaim_.Stop();
  ctfWins_.Reset();
  // ...and its claims in flight end here, v1's and v2's: no answer of either
  // counts any more (claim_ and ledgerClaim_, the session's), and their
  // watchdogs go, so neither can give up on the next account's claim; Claim
  // is the next account's. Their sheets, the departed account's, close, as
  // Android's dialogs do.
  ledgerClaim_.Drop();
  claim_.Drop();
  claimAnswers_.Clear();
  claimRows_.clear();
  ++claimFlow_.generation;
  claimFlow_.timer.disconnect();
  ++ledgerClaimFlow_.generation;
  ledgerClaimFlow_.timer.disconnect();
  if (auto open = claimSheet_.lock()) open->set_visible(false);
  if (auto open = ledgerClaimSheet_.lock()) open->set_visible(false);
  // a wallet disconnect in flight, and its sheet, were the departed account's:
  // its watchdog goes too, so it cannot report to the next account
  walletDisconnectFlow_.Abandon();
  walletDisconnectHoldTimer_.disconnect();
  walletDisconnectHeld_ = false;
  if (auto open = walletDisconnectSheet_.lock()) open->set_visible(false);
  // the Top 200 claim and its notification end with the session, and its screen,
  // its wallet step and an open conversion were the departed account's
  ++spotSignFlow_.generation;
  spotSignFlow_.timer.disconnect();
  if (auto open = spotScreen_.lock()) open->set_visible(false);
  if (auto open = convertScreen_.lock()) open->set_visible(false);
  spot_->SignedOut();
  // The session's points controller closes with it, and with it the points
  // header's emoji and switch: a switch change or an emoji save still in
  // flight was the departed account's, and the next sign-in opens a
  // controller of its own.
  ClosePointsBoard();
  // ...and so does its account points controller: the next sign-in's load
  // opens one on its own Api
  CloseAccountPoints();
  ++rankingFlow_.generation;
  rankingFlow_.timer.disconnect();
  settingRankingPublic_ = false;
  publicToggle_->set_sensitive(true);
  kit::SetSwitchWaiting(*publicToggle_, false);
  // the public leaderboard switch: ApplyRanking writes it only with a ranking
  rankingPublic_ = false;
  SetRankingToggle(false);
  // the Protocol board's requests, board and own place were the departed
  // account's
  protocol_->ResetForSignOut();
  Load();
}

void EarningsPage::ApplyBreakpoint(int widthDip) {
  const int lanes = widthDip >= kThreePaneDip ? 3 : (widthDip >= kTwoPaneDip ? 2 : 1);
  if (lanes_ == lanes) return;
  lanes_ = lanes;
  // the HISTORY survives to the smallest width; in one column pane A stands
  // above it, on the same scroller
  PlaceEarningsPane(lanes < 2);
  paneA_.root->set_visible(lanes >= 2);
  ruleB_->set_visible(lanes >= 2);
  paneC_.root->set_visible(lanes >= 3);
  ruleC_->set_visible(lanes >= 3);
  // the Protocol board's banner, card and explainer: beside the list in pane
  // C, else on top of it (the phone layout's order); its "Claim on Earnings"
  // is the primary button only while pane A's Top 200 tile is off screen
  protocol_->SetCompact(lanes < 3);
  protocol_->SetClaimPrimary(lanes < 2);
}

// One column: pane A's content and then the ledger's tabs stand at the top of
// pane B's scrolled content, so points, coldkey and wallet are reached and the
// whole page scrolls. Inside that content, the list's own scroll positions
// (PointsRowsTop, ProtocolBoard) count them in. Wider, each goes back.
void EarningsPage::PlaceEarningsPane(bool oneColumn) {
  if (oneColumn == (paneAContent_->get_parent() == paneB_.content)) return;
  // between their two places nobody else holds them
  paneAContent_->reference();
  paneB_.header->reference();
  if (oneColumn) {
    paneA_.scroller->unset_child();
    paneB_.root->remove(*paneB_.header);
    paneB_.content->prepend(*paneB_.header);
    paneB_.content->prepend(*paneAContent_);
  } else {
    paneB_.content->remove(*paneAContent_);
    paneB_.content->remove(*paneB_.header);
    paneA_.scroller->set_child(*paneAContent_);
    paneB_.root->prepend(*paneB_.header);
  }
  paneAContent_->unreference();
  paneB_.header->unreference();
}

// Where the ledger begins in pane B's scrolled content: under pane A in one
// column, at the top otherwise.
double EarningsPage::LedgerTop() const {
  graphene_rect_t bounds;
  if (paneB_.header->get_parent() != paneB_.content ||
      !gtk_widget_compute_bounds(GTK_WIDGET(paneB_.header->gobj()),
                                 GTK_WIDGET(paneB_.content->gobj()), &bounds)) {
    return 0.0;
  }
  return bounds.origin.y;
}

void EarningsPage::SetBalanceState(bool isPro, bool guest) {
  isPro_ = isPro;
  isGuest_ = guest;
  // a guest network has no login to come back to: no key, only the wallet
  keys_->SetGuest(KeyGuest());
}

void EarningsPage::SetPreviewMode(bool on) {
  previewMode_ = on;
  protocol_->SetPreviewMode(on);
}

void EarningsPage::ShowPreviewState() { SettleAllEmpty(); }

void EarningsPage::ShowPreviewSnackbar() {
  Notify(T_("wallet_connect_failed", "Failed to connect the wallet."),
         kit::Snackbar::Severity::Error);
}

void EarningsPage::SettleAllEmpty() {
  // no session: no consent to show, and nothing in flight counts any more
  consent_.Reset();
  winsAfterClaim_.Stop();
  // ...and no key's flow: its phrase in memory, if any, goes
  keyConsentFed_.reset();
  keys_->SignedOut();
  claimStatus_.reset();
  claimNowOutcome_ = ClaimNowOutcome{};
  ctfWins_.Reset();
  // no session: no points controller, and no points, an answer
  CloseAccountPoints();
  urnet::AccountPointsSnapshot noPoints;
  noPoints.load_state = urnet::AccountPointsLoadLoaded;
  ApplyPoints(noPoints);
  ApplyEpochs(std::vector<AccountEpochRow>{}, Fetch::Ready);
  ApplySnWallet(std::nullopt, Fetch::Ready);
  ApplyClaims(std::vector<SnClaimRow>{}, 0, Fetch::Ready);
  ApplyGas(std::nullopt);
  // the Protocol board signed out: its own place goes, the tile hides
  if (previewMode_) {
    protocol_->ShowPreviewState();
  } else {
    protocol_->LoadMine();
  }
  ApplyReliability(std::nullopt, Fetch::Ready);
  ApplyRanking(std::nullopt, false);
  // the leaderboard is not this network's data: "no session" is not an answer
  // about it, so it must never be settled Ready+empty here (the preview
  // harness is the only caller that wants the REAL empty state)
  if (previewMode_) {
    ApplyLeaderboard(urnet::LeaderboardEarnersList{}, Fetch::Ready);
  } else {
    ApplyLeaderboard(std::nullopt, Fetch::NoSession);
  }
  SettlePointsBoardPreview();
}

// ---- PANE A: earnings (360) --------------------------------------------------

void EarningsPage::BuildEarningsPane() {
  paneA_ = kit::MakePane(T_("earnings", "Earnings"));
  paneA_.root->set_size_request(kPaneAWidth, -1);
  paneA_.root->set_hexpand(false);
  kit::SetAccessibleLabel(*paneA_.root, T_("earnings", "Earnings"));
  Gtk::Box* content = paneA_.content;
  paneAContent_ = content;

  // 0. the backup banner: leads Earnings while the one-tap key's phrase isn't
  //    known to be saved (the flow's BackupReminder), and opens the Key screen
  {
    keyBanner_ = Gtk::make_managed<Gtk::Button>();
    keyBanner_->add_css_class("ur-key-banner");
    keyBanner_->set_margin_start(kit::kPaneInset);
    keyBanner_->set_margin_end(kit::kPaneInset);
    keyBanner_->set_margin_top(kit::kPaneInset);
    auto* inside = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    auto* warning = Gtk::make_managed<Gtk::Image>();
    warning->set_from_icon_name("dialog-warning-symbolic");
    warning->set_valign(Gtk::Align::START);
    warning->add_css_class("ur-key-icon-warn");
    kit::MarkDecorative(*warning);
    inside->append(*warning);
    auto* words = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
    words->set_hexpand(true);
    auto* title = MakeWrappedNote(T_("bittensor_key_back_up", "Back up your key"), "ur-value");
    title->add_css_class("ur-key-strong");
    words->append(*title);
    words->append(*MakeWrappedNote(
        T_("bittensor_key_banner_body",
           "If you lose this device before saving your recovery phrase, your SN25α can't be "
           "reached."),
        "ur-row-note"));
    inside->append(*words);
    auto* chevron = Gtk::make_managed<Gtk::Image>();
    chevron->set_from_icon_name("go-next-symbolic");
    chevron->set_valign(Gtk::Align::CENTER);
    kit::MarkDecorative(*chevron);
    inside->append(*chevron);
    keyBanner_->set_child(*inside);
    kit::SetAccessibleLabel(*keyBanner_, T_("bittensor_key_back_up", "Back up your key"));
    keyBanner_->signal_clicked().connect([this] { keys_->OpenScreen(); });
    keyBanner_->set_visible(false);
    content->append(*keyBanner_);
  }

  // 1. points earned — the headline, always
  {
    auto group = kit::MakePaneGroupHeader(T_("points_earned", "Points earned"),
                                          T_("loading", "Loading..."));
    pointsStatus_ = group.meta;
    content->append(*group.root);
  }
  {
    auto row = MakePaddedRow(12);
    pointsCard_ = row.root;
    pointsPanel_ = row.content;
    pointsCard_->set_visible(false);  // collapsed until Ready
    content->append(*row.root);
  }

  // 2. how and when SN payouts happen — collapsed until the coldkey is known
  {
    auto row = MakePaddedRow(10);
    row.content->set_spacing(8);
    payoutCard_ = row.root;
    payoutText_ = MakeWrappedNote({}, "ur-row-note");
    row.content->append(*payoutText_);
    payoutTimes_ = MakeWrappedNote({}, "ur-row-note");
    payoutTimes_->set_visible(false);
    row.content->append(*payoutTimes_);
    // the coldkey flow the Bittensor block's button opens
    setColdkeyButton_ = Gtk::make_managed<Gtk::Button>(T_("set_coldkey", "Set coldkey"));
    setColdkeyButton_->add_css_class("flat");
    setColdkeyButton_->set_halign(Gtk::Align::START);
    setColdkeyButton_->set_visible(false);
    setColdkeyButton_->signal_clicked().connect(
        sigc::mem_fun(*this, &EarningsPage::OnConnectWithBridge));
    row.content->append(*setColdkeyButton_);
    // the claim sheet the unclaimed tile opens; the app never claims by itself
    payoutClaimButton_ = MakeGoldButton(T_("claim", "Claim"));
    payoutClaimButton_->set_visible(false);
    payoutClaimButton_->signal_clicked().connect(sigc::mem_fun(*this, &EarningsPage::OnClaim));
    row.content->append(*payoutClaimButton_);
    payoutCard_->set_visible(false);
    content->append(*row.root);
  }


  // 3. the unclaimed tile — wallet only
  {
    auto row = MakePaddedRow(10);
    unclaimedCard_ = row.root;
    auto* tile = MakeGoldTile();
    tile->append(*MakeGoldLabel(T_("unclaimed", "Unclaimed"), 12));
    unclaimedValue_ = MakeGoldLabel("-", 34, /*condensed=*/true);
    tile->append(*unclaimedValue_);
    unclaimedStatus_ = MakeWrappedNote({}, "ur-row-note");
    unclaimedStatus_->set_visible(false);
    tile->append(*unclaimedStatus_);
    claimButton_ = MakeGoldButton(T_("claim", "Claim"));
    claimButton_->set_margin_top(4);
    claimButton_->set_sensitive(false);
    claimButton_->signal_clicked().connect(sigc::mem_fun(*this, &EarningsPage::OnClaim));
    tile->append(*claimButton_);
    // the first claim tile carries the claim card's disclaimer, while the
    // payout card shows none (the flow's ClaimFundsDisclaimer)
    unclaimedDisclaimer_ = MakeBittensorFundsDisclaimer(/*boxed=*/false);
    unclaimedDisclaimer_->set_margin_top(4);
    tile->append(*unclaimedDisclaimer_);
    row.content->append(*tile);
    unclaimedCard_->set_visible(false);
    content->append(*row.root);
  }

  // 3b. settlement v2 — the coldkey's v2 accounts, apart from the v1 claims
  //     above (snledger::SectionFor decides what shows)
  {
    auto row = MakePaddedRow(10);
    ledgerCard_ = row.root;
    auto* tile = MakeGoldTile();
    tile->append(*MakeGoldLabel(T_("sn_ledger_title", "Settlement v2"), 12));
    ledgerRows_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    tile->append(*ledgerRows_);
    ledgerStatus_ = MakeWrappedNote({}, "ur-row-note");
    ledgerStatus_->set_visible(false);
    tile->append(*ledgerStatus_);
    // what URnetwork's claim relay says (ClaimRelay.hpp): in place of the
    // device's own Claim while it says something
    ledgerRelay_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    ledgerRelay_->set_margin_top(8);
    ledgerRelay_->set_visible(false);
    tile->append(*ledgerRelay_);
    ledgerClaimButton_ = MakeGoldButton(T_("claim", "Claim"));
    ledgerClaimButton_->set_margin_top(4);
    ledgerClaimButton_->set_sensitive(false);
    ledgerClaimButton_->signal_clicked().connect(
        sigc::mem_fun(*this, &EarningsPage::OnLedgerClaim));
    tile->append(*ledgerClaimButton_);
    ledgerDisclaimer_ = MakeBittensorFundsDisclaimer(/*boxed=*/false);
    ledgerDisclaimer_->set_margin_top(4);
    tile->append(*ledgerDisclaimer_);
    row.content->append(*tile);
    ledgerCard_->set_visible(false);
    content->append(*row.root);
  }

  // 3c. the payout consent — one signature by the network's coldkey pays every
  //     provider client of the network (consent::Flow decides what shows)
  {
    auto group = kit::MakePaneGroupHeader(T_("sn_consent_title", "Payout consent"));
    consentHeader_ = group.root;
    consentHeader_->set_visible(false);
    content->append(*group.root);
  }
  {
    auto row = MakePaddedRow(12);
    row.content->set_spacing(8);
    consentCard_ = row.root;
    consentLine_ = MakeWrappedNote({}, "ur-key");
    row.content->append(*consentLine_);
    consentBody_ = MakeWrappedNote(
        T_("sn_consent_body",
           "Sign once with your Bittensor wallet so this network's earnings are paid to it."),
        "ur-row-note");
    row.content->append(*consentBody_);
    // the one-tap key's part of the card (RebuildConsentKeyPart)
    consentKeyBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    consentKeyBox_->set_visible(false);
    row.content->append(*consentKeyBox_);
    consentNotice_ = MakeWrappedNote({}, "ur-row-note");
    consentNotice_->add_css_class("ur-danger-text");
    consentNotice_->set_visible(false);
    row.content->append(*consentNotice_);
    consentSignButton_ = Gtk::make_managed<Gtk::Button>(T_("sn_consent_sign", "Sign with wallet"));
    consentSignButton_->add_css_class("ur-pane-primary");
    consentSignButton_->set_hexpand(true);
    consentSignButton_->signal_clicked().connect(
        sigc::mem_fun(*this, &EarningsPage::OnConsentAction));
    row.content->append(*consentSignButton_);
    consentChangeButton_ = Gtk::make_managed<Gtk::Button>(T_("sn_consent_change", "Change wallet"));
    consentChangeButton_->add_css_class("flat");
    consentChangeButton_->set_halign(Gtk::Align::START);
    consentChangeButton_->signal_clicked().connect(
        sigc::mem_fun(*this, &EarningsPage::OnConsentAction));
    row.content->append(*consentChangeButton_);
    consentChangeNote_ = MakeWrappedNote(
        T_("sn_consent_change_note", "A new wallet takes effect from the next epoch."),
        "ur-row-note");
    row.content->append(*consentChangeNote_);
    // the flow's funds disclaimer for the card (none for the wallet card)
    consentDisclaimer_ = MakeBittensorFundsDisclaimer(/*boxed=*/false);
    consentDisclaimer_->set_margin_top(4);
    row.content->append(*consentDisclaimer_);
    consentCard_->set_visible(false);
    content->append(*row.root);
  }

  // 4. the Bittensor wallet block
  {
    auto group = kit::MakePaneGroupHeader(T_("bittensor_wallet", "Bittensor wallet"),
                                          T_("loading", "Loading..."));
    walletStatus_ = group.meta;
    content->append(*group.root);
  }
  {
    // connected: the address, Change, and what being connected means
    auto row = MakePaddedRow(12);
    row.content->set_spacing(8);
    walletConnectedPanel_ = row.root;
    auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    walletAddressLabel_ = Gtk::make_managed<Gtk::Label>();
    walletAddressLabel_->add_css_class("ur-earn-address");
    walletAddressLabel_->set_xalign(0);
    walletAddressLabel_->set_hexpand(true);
    walletAddressLabel_->set_selectable(true);
    line->append(*walletAddressLabel_);
    changeWalletButton_ = Gtk::make_managed<Gtk::Button>(T_("change", "Change"));
    changeWalletButton_->add_css_class("flat");
    changeWalletButton_->set_valign(Gtk::Align::CENTER);
    changeWalletButton_->signal_clicked().connect(
        sigc::mem_fun(*this, &EarningsPage::OnChangeWallet));
    line->append(*changeWalletButton_);
    row.content->append(*line);
    row.content->append(*MakeWrappedNote(
        T_("wallet_connected_to_protocol",
           "Connected to the UR protocol. Claims land here. Alpha accrues from the next "
           "epoch after connecting."),
        "ur-row-note"));
    // a wallet connected without a signed consent can go (the wallet read
    // says so): flat on the card, red only in its confirmation
    disconnectWalletButton_ =
        Gtk::make_managed<Gtk::Button>(T_("wallet_disconnect", "Disconnect wallet"));
    disconnectWalletButton_->add_css_class("flat");
    disconnectWalletButton_->set_halign(Gtk::Align::START);
    disconnectWalletButton_->set_visible(false);
    disconnectWalletButton_->signal_clicked().connect(
        sigc::mem_fun(*this, &EarningsPage::OnDisconnectWallet));
    row.content->append(*disconnectWalletButton_);
    walletConnectedPanel_->set_visible(false);
    content->append(*row.root);
  }
  {
    // the one-tap key on this device, while no wallet is read: its address in
    // place of the connect call, which would invite a second wallet
    auto row = MakePaddedRow(12);
    row.content->set_spacing(8);
    walletKeyPanel_ = row.root;
    auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    walletKeyIcon_ = Gtk::make_managed<Gtk::Image>();
    walletKeyIcon_->set_valign(Gtk::Align::CENTER);
    kit::MarkDecorative(*walletKeyIcon_);
    line->append(*walletKeyIcon_);
    walletKeyAddress_ = Gtk::make_managed<Gtk::Label>();
    walletKeyAddress_->add_css_class("ur-earn-address");
    walletKeyAddress_->set_xalign(0);
    walletKeyAddress_->set_hexpand(true);
    line->append(*walletKeyAddress_);
    row.content->append(*line);
    walletKeyNote_ = MakeWrappedNote({}, "ur-row-note");
    row.content->append(*walletKeyNote_);
    walletKeyPanel_->set_visible(false);
    content->append(*row.root);
  }
  {
    // not connected (or changing): the bridge, and the manual entry behind it
    auto row = MakePaddedRow(12);
    row.content->set_spacing(8);
    walletConnectPanel_ = row.root;
    // no wallet attached to the network at all: said plainly, above the hint
    walletNoPayoutNote_ = MakeWrappedNote(
        T_("wallet_none_no_payout",
           "No payout wallet. Your earnings can't be paid out until you connect one."),
        "ur-row-note");
    walletNoPayoutNote_->set_visible(false);
    row.content->append(*walletNoPayoutNote_);
    // plain note (not a link), then a "Learn more" link in the pink accent with
    // an outward arrow that opens the protocol site; inline, so it shares the
    // last line when it fits
    walletConnectNote_ = Gtk::make_managed<Gtk::Label>();
    walletConnectNote_->set_markup(
        Glib::Markup::escape_text(
            T_("wallet_not_retroactive",
               "Connect a wallet to earn SN25α from the next epoch. Earlier epochs are not "
               "settled retroactively.")) +
        "\xC2\xA0<a href=\"" + Glib::Markup::escape_text(kUrXyzUrl) + "\">" +
        Glib::Markup::escape_text(T_("learn_more", "Learn more")) + "\xC2\xA0\xE2\x86\x97</a>");
    walletConnectNote_->add_css_class("ur-row-note");
    walletConnectNote_->add_css_class("ur-learn-more");
    walletConnectNote_->set_xalign(0);
    walletConnectNote_->set_wrap(true);
    walletConnectNote_->set_ellipsize(Pango::EllipsizeMode::NONE);
    walletConnectNote_->signal_activate_link().connect(
        [this](const Glib::ustring& uri) -> bool {
          OpenLink(uri.raw());
          return true;  // handled; GTK must not launch a second time
        },
        false);
    row.content->append(*walletConnectNote_);
    connectBridgeButton_ =
        Gtk::make_managed<Gtk::Button>(T_("connect_bittensor_wallet", "Connect Bittensor wallet"));
    connectBridgeButton_->add_css_class("ur-pane-primary");
    connectBridgeButton_->set_hexpand(true);
    connectBridgeButton_->signal_clicked().connect(
        sigc::mem_fun(*this, &EarningsPage::OnConnectWithBridge));
    row.content->append(*connectBridgeButton_);
    manualToggleButton_ =
        Gtk::make_managed<Gtk::Button>(T_("enter_address_manually", "Enter address manually"));
    manualToggleButton_->add_css_class("flat");
    manualToggleButton_->set_halign(Gtk::Align::START);
    manualToggleButton_->signal_clicked().connect(
        sigc::mem_fun(*this, &EarningsPage::OnToggleManualEntry));
    row.content->append(*manualToggleButton_);

    manualPanel_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    walletAddressBox_ = Gtk::make_managed<Gtk::Entry>();
    walletAddressBox_->add_css_class("ur-input");
    walletAddressBox_->set_placeholder_text(T_("enter_wallet_address", "Enter wallet address"));
    kit::SetAccessibleLabel(*walletAddressBox_,
                            T_("enter_wallet_address", "Enter wallet address"));
    walletAddressBox_->signal_changed().connect(
        sigc::mem_fun(*this, &EarningsPage::OnWalletAddressChanged));
    manualPanel_->append(*walletAddressBox_);
    walletSupportingText_ = MakeWrappedNote({}, "ur-row-note");
    walletSupportingText_->set_visible(false);
    manualPanel_->append(*walletSupportingText_);
    manualPanel_->append(*MakeWrappedNote(
        T_("wallet_connect_signed_note_linux",
           "Your wallet signs a message to prove it is yours. Nothing is sent on chain."),
        "ur-row-note"));
    connectManualButton_ = Gtk::make_managed<Gtk::Button>(T_("connect", "Connect"));
    connectManualButton_->set_sensitive(false);  // nothing is validated yet
    connectManualButton_->signal_clicked().connect(
        sigc::mem_fun(*this, &EarningsPage::OnConnectManual));
    manualPanel_->append(*connectManualButton_);
    manualPanel_->set_visible(false);
    row.content->append(*manualPanel_);

    // "waiting" must be VISIBLE — a silently greyed button is indistinguishable
    // from a broken one
    connectingStatus_ = MakeWrappedNote({}, "ur-row-note");
    connectingStatus_->set_visible(false);
    row.content->append(*connectingStatus_);
    content->append(*row.root);
  }

  // 5. Top 200: this network's projected place on the Protocol board (GET
  // /sn/top/me) with the claim prompt, or a claimed fleet's status
  {
    auto row = MakePaddedRow(10);
    top200Card_ = row.root;
    top200Panel_ = row.content;
    top200Card_->set_visible(false);
    const auto shown = [this, alive = alive_] {
      if (*alive) ApplySpotTileShown();
    };
    top200Card_->signal_map().connect(shown);
    top200Card_->signal_unmap().connect(shown);
    content->append(*row.root);
  }

  // 6. the pane's snackbar surface
  walletInfo_.root().set_margin_top(8);
  walletInfo_.root().set_margin_bottom(8);
  content->append(walletInfo_.root());
}

// ---- PANE B: the history ledger (star column) --------------------------------

void EarningsPage::BuildLedgerPane() {
  paneB_ = kit::MakePane(T_("epoch_history", "History"));
  paneB_.root->set_hexpand(true);
  kit::SetAccessibleLabel(*paneB_.root, T_("epoch_history", "History"));

  // the header strip carries a 2-item segmented switch instead of a title
  paneB_.title->set_visible(false);
  auto* tabs = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
  tabs->add_css_class("linked");
  tabs->set_valign(Gtk::Align::CENTER);
  tabs->set_hexpand(true);
  tabs->set_halign(Gtk::Align::START);
  historyTab_ = Gtk::make_managed<Gtk::ToggleButton>(T_("epoch_history", "History"));
  leaderboardTab_ = Gtk::make_managed<Gtk::ToggleButton>(T_("leaderboard", "Leaderboard"));
  leaderboardTab_->set_group(*historyTab_);
  historyTab_->set_active(true);  // History is the default selection
  for (Gtk::ToggleButton* tab : {historyTab_, leaderboardTab_}) {
    tabs->append(*tab);
    tab->signal_toggled().connect([this, tab] {
      if (tab->get_active()) OnLedgerTabChanged();
    });
  }
  paneB_.header->prepend(*tabs);

  historyHost_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  historyHost_->set_vexpand(true);
  historyPanel_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  historyHost_->append(*historyPanel_);
  historyStatus_ = kit::MakePaneEmptyLine(T_("loading", "Loading..."));
  historyHost_->append(*historyStatus_);
  paneB_.content->append(*historyHost_);

  // Three boards behind one more switch: Protocol (the SN25 top board, first
  // and the default, apple/LEADERTOP.md), Points (the all-time points board,
  // android/POINTSLEADERBOARD.md) and Data (the last-4-payments board).
  leaderboardHost_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  leaderboardHost_->set_vexpand(true);
  leaderboardHost_->set_visible(false);
  {
    auto* boards = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
    boards->add_css_class("linked");
    boards->set_halign(Gtk::Align::START);
    boards->set_margin_start(kit::kPaneInset);
    boards->set_margin_end(kit::kPaneInset);
    boards->set_margin_top(8);
    boards->set_margin_bottom(8);
    protocolBoardTab_ =
        Gtk::make_managed<Gtk::ToggleButton>(T_("leaderboard_tab_protocol", "Protocol"));
    pointsBoardTab_ = Gtk::make_managed<Gtk::ToggleButton>(T_("points", "Points"));
    dataBoardTab_ = Gtk::make_managed<Gtk::ToggleButton>(T_("data", "Data"));
    pointsBoardTab_->set_group(*protocolBoardTab_);
    dataBoardTab_->set_group(*protocolBoardTab_);
    protocolBoardTab_->set_active(true);  // Protocol is the first board and the default (Q14)
    for (Gtk::ToggleButton* tab : {protocolBoardTab_, pointsBoardTab_, dataBoardTab_}) {
      boards->append(*tab);
      tab->signal_toggled().connect([this, tab] {
        if (tab->get_active()) OnBoardTabChanged();
      });
      // activating a tab -- the already-active one included -- scrolls its
      // list to the top (mmm/DESIGNSTYLE.md "Long ranked lists"); a press on
      // the active tab of a group toggles nothing, so this hangs on clicked
      tab->signal_clicked().connect([this, tab] {
        if (tab->get_active()) ResetBoardList(tab == pointsBoardTab_);
      });
    }
    leaderboardHost_->append(*boards);
  }
  // the Protocol board's list (with its side block on top of it while pane C
  // is folded away)
  leaderboardHost_->append(protocol_->ListHost());
  leaderboardDataHost_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  leaderboardDataHost_->set_vexpand(true);
  leaderboardDataHost_->set_visible(false);
  leaderboardRows_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  leaderboardDataHost_->append(*leaderboardRows_);
  leaderboardStatus_ = kit::MakePaneEmptyLine(T_("loading", "Loading..."));
  leaderboardDataHost_->append(*leaderboardStatus_);
  leaderboardHost_->append(*leaderboardDataHost_);
  BuildPointsBoard();
  paneB_.content->append(*leaderboardHost_);
}

// ---- PANE C: network (380) ---------------------------------------------------

void EarningsPage::BuildNetworkPane() {
  paneC_ = kit::MakePane(T_("network_earnings", "Network earnings"));
  paneC_.root->set_size_request(kPaneCWidth, -1);
  paneC_.root->set_hexpand(false);
  kit::SetAccessibleLabel(*paneC_.root, T_("network_earnings", "Network earnings"));
  Gtk::Box* content = paneC_.content;

  // 1 + 2. own ranking. The rank rides the group header as its meta
  // ("Current Ranking … #42"), so the Net Provided row under it is one label
  // and one figure, not two figures merging on one baseline.
  {
    auto header = kit::MakePaneGroupHeader(T_("current_ranking", "Current Ranking"));
    rankValue_ = header.meta;
    rankValue_->set_visible(true);  // always a rank or the faint dash
    content->append(*header.root);
    dataRankingWidgets_.push_back(header.root);
  }
  {
    auto row = MakePaddedRow(12);
    auto* grid = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    auto* key = Gtk::make_managed<Gtk::Label>(T_("net_provided", "Net Provided"));
    key->add_css_class("ur-key");
    key->set_xalign(0);
    key->set_hexpand(true);
    key->set_valign(Gtk::Align::CENTER);
    kit::MarkDecorative(*key);
    grid->append(*key);
    netProvidedValue_ = MakeStrongValue(18);
    grid->append(*netProvidedValue_);
    row.content->append(*grid);
    content->append(*row.root);
    dataRankingWidgets_.push_back(row.root);
  }

  // 3. the public-leaderboard switch
  {
    auto row = kit::MakePaneTwoLineRow(
        T_("display_network_on_leaderboard", "Display network on leaderboard"), {}, 44);
    publicToggle_ = Gtk::make_managed<Gtk::Switch>();
    publicToggle_->set_valign(Gtk::Align::CENTER);
    kit::SetAccessibleLabel(
        *publicToggle_, T_("display_network_on_leaderboard", "Display network on leaderboard"));
    publicToggle_->property_active().signal_changed().connect(
        sigc::mem_fun(*this, &EarningsPage::OnLeaderboardPublicToggled));
    row.trailing->append(*publicToggle_);
    content->append(*row.root);
    dataRankingWidgets_.push_back(row.root);
  }

  // 4. what the board actually measures
  {
    auto row = MakePaddedRow(8);
    row.content->append(*MakeWrappedNote(
        T_("leaderboard_description",
           "The leaderboard is the sum of the last 4 payments. It is updated each payment "
           "cycle."),
        "ur-row-note"));
    content->append(*row.root);
    dataRankingWidgets_.push_back(row.root);
  }

  // 4b. the points board's block, in the data block's place while that board shows
  BuildPointsNetworkBlock();
  // 4c. the Protocol board's banner, own-status card and explainer, in the data
  // block's place while that board shows (the default)
  content->append(protocol_->WideSide());

  // 5. the network pane's snackbar surface
  leaderboardInfo_.root().set_margin_top(8);
  leaderboardInfo_.root().set_margin_bottom(8);
  content->append(leaderboardInfo_.root());

  // 6 + 7. network reliability
  {
    auto group = kit::MakePaneGroupHeader(
        T_("site_app_network_reliability", "Network reliability"), T_("loading", "Loading..."));
    reliabilityStatus_ = group.meta;
    content->append(*group.root);
  }
  {
    auto row = MakePaddedRow(10);
    row.content->set_spacing(8);
    reliabilityCard_ = row.root;
    reliabilityPanel_ = row.content;
    reliabilityCard_->set_visible(false);
    content->append(*row.root);
  }

  // 8. extender statistics (EXTENDER.md O4, O8): the traffic this device's
  // extender role relayed, egress toward clients above the axis and ingress
  // toward the operator below. Shown only with the provider statistics and a
  // running role; hidden otherwise with no placeholder, since the extender row
  // in the provider group already says why.
  extenderStatsHeader_ =
      kit::MakePaneGroupHeader(T_("extender_statistics", "Extender statistics"));
  content->append(*extenderStatsHeader_.root);
  extenderChart_ = Gtk::make_managed<TransferChart>(
      T_("extender", "Extender"), TransferChart::Route::Remote, kUrLightBlue, kUrPink,
      TransferChart::CountUnit::Reads);
  extenderChartRow_ = MakeChartRow(kStatsChartHeight, extenderChart_);
  content->append(*extenderChartRow_);

  // 9. provider statistics (O5, O8). The header is static: this platform has
  // no provider contracts feed yet. While the statistics are not visible its
  // meta says providing_disabled and the chart rows collapse; the provide mode
  // row and the extender row stay, which is when their text matters.
  providerStatsHeader_ =
      kit::MakePaneGroupHeader(T_("provider_statistics", "Provider statistics"));
  content->append(*providerStatsHeader_.root);

  // 9a. provide mode, moved here from above the reliability group as macOS
  // keeps it (EXTENDER.md O8): the connect page's indicator + label with the
  // current mode; the whole row opens the connect page where it is changed
  {
    auto* rowBox = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    provideModeDot_.set_valign(Gtk::Align::CENTER);
    rowBox->append(provideModeDot_);
    auto* label = Gtk::make_managed<Gtk::Label>(T_("provide_mode", "Provide mode"));
    label->set_xalign(0);
    label->set_hexpand(true);
    rowBox->append(*label);
    controlMode_ = host_.GetProvideControlMode();
    provideModeValue_ = Gtk::make_managed<Gtk::Label>(ProvideModeValueText(controlMode_));
    provideModeValue_->add_css_class("dim-label");
    rowBox->append(*provideModeValue_);
    auto* chevron = Gtk::make_managed<Gtk::Image>();
    chevron->set_from_icon_name("go-next-symbolic");
    chevron->add_css_class("dim-label");
    rowBox->append(*chevron);
    provideModeRow_ = Gtk::make_managed<Gtk::Button>();
    provideModeRow_->set_child(*rowBox);
    provideModeRow_->add_css_class("flat");
    provideModeRow_->set_has_frame(false);
    provideModeRow_->set_margin_bottom(8);
    provideModeRow_->signal_clicked().connect([this] {
      if (on_open_provide_settings) on_open_provide_settings();
    });
    content->append(*provideModeRow_);
  }

  // 9a'. why an enabled provider is idle (P008): one muted line directly under
  // the provide mode row, the local reason or the server's (ApplyStatusLine),
  // and a Change that opens the provide mode where the row does. It only
  // navigates; the mode is changed there. Hidden while there is no reason.
  {
    statusLineRow_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    statusLineRow_->set_margin_start(kit::kPaneInset);
    statusLineRow_->set_margin_end(kit::kPaneInset);
    statusLineRow_->set_margin_bottom(8);
    statusLineText_ = MakeWrappedNote({}, "ur-row-note");
    statusLineText_->set_hexpand(true);
    statusLineRow_->append(*statusLineText_);
    auto* change = Gtk::make_managed<Gtk::Button>(T_("change", "Change"));
    change->add_css_class("flat");
    change->set_valign(Gtk::Align::CENTER);
    change->signal_clicked().connect([this] {
      if (on_open_provide_settings) on_open_provide_settings();
    });
    statusLineRow_->append(*change);
    statusLineRow_->set_visible(false);
    content->append(*statusLineRow_);
  }

  // 9b. the read-only extender row (N7): the connect page's row with the
  // provide mode row's chevron in place of the switch, opening the same page
  {
    auto* rowBox = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    extenderDot_ = Gtk::make_managed<Gtk::Label>();
    extenderDot_->set_valign(Gtk::Align::CENTER);
    kit::MarkDecorative(*extenderDot_);
    rowBox->append(*extenderDot_);
    auto* text = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    text->set_hexpand(true);
    text->set_valign(Gtk::Align::CENTER);
    auto* title = Gtk::make_managed<Gtk::Label>(T_("extender", "Extender"));
    title->add_css_class("ur-row-title");
    title->set_xalign(0);
    kit::MarkDecorative(*title);  // the button carries the name
    text->append(*title);
    extenderState_ = Gtk::make_managed<Gtk::Label>();
    extenderState_->add_css_class("ur-row-note");
    extenderState_->set_xalign(0);
    extenderState_->set_single_line_mode(true);
    extenderState_->set_ellipsize(Pango::EllipsizeMode::END);
    // the 380 rail holds only if a long listen failure does not ask for more;
    // the tooltip carries the whole text
    extenderState_->set_max_width_chars(34);
    kit::MarkDecorative(*extenderState_);
    text->append(*extenderState_);
    rowBox->append(*text);
    auto* chevron = Gtk::make_managed<Gtk::Image>();
    chevron->set_from_icon_name("go-next-symbolic");
    chevron->add_css_class("dim-label");
    rowBox->append(*chevron);
    extenderRow_ = Gtk::make_managed<Gtk::Button>();
    extenderRow_->set_child(*rowBox);
    extenderRow_->add_css_class("flat");
    extenderRow_->set_has_frame(false);
    extenderRow_->set_margin_bottom(8);
    extenderRow_->signal_clicked().connect([this] {
      if (on_open_provide_settings) on_open_provide_settings();
    });
    extenderRow_->set_visible(false);
    content->append(*extenderRow_);
  }

  // 9c. the Local chart of the provider series
  localChart_ = Gtk::make_managed<TransferChart>(T_("local", "Local"), TransferChart::Route::Local,
                                                 kUrGreen, kUrPink);
  localChartRow_ = MakeChartRow(kStatsChartHeight, localChart_);
  content->append(*localChartRow_);

  // 9d. the provider's relayed traffic by transport, the connect page's pane B
  // bar in its provider kind; its click opens the provider transport settings
  providerTransportRow_ = kit::MakePaneRow(-1);
  providerTransportBar_ = Gtk::make_managed<TransportBar>();
  providerTransportBar_->set_hexpand(true);
  providerTransportBar_->set_margin_top(12);
  providerTransportBar_->set_margin_bottom(12);
  providerTransportBar_->SetSurfaceColor(kUrBackground);  // the pane fill, not the card
  providerTransportBar_->on_activate = [this] { OpenProviderTransportSheet(); };
  if (auto* inner = dynamic_cast<Gtk::Box*>(providerTransportRow_->get_first_child())) {
    inner->append(*providerTransportBar_);
  }
  content->append(*providerTransportRow_);

  // 9e. the Blocked chart at half height
  blockedChart_ = Gtk::make_managed<TransferChart>(
      T_("blocked", "Blocked"), TransferChart::Route::Block, kUrCoral, kUrMutedCoral);
  // a drawing area's content height is its minimum height too, so the
  // half-height chart is fitted inside its row's hairline, or the row would
  // grow to the chart's default 128
  blockedChart_->set_content_height(kBlockedChartHeight - 1);
  blockedChartRow_ = MakeChartRow(kBlockedChartHeight, blockedChart_);
  content->append(*blockedChartRow_);

  // 9f. how often the network offered this device to clients in each minute of
  // the last hour (P008), next to the other provider plots and under their
  // gate: the Demand histogram, with the loading or unavailable line in its
  // place until there is one, so the layout does not jump. Its height follows
  // the caption's wrap (DemandChart measures it).
  demandChart_ = Gtk::make_managed<DemandChart>(
      T_("provider_status_demand", "Demand"),
      T_("provider_status_histogram_title",
         "Times clients were offered this device, per minute, last hour"),
      T_("provider_status_histogram_start", "60 min ago"),
      T_("provider_status_histogram_end", "Now"));
  demandChart_->set_margin_bottom(8);
  demandChartRow_ = kit::MakePaneRow(-1);
  if (auto* inner = dynamic_cast<Gtk::Box*>(demandChartRow_->get_first_child())) {
    inner->append(*demandChart_);
  }
  content->append(*demandChartRow_);

  // 9f'. what SN25 counted in its newest settled epoch (feature 14), beside
  // this device's own status and from the same controller (ApplyProvidedLines):
  // this device's data, with the line saying SN25 paid nothing for it while it
  // had no payout wallet; then the network's unpaid data provided, built as a
  // "Why?" row is (the label and the figure over the help line). Each row is
  // hidden while there is nothing to say.
  {
    auto row = MakePaddedRow(8);
    row.content->set_spacing(4);
    providedText_ = MakeWrappedNote({}, "ur-key");
    row.content->append(*providedText_);
    providedNotPaidText_ = MakeWrappedNote(
        T_("provided_not_paid_no_wallet", "Not paid: no payout wallet"), "ur-row-note");
    providedNotPaidText_->set_visible(false);
    row.content->append(*providedNotPaidText_);
    providedRow_ = row.root;
    providedRow_->set_visible(false);
    content->append(*providedRow_);
  }
  {
    auto row = MakePaddedRow(8);
    row.content->set_spacing(4);
    auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    auto* label =
        Gtk::make_managed<Gtk::Label>(T_("unpaid_data_provided", "Unpaid data provided"));
    label->add_css_class("ur-key");
    label->set_xalign(0);
    label->set_hexpand(true);
    label->set_wrap(true);
    kit::MarkDecorative(*label);  // the value carries "Label, value"
    line->append(*label);
    unpaidValue_ = Gtk::make_managed<Gtk::Label>();
    unpaidValue_->add_css_class("ur-value");
    unpaidValue_->set_xalign(1.f);
    line->append(*unpaidValue_);
    row.content->append(*line);
    unpaidHelpText_ = MakeWrappedNote({}, "ur-row-note");
    row.content->append(*unpaidHelpText_);
    unpaidRow_ = row.root;
    unpaidRow_->set_visible(false);
    content->append(*unpaidRow_);
  }

  // 9g. "Why?": a disclosure, collapsed by default; expanded, one row per number
  // the network ranks this device by, in the server's order, then the country
  // (RebuildWhyRows)
  {
    auto* rowBox = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    auto* label = Gtk::make_managed<Gtk::Label>(T_("provider_status_why", "Why?"));
    label->set_xalign(0);
    label->set_hexpand(true);
    rowBox->append(*label);
    whyChevron_ = Gtk::make_managed<Gtk::Image>();
    whyChevron_->set_from_icon_name("go-next-symbolic");
    whyChevron_->add_css_class("dim-label");
    kit::MarkDecorative(*whyChevron_);
    rowBox->append(*whyChevron_);
    whyRow_ = Gtk::make_managed<Gtk::Button>();
    whyRow_->set_child(*rowBox);
    whyRow_->add_css_class("flat");
    whyRow_->set_has_frame(false);
    kit::SetAccessibleLabel(*whyRow_, T_("provider_status_why", "Why?"));
    gtk_accessible_update_state(GTK_ACCESSIBLE(whyRow_->gobj()), GTK_ACCESSIBLE_STATE_EXPANDED,
                                FALSE, -1);
    whyRow_->signal_clicked().connect(sigc::mem_fun(*this, &EarningsPage::OnWhyToggled));
    whyRow_->set_visible(false);
    content->append(*whyRow_);
    whyRows_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    whyRows_->set_visible(false);
    content->append(*whyRows_);
  }
}

// ---- loads -------------------------------------------------------------------

// Independent requests, never chained: each settles its own panel, so one
// failure cannot blank the rest. Every callback may land on an SDK thread and
// is marshaled with PostToMain, then dropped if the epoch moved.
void EarningsPage::LoadEarnings() {
  if (!CanCallApi()) {
    g_message("earnings: no session; settling the panels on their empty state");
    SettleAllEmpty();
    return;
  }
  if (auto jwt = host_.ParseByJwt()) {
    ownNetworkId_ = jwt->NetworkId.value_or(std::string());
  }

  ApplyEpochs(std::nullopt, Fetch::Loading);
  ApplySnWallet(std::nullopt, Fetch::Loading);
  ApplyReliability(std::nullopt, Fetch::Loading);

  auto epoch = epoch_;
  const uint64_t seen = *epoch_;

  // 1. account points (the headline): the sdk's controller reads them, sums
  // them and keeps the figures shown when a reload fails; ApplyPoints draws
  // each snapshot it reports
  OpenAccountPoints();
  if (accountPointsVc_) accountPointsVc_->refresh();

  // 2. the per-epoch history
  sn::FetchEpochs(host_, [this, epoch, seen](std::optional<std::vector<AccountEpochRow>> rows,
                                              std::string err) {
    PostToMain([this, epoch, seen, rows = std::move(rows), err = std::move(err)] {
      if (*epoch != seen) return;
      if (!rows) {
        g_warning("earnings: account epochs failed: %s", logtext::WithoutAddresses(err).c_str());
        ApplyEpochs(std::nullopt, Fetch::Failed);
        return;
      }
      ApplyEpochs(std::move(rows), Fetch::Ready);
    });
  });

  // 4. the attached wallet — and, once known, the claims behind it
  LoadSnWallet();

  // 4b. the payout consent: the status, whatever the wallet above
  consent_.Load();

  // 4c. the one-tap key's flow for this network, read again (a key comes back
  //     here after a sign-out, a crash or a reinstall), and what URnetwork's
  //     claim relay says of the network's settlement v2 balance
  VisitKeys();
  LoadClaimStatus();
  // 4d. the capture the flag wins not claimed yet, a line each on the tile
  LoadCtfWins();

  // 5. the Top 200 tile and the Protocol card: this network's own place on
  // the board (GET /sn/top/me). A failure only hides the tile: it must not
  // shout; the card says it and offers a retry.
  protocol_->LoadMine();

  // 6. the reliability window
  host_.api().getNetworkReliability(
      [this, epoch, seen](std::optional<urnet::GetNetworkReliabilityResult> result,
                          std::optional<std::string> err) {
        PostToMain([this, epoch, seen, result = std::move(result), err = std::move(err)] {
          if (*epoch != seen) return;
          if (err || !result || result->error) {
            g_warning("earnings: getNetworkReliability failed: %s",
                      logtext::WithoutAddresses(err ? *err : "(server error)").c_str());
            ApplyReliability(std::nullopt, Fetch::Failed);
            return;
          }
          ApplyReliability(result->reliability_window, Fetch::Ready);
        });
      });
}

// The Bittensor wallet card's read: the wallet that counts for this device and
// what the network's wallets allow (Disconnect wallet, the no payout wallet
// line), then the subnet layer behind the wallet.
void EarningsPage::LoadSnWallet() {
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  sn::FetchWallet(host_, ProviderClientId(),
                  [this, epoch, seen](bool ok, std::optional<SnWalletInfo> wallet,
                                      SnWalletPayout payout, std::string err) {
    PostToMain([this, epoch, seen, ok, wallet = std::move(wallet), payout,
                err = std::move(err)] {
      if (*epoch != seen) return;
      if (!ok) {
        g_warning("earnings: sn wallet failed: %s", logtext::WithoutAddresses(err).c_str());
        ApplySnWallet(std::nullopt, Fetch::Failed);
        return;
      }
      ApplySnWallet(std::move(wallet), Fetch::Ready, payout);
      LoadWalletLayer();
    });
  });
}

// The subnet layer: the vault's view of this network's epochs, the coldkey's
// v2 accounts and the gas key. Only with an attached wallet — without one
// there is nothing to read. The claims and the accounts show Loading from here
// until this read answers: a visit, a wallet connect and every claim's end
// (its Done, or its watchdog's give-up) read them again, and only the newest
// read of each counts (snledger::NewestRead), so a read still out from before
// a claim's end, which may list what the claim paid, never lands over the
// end's.
void EarningsPage::LoadWalletLayer() {
  if (!wallet_ || !CanCallApi()) return;
  ApplyClaims(std::nullopt, 0, Fetch::Loading);
  ApplyLedger(snledger::Load::Loading, {}, {}, ledgerConfigured_);
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  const uint64_t claimsRead = claimsReads_.Start();
  const uint64_t ledgerRead = ledgerReads_.Start();
  sn::FetchClaims(host_, [this, epoch, seen, claimsRead](
                             std::optional<std::vector<SnClaimRow>> claims, int64_t total,
                             std::string err, std::optional<snpayout::EpochSchedule> schedule) {
    PostToMain([this, epoch, seen, claimsRead, claims = std::move(claims), total,
                err = std::move(err), schedule] {
      if (*epoch != seen) return;
      if (!claimsReads_.Current(claimsRead)) return;  // a newer read of the claims decides
      if (!claims) {
        g_warning("earnings: sn claims failed: %s", logtext::WithoutAddresses(err).c_str());
        if (err == sn::kNoDevice) {
          // no device this session yet: the wallet is known, the vault is
          // not, and there are no claims to keep
          ApplyClaims(std::vector<SnClaimRow>{}, 0, Fetch::Failed,
                      T_("claim_unavailable_linux", "Claiming is not available on this device yet."));
          return;
        }
        // no answer: the claims the last read listed stay, and the line
        // says why in the sdk's kind of the error
        ApplyClaims(std::nullopt, 0, Fetch::Failed, ClaimsReadFailureText(err));
        return;
      }
      ApplyClaims(std::move(claims), total, Fetch::Ready, {}, schedule);
    });
  });
  sn::FetchLedger(host_, [this, epoch, seen, ledgerRead](
                             std::optional<std::vector<snledger::Account>> accounts,
                             std::vector<snledger::UnavailablePool> unavailable, bool configured,
                             std::string err) {
    PostToMain([this, epoch, seen, ledgerRead, accounts = std::move(accounts),
                unavailable = std::move(unavailable), configured, err = std::move(err)] {
      if (*epoch != seen) return;
      if (!ledgerReads_.Current(ledgerRead)) return;  // a newer read of the accounts decides
      if (!accounts) {
        g_warning("earnings: sn ledger accounts failed: %s",
                  logtext::WithoutAddresses(err).c_str());
        ApplyLedger(snledger::Load::Unavailable, {}, {}, configured);
        return;
      }
      ApplyLedger(snledger::Load::Ready, *accounts, unavailable, configured);
    });
  });
  LoadGas();
}

// The gas key and its balance, which both sheets' top-up and Claim follow. The
// newest read decides (snledger::NewestRead): one from before a claim spent gas
// never lands over a read since.
void EarningsPage::LoadGas() {
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  const uint64_t read = gasReads_.Start();
  sn::FetchGas(host_, [this, epoch, seen, read](std::optional<SnGasInfo> gas, std::string err) {
    PostToMain([this, epoch, seen, read, gas = std::move(gas), err = std::move(err)] {
      if (*epoch != seen) return;
      if (!gasReads_.Current(read)) return;  // a newer read of the gas decides
      if (!gas) g_message("earnings: sn gas key unavailable: %s",
                          logtext::WithoutAddresses(err).c_str());
      ApplyGas(std::move(gas));
    });
  });
}

void EarningsPage::LoadLeaderboard() {
  if (!CanCallApi()) {
    g_message("earnings: no session; the leaderboard is left unasked");
    ApplyRanking(std::nullopt, false);
    ApplyLeaderboard(std::nullopt, Fetch::NoSession);
    return;
  }
  leaderboardState_ = Fetch::Loading;
  kit::SetTextOrCollapse(*leaderboardStatus_, T_("loading", "Loading..."));
  if (auto jwt = host_.ParseByJwt()) {
    ownNetworkId_ = jwt->NetworkId.value_or(std::string());
  }

  auto epoch = epoch_;
  const uint64_t seen = *epoch_;

  host_.api().getNetworkLeaderboardRanking(
      [this, epoch, seen](std::optional<urnet::GetNetworkRankingResult> result,
                          std::optional<std::string> err) {
        PostToMain([this, epoch, seen, result = std::move(result), err = std::move(err)] {
          if (*epoch != seen) return;
          if (err || !result || result->error || !result->network_ranking) {
            g_warning("earnings: getNetworkLeaderboardRanking failed: %s",
                      logtext::WithoutAddresses(
                          err ? *err
                              : (result && result->error ? result->error->message : "(no ranking)"))
                          .c_str());
            ApplyRanking(std::nullopt, false);
            return;
          }
          ApplyRanking(result->network_ranking, true);
        });
      });

  host_.api().getLeaderboard(
      urnet::GetLeaderboardArgs{},
      [this, epoch, seen](std::optional<urnet::LeaderboardResult> result,
                          std::optional<std::string> err) {
        PostToMain([this, epoch, seen, result = std::move(result), err = std::move(err)] {
          if (*epoch != seen) return;
          // `!result->earners` is part of the FAILURE predicate: a nil Go
          // result arrives as an engaged optional whose fields are all unset
          if (err || !result || result->error || !result->earners) {
            g_warning("earnings: getLeaderboard failed: %s",
                      logtext::WithoutAddresses(
                          err ? *err
                              : (result && result->error ? result->error->message
                                                         : "(no earners in the result)"))
                          .c_str());
            ApplyLeaderboard(std::nullopt, Fetch::Failed);
            return;
          }
          g_message("earnings: getLeaderboard ok: %zu earner(s)", result->earners->size());
          ApplyLeaderboard(result->earners, Fetch::Ready);
        });
      });
}

// ---- appliers ----------------------------------------------------------------

void EarningsPage::OpenAccountPoints() {
  if (accountPointsVc_) return;  // open for this session
  try {
    urnet::AccountPointsViewController controller = host_.api().openAccountPointsViewController();
    if (!controller) {
      g_warning("earnings: the api opened no account points controller");
      return;
    }
    accountPointsVc_.emplace(std::move(controller));
    auto alive = alive_;
    accountPointsOpen_ = std::make_shared<bool>(true);
    auto open = accountPointsOpen_;
    // on a goroutine of the controller's: marshal only, and drop a change of
    // a controller since closed
    accountPointsSub_.emplace(accountPointsVc_->addSnapshotListener(
        [this, alive, open](std::optional<urnet::AccountPointsSnapshot> snapshot) {
          if (!snapshot) return;
          PostToMain([this, alive, open, snapshot = std::move(*snapshot)] {
            if (!*alive || !*open) return;
            ApplyPoints(snapshot);
          });
        }));
    // a listener hears only later changes: the state now
    ApplyPoints(accountPointsVc_->getSnapshot().value_or(urnet::AccountPointsSnapshot{}));
  } catch (const std::exception& e) {
    g_warning("earnings: the account points controller could not be opened: %s", e.what());
    CloseAccountPoints();
  }
}

void EarningsPage::CloseAccountPoints() {
  // the listener first: nothing is posted for the controller that closes
  accountPointsSub_.reset();
  if (accountPointsOpen_) *accountPointsOpen_ = false;
  accountPointsOpen_.reset();
  if (accountPointsVc_) {
    try {
      accountPointsVc_->close();
    } catch (const std::exception& e) {
      g_warning("earnings: the account points controller could not be closed: %s", e.what());
    }
    accountPointsVc_.reset();
  }
}

void EarningsPage::ApplyPoints(const urnet::AccountPointsSnapshot& snapshot) {
  points_ = snapshot;
  // the sdk's load state: the card stays through a reload and a failed one;
  // only the first load, and a failure with nothing shown, put it away
  if (snapshot.load_state == urnet::AccountPointsLoadLoaded) {
    kit::SetTextOrCollapse(*pointsStatus_, {});
    pointsCard_->set_visible(true);
    RebuildPointsCard();
    return;
  }
  if (snapshot.load_state == urnet::AccountPointsLoadFailed) {
    kit::SetTextOrCollapse(*pointsStatus_, T_("something_went_wrong", "Something went wrong."));
  } else {
    kit::SetTextOrCollapse(*pointsStatus_, T_("loading", "Loading..."));
  }
  pointsCard_->set_visible(false);
  RemoveAllChildren(*pointsPanel_);
}

void EarningsPage::ApplyEpochs(std::optional<std::vector<AccountEpochRow>> epochs, Fetch state) {
  epochsState_ = state;
  if (state == Fetch::Loading) {
    kit::SetTextOrCollapse(*historyStatus_, T_("loading", "Loading..."));
    return;
  }
  if (state == Fetch::Failed) {
    epochs_.clear();
    kit::SetTextOrCollapse(*historyStatus_, T_("something_went_wrong", "Something went wrong."));
    RemoveAllChildren(*historyPanel_);
    ApplyLedgerMeta();
    return;
  }
  epochs_ = epochs.value_or(std::vector<AccountEpochRow>{});
  // newest first, whatever order the server promised
  std::stable_sort(epochs_.begin(), epochs_.end(),
                   [](const AccountEpochRow& a, const AccountEpochRow& b) {
                     return a.epoch > b.epoch;
                   });
  kit::SetTextOrCollapse(*historyStatus_, {});
  RebuildHistory();
}

void EarningsPage::ApplySnWallet(std::optional<SnWalletInfo> wallet, Fetch state,
                                 std::optional<SnWalletPayout> payout) {
  walletState_ = state;
  walletPayout_ = state == Fetch::Ready ? payout : std::nullopt;
  if (state == Fetch::Loading) {
    kit::SetTextOrCollapse(*walletStatus_, T_("loading", "Loading..."));
    RebuildWalletBlock();
    return;
  }
  if (state == Fetch::Failed) {
    wallet_.reset();
    kit::SetTextOrCollapse(*walletStatus_, T_("something_went_wrong", "Something went wrong."));
  } else {
    wallet_ = std::move(wallet);
    if (wallet_ && wallet_->coldkeySs58.empty()) wallet_.reset();
    kit::SetTextOrCollapse(*walletStatus_, {});
  }
  if (!wallet_) {
    // no wallet: the subnet layer is empty by definition, an answer that
    // needs no read, and a read still out for the coldkey before counts no
    // more (snledger::NewestRead)
    claimsReads_.Start();
    ledgerReads_.Start();
    claims_.clear();
    claimsTotal_ = {};
    claimsState_ = Fetch::Ready;
    claimsFailure_.clear();
    schedule_.reset();
    ledgerAccounts_.clear();
    ledgerUnavailable_.clear();
    ledgerLoad_ = snledger::Load::Ready;
  }
  RebuildWalletBlock();
  RebuildPayoutLine();
  RebuildUnclaimedTile();
  RebuildLedgerTile();
  RebuildHistory();  // the alpha column follows the wallet
}

void EarningsPage::ApplyClaims(std::optional<std::vector<SnClaimRow>> claims,
                               int64_t totalClaimableRao, Fetch state,
                               const Glib::ustring& failure,
                               std::optional<snpayout::EpochSchedule> schedule) {
  claimsState_ = state;
  claimsFailure_ = failure;
  // An answer replaces the claims: a read's (Ready), or none to keep (no
  // device this session). A read that failed with no answer keeps the claims
  // the last read listed and says why (owner, 2026-12-08: "Fix now, through
  // the SDK"; Android's behaviour on every app); the sheet's Claim still waits
  // for a read that answers (claimsState_).
  if (claims) {
    claims_ = std::move(*claims);
    // an answer for the wallet sets the total, by the sdk's rule; none to keep
    // leaves it unknown, "-"
    claimsTotal_ = state == Fetch::Ready && wallet_.has_value()
                       ? urnet::snClaimsTotalAfterRead(claimsTotal_, true, totalClaimableRao)
                             .value_or(urnet::SnClaimsTotal{})
                       : urnet::SnClaimsTotal{};
    schedule_ = state == Fetch::Ready ? schedule : std::nullopt;
  } else if (state == Fetch::Failed) {
    // a failed read keeps the total, unknown if no read has answered
    claimsTotal_ =
        urnet::snClaimsTotalAfterRead(claimsTotal_, false, 0).value_or(urnet::SnClaimsTotal{});
  } else if (state == Fetch::Loading) {
    // a read out keeps the last known total, the sdk's rule: never "-" again
    claimsTotal_ = urnet::snClaimsTotalReadStarted(claimsTotal_).value_or(urnet::SnClaimsTotal{});
  }
  RebuildPayoutLine();
  RebuildUnclaimedTile();
  RebuildHistory();
  FeedKeyEarnings();
  // a v1 sheet open meanwhile: its Claim waits while the claims are read
  // again, and no longer once they answered (OpenClaimSheet's claim_held)
  if (auto open = claimSheet_.lock()) open->Redraw();
}

void EarningsPage::ApplyGas(std::optional<SnGasInfo> gas) {
  gas_ = std::move(gas);
  if (auto sheet = claimSheet_.lock()) sheet->SetGas(gas_);
  if (auto sheet = ledgerClaimSheet_.lock()) sheet->SetGas(gas_);
}

void EarningsPage::ApplyLedger(snledger::Load load, std::vector<snledger::Account> accounts,
                               std::vector<snledger::UnavailablePool> unavailable,
                               bool claimConfigured) {
  ledgerLoad_ = load;
  ledgerAccounts_ = std::move(accounts);
  ledgerUnavailable_ = std::move(unavailable);
  ledgerConfigured_ = claimConfigured;
  RebuildLedgerTile();
  FeedKeyEarnings();
  // a v2 sheet open meanwhile: its Claim waits while the accounts are read
  // again, and no longer once they answered (OnLedgerClaim's claim_held)
  if (auto open = ledgerClaimSheet_.lock()) open->Redraw();
}

void EarningsPage::ApplyReliability(std::optional<urnet::ReliabilityWindow> window,
                                    Fetch state) {
  reliabilityState_ = state;
  lastReliability_ = window;
  lastReliabilityState_ = state;
  if (!providingEnabled_) {
    // providing is off: the chart hides and the group says so, the same gate
    // and message as the stats widget
    kit::SetTextOrCollapse(*reliabilityStatus_, T_("providing_disabled", "Providing is disabled"));
    reliabilityCard_->set_visible(false);
    return;
  }
  if (state == Fetch::Loading) {
    kit::SetTextOrCollapse(*reliabilityStatus_, T_("loading", "Loading..."));
    reliabilityCard_->set_visible(false);
    return;
  }
  if (state == Fetch::Failed) {
    reliability_.reset();
    kit::SetTextOrCollapse(*reliabilityStatus_,
                           T_("something_went_wrong", "Something went wrong."));
    reliabilityCard_->set_visible(false);
    return;
  }
  reliability_ = std::move(window);
  if (!reliability_) {
    kit::SetTextOrCollapse(*reliabilityStatus_,
                           T_("site_app_no_reliability", "No reliability data yet."));
    reliabilityCard_->set_visible(false);
    return;
  }
  kit::SetTextOrCollapse(*reliabilityStatus_, {});
  reliabilityCard_->set_visible(true);
  RebuildReliabilityCard();
}

void EarningsPage::ApplyRanking(std::optional<urnet::NetworkRanking> ranking, bool ok) {
  if (!ok || !ranking) {
    SetStatValue(netProvidedValue_, T_("net_provided", "Net Provided"), {}, false);
    SetStatValue(rankValue_, T_("current_ranking", "Current Ranking"), {}, false);
    return;
  }
  SetStatValue(netProvidedValue_, T_("net_provided", "Net Provided"),
               FormatMiB(ranking->net_mib_count), true);
  const bool ranked = ranking->leaderboard_rank > 0;
  SetStatValue(rankValue_, T_("current_ranking", "Current Ranking"),
               ranked ? Glib::ustring("#" + std::to_string(ranking->leaderboard_rank))
                      : Glib::ustring(),
               ranked);
  rankingPublic_ = ranking->leaderboard_public;
  SetRankingToggle(rankingPublic_);  // through the echo guard, never bare
}

void EarningsPage::ApplyLeaderboard(std::optional<urnet::LeaderboardEarnersList> earners,
                                    Fetch state) {
  leaderboardState_ = state;
  if (state == Fetch::Loading) {
    kit::SetTextOrCollapse(*leaderboardStatus_, T_("loading", "Loading..."));
    return;
  }
  if (state == Fetch::NoSession) {
    leaderboardRequested_ = false;
    leaderboard_.clear();
    leaderboardCount_ = 0;
    RemoveAllChildren(*leaderboardRows_);
    kit::SetTextOrCollapse(*leaderboardStatus_,
                           T_("please_login_to_urnetwork", "Please login to URnetwork"));
    ApplyLedgerMeta();
    return;
  }
  if (state == Fetch::Failed) {
    leaderboardRequested_ = false;  // retryable on the next look
    leaderboard_.clear();
    leaderboardCount_ = 0;
    RemoveAllChildren(*leaderboardRows_);
    kit::SetTextOrCollapse(*leaderboardStatus_,
                           T_("something_went_wrong", "Something went wrong."));
    ApplyLedgerMeta();
    return;
  }
  leaderboard_ = earners.value_or(urnet::LeaderboardEarnersList{});
  leaderboardCount_ = static_cast<int>(leaderboard_.size());
  if (leaderboard_.empty()) {
    RemoveAllChildren(*leaderboardRows_);
    kit::SetTextOrCollapse(
        *leaderboardStatus_,
        T_("site_app_leaderboard_empty", "No networks on the leaderboard yet."));
    ApplyLedgerMeta();
    return;
  }
  kit::SetTextOrCollapse(*leaderboardStatus_, {});
  RebuildLeaderboard();
}

// ---- rebuilders --------------------------------------------------------------

void EarningsPage::RebuildPointsCard() {
  RemoveAllChildren(*pointsPanel_);
  pointsPanel_->append(*BuildPointsBreakdown(points_));
}

// How and when SN payouts happen, under the points. The decision is
// snpayout::PayoutLineFor's; the times are the reader's local time, with the
// zone's offset taken at each instant. Claim opens the claim sheet and Set
// coldkey the coldkey flow, the same handlers as the unclaimed tile's button
// and the Bittensor block's.
void EarningsPage::RebuildPayoutLine() {
  if (payoutCard_ == nullptr) return;
  // the SDK says the consent pays the key on this device: the network has a
  // coldkey before the wallet read lists one, so the line never asks for one
  const bool paysKeyHere = keys_->Card().pays_key_on_this_device;
  const snpayout::PayoutLineView view = snpayout::PayoutLineFor(
      walletState_ == Fetch::Ready || paysKeyHere, wallet_.has_value() || paysKeyHere,
      claimsTotal_.claimable_rao, schedule_,
      g_get_real_time() / 1000, [](int64_t millis) {
        return snpayout::FormatScheduleTime(millis, LocalUtcOffsetMinutes(millis));
      });
  const bool shown = view.kind != snpayout::LineKind::Hidden;
  payoutCard_->set_visible(shown);
  if (!shown) return;
  const bool setColdkey = view.kind == snpayout::LineKind::SetColdkey;
  payoutText_->set_text(
      setColdkey ? Glib::ustring(T_("set_coldkey_to_get_paid",
                                    "Set your Bittensor coldkey to get paid"))
                 : Glib::ustring(T_("sn_payout_schedule",
                                    "Earnings settle every epoch and are paid in SN25α to your "
                                    "Bittensor coldkey when you claim them.")));
  kit::SetTextOrCollapse(
      *payoutTimes_,
      view.showTimes
          ? Glib::ustring(Format(T_("sn_payout_schedule_times",
                                    "This epoch ends {0}. Claim your share from {1} until {2}."),
                                 view.epochEnd, view.claimOpen, view.expiry))
          : Glib::ustring());
  setColdkeyButton_->set_visible(setColdkey);
  payoutClaimButton_->set_visible(view.showClaim);
  // as the tile's Claim: while the claims read is out (after a visit, a wallet
  // connect or a claim's Done) the total is the read before it's, which may
  // still count what a claim paid
  payoutClaimButton_->set_sensitive(
      view.showClaim && snpayout::V1ClaimEnabled(claim_.InFlight(), claimsState_ == Fetch::Ready,
                                                 claimsTotal_.claimable_rao, Claiming()));
}

void EarningsPage::RebuildUnclaimedTile() {
  if (unclaimedCard_ == nullptr) return;
  const bool connected = wallet_.has_value() && walletState_ == Fetch::Ready;
  unclaimedCard_->set_visible(connected);
  if (!connected) return;
  const bool ready = claimsState_ == Fetch::Ready;
  // a failed read shows the claims the last read listed, with why; a total no
  // read has answered is unknown, the sdk's word, and "-"; a read out keeps
  // the last known total (owner, 2026-12-08, through the coordinator)
  const bool known = claimsTotal_.known;
  const std::string figure = known ? FormatAlphaRao(claimsTotal_.claimable_rao) : std::string("-");
  unclaimedValue_->set_markup("<span foreground='" + HexForMarkup(kProGold) + "' size='" +
                              std::to_string(24 * PANGO_SCALE) + "'>" +
                              Glib::Markup::escape_text(figure) + "</span>");
  kit::SetAccessibleLabel(*unclaimedValue_,
                          Glib::ustring(T_("unclaimed", "Unclaimed")) + ", " + figure);
  Glib::ustring status;
  if (claimsState_ == Fetch::Loading) {
    status = T_("loading", "Loading...");
  } else if (claimsState_ == Fetch::Failed) {
    status = claimsFailure_.empty()
                 ? Glib::ustring(T_("something_went_wrong", "Something went wrong."))
                 : claimsFailure_;
  } else if (claimsTotal_.claimable_rao <= 0) {
    status = T_("no_claims_yet_linux",
                "Nothing to claim yet. Alpha accrues from the next finalized epoch.");
  }
  kit::SetTextOrCollapse(*unclaimedStatus_, status);
  // Claim waits while a claim is in flight, but the v1 claim's own opens its
  // sheet on the claim in progress, whatever the read says, as the v2 tile's
  // does for its claim; and it waits for the claims read, which a claim's Done
  // starts again
  claimButton_->set_sensitive(
      snpayout::V1ClaimEnabled(claim_.InFlight(), ready, claimsTotal_.claimable_rao, Claiming()));
  // the first claim tile shown carries the claim card's disclaimer
  SetBittensorFundsDisclaimer(*unclaimedDisclaimer_, keys_->Card().claim_funds_disclaimer);
}

// The Settlement v2 tile under the unclaimed one: snledger::SectionFor's
// decision, with the alpha in the app's formatting. Claim opens the v2 claim
// dialog. URnetwork's claim relay (ClaimRelay.hpp) takes the Claim's place
// while it says something, and a network with no wallet here sees the balance
// the relay claims for its consent. Each pool's account is its own row, named
// by its kind beside a capture the flag account; a pool the server could not
// read says so in its row, an account below the claim minimum says so too,
// and a line for each capture the flag win not claimed yet closes the rows.
void EarningsPage::RebuildLedgerTile() {
  if (ledgerCard_ == nullptr) return;
  const bool connected = wallet_.has_value() && walletState_ == Fetch::Ready;
  // while the v2 claim is in flight, Claim opens its sheet on its rows
  const snledger::SectionView view =
      snledger::SectionFor(connected, ledgerLoad_, ledgerAccounts_, ledgerUnavailable_,
                           TransferFloorRao(), ledgerConfigured_, Claiming(), FormatAlphaRao,
                           ledgerClaim_.InFlight());
  const bool relayOnly = !view.visible && LedgerTileShowsRelayOnly();
  ledgerCard_->set_visible(view.visible || relayOnly);
  if (!view.visible && !relayOnly) return;
  RemoveAllChildren(*ledgerRows_);
  if (relayOnly) {
    const std::vector<snledger::RelayAccount> relayAccounts = RelayAccountsOf(*claimStatus_);
    const std::string coldkey = claimStatus_->coldkey_ss58.value_or(std::string());
    const std::vector<snledger::UnavailablePool> unavailable =
        UnavailablePoolsOf(claimStatus_->unavailable_pools);
    const int64_t floorRao = claimStatus_->transfer_floor_rao;
    // with none of the coldkey's pools read there is no sum to show, only the
    // unavailable rows: never a zero
    if (snledger::RelayTotalKnown(relayAccounts, coldkey, unavailable)) {
      const Glib::ustring claimableLabel = T_("sn_ledger_claimable", "Claimable");
      const std::string claimable = FormatAlphaRao(claimStatus_->claimable_rao);
      auto* block = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
      block->append(*MakeSizedLabel(claimableLabel, 12, "ur-caption"));
      auto* value = MakeGoldLabel(claimable, 34, /*condensed=*/true);
      kit::SetAccessibleLabel(*value, claimableLabel + ", " + claimable);
      block->append(*value);
      // the sum is one account below the claim minimum: it says so, as the
      // wallet's lone account does
      if (snledger::RelayTileSumUnderFloor(relayAccounts, coldkey, unavailable, floorRao)) {
        block->append(*MakeWrappedNote(
            T_("sn_ledger_pool_under_floor", "Below the claim minimum"), "ur-row-note"));
      }
      ledgerRows_->append(*block);
    }
    // what the sum adds up, pool by pool, and the pools it leaves out, so it is
    // not read as theirs too; Pending, with why, is the relay's part below
    AppendRelayRows(*ledgerRows_,
                    snledger::RelayTileRowsFor(relayAccounts, coldkey, unavailable, floorRao),
                    [this](const std::string& url) { OpenLink(url); }, /*pendingPill=*/false);
  }
  for (const snledger::AccountView& account : view.accounts) {
    auto* block = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
    if (account.pool != snledger::PoolName::None) {
      block->append(*MakeSizedLabel(LedgerPoolName(account.pool, account.noId), 12, "ur-caption"));
    }
    if (account.unavailable) {
      // its pool could not be read: no figure, never a zero, and the other
      // rows as usual
      block->append(*MakeWrappedNote(
          T_("sn_ledger_pool_unavailable", "Unavailable right now"), "ur-row-note"));
      ledgerRows_->append(*block);
      continue;
    }
    const Glib::ustring claimableLabel = T_("sn_ledger_claimable", "Claimable");
    block->append(*MakeSizedLabel(claimableLabel, 12, "ur-caption"));
    auto* claimable = MakeGoldLabel(account.claimable, 34, /*condensed=*/true);
    kit::SetAccessibleLabel(*claimable, claimableLabel + ", " + account.claimable);
    block->append(*claimable);
    auto* cells = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
    cells->append(*MakeStatCell(T_("sn_ledger_paid", "Paid"), account.paid));
    cells->append(*MakeStatCell(T_("sn_ledger_earned", "Earned"), account.earned));
    block->append(*cells);
    if (!account.pendingIncrease.empty()) {
      block->append(*MakeWrappedNote(
          Format(T_("sn_ledger_pending", "Pending: +{}, awaiting finalization"),
                 account.pendingIncrease),
          "ur-row-note"));
    }
    if (account.underFloor) {
      // no claim moves it until it rises: it counts for no Claim
      block->append(*MakeWrappedNote(
          T_("sn_ledger_pool_under_floor", "Below the claim minimum"), "ur-row-note"));
    }
    ledgerRows_->append(*block);
  }
  // every capture the flag win not claimed yet, newest first: one of a
  // country's slots, by role
  for (const snledger::WonLine& won : snledger::WonLinesFor(ctfWins_.Wins())) {
    const std::string country = CountryNameOrCode(won.country);
    ledgerRows_->append(*MakeWrappedNote(
        won.slot == snledger::WonSlot::Provider
            ? Format(T_("sn_ctf_won_provider_slot", "You won one of the {} provider slots"), country)
            : Format(T_("sn_ctf_won_extender_slot", "You won one of the {} extender slots"), country),
        "ur-row-note"));
  }
  Glib::ustring status;
  switch (view.status) {
    case snledger::Status::None:
      break;
    case snledger::Status::Loading:
      status = T_("loading", "Loading...");
      break;
    case snledger::Status::Unavailable:
      status = T_("sn_ledger_unavailable", "Unavailable");
      break;
    case snledger::Status::NothingYet:
      status = T_("no_claims_yet_linux",
                  "Nothing to claim yet. Alpha accrues from the next finalized epoch.");
      break;
  }
  kit::SetTextOrCollapse(*ledgerStatus_, status);
  // the relay's part, while it says something or its claim is the latest, in
  // place of the device's own Claim, which stays as its fallback link
  const bool relay = claimStatus_ && !claimStatus_->error &&
                     (claimStatus_->action != urnet::SnClaimActionNone ||
                      0 < claimStatus_->claimable_rao || claimStatus_->shows_claimed);
  RemoveAllChildren(*ledgerRelay_);
  ledgerRelay_->set_visible(relay);
  if (relay) {
    AppendClaimRelaySection(
        *ledgerRelay_, *claimStatus_, [this] { OnRelayClaimNow(); }, [this] { OnLedgerClaim(); },
        [this](const std::string& url) { OpenLink(url); });
  }
  ledgerClaimButton_->set_visible(!relay && view.showClaim);
  ledgerClaimButton_->set_sensitive(view.claimEnabled);
  // the pool's account and the capture the flag account, claimed together
  ledgerClaimButton_->set_label(view.claimBoth ? T_("sn_ledger_claim_both", "Claim both")
                                               : T_("claim", "Claim"));
  // the claim card's disclaimer when this is the first claim tile on Earnings:
  // with a wallet here the unclaimed tile above carries it
  SetBittensorFundsDisclaimer(*ledgerDisclaimer_,
                              connected ? std::string(urnet::BittensorFundsDisclaimerNone)
                                        : keys_->Card().claim_funds_disclaimer);
}

void EarningsPage::RebuildWalletBlock() {
  if (walletConnectedPanel_ == nullptr) return;
  const bool connected = wallet_.has_value() && walletState_ == Fetch::Ready;
  walletConnectedPanel_->set_visible(connected);
  if (connected) {
    walletAddressLabel_->set_text(ShortSs58(wallet_->coldkeySs58));
    walletAddressLabel_->set_tooltip_text(wallet_->coldkeySs58);
    kit::SetAccessibleLabel(*walletAddressLabel_,
                            Glib::ustring(T_("bittensor_wallet", "Bittensor wallet")) + ", " +
                                wallet_->coldkeySs58);
    changeWalletButton_->set_sensitive(!connecting_ && !consent_.Busy());
  }
  // Disconnect wallet only while the wallet read says one can go
  disconnectWalletButton_->set_visible(connected && walletPayout_ &&
                                       walletPayout_->disconnectable);
  disconnectWalletButton_->set_sensitive(!connecting_ && !consent_.Busy());
  // the one-tap key on this device, while no wallet is read: its address, and
  // whether the consent pays it yet
  const bool keyPanel = KeyPanelShows();
  walletKeyPanel_->set_visible(keyPanel);
  if (keyPanel) {
    const urnet::BittensorLocalKeyCard& card = keys_->Card();
    const bool linked = card.pays_key_on_this_device;
    walletKeyIcon_->set_from_icon_name(linked ? "emblem-ok-symbolic" : "dialog-password-symbolic");
    walletKeyAddress_->set_text(ShortSs58(card.stored_address));
    walletKeyAddress_->set_tooltip_text(card.stored_address);
    kit::SetAccessibleLabel(*walletKeyAddress_,
                            Glib::ustring(T_("bittensor_wallet", "Bittensor wallet")) + ", " +
                                card.stored_address);
    walletKeyNote_->set_text(
        linked ? T_("wallet_connected_to_protocol",
                    "Connected to the UR protocol. Claims land here. Alpha accrues from the next "
                    "epoch after connecting.")
               : T_("bittensor_key_card_not_linked",
                    "Your key is on this device, but payouts aren't set up yet."));
  }
  const bool offerConnect =
      walletState_ != Fetch::Loading && (!connected || changingWallet_) && !keyPanel;
  walletConnectPanel_->set_visible(offerConnect);
  // a link label keeps its markup; only its visibility follows the wallet state
  walletConnectNote_->set_visible(!connected);
  // the read found no wallet attached to the network: nothing can be paid out
  walletNoPayoutNote_->set_visible(!connected && walletPayout_ && !walletPayout_->hasWallet);
  // the bridge carries one wallet flow at a time: a consent signing holds it too
  const bool bridgeBusy = connecting_ || consent_.Busy();
  connectBridgeButton_->set_sensitive(!bridgeBusy);
  manualToggleButton_->set_sensitive(!bridgeBusy);
  manualPanel_->set_visible(manualEntryOpen_);
  const std::string typed = TrimWhitespace(walletAddressBox_->get_text().raw());
  const bool checked = check_.has_value() && !typed.empty() && checkedAddress_ == typed &&
                       check_->validSyntax && !check_->banned;
  connectManualButton_->set_sensitive(checked && !bridgeBusy);
  kit::SetTextOrCollapse(
      *connectingStatus_,
      connecting_ ? Glib::ustring(T_("opening_bittensor_wallet_in_browser",
                                     "Opening your Bittensor wallet in the browser…"))
                  : Glib::ustring());
  RebuildConsentSection();  // its button follows the connect's hold on the bridge
}

void EarningsPage::RebuildTop200() {
  if (top200Panel_ == nullptr) return;
  RemoveAllChildren(*top200Panel_);
  top200ClaimButton_ = nullptr;
  // the tile reads this network's place on the Protocol board (GET /sn/top/me),
  // so it shows the projected position, margin and label the board does
  const protocol_board::Tile tile =
      protocol_board::TileFor(protocol_->Mine(), protocol_->SignedIn(), ProtocolBoardWords());
  const bool show = tile.kind != protocol_board::TileKind::Hidden;
  // a claimed spot, from before it starts: its own claim is read beside it, as
  // it can have more devices to bind until then
  const bool claimed = tile.kind == protocol_board::TileKind::Claimed ||
                       tile.kind == protocol_board::TileKind::Starting;
  spotTileOffers_ = show && (claimed || tile.bindingOpen);
  spotTile_ = SpotTileNow();
  top200Card_->set_visible(show);
  ApplySpotTileShown();
  if (!show) return;
  // Sign fleet binding, once binding is open: a binding lasts up to 12 epochs,
  // and new devices join the fleet after the spot is bound
  const auto signButton = [this, &tile] {
    auto* sign = Gtk::make_managed<Gtk::Button>(tile.signText);
    sign->add_css_class("ur-btn-secondary");
    sign->set_halign(Gtk::Align::START);
    sign->set_margin_top(4);
    sign->signal_clicked().connect([this] { OpenTop200SignSheet(std::nullopt, false); });
    return sign;
  };
  // the gold tile while the spot is to be claimed; the status card once bound
  auto* card = claimed ? Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8) : MakeGoldTile();
  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  auto* title = MakeGoldLabel(tile.title, 14);
  title->set_hexpand(true);
  line->append(*title);
  if (!tile.labelText.empty()) line->append(*MakeProtocolLabelChip(tile.label, tile.labelText));
  card->append(*line);
  // "#173" and "projected · 12% above the Top 200 line"; a starting spot may
  // have no rank yet
  if (!tile.position.empty()) {
    auto* place = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    auto* position = MakeCondensedValue(tile.position, 30);
    position->set_valign(Gtk::Align::END);
    place->append(*position);
    auto* projected = MakeSizedLabel(tile.projectedLine, 13, "ur-key");
    projected->set_hexpand(true);
    projected->set_max_width_chars(40);
    projected->set_valign(Gtk::Align::END);
    projected->set_margin_bottom(4);
    place->append(*projected);
    kit::SetAccessibleLabel(*place, tile.position + " " + tile.projectedLine);
    kit::MarkDecorative(*position);
    kit::MarkDecorative(*projected);
    card->append(*place);
  }
  if (claimed) {
    if (!tile.starts.empty()) card->append(*MakeWrappedNote(tile.starts, "ur-value"));
    // each bound fleet: its UID, the validator's rank and its selection
    for (const protocol_board::TileFleet& fleet : tile.fleets) {
      auto* status = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
      auto* text = MakeSizedLabel(fleet.status, 13, "ur-value");
      text->set_hexpand(true);
      status->append(*text);
      if (!fleet.selection.empty()) {
        status->append(*MakeProtocolLabelChip(fleet.selected ? protocol_board::Label::Likely
                                                              : protocol_board::Label::Unlikely,
                                              fleet.selection));
      }
      card->append(*status);
    }
    card->append(*MakeWrappedNote(tile.boundDetail, "ur-row-note"));
    if (!tile.demotion.empty()) card->append(*MakeWrappedNote(tile.demotion, "ur-danger-text"));
    auto* open = Gtk::make_managed<Gtk::Button>(T_("top200_claim_open", "See your spot"));
    open->add_css_class("flat");
    open->add_css_class("ur-key-link");
    open->set_halign(Gtk::Align::START);
    open->signal_clicked().connect([this] { OpenTop200Screen(); });
    card->append(*open);
    if (tile.showSign) card->append(*signButton());
  } else {
    card->append(*MakeWrappedNote(tile.body, "ur-key"));
    if (!tile.bindingOpen) {
      // the note in the claim button's place: nothing invites registering early
      auto* soon = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
      soon->add_css_class("ur-protocol-prompt");
      soon->append(*MakeSizedLabel(tile.soonTitle, 14, "ur-value"));
      soon->append(*MakeWrappedNote(tile.soonBody, "ur-row-note"));
      card->append(*soon);
    } else {
      // the one tap: what it does, what it costs and its warning are read above
      // the button, the claim's own texts. Until the claim offers the tap, the
      // button opens the Top 200 screen, which says where it stands.
      for (const std::string* text :
           {&spotTile_.title, &spotTile_.body, &spotTile_.detail, &spotTile_.warning}) {
        if (text->empty()) continue;
        card->append(*MakeWrappedNote(
            *text, text == &spotTile_.warning ? "ur-protocol-borderline" : "ur-key"));
      }
      auto* button = MakeGoldButton(spotTile_.tap ? spotTile_.label : tile.claimText);
      button->set_margin_top(4);
      button->signal_clicked().connect([this] { OnTop200Claim(); });
      top200ClaimButton_ = button;
      card->append(*button);
      if (tile.showSign) card->append(*signButton());
      if (!tile.borderline.empty()) {
        card->append(*MakeWrappedNote(tile.borderline, "ur-protocol-borderline"));
      }
      if (!tile.warning.empty() && spotTile_.warning.empty()) {
        card->append(*MakeWrappedNote(tile.warning, "ur-row-note"));
      }
    }
  }
  auto* see = Gtk::make_managed<Gtk::Button>(tile.seeBoard);
  see->add_css_class("flat");
  see->set_halign(Gtk::Align::START);
  see->signal_clicked().connect([this] { ShowProtocolBoard(); });
  card->append(*see);
  top200Panel_->append(*card);
}

void EarningsPage::RebuildHistory() {
  if (historyPanel_ == nullptr) return;
  RemoveAllChildren(*historyPanel_);
  if (epochsState_ != Fetch::Ready) {
    ApplyLedgerMeta();
    return;
  }
  if (epochs_.empty()) {
    auto* empty = kit::MakeEmptyStateCard(
        "", T_("no_points_yet", "No epochs yet. Points appear after your first finalized epoch."));
    empty->set_margin(16);
    historyPanel_->append(*empty);
  } else {
    const bool withAlpha = wallet_.has_value() && walletState_ == Fetch::Ready;
    // textColumns = 2: epoch and share read left as text, the figures right
    std::vector<int> weights{2, 3, 3};
    std::vector<Glib::ustring> titles{T_("epoch_column_epoch_linux", "Epoch"),
                                      T_("epoch_column_share_linux", "Share of block"),
                                      T_("epoch_column_points_linux", "Points")};
    if (withAlpha) {
      weights = {2, 3, 3, 3, 2};
      titles.push_back(kAlphaSymbol);
      titles.push_back(T_("epoch_column_status_linux", "Status"));
    }
    historyPanel_->append(*kit::MakePaneTableHeader(weights, titles, 2));
    for (const auto& row : epochs_) {
      auto cells = kit::MakePaneTableRow(weights, 36, 2);
      cells.cells[0]->set_text(std::to_string(row.epoch));
      // a paid share under 0.01% reads "<0.01%", never 0
      cells.cells[1]->set_text(FormatEpochShare(row.shareBps, row.amountRao));
      cells.cells[2]->set_text(FormatPointsValue(row.points));
      cells.cells[2]->remove_css_class("dim-label");
      Glib::ustring name = Format(T_("epoch_row_title", "Epoch {}"), row.epoch);
      name += Glib::ustring(", ") +
              Format(T_("points_short", "{} pts"), FormatPointsValue(row.points));
      if (withAlpha) {
        const SnClaimRow* claim = nullptr;
        for (const auto& candidate : claims_) {
          if (candidate.epoch == row.epoch) {
            claim = &candidate;
            break;
          }
        }
        if (claim == nullptr) {
          if (0 < row.amountRao) {
            // a settlement v2 epoch's amount: no v1 claim, claimed through the ledger
            cells.cells[3]->set_text(FormatAlphaRao(row.amountRao));
            cells.cells[4]->set_text("");
            name += Glib::ustring(", ") + FormatAlphaRao(row.amountRao);
          } else {
            // no claim row from the SDK (before the wallet was attached, or out of its
            // window): points only
            cells.cells[3]->set_text("-");
            cells.cells[3]->add_css_class("ur-label-faint");
            cells.cells[4]->set_text("");
          }
        } else {
          cells.cells[3]->set_text(FormatAlphaRao(claim->amountRao));
          Glib::ustring status;
          switch (snpayout::ClaimStatusWordFor(claim->status)) {
            case snpayout::ClaimStatusWord::Claimed:
              status = T_("claim_confirmed", "Claimed");
              cells.cells[4]->remove_css_class("dim-label");
              cells.cells[4]->add_css_class("ur-value-on");
              break;
            case snpayout::ClaimStatusWord::Expired:
              status = T_("claim_expired", "Expired");
              break;
            case snpayout::ClaimStatusWord::Unclaimed:
              status = T_("unclaimed", "Unclaimed");
              break;
            case snpayout::ClaimStatusWord::Pending:
              status = T_("pending_data_key", "Pending");
              break;
            case snpayout::ClaimStatusWord::NoPayoutPublished:
              status = T_("sn_status_not_finalized", "No payout published");
              break;
          }
          cells.cells[4]->set_text(status);
          name += Glib::ustring(", ") + FormatAlphaRao(claim->amountRao) + ", " + status;
        }
      }
      kit::SetAccessibleLabel(*cells.root, name);
      historyPanel_->append(*cells.root);
    }
    if (withAlpha) {
      auto note = MakePaddedRow(8);
      note.content->append(*MakeWrappedNote(
          T_("claims_open_after_finalization",
             "Each epoch's claims open after its payout list is finalized and stay open until "
             "they expire."),
          "ur-row-note"));
      historyPanel_->append(*note.root);
    }
  }
  ApplyLedgerMeta();
}

void EarningsPage::RebuildLeaderboard() {
  constexpr int kRowMenuWidth = 40;
  RemoveAllChildren(*leaderboardRows_);
  const std::vector<int> weights{1, 5, 2};
  auto* header = kit::MakePaneTableHeader(
      weights,
      {T_("current_ranking", "Current Ranking"), T_("network", "Network"),
       T_("net_provided", "Net Provided")},
      2);
  // over the rows' menus, and as wide
  if (auto* line = dynamic_cast<Gtk::Box*>(header)) {
    auto* room = Gtk::make_managed<Gtk::Box>();
    room->set_size_request(kRowMenuWidth, -1);
    line->append(*room);
  }
  leaderboardRows_->append(*header);
  int rank = 0;
  for (const auto& earner : leaderboard_) {
    ++rank;
    auto row = kit::MakePaneTableRow(weights, 36, 2);
    const bool isOwn = !ownNetworkId_.empty() && earner.network_id == ownNetworkId_;
    const bool masked = !isOwn && (!earner.is_public || earner.contains_profanity);
    row.cells[0]->set_text("#" + std::to_string(rank));
    row.cells[1]->set_text(masked ? Glib::ustring(T_("private_network", "Private Network"))
                                  : Glib::ustring(SanitizeExternalDisplayText(earner.network_name)));
    row.cells[2]->set_text(FormatMiB(earner.net_mib_count));
    if (masked) {
      for (Gtk::Label* cell : row.cells) cell->add_css_class("dim-label");
    }
    if (isOwn) {
      for (Gtk::Label* cell : row.cells) {
        cell->remove_css_class("dim-label");
        cell->add_css_class("ur-value-on");
      }
      row.root->add_css_class("ur-earn-own-row");
    }
    if (auto* line = dynamic_cast<Gtk::Box*>(row.cells.back()->get_parent())) {
      auto* room = Gtk::make_managed<Gtk::Box>();
      room->set_size_request(kRowMenuWidth, -1);
      if (!isOwn && !masked) {
        auto* menu = sidecar::MakeMenuButton(
            {{T_("name_report", "Report this name"), [this, name = earner.network_name] {
                if (on_report_name) on_report_name(name);
              }}});
        menu->set_hexpand(true);
        menu->set_halign(Gtk::Align::END);
        menu->set_valign(Gtk::Align::CENTER);
        room->append(*menu);
      }
      line->append(*room);
    }
    leaderboardRows_->append(*row.root);
  }
  ApplyLedgerMeta();
}

void EarningsPage::RebuildReliabilityCard() {
  RemoveAllChildren(*reliabilityPanel_);
  if (!reliability_) return;
  const urnet::ReliabilityWindow& window = *reliability_;

  auto* stats = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 24);
  stats->set_homogeneous(true);
  char meanText[32];
  std::snprintf(meanText, sizeof(meanText), "%.2f", window.mean_reliability_weight);
  stats->append(*MakeStatCell(T_("average_reliability", "Average reliability"), meanText));
  stats->append(*MakeStatCell(T_("total_clients", "Total Clients"),
                              std::to_string(window.max_total_client_count)));
  reliabilityPanel_->append(*stats);

  const std::vector<double> weights =
      window.reliability_weights.value_or(urnet::Float64List{});
  std::vector<double> clients;
  if (window.total_client_counts) {
    for (const int64_t count : *window.total_client_counts) {
      clients.push_back(static_cast<double>(count));
    }
  }
  if (weights.size() >= 2 || clients.size() >= 2) {
    // how the window draws (urnet::ReliabilityChart): an excused bucket, a
    // network-wide event that counts against no one, is a gap under a band.
    // Without an answer every bucket draws, as before the flag.
    std::vector<ChartRun> drawRuns{{0, std::max(weights.size(), clients.size())}};
    std::vector<ChartRun> excusedRuns;
    bool showExcusedLegend = false;
    if (const std::optional<urnet::ReliabilityChart> chart = urnet::reliabilityChartOf(window)) {
      drawRuns = ChartRuns(chart->draw_runs);
      excusedRuns = ChartRuns(chart->excused_runs);
      showExcusedLegend = chart->show_excused_legend;
    }
    reliabilityPanel_->append(*MakeReliabilityChart(
        weights, clients, window.mean_reliability_weight, drawRuns, excusedRuns));
    auto* legend = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 16);
    legend->append(
        *MakeChartLegendEntry(kUrPink, T_("reliability_weight", "Reliability Weight")));
    legend->append(*MakeChartLegendEntry(kUrGreen, T_("total_clients", "Total Clients")));
    legend->append(
        *MakeChartLegendEntry(kUrTextMuted, T_("average_reliability_2", "Average Reliability")));
    reliabilityPanel_->append(*legend);
    // the band's meaning, on its own line, only while the chart has one
    if (showExcusedLegend) {
      reliabilityPanel_->append(*MakeChartBandLegendEntry(
          T_("reliability_network_event_not_counted", "Network-wide event, not counted")));
    }
  }

  std::vector<urnet::CountryMultiplier> multipliers;
  if (window.country_multipliers) {
    for (const auto& entry : *window.country_multipliers) {
      if (entry.reliability_multiplier > 1.0) multipliers.push_back(entry);
    }
  }
  if (multipliers.empty()) return;
  std::stable_sort(multipliers.begin(), multipliers.end(),
                   [](const urnet::CountryMultiplier& a, const urnet::CountryMultiplier& b) {
                     return a.reliability_multiplier > b.reliability_multiplier;
                   });
  auto* rule = kit::MakeDivider();
  rule->set_margin_top(4);
  rule->set_margin_bottom(4);
  reliabilityPanel_->append(*rule);
  reliabilityPanel_->append(
      *MakeSizedLabel(T_("country_multipliers", "Country multipliers"), 15, "ur-value"));
  auto* header = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  auto* countryHeader = MakeSizedLabel(T_("country", "Country"), 12, "ur-caption");
  countryHeader->set_hexpand(true);
  header->append(*countryHeader);
  header->append(*MakeSizedLabel(T_("multiplier", "Multiplier"), 12, "ur-caption"));
  reliabilityPanel_->append(*header);
  for (const auto& entry : multipliers) {
    auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    const bool high = entry.reliability_multiplier >= kMultiplierHighlight;
    auto* country = MakeSizedLabel(entry.country, 13, "ur-value");
    country->set_hexpand(true);
    char factor[32];
    std::snprintf(factor, sizeof(factor), "x%.2f", entry.reliability_multiplier);
    auto* value = MakeSizedLabel(factor, 13, "ur-value");
    if (high) {
      country->add_css_class("ur-value-on");
      value->add_css_class("ur-value-on");
    }
    row->append(*country);
    row->append(*value);
    reliabilityPanel_->append(*row);
  }
}

void EarningsPage::ApplyLedgerMeta() {
  const int boardCount = protocolBoardShowing_ ? static_cast<int>(protocol_->List().rows.size())
                         : pointsBoardShowing_ ? static_cast<int>(pointsRowsUi_.size())
                                               : leaderboardCount_;
  const int count = (leaderboardTab_ != nullptr && leaderboardTab_->get_active())
                        ? boardCount
                        : static_cast<int>(epochs_.size());
  kit::SetTextOrCollapse(
      *paneB_.meta, count > 0 ? Glib::ustring(std::to_string(count)) : Glib::ustring());
}

void EarningsPage::OnLedgerTabChanged() {
  const bool history = !leaderboardTab_->get_active();
  historyHost_->set_visible(history);
  leaderboardHost_->set_visible(!history);
  ApplyLedgerMeta();
  if (!history && !leaderboardRequested_) {
    leaderboardRequested_ = true;
    LoadLeaderboard();
  }
  if (!history && (pointsBoardShowing_ || protocolBoardShowing_)) EnsurePointsBoard();
  if (!history && protocolBoardShowing_ && !protocol_->ListRequested()) protocol_->LoadList();
  protocol_->SetShowing(!history && protocolBoardShowing_);
  UpdatePointsIndicator();
}

// ---- attach a Bittensor wallet -----------------------------------------------

void EarningsPage::OnConnectWithBridge() {
  if (connecting_ || consent_.Busy()) return;
  if (!CanCallApi()) {
    RefuseNoSession();
    return;
  }
  // whichever account the wallet picks
  ChooseBittensorWallet(
      [this](const std::string& walletId) { StartWalletSignature(walletId, std::string()); });
}

void EarningsPage::ChooseBittensorWallet(
    std::function<void(const std::string& walletId)> chosen, Gtk::Window* parent) {
  auto* window = parent != nullptr ? parent : dynamic_cast<Gtk::Window*>(get_root());
  GtkWidget* dialog = NewBittensorWalletChooser(window ? window->gobj() : nullptr);
  struct Ctx {
    std::function<void(const std::string& walletId)> chosen;
    std::shared_ptr<uint64_t> epoch;
    uint64_t seen;
  };
  g_signal_connect_data(
      dialog, "response",
      G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
        auto* ctx = static_cast<Ctx*>(data);
        if (*ctx->epoch != ctx->seen) return;  // the page was reset meanwhile
        const std::string_view walletId = bittensor::ChosenWallet(response ? response : "");
        if (!walletId.empty()) ctx->chosen(std::string(walletId));
      }),
      new Ctx{std::move(chosen), epoch_, *epoch_},
      +[](gpointer data, GClosure*) { delete static_cast<Ctx*>(data); }, G_CONNECT_DEFAULT);
  gtk_window_present(GTK_WINDOW(dialog));
}

void EarningsPage::OnToggleManualEntry() {
  manualEntryOpen_ = !manualEntryOpen_;
  RebuildWalletBlock();
  if (manualEntryOpen_ && walletAddressBox_ != nullptr) walletAddressBox_->grab_focus();
}

void EarningsPage::OnChangeWallet() {
  if (connecting_) return;
  changingWallet_ = !changingWallet_;
  RebuildWalletBlock();
}

void EarningsPage::OnWalletAddressChanged() {
  // every keystroke: forget the verdict, drop the in-flight answer, disarm
  check_.reset();
  checkedAddress_.clear();
  checkInFlight_ = false;
  ++checkGeneration_;
  kit::SetTextOrCollapse(*walletSupportingText_, {});
  RebuildWalletBlock();
  checkDebounce_.disconnect();
  checkDebounce_ = Glib::signal_timeout().connect(
      [this]() -> bool {
        ValidateWalletAddress();
        return false;  // non-repeating
      },
      kValidateDebounceMs);
}

// Syntax first, locally, before ANY network call; then the unauthenticated
// validate endpoint, which may warn (a new wallet) or block (a banned one).
void EarningsPage::ValidateWalletAddress() {
  const std::string address = TrimWhitespace(walletAddressBox_->get_text().raw());
  if (address.empty()) return;  // nothing typed yet: silent
  if (!sn::ValidateSs58(address)) {
    SnWalletCheck check;
    check.validSyntax = false;
    checkedAddress_ = address;
    check_ = check;
    kit::ApplySupportingText(*walletSupportingText_,
                             T_("invalid_ss58_address", "That is not a valid Bittensor address."),
                             kit::ValidationState::Invalid);
    walletSupportingText_->set_visible(true);
    RebuildWalletBlock();
    return;
  }
  // The ONE affordance allowed to decline SILENTLY: the user did not ask for
  // anything, so with no session the box says nothing at all.
  if (!CanCallApi()) return;
  const uint64_t generation = ++checkGeneration_;
  checkInFlight_ = true;
  kit::ApplySupportingText(*walletSupportingText_,
                           T_("checking_wallet_address", "Checking address…"),
                           kit::ValidationState::Validating);
  walletSupportingText_->set_visible(true);
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  sn::CheckWallet(host_, address,
                  [this, epoch, seen, generation, address](std::optional<SnWalletCheck> check,
                                                           std::string err) {
                    PostToMain([this, epoch, seen, generation, address, check = std::move(check),
                                err = std::move(err)] {
                      if (*epoch != seen) return;
                      ApplyWalletCheck(generation, address, check, err);
                    });
                  });
}

void EarningsPage::ApplyWalletCheck(uint64_t generation, const std::string& address,
                                    std::optional<SnWalletCheck> check, const std::string& err) {
  if (generation != checkGeneration_) return;  // the box moved on
  checkInFlight_ = false;
  if (!check) {
    // the validate call itself failed: the address is NOT sent anywhere until
    // it can be checked; retyping retries
    g_warning("earnings: sn wallet validate failed: %s", logtext::WithoutAddresses(err).c_str());
    kit::ApplySupportingText(*walletSupportingText_,
                             T_("something_went_wrong", "Something went wrong."),
                             kit::ValidationState::Invalid);
    walletSupportingText_->set_visible(true);
    RebuildWalletBlock();
    return;
  }
  checkedAddress_ = address;
  check_ = check;
  Glib::ustring text;
  kit::ValidationState state = kit::ValidationState::Valid;
  if (!check->validSyntax) {
    text = T_("invalid_ss58_address", "That is not a valid Bittensor address.");
    state = kit::ValidationState::Invalid;
  } else if (check->banned) {
    // blocked: the Connect button stays off and nothing is sent
    text = T_("wallet_blocked", "This wallet can't be used with URnetwork.");
    state = kit::ValidationState::Invalid;
  } else if (!check->existsOnChain) {
    // a warning, not a block: the user may continue
    text = T_("wallet_looks_new_warning",
              "This address has no activity on the Bittensor chain yet. It looks like a new "
              "wallet. Make sure it is yours before continuing.");
    state = kit::ValidationState::Validating;
  } else {
    text = check->message;
  }
  if (text.empty()) {
    kit::SetTextOrCollapse(*walletSupportingText_, {});
  } else {
    kit::ApplySupportingText(*walletSupportingText_, text, state);
    walletSupportingText_->set_visible(true);
  }
  RebuildWalletBlock();
}

void EarningsPage::OnConnectManual() {
  if (connecting_ || consent_.Busy()) return;
  const std::string address = TrimWhitespace(walletAddressBox_->get_text().raw());
  if (address.empty()) return;
  if (!check_ || checkedAddress_ != address || !check_->validSyntax || check_->banned) {
    ValidateWalletAddress();  // the verdict is stale: ask again, never send unchecked
    return;
  }
  if (!CanCallApi()) {
    RefuseNoSession();
    return;
  }
  // still signed: the wallet must sign with THIS account
  ChooseBittensorWallet(
      [this, address](const std::string& walletId) { StartWalletSignature(walletId, address); });
}

void EarningsPage::StartWalletSignature(const std::string& walletId,
                                        const std::string& expectedAddress) {
  if (connecting_) return;
  connecting_ = true;
  RebuildWalletBlock();
  // minutes, not 20s: the bridge reports errors only when a deep link comes
  // BACK, and a closed browser tab produces nothing, ever; the wait lasts as
  // long as the challenge, which the page's manual form can take all of
  NotifyContinueInBrowser(walletId);
  const uint32_t generation =
      BeginFlow(connectFlow_, static_cast<int>(bittensor::kBridgeTimeoutMs), [this] {
    FinishConnecting();
    Notify(T_("wallet_connect_failed", "Failed to connect the wallet."),
           kit::Snackbar::Severity::Error);
  });
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  host_.SignBittensorConnect(
      walletId, expectedAddress,
      [this, epoch, seen, generation, expectedAddress](SdkHost::WalletSignature signature) {
        PostToMain([this, epoch, seen, generation, expectedAddress,
                    signature = std::move(signature)] {
          if (*epoch != seen) return;
          OnWalletSigned(generation, signature, expectedAddress);
        });
      });
}

void EarningsPage::NotifyContinueInBrowser(const std::string& walletId) {
  Notify(ContinueInBrowserText(walletId), kit::Snackbar::Severity::Info);
}

Glib::ustring EarningsPage::ContinueInBrowserText(const std::string& walletId) {
  // the page in the browser carries the flow now: say where to look
  const bittensor::ContinueText text = bittensor::ContinueTextFor(walletId);
  const std::string key(text.key);
  const std::string english(text.english);
  const char* localized = g_dpgettext2(GETTEXT_PACKAGE, key.c_str(), english.c_str());
  return text.takesWalletName ? Format(localized, urnet::bittensorWalletDisplayName(walletId))
                              : std::string(localized);
}

void EarningsPage::OnWalletSigned(uint32_t generation, const SdkHost::WalletSignature& signature,
                                  const std::string& expectedAddress) {
  if (!SettleFlow(connectFlow_, generation, "wallet signature")) return;
  if (!signature.ok) {
    FinishConnecting();
    if (bridge::IsSuperseded(signature.error)) {
      // the user started another wallet flow (adding a sign-in method on
      // Account): this attempt ended by their choice, and the block is simply
      // ready again
      g_message("earnings: the Bittensor wallet connect was superseded (%s)",
                logtext::WithoutAddresses(signature.error).c_str());
      return;
    }
    Notify(signature.error.empty()
               ? Glib::ustring(T_("wallet_connect_failed", "Failed to connect the wallet."))
               : Glib::ustring(signature.error),
           kit::Snackbar::Severity::Error);
    return;
  }
  if (!expectedAddress.empty() && signature.address != expectedAddress) {
    FinishConnecting();
    Notify(T_("wallet_signature_mismatch_linux",
              "The wallet that signed is not the address you entered."),
           kit::Snackbar::Severity::Error);
    return;
  }
  // validation runs BEFORE the send, whichever way the address arrived
  if (!sn::ValidateSs58(signature.address)) {
    FinishConnecting();
    Notify(T_("invalid_ss58_address", "That is not a valid Bittensor address."),
           kit::Snackbar::Severity::Error);
    return;
  }
  if (check_ && checkedAddress_ == signature.address && check_->validSyntax) {
    // the manual path already checked this exact address
    if (check_->banned) {
      FinishConnecting();
      Notify(T_("wallet_blocked", "This wallet can't be used with URnetwork."),
             kit::Snackbar::Severity::Error);
      return;
    }
    SetSnWallet(signature.address, signature.signature, signature.message);
    return;
  }
  const uint32_t checkGeneration = BeginFlow(setWalletFlow_, kApiTimeoutMs, [this] {
    FinishConnecting();
    Notify(T_("something_went_wrong", "Something went wrong."), kit::Snackbar::Severity::Error);
  });
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  const std::string address = signature.address;
  const std::string sig = signature.signature;
  const std::string message = signature.message;
  sn::CheckWallet(host_, address,
                  [this, epoch, seen, checkGeneration, address, sig, message](
                      std::optional<SnWalletCheck> check, std::string err) {
                    PostToMain([this, epoch, seen, checkGeneration, address, sig, message,
                                check = std::move(check), err = std::move(err)] {
                      if (*epoch != seen) return;
                      if (!SettleFlow(setWalletFlow_, checkGeneration, "wallet validate")) return;
                      if (!check) {
                        g_warning("earnings: sn wallet validate failed: %s",
                                  logtext::WithoutAddresses(err).c_str());
                        FinishConnecting();
                        Notify(T_("something_went_wrong", "Something went wrong."),
                               kit::Snackbar::Severity::Error);
                        return;
                      }
                      if (!check->validSyntax) {
                        FinishConnecting();
                        Notify(T_("invalid_ss58_address",
                                  "That is not a valid Bittensor address."),
                               kit::Snackbar::Severity::Error);
                        return;
                      }
                      if (check->banned) {
                        // blocked: the address goes nowhere
                        FinishConnecting();
                        Notify(T_("wallet_blocked", "This wallet can't be used with URnetwork."),
                               kit::Snackbar::Severity::Error);
                        return;
                      }
                      if (!check->existsOnChain) {
                        Notify(T_("wallet_looks_new_warning",
                                  "This address has no activity on the Bittensor chain yet. "
                                  "It looks like a new wallet. Make sure it is yours before "
                                  "continuing."),
                               kit::Snackbar::Severity::Warning);
                      }
                      SetSnWallet(address, sig, message);
                    });
                  });
}

void EarningsPage::SetSnWallet(const std::string& address, const std::string& signature,
                               const std::string& message) {
  const uint32_t generation = BeginFlow(setWalletFlow_, kApiTimeoutMs, [this] {
    FinishConnecting();
    Notify(T_("wallet_connect_failed", "Failed to connect the wallet."),
           kit::Snackbar::Severity::Error);
  });
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  sn::SetWallet(host_, address, ProviderClientId(), signature, message,
                [this, epoch, seen, generation, address](bool ok, std::string err) {
                  PostToMain([this, epoch, seen, generation, address, ok, err = std::move(err)] {
                    if (*epoch != seen) return;
                    ApplyWalletConnectResult(generation, ok, err, address);
                  });
                });
}

void EarningsPage::ApplyWalletConnectResult(uint32_t generation, bool ok,
                                            const std::string& serverError,
                                            const std::string& address) {
  if (!SettleFlow(setWalletFlow_, generation, "wallet connect")) return;
  if (!ok) {
    FinishConnecting();
    // a coded refusal in the store's words (wallet_blocked, invalid address),
    // else the raw server error VERBATIM (often the only diagnostic); Error
    // severity persists until dismissed
    Notify(SnErrorMessage(serverError,
                          T_("wallet_connect_failed", "Failed to connect the wallet.")),
           kit::Snackbar::Severity::Error);
    return;
  }
  SnWalletInfo wallet;
  wallet.coldkeySs58 = address;
  wallet.clientId = ProviderClientId();
  wallet.setAtMillis = g_get_real_time() / 1000;
  wallet_ = wallet;
  walletState_ = Fetch::Ready;
  kit::SetTextOrCollapse(*walletStatus_, {});
  changingWallet_ = false;
  manualEntryOpen_ = false;
  check_.reset();
  checkedAddress_.clear();
  walletAddressBox_->set_text("");  // resets the verdict through changed()
  FinishConnecting();
  Notify(T_("wallet_connected", "Wallet connected."), kit::Snackbar::Severity::Success);
  RebuildUnclaimedTile();
  RebuildHistory();
  LoadWalletLayer();
}

void EarningsPage::FinishConnecting() {
  connecting_ = false;
  RebuildWalletBlock();
}

// ---- disconnect the payout wallet ----------------------------------------------
// Disconnect wallet on the connected card (sdk api_sn_wallet_disconnect.go):
// the confirmation, then the code the server emails, each call behind a 20 s
// watchdog. The routes take only the network credential, which the sdk sends.
// A disconnect lands on the card whether or not its sheet is still open: the
// wallet is read again and the card says so.

void EarningsPage::OnDisconnectWallet() {
  // the card's wallet actions wait for the bridge's flow, as Change does
  if (connecting_ || consent_.Busy()) return;
  if (!CanCallApi()) {
    RefuseNoSession();
    return;
  }
  auto* root = dynamic_cast<Gtk::Window*>(get_root());
  if (root == nullptr || sheet_ || (sheet_open && sheet_open())) return;
  auto sheet = std::make_shared<WalletDisconnectSheet>(*root);
  sheet->on_send_code = [this] { SendWalletDisconnectCode(); };
  sheet->on_disconnect = [this](const std::string& code) { DisconnectWallet(code); };
  walletDisconnectSheet_ = sheet;
  // a keyed call of an earlier opening is still out: this sheet waits for its
  // answer, which it shows (owner decision 8)
  if (walletDisconnectFlow_.Running()) {
    sheet->SetBusy();
    if (walletDisconnectFlow_.Slow()) sheet->ShowStillWorking();
  }
  // a code that may be on its way still holds Email me a code
  if (walletDisconnectHeld_) sheet->SetHeld(true);
  PresentSheet(sheet);
}

void EarningsPage::SendWalletDisconnectCode() {
  auto open = walletDisconnectSheet_.lock();
  if (!open) return;
  if (!CanCallApi()) {
    open->ShowError(T_("please_login_to_urnetwork", "Please login to URnetwork"));
    return;
  }
  // a keyed call: the sdk's operation is its only cut-off (owner decision 8),
  // and past about 10 s the sheet says it is still working
  const uint32_t generation = walletDisconnectFlow_.Begin([this] {
    if (auto sheet = walletDisconnectSheet_.lock()) sheet->ShowStillWorking();
  });
  if (generation == 0) return;
  open->SetBusy();
  // the session's epoch, not the load's: navigating away cancels no keyed
  // call, and its answer is still applied (owner decision 8)
  auto epoch = keyedEpoch_;
  const uint64_t seen = *keyedEpoch_;
  host_.api().snWalletDisconnectCode(
      [this, epoch, seen, generation](std::optional<urnet::SnWalletDisconnectCodeResult> result,
                                      std::optional<std::string> err) {
        // the answer as plain data, read on the sdk's thread
        wallet_disconnect::CodeAnswer answer;
        answer.answered = result.has_value() && !err;
        std::optional<urnet::SnWalletDisconnectError> refusal;
        if (result) {
          // the masked sign-in addresses the code went to
          for (const std::string& address : result->sent_to.value_or(urnet::StringList{})) {
            if (!answer.sentTo.empty()) answer.sentTo += ", ";
            answer.sentTo += address;
          }
          if (result->error) {
            refusal = result->error;
            answer.refusalCode = result->error->code;
            answer.refusalMessage = result->error->message;
          }
        }
        if (!answer.answered) {
          // the kind of the very error this callback was handed
          const ApiFailure failure = ApiFailureOf(err);
          answer.errorKind = failure.kind;
          answer.retryAfterMillis = failure.retryAfterMillis;
          g_warning("earnings: the wallet disconnect code failed (%s)", answer.errorKind.c_str());
        }
        PostToMain([this, epoch, seen, generation, answer, refusal] {
          if (*epoch != seen) return;
          if (!walletDisconnectFlow_.Settle(generation)) return;
          ApplyWalletDisconnectVerdict(
              wallet_disconnect::DecideCode(answer, walletDisconnectSettings_), refusal);
        });
      });
}

// A verdict of the disconnect dialog (WalletDisconnectFlow.hpp): the code
// step, a refusal, the disconnect done, or a line on the step it came from.
void EarningsPage::ApplyWalletDisconnectVerdict(
    const wallet_disconnect::Verdict& verdict,
    const std::optional<urnet::SnWalletDisconnectError>& refusal) {
  std::shared_ptr<WalletDisconnectSheet> sheet = walletDisconnectSheet_.lock();
  HoldWalletDisconnect(verdict.holdMs);
  switch (verdict.next) {
    case wallet_disconnect::Next::Refusal:
      if (refusal) ApplyWalletDisconnectRefusal(*refusal);
      return;
    case wallet_disconnect::Next::CodeStep:
      if (!sheet) return;
      if (verdict.sentTo.empty() && verdict.line.key[0] != '\0') {
        // a code may be on its way: enter it if it arrives
        sheet->ShowCodeUnconfirmed(T_(verdict.line.key, verdict.line.english));
      } else {
        sheet->ShowCodeSent(verdict.sentTo);
      }
      return;
    case wallet_disconnect::Next::Done:
      // the network has no payout wallet now: the sheet closes, the card
      // reads the wallet again and says what that means
      if (sheet) sheet->set_visible(false);
      changingWallet_ = false;
      LoadSnWallet();
      Notify(T_("wallet_disconnected",
                "Wallet disconnected. Your earnings can't be paid out until you connect a "
                "payout wallet."),
             kit::Snackbar::Severity::Success);
      return;
    case wallet_disconnect::Next::Line:
      if (sheet) sheet->ShowError(T_(verdict.line.key, verdict.line.english));
      return;
  }
}

void EarningsPage::DisconnectWallet(const std::string& code) {
  auto open = walletDisconnectSheet_.lock();
  if (!open) return;
  if (!CanCallApi()) {
    open->ShowError(T_("please_login_to_urnetwork", "Please login to URnetwork"));
    return;
  }
  const uint32_t generation = walletDisconnectFlow_.Begin([this] {
    if (auto sheet = walletDisconnectSheet_.lock()) sheet->ShowStillWorking();
  });
  if (generation == 0) return;
  open->SetBusy();
  // the session's epoch, not the load's: navigating away cancels no keyed
  // call, and its answer is still applied (owner decision 8)
  auto epoch = keyedEpoch_;
  const uint64_t seen = *keyedEpoch_;
  // the sdk normalizes the code as an email change code; its re-check helper
  // reads the wallets when the outcome is unknown, so a disconnect that
  // happened is done, never "code expired" (linux audit LIN-7)
  host_.api().snWalletDisconnectAndRecheck(
      code, [this, epoch, seen, generation](std::optional<urnet::SnWalletDisconnectRecheck> recheck,
                                            std::optional<std::string> err) {
        wallet_disconnect::DisconnectAnswer answer;
        std::optional<urnet::SnWalletDisconnectError> refusal;
        if (recheck) {
          answer.outcome = recheck->outcome;
          answer.errorKind = SdkText(recheck->error_kind);
          answer.retryAfterMillis = SdkMillis(recheck->retry_after_millis);
          if (recheck->result) {
            answer.answered = true;
            answer.disconnected = recheck->result->disconnected;
            if (recheck->result->error) {
              refusal = recheck->result->error;
              answer.refusalCode = recheck->result->error->code;
              answer.refusalMessage = recheck->result->error->message;
            }
          }
        } else {
          answer.errorKind = ApiFailureOf(err).kind;
        }
        if (!answer.answered) {
          g_warning("earnings: the wallet disconnect was not answered (%s, %s)",
                    answer.outcome.c_str(), answer.errorKind.c_str());
        }
        PostToMain([this, epoch, seen, generation, answer, refusal] {
          if (*epoch != seen) return;
          if (!walletDisconnectFlow_.Settle(generation)) return;
          ApplyWalletDisconnectVerdict(
              wallet_disconnect::DecideDisconnect(answer, walletDisconnectSettings_), refusal);
        });
      });
}

// The dialog's actions wait `ms`: a code that may be on its way holds Email
// me a code a minute, a first copy that may run or a busy server a few
// seconds. The hold is the page's, so a reopened dialog keeps it.
void EarningsPage::HoldWalletDisconnect(int64_t ms) {
  if (ms <= 0) return;
  walletDisconnectHoldTimer_.disconnect();
  walletDisconnectHeld_ = true;
  if (auto sheet = walletDisconnectSheet_.lock()) sheet->SetHeld(true);
  walletDisconnectHoldTimer_ = Glib::signal_timeout().connect(
      [this]() -> bool {
        walletDisconnectHeld_ = false;
        if (auto sheet = walletDisconnectSheet_.lock()) sheet->SetHeld(false);
        return false;
      },
      static_cast<unsigned int>(ms));
}

void EarningsPage::ApplyWalletDisconnectRefusal(const urnet::SnWalletDisconnectError& refusal) {
  std::shared_ptr<WalletDisconnectSheet> sheet = walletDisconnectSheet_.lock();
  if (refusal.code == urnet::SnWalletDisconnectErrorCodeNoWallet) {
    // nothing is left to disconnect: the card reads the wallet again
    if (sheet) sheet->set_visible(false);
    LoadSnWallet();
    return;
  }
  g_message("earnings: the wallet disconnect was refused: %s", refusal.code.c_str());
  if (!sheet) return;
  const std::optional<account_code::Text> text =
      account_code::WalletDisconnectRefusalText(refusal.code);
  Glib::ustring message;
  if (text) {
    message = g_dpgettext2(GETTEXT_PACKAGE, text->key, text->english);
  } else if (!refusal.message.empty()) {
    message = refusal.message;  // owner_only, or a newer server's code
  } else {
    message = T_("something_went_wrong", "Something went wrong.");
  }
  // an expired or used-up code: the confirmation asks for a new one; a wrong
  // code keeps the field
  sheet->ShowError(message, refusal.code == urnet::SnWalletDisconnectErrorCodeCodeExpired);
}

// ---- the network payout consent ------------------------------------------------
// consent::Flow decides; the section draws its view, and its ports answer it
// through the SDK's consent calls and the wallet's consent session over the
// issued message. Sign with wallet asks the wallet, then the coldkey.

void EarningsPage::RebuildConsentSection() {
  if (consentCard_ == nullptr) return;
  const consent::View view = consent_.Current();
  consentHeader_->set_visible(view.visible);
  consentCard_->set_visible(view.visible);
  if (!view.visible) return;
  Glib::ustring line;
  switch (view.line) {
    case consent::Line::Loading:
      line = T_("loading", "Loading...");
      break;
    case consent::Line::Unavailable:
      line = T_("something_went_wrong", "Something went wrong.");
      break;
    case consent::Line::None:
      line = T_("sn_consent_none", "No payout wallet yet. Earnings aren't paid until you sign.");
      break;
    case consent::Line::Active:
      line = Format(T_("sn_consent_active", "Earnings are paid to {}"),
                    ShortSs58(view.coldkeySs58));
      break;
    case consent::Line::Signing:
      line = T_("sn_consent_signing", "Waiting for your wallet's signature…");
      break;
  }
  consentLine_->set_text(line);
  // the whole coldkey behind its short form
  consentLine_->set_tooltip_text(view.coldkeySs58);
  consentLine_->set_has_tooltip(!view.coldkeySs58.empty());
  consentBody_->set_visible(view.body);
  Glib::ustring notice;
  switch (view.notice) {
    case consent::Notice::None:
      break;
    case consent::Notice::Expired:
      notice = T_("sn_consent_expired", "The request expired. Try again.");
      break;
    case consent::Notice::Failed:
      notice = T_("sn_consent_failed", "The signature didn't match this wallet. Try again.");
      break;
    case consent::Notice::OwnerOnly:
      notice = T_("sn_consent_owner_only", "Only the network owner can choose the payout wallet.");
      break;
  }
  kit::SetTextOrCollapse(*consentNotice_, notice);
  consentSignButton_->set_visible(view.action == consent::Action::Sign);
  consentChangeButton_->set_visible(view.action == consent::Action::Change);
  // the coldkey connect above holds the bridge while it runs
  consentSignButton_->set_sensitive(!connecting_);
  consentChangeButton_->set_sensitive(!connecting_);
  consentChangeNote_->set_visible(view.changeNote);
  // The one-tap key's part, from the flow's card: where it applies it draws
  // the whole card (the one tap with no consent in force, and where the key is
  // with one); elsewhere it adds its lines under the consent's. The card's
  // disclaimer is the flow's: none for the wallet card.
  const bool keyDraws = RebuildConsentKeyPart(view);
  consentLine_->set_visible(!keyDraws);
  if (keyDraws) {
    consentBody_->set_visible(false);
    consentSignButton_->set_visible(false);
    consentChangeButton_->set_visible(false);
    consentChangeNote_->set_visible(false);
  }
  SetBittensorFundsDisclaimer(*consentDisclaimer_,
                              keys_->HasFlow() ? keys_->Card().funds_disclaimer : std::string());
}

void EarningsPage::OnConsentAction() {
  // the bridge carries one wallet flow at a time
  if (connecting_ || consent_.Busy()) return;
  if (!CanCallApi()) {
    RefuseNoSession();
    return;
  }
  // Change wallet on a consent in force offers a key on this device first,
  // while the flow offers one (3b)
  if (consent_.phase() == consent::Phase::Active && keys_->Card().offers_set_up) {
    ShowChangeWalletSheet();
    return;
  }
  ChooseBittensorWallet([this](const std::string& walletId) { AskConsentColdkey(walletId); });
}

// The coldkey the consent names, typed after the wallet is chosen. The payout
// coldkey is a deliberate choice (it may not be the wallet's sign-in account),
// so the field starts empty, and Continue waits for an address the SDK's ss58
// check accepts: nothing is asked of the server before. The dialog is the
// app's AdwMessageDialog idiom (MainWindow::OnSolanaChooser): AdwMessageDialog
// is deprecated from libadwaita 1.6 in favour of AdwAlertDialog, and stays the
// one idiom this app uses, so its deprecation warnings are silenced here only.
void EarningsPage::AskConsentColdkey(const std::string& walletId) {
  auto* window = dynamic_cast<Gtk::Window*>(get_root());
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  GtkWidget* dialog = adw_message_dialog_new(
      window ? window->gobj() : nullptr, T_("sn_consent_title", "Payout consent"),
      T_("sn_consent_body",
         "Sign once with your Bittensor wallet so this network's earnings are paid to it."));
  auto* fields = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  auto* field = Gtk::make_managed<Gtk::Entry>();
  field->add_css_class("ur-input");
  field->set_placeholder_text(T_("earnings_address_placeholder", "Enter a Bittensor address"));
  kit::SetAccessibleLabel(*field, T_("earnings_address_placeholder", "Enter a Bittensor address"));
  fields->append(*field);
  auto* invalid = MakeWrappedNote(
      T_("invalid_ss58_address", "That is not a valid Bittensor address."), "ur-row-note");
  invalid->add_css_class("ur-danger-text");
  invalid->set_visible(false);
  fields->append(*invalid);
  adw_message_dialog_set_extra_child(ADW_MESSAGE_DIALOG(dialog), GTK_WIDGET(fields->gobj()));
  adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "cancel", T_("cancel", "Cancel"),
                                   "continue", T_("continue_txt", "Continue"), nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "continue",
                                             ADW_RESPONSE_SUGGESTED);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "continue");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "cancel");
  adw_message_dialog_set_response_enabled(ADW_MESSAGE_DIALOG(dialog), "continue", FALSE);
  field->signal_changed().connect([dialog, field, invalid] {
    const std::string address = TrimWhitespace(field->get_text().raw());
    const bool valid = sn::ValidateSs58(address);
    adw_message_dialog_set_response_enabled(ADW_MESSAGE_DIALOG(dialog), "continue", valid);
    invalid->set_visible(!address.empty() && !valid);
  });
  // Enter continues once the address is valid
  field->signal_activate().connect([dialog, field] {
    if (sn::ValidateSs58(TrimWhitespace(field->get_text().raw()))) {
      adw_message_dialog_response(ADW_MESSAGE_DIALOG(dialog), "continue");
    }
  });
  G_GNUC_END_IGNORE_DEPRECATIONS
  struct Ctx {
    EarningsPage* self;
    Gtk::Entry* field;
    std::string walletId;
    std::shared_ptr<uint64_t> epoch;
    uint64_t seen;
  };
  g_signal_connect_data(
      dialog, "response",
      G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
        auto* ctx = static_cast<Ctx*>(data);
        if (*ctx->epoch != ctx->seen) return;  // the page was reset meanwhile
        if (g_strcmp0(response, "continue") != 0 || ctx->self->connecting_) return;
        ctx->self->consent_.Start(ctx->walletId, TrimWhitespace(ctx->field->get_text().raw()));
      }),
      new Ctx{this, field, walletId, epoch_, *epoch_},
      +[](gpointer data, GClosure*) { delete static_cast<Ctx*>(data); }, G_CONNECT_DEFAULT);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

consent::Flow::Ports EarningsPage::ConsentPorts() {
  consent::Flow::Ports ports;
  // a read: it settles when it answers, like the page's other reads
  ports.status = [this](consent::Flow::StatusDone done) {
    auto epoch = epoch_;
    const uint64_t seen = *epoch_;
    sn::FetchConsentStatus(host_, [epoch, seen, done](std::optional<consent::Status> status,
                                                      std::string err) {
      PostToMain([epoch, seen, done, status = std::move(status), err = std::move(err)] {
        if (*epoch != seen) return;
        if (!status) g_warning("earnings: sn consent status failed: %s",
                               logtext::WithoutAddresses(err).c_str());
        done(status, err);
      });
    });
  };
  ports.validSs58 = [](const std::string& address) { return sn::ValidateSs58(address); };
  ports.challenge = [this](const std::string& coldkeySs58, consent::Flow::ChallengeDone done) {
    const uint32_t generation = BeginFlow(consentStep_, kApiTimeoutMs, [done] {
      done(std::nullopt, T_("something_went_wrong", "Something went wrong."));
    });
    auto epoch = epoch_;
    const uint64_t seen = *epoch_;
    sn::RequestConsentChallenge(
        host_, coldkeySs58,
        [this, epoch, seen, generation, done](std::optional<consent::Challenge> challenge,
                                              std::string err) {
          PostToMain([this, epoch, seen, generation, done, challenge = std::move(challenge),
                      err = std::move(err)] {
            if (*epoch != seen) return;
            if (!SettleFlow(consentStep_, generation, "consent challenge")) return;
            if (!challenge) g_warning("earnings: sn consent challenge failed: %s",
                                      logtext::WithoutAddresses(err).c_str());
            done(challenge, err);
          });
        });
  };
  // the session takes the challenge as the SDK returned it: its message is
  // what the wallet signs. It waits as long as the coldkey connect's does: the
  // challenge's life.
  ports.sign = [this](const std::string& walletId, const consent::Challenge& challenge,
                      consent::Flow::SignDone done) {
    NotifyContinueInBrowser(walletId);
    const uint32_t generation =
        BeginFlow(consentStep_, static_cast<int>(bittensor::kBridgeTimeoutMs), [done] {
          done(consent::Signed{false, {}, {}, {},
                               T_("wallet_connect_failed", "Failed to connect the wallet.")});
        });
    auto epoch = epoch_;
    const uint64_t seen = *epoch_;
    host_.SignBittensorConsent(
        walletId, sn::ToSdkChallenge(challenge),
        [this, epoch, seen, generation, done](SdkHost::WalletSignature signature) {
          PostToMain([this, epoch, seen, generation, done, signature = std::move(signature)] {
            if (*epoch != seen) return;
            if (!SettleFlow(consentStep_, generation, "consent signature")) return;
            // the session's proof: the flow submits it only for the issued
            // message and its coldkey
            done(consent::Signed{signature.ok, signature.address, signature.message,
                                 signature.signature, signature.error});
          });
        });
  };
  ports.submit = [this](const std::string& coldkeySs58, const std::string& message,
                        const std::string& signature, consent::Flow::SubmitDone done) {
    const uint32_t generation = BeginFlow(consentStep_, kApiTimeoutMs, [done] {
      done(consent::Submitted{false, T_("something_went_wrong", "Something went wrong.")});
    });
    auto epoch = epoch_;
    const uint64_t seen = *epoch_;
    sn::SubmitConsent(host_, coldkeySs58, message, signature,
                      [this, epoch, seen, generation, done](bool ok, std::string err) {
                        PostToMain([this, epoch, seen, generation, done, ok, err = std::move(err)] {
                          if (*epoch != seen) return;
                          if (!SettleFlow(consentStep_, generation, "consent submit")) return;
                          if (!ok) g_warning("earnings: sn consent submit failed: %s",
                                             logtext::WithoutAddresses(err).c_str());
                          done(consent::Submitted{ok, err});
                        });
                      });
  };
  return ports;
}

void EarningsPage::OnConsentChanged() {
  FeedKeyConsent();
  RebuildWalletBlock();
}

// ---- the one-tap Bittensor key ---------------------------------------------------
// The SDK's flow decides every state of the key and what each screen offers
// (BittensorKeyHost mirrors it); the page draws the payout card's key part,
// the banner, the key in the wallet card, the payout line, the claim tiles'
// disclaimer and the Key screen from it, and adds only the warning before a
// replacement and the order of the cards.

void EarningsPage::VisitKeys() {
  if (!CanCallApi() || ownNetworkId_.empty()) {
    keyConsentFed_.reset();
    keys_->SignedOut();
    return;
  }
  // a claim that could not be opened at the sign-in is opened here
  spot_->SignedIn(ownNetworkId_);
  keys_->Visit(host_.api(), ownNetworkId_, KeyGuest());
  // the flow, new or read again, is told the consent and the Top 200 place
  keyConsentFed_.reset();
  FeedKeyConsent();
  keys_->SetTop200Registered(Top200Registered());
}

void EarningsPage::FeedKeyConsent() {
  const consent::Phase phase = consent_.phase();
  KeyConsentFed fed;
  fed.phase = phase;
  switch (phase) {
    case consent::Phase::Unavailable:
    case consent::Phase::None:
      break;
    case consent::Phase::Active:
      if (!consent_.status()) return;
      fed.coldkeySs58 = consent_.status()->coldkeySs58;
      fed.fromEpoch = consent_.status()->fromEpoch;
      break;
    case consent::Phase::Hidden:
    case consent::Phase::Loading:
    case consent::Phase::Signing:
      // nothing new is known: the flow keeps what it was told
      return;
  }
  // a flow publishes on every input, so it is told only what changed
  if (keyConsentFed_ && *keyConsentFed_ == fed) return;
  keyConsentFed_ = fed;
  if (phase == consent::Phase::Unavailable) {
    keys_->SetConsentUnavailable();
  } else if (phase == consent::Phase::None) {
    keys_->SetConsent(false, std::string(), 0);
  } else {
    keys_->SetConsent(true, fed.coldkeySs58, fed.fromEpoch);
  }
}

void EarningsPage::FeedKeyEarnings() {
  int64_t ledgerClaimableRao = 0;
  for (const snledger::Account& account : ledgerAccounts_) ledgerClaimableRao += account.claimableRao;
  const int64_t relayClaimableRao =
      claimStatus_ && !claimStatus_->error ? claimStatus_->claimable_rao : 0;
  const bool claimable =
      0 < claimsTotal_.claimable_rao || 0 < ledgerClaimableRao || 0 < relayClaimableRao;
  keys_->EarningsRead(schedule_ ? schedule_->epoch : 0, schedule_ ? schedule_->claimOpenMillis : 0,
                      schedule_ ? schedule_->epochBlocks : 0, claimable);
}

// The balance's word or the jwt's: a guest gets no key.
bool EarningsPage::KeyGuest() {
  if (isGuest_) return true;
  const std::optional<urnet::ByJwt> jwt = host_.ParseByJwt();
  return jwt && jwt->GuestMode;
}

bool EarningsPage::Top200Registered() {
  const protocol_board::MeState& mine = protocol_->Mine();
  return mine.me && !mine.me->row.fleets.empty();
}

void EarningsPage::OnKeysChanged() {
  RebuildKeyBanner();
  PlaceConsentBlock();
  RebuildWalletBlock();  // the payout card and the key in the wallet card
  RebuildPayoutLine();
  RebuildUnclaimedTile();
  RebuildLedgerTile();
  ApplyClaimRelaySheet();
  ApplyKeyScreen();
}

void EarningsPage::RebuildKeyBanner() {
  if (keyBanner_ == nullptr) return;
  // until the key's phrase is saved, and for nothing else
  keyBanner_->set_visible(keys_->HasFlow() && keys_->Card().backup_reminder);
}

void EarningsPage::PlaceConsentBlock() {
  if (paneAContent_ == nullptr || consentHeader_ == nullptr || consentCard_ == nullptr) return;
  const bool lead = keys_->HasFlow() && keys_->Card().shows_key_path;
  if (lead == keyLeads_) return;
  keyLeads_ = lead;
  // right under the banner while it needs action, else in its place under the
  // Settlement v2 tile
  const Gtk::Widget& anchor =
      lead ? static_cast<const Gtk::Widget&>(*keyBanner_) : static_cast<const Gtk::Widget&>(*ledgerCard_);
  paneAContent_->reorder_child_after(*consentHeader_, anchor);
  paneAContent_->reorder_child_after(*consentCard_, *consentHeader_);
}

bool EarningsPage::KeyPanelShows() const {
  return !wallet_.has_value() && walletState_ != Fetch::Failed && keys_->HasFlow() &&
         !keys_->Card().stored_address.empty();
}

bool EarningsPage::RebuildConsentKeyPart(const consent::View& view) {
  RemoveAllChildren(*consentKeyBox_);
  consentKeyBox_->set_visible(false);
  if (!keys_->HasFlow() || !view.visible) return false;
  const urnet::BittensorLocalKeyCard& card = keys_->Card();
  const std::string& state = card.state;
  const bool busy = card.busy;
  Gtk::Box& box = *consentKeyBox_;

  const auto title = [&box](const Glib::ustring& text) {
    auto* label = MakeWrappedNote(text, "ur-value");
    label->add_css_class("ur-key-strong");
    box.append(*label);
  };
  const auto note = [&box](const Glib::ustring& text) {
    box.append(*MakeWrappedNote(text, "ur-row-note"));
  };
  const auto failure = [&box, &card] {
    const Glib::ustring text = BittensorKeyFailureText(card.failure_code, card.failure_message);
    if (text.empty()) return;
    auto* label = MakeWrappedNote(text, "ur-row-note");
    label->add_css_class("ur-danger-text");
    box.append(*label);
  };
  const auto link = [&box](const Glib::ustring& text, std::function<void()> action) {
    auto* button = Gtk::make_managed<Gtk::Button>(text);
    button->add_css_class("flat");
    button->add_css_class("ur-key-link");
    button->set_halign(Gtk::Align::START);
    button->signal_clicked().connect([action] { action(); });
    box.append(*button);
    return button;
  };
  // a button with a spinner while the flow works
  const auto action = [&box](const Glib::ustring& text, const char* cssClass, bool working,
                             std::function<void()> act) {
    auto* button = Gtk::make_managed<Gtk::Button>();
    auto* inside = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    inside->set_halign(Gtk::Align::CENTER);
    inside->append(*Gtk::make_managed<Gtk::Label>(text));
    if (working) {
      auto* spinner = Gtk::make_managed<Gtk::Spinner>();
      spinner->set_halign(Gtk::Align::CENTER);
      spinner->set_valign(Gtk::Align::CENTER);
      spinner->set_spinning(true);
      inside->append(*spinner);
    }
    button->set_child(*inside);
    button->add_css_class(cssClass);
    button->set_hexpand(true);
    button->set_sensitive(!working);
    kit::SetAccessibleLabel(*button, text);
    button->signal_clicked().connect([act] { act(); });
    box.append(*button);
  };
  // where the key is: a colored dot or an icon, then the words
  const auto status = [&box](const char* dotClass, const char* iconName, const Glib::ustring& text) {
    auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    if (dotClass != nullptr) {
      auto* dot = Gtk::make_managed<Gtk::Label>("●");
      dot->add_css_class(dotClass);
      kit::MarkDecorative(*dot);
      row->append(*dot);
    } else {
      auto* icon = Gtk::make_managed<Gtk::Image>();
      icon->set_from_icon_name(iconName);
      icon->add_css_class("ur-key-muted-icon");
      kit::MarkDecorative(*icon);
      row->append(*icon);
    }
    auto* label = MakeWrappedNote(text, "ur-value");
    label->add_css_class("ur-key-strong");
    label->set_hexpand(true);
    row->append(*label);
    box.append(*row);
  };
  // the address the consent pays, with Copy: not a secret
  const auto address = [this, &box](const std::string& coldkeySs58) {
    auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    auto* seal = Gtk::make_managed<Gtk::Image>();
    seal->set_from_icon_name("emblem-ok-symbolic");
    seal->add_css_class("ur-key-icon-info");
    kit::MarkDecorative(*seal);
    row->append(*seal);
    auto* label = Gtk::make_managed<Gtk::Label>(ShortSs58(coldkeySs58));
    label->add_css_class("ur-earn-address");
    label->set_tooltip_text(coldkeySs58);
    kit::SetAccessibleLabel(*label, coldkeySs58);
    row->append(*label);
    auto* copy = Gtk::make_managed<Gtk::Button>();
    copy->set_icon_name("edit-copy-symbolic");
    copy->add_css_class("flat");
    copy->set_valign(Gtk::Align::CENTER);
    kit::SetAccessibleLabel(*copy, T_("copy", "Copy"));
    copy->signal_clicked().connect([this, copy, coldkeySs58] {
      copy->get_clipboard()->set_text(coldkeySs58);
      Notify(T_("copied", "Copied!"), kit::Snackbar::Severity::Success);
    });
    row->append(*copy);
    box.append(*row);
  };
  const auto openScreen = [this] { keys_->OpenScreen(); };
  const auto changeWallet = [this] { OnConsentAction(); };
  const auto payoutsTitle = [&title, &card] {
    title(card.payouts_start_next_epoch ? T_("bittensor_key_payouts_start", "Payouts start next epoch")
                                        : T_("bittensor_key_payouts_on", "Payouts are on"));
  };
  const auto changeWalletButton = [&card, &action, &note, &changeWallet] {
    if (card.owner_only) return;
    action(T_("sn_consent_change", "Change wallet"), "ur-pane-secondary", false, changeWallet);
    note(T_("sn_consent_change_note", "A new wallet takes effect from the next epoch."));
  };
  const auto ownerOnly = [&note, &card] {
    if (card.owner_only) {
      note(T_("sn_consent_owner_only", "Only the network owner can choose the payout wallet."));
    }
  };

  bool drawsAll = false;
  switch (view.line) {
    case consent::Line::None:
      // no consent in force: the one tap, Finish setup, or a store that can't
      // answer (1a, 1b, 3i)
      if (!card.shows_key_path) break;
      drawsAll = true;
      if (state == urnet::BittensorLocalKeyStateSaveLaterNotLinked) {
        title(T_("bittensor_key_card_not_linked",
                 "Your key is on this device, but payouts aren't set up yet."));
        note(T_("bittensor_key_finish_body",
                "Setup stopped before signing, so nothing was paid to this key. Finish setup signs "
                "the consent with it."));
        failure();
        if (card.offers_finish_setup) {
          action(T_("bittensor_key_finish_setup", "Finish setup"), "ur-pane-primary", busy,
                 [this] { RequestKeyAction(KeyAction::FinishSetup); });
        }
        if (card.offers_wallet) {
          link(T_("bittensor_key_use_wallet", "Use a wallet I already have"), [this] {
            OnUseWallet();
          })->set_sensitive(!busy);
        }
      } else if (state == urnet::BittensorLocalKeyStateStoreUnavailable) {
        note(T_("bittensor_key_failure_keychain",
                "Couldn't read this device's secure storage. Unlock your device and try again."));
        link(T_("retry", "Retry"), [this] { keys_->Reload(); });
      } else {
        title(T_("bittensor_key_card_none",
                 "No payout wallet yet. Earnings aren't paid until you set one up."));
        note(T_("bittensor_key_card_short",
                "URnetwork is not a wallet. Set up payouts creates a Bittensor key on this device, "
                "and your whole network's SN25α is paid to it. Back up its recovery phrase: if you "
                "lose this device before saving it, your SN25α can't be reached."));
        failure();
        action(T_("bittensor_key_set_up", "Set up payouts"), "ur-pane-primary", busy,
               [this] { RequestKeyAction(KeyAction::SetUp); });
        if (busy) {
          note(T_("bittensor_key_setting_up",
                  "Saving the key on this device and reading it back, then signing."));
        }
        link(T_("bittensor_key_save_first", "Save the recovery phrase first"), [this] {
          RequestKeyAction(KeyAction::SaveFirst);
        })->set_sensitive(!busy);
        if (card.offers_wallet) {
          link(T_("bittensor_key_use_wallet", "Use a wallet I already have"), [this] {
            OnUseWallet();
          })->set_sensitive(!busy);
        }
      }
      break;
    case consent::Line::Active:
      if (state == urnet::BittensorLocalKeyStateSaveLaterLinked) {
        // the key here is paid (1c, 1i)
        drawsAll = true;
        payoutsTitle();
        address(view.coldkeySs58);
        note(T_("bittensor_key_every_device", "Every device on your network is paid to this address."));
        if (card.key_saved) {
          status("ur-key-dot-green", nullptr,
                 T_("bittensor_key_status_saved", "Key on this device, recovery phrase saved"));
          link(T_("bittensor_key_view", "View key"), openScreen);
        } else {
          status("ur-key-dot-amber", nullptr,
                 T_("bittensor_key_status_unsaved", "Key on this device, not backed up yet"));
          action(T_("bittensor_key_back_up", "Back up your key"), "ur-pane-secondary", false,
                 openScreen);
        }
        failure();
        if (!card.owner_only) link(T_("sn_consent_change", "Change wallet"), changeWallet);
        ownerOnly();
      } else if (state == urnet::BittensorLocalKeyStateSavedAndDeleted) {
        // the key was here and is gone (1l, 2h)
        drawsAll = true;
        payoutsTitle();
        address(view.coldkeySs58);
        note(T_("bittensor_key_every_device", "Every device on your network is paid to this address."));
        status(nullptr, "action-unavailable-symbolic",
               T_("bittensor_key_no_longer_here", "This app no longer has the key"));
        note(T_("bittensor_key_deleted_body",
                "Claims keep working. To transfer or convert your SN25α, or to claim a Top 200 "
                "spot, use a Bittensor wallet holding your recovery phrase."));
        failure();
        changeWalletButton();
        ownerOnly();
      } else if (state == urnet::BittensorLocalKeyStateElsewhere) {
        // a wallet, or another device's key: nothing here tells them apart (3a, 3d)
        drawsAll = true;
        title(Format(T_("sn_consent_active", "Earnings are paid to {}"), ShortSs58(view.coldkeySs58)));
        status(nullptr, "dialog-password-symbolic",
               T_("bittensor_key_elsewhere", "This key is on another device or in your wallet."));
        note(T_("bittensor_key_elsewhere_body", "Its recovery phrase can't be shown here."));
        failure();
        changeWalletButton();
        ownerOnly();
      } else if (state == urnet::BittensorLocalKeyStateSaveLaterNotLinked) {
        // a key here that another consent pays instead: under the consent's own line
        note(T_("bittensor_key_card_other_consent", "The key on this device isn't receiving payouts."));
        if (card.offers_finish_setup) {
          action(T_("bittensor_key_finish_setup", "Finish setup"), "ur-pane-secondary", busy,
                 [this] { RequestKeyAction(KeyAction::FinishSetup); });
        }
        if (card.offers_key_screen) {
          link(card.key_saved ? T_("bittensor_key_view", "View key")
                              : T_("bittensor_key_back_up", "Back up your key"),
               openScreen);
        }
        failure();
      } else if (state == urnet::BittensorLocalKeyStateStoreUnavailable) {
        note(T_("bittensor_key_failure_keychain",
                "Couldn't read this device's secure storage. Unlock your device and try again."));
        link(T_("retry", "Retry"), [this] { keys_->Reload(); });
      } else {
        failure();
      }
      break;
    case consent::Line::Loading:
    case consent::Line::Unavailable:
    case consent::Line::Signing:
      // the consent's own line: a stored key still offers its screen
      if (card.offers_key_screen) {
        link(card.key_saved ? T_("bittensor_key_view", "View key")
                            : T_("bittensor_key_back_up", "Back up your key"),
             openScreen);
      }
      break;
  }
  if (card.offers_convert) {
    link(T_("bittensor_convert_action", "Convert to TAO"), [this] { OpenConvertScreen(); });
  }
  consentKeyBox_->set_visible(box.get_first_child() != nullptr);
  return drawsAll;
}

void EarningsPage::RequestKeyAction(KeyAction action) {
  // the bridge's consent signing and a key's are one consent at a time
  if (connecting_ || consent_.Busy()) return;
  if (!CanCallApi()) {
    RefuseNoSession();
    return;
  }
  // a key replaces the payout wallet from the next epoch: warned first, and
  // never the default
  if (keys_->Card().replaces_payout_wallet) {
    ShowReplaceWarning(action);
    return;
  }
  RunKeyAction(action, false);
}

void EarningsPage::RunKeyAction(KeyAction action, bool replaceConfirmed) {
  switch (action) {
    case KeyAction::SetUp:
      keys_->SetUpPayouts(replaceConfirmed);
      break;
    case KeyAction::SaveFirst:
      keys_->SaveFirst(replaceConfirmed);
      break;
    case KeyAction::FinishSetup:
      keys_->FinishSetup(replaceConfirmed);
      break;
  }
}

// The replace warning (3c), the app's AdwMessageDialog idiom (AskConsentColdkey).
void EarningsPage::ShowReplaceWarning(KeyAction action) {
  auto* window = dynamic_cast<Gtk::Window*>(get_root());
  const std::string body =
      Format(T_("bittensor_key_replace_message_2",
                "From the next epoch, your network's earnings go to a new key on this device. "
                "Earlier earnings stay on {}. The network admin gets an email about this change."),
             ShortSs58(keys_->Card().address));
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  GtkWidget* dialog = adw_message_dialog_new(
      window ? window->gobj() : nullptr,
      T_("bittensor_key_replace_title", "Replace your payout wallet?"), body.c_str());
  adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "cancel", T_("cancel", "Cancel"),
                                   "replace",
                                   T_("bittensor_key_replace_confirm", "Replace payout wallet"),
                                   nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "replace",
                                             ADW_RESPONSE_DESTRUCTIVE);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "cancel");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "cancel");
  G_GNUC_END_IGNORE_DEPRECATIONS
  struct Ctx {
    EarningsPage* self;
    KeyAction action;
    std::shared_ptr<uint64_t> epoch;
    uint64_t seen;
  };
  g_signal_connect_data(
      dialog, "response",
      G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
        auto* ctx = static_cast<Ctx*>(data);
        if (*ctx->epoch != ctx->seen) return;  // the page was reset meanwhile
        if (g_strcmp0(response, "replace") != 0) return;
        ctx->self->RunKeyAction(ctx->action, /*replaceConfirmed=*/true);
      }),
      new Ctx{this, action, epoch_, *epoch_},
      +[](gpointer data, GClosure*) { delete static_cast<Ctx*>(data); }, G_CONNECT_DEFAULT);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

// Change wallet with a key on this device first (3b): the key's offer, its
// disclaimer, then the wallets of the shared chooser. Creating the key closes
// the sheet first; the replace warning follows once it is gone.
void EarningsPage::ShowChangeWalletSheet() {
  auto* root = dynamic_cast<Gtk::Window*>(get_root());
  if (root == nullptr || sheet_ || (sheet_open && sheet_open())) return;
  auto sheet = std::make_shared<Gtk::Window>();
  sheet->set_title(T_("sn_consent_title", "Payout consent"));
  sheet->set_default_size(kSheetMinWidth, -1);
  auto* column = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  column->set_margin(24);
  column->set_size_request(kSheetMinWidth, -1);
  auto* heading = MakeWrappedNote(T_("sn_consent_title", "Payout consent"), "ur-step-heading");
  column->append(*heading);
  column->append(*MakeWrappedNote(
      T_("bittensor_key_change_wallet_body",
         "Choose where this network's earnings are paid from the next epoch. Earlier earnings "
         "stay where they were paid."),
      "ur-body"));
  std::weak_ptr<Gtk::Window> weakSheet = sheet;
  auto alive = alive_;
  auto* create = Gtk::make_managed<Gtk::Button>(
      T_("bittensor_key_create_here", "Create a key on this device"));
  create->add_css_class("ur-pane-primary");
  create->signal_clicked().connect([this, weakSheet, alive] {
    if (auto open = weakSheet.lock()) open->set_visible(false);
    // after the sheet's close has run, so the warning has the window to itself
    PostToMain([this, alive] {
      if (*alive) RequestKeyAction(KeyAction::SetUp);
    });
  });
  column->append(*create);
  column->append(*MakeWrappedNote(
      T_("bittensor_key_create_here_body",
         "URnetwork is not a wallet. One tap creates a Bittensor key on this device; back up its "
         "recovery phrase afterwards."),
      "ur-row-note"));
  auto* disclaimer = MakeBittensorFundsDisclaimer(/*boxed=*/true);
  SetBittensorFundsDisclaimer(
      *disclaimer, keys_->FundsDisclaimerAt(urnet::BittensorFundsDisclaimerPlaceChangeWallet));
  column->append(*disclaimer);
  auto* choose =
      MakeWrappedNote(T_("bittensor_key_or_choose_wallet", "Or choose your Bittensor wallet"),
                      "ur-value");
  choose->add_css_class("ur-key-strong");
  choose->set_margin_top(8);
  column->append(*choose);
  for (const auto& wallet : bittensor::kChooserWallets) {
    const std::string walletId(wallet.walletId);
    // wallet names are product names: never translated (the SDK names them)
    auto* button = Gtk::make_managed<Gtk::Button>(urnet::bittensorWalletDisplayName(walletId));
    button->add_css_class("ur-pane-secondary");
    button->signal_clicked().connect([this, weakSheet, alive, walletId] {
      if (auto open = weakSheet.lock()) open->set_visible(false);
      PostToMain([this, alive, walletId] {
        if (*alive && !connecting_ && !consent_.Busy()) AskConsentColdkey(walletId);
      });
    });
    column->append(*button);
    if (!wallet.hintKey.empty()) {
      const std::string hintKey(wallet.hintKey);
      const std::string hintEnglish(wallet.hintEnglish);
      column->append(*MakeWrappedNote(
          g_dpgettext2(GETTEXT_PACKAGE, hintKey.c_str(), hintEnglish.c_str()), "ur-row-note"));
    }
  }
  auto* cancel = Gtk::make_managed<Gtk::Button>(T_("cancel", "Cancel"));
  cancel->add_css_class("flat");
  cancel->set_halign(Gtk::Align::CENTER);
  cancel->signal_clicked().connect([weakSheet] {
    if (auto open = weakSheet.lock()) open->set_visible(false);
  });
  column->append(*cancel);
  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_propagate_natural_height(true);
  scroller->set_max_content_height(kClaimSheetMaxHeight);
  scroller->set_child(*column);
  sheet->set_child(*scroller);
  PresentSheet(sheet);
}

void EarningsPage::OnUseWallet() {
  // the bridge carries one wallet flow at a time
  if (connecting_ || consent_.Busy()) return;
  if (!CanCallApi()) {
    RefuseNoSession();
    return;
  }
  ChooseBittensorWallet([this](const std::string& walletId) { AskConsentColdkey(walletId); });
}

void EarningsPage::ApplyKeyScreen() {
  const urnet::BittensorLocalKeyScreen& screen = keys_->Screen();
  if (!screen.open) {
    if (keyScreen_) {
      // its hide handler lets the window go, outside the hide signal
      std::shared_ptr<BittensorKeyScreen> closing = std::move(keyScreen_);
      closing->set_visible(false);
    }
    return;
  }
  if (!keyScreen_) {
    auto* root = dynamic_cast<Gtk::Window*>(get_root());
    // one modal at a time: a screen that can't show isn't open, and a phrase
    // that is only in memory goes with it
    if (root == nullptr || sheet_ || (sheet_open && sheet_open())) {
      g_message("earnings: the key screen was not opened: a modal is already open");
      keys_->CloseScreen();
      return;
    }
    auto opened = std::make_shared<BittensorKeyScreen>(*root, *keys_);
    keyScreen_ = opened;
    if (on_sheet_open_changed) on_sheet_open_changed(true);
    auto alive = alive_;
    std::weak_ptr<BittensorKeyScreen> weak = opened;
    opened->signal_hide().connect([this, alive, weak] {
      // never destroy a window inside its own signal
      PostToMain([this, alive, weak] {
        if (!*alive) return;
        std::shared_ptr<BittensorKeyScreen> closed = weak.lock();
        if (closed && closed == keyScreen_) {
          // closed by the window manager: leaving discards a phrase in memory
          if (keys_->Screen().open) keys_->CloseScreen();
          keyScreen_.reset();
        }
        if (on_sheet_open_changed) on_sheet_open_changed(false);
      });
    });
    opened->present();
  }
  keyScreen_->Apply();
}

void EarningsPage::OpenBittensorKeyScreen() {
  if (!CanCallApi()) return;
  keys_->OpenScreen();
}

// ---- the one-tap Top 200 spot and Convert to TAO --------------------------------------
// The SDK's controllers decide every state (SnFleetClaimHost, BittensorConvertScreen);
// the page says when the sign-in starts and ends, when the app is in front, and
// brings the wallet's signature.

void EarningsPage::SignedIn() {
  if (!CanCallApi()) return;
  const std::optional<urnet::ByJwt> jwt = host_.ParseByJwt();
  if (jwt) spot_->SignedIn(jwt->NetworkId.value_or(std::string()));
}

void EarningsPage::AppInFront() {
  spot_->CheckNow();
  if (auto open = convertScreen_.lock()) open->CheckNow();
}

void EarningsPage::OnSpotChanged() {
  if (auto open = spotScreen_.lock()) open->Apply();
  // the tile is drawn again only for what it shows: its button stays under the
  // pointer while the claim goes on
  if (!(SpotTileNow() == spotTile_)) RebuildTop200();
}

EarningsPage::SpotTile EarningsPage::SpotTileNow() const {
  SpotTile tile;
  const urnet::SnFleetClaimSnapshot& claim = spot_->Snapshot();
  // the SDK says when a claim may start from the tile. At every other time the
  // button only opens the screen, which says what its tap costs.
  if (!claim.tile_taps) return tile;
  tile.tap = true;
  tile.label = FleetClaimLabel(claim.action_label_id);
  // the button says the title of a claim that can start; the others need theirs
  if (claim.title_id != claim.action_label_id) tile.title = FleetClaimText(claim.title_id, claim);
  tile.body = FleetClaimText(claim.body_id, claim);
  tile.detail = FleetClaimText(claim.detail_id, claim);
  tile.warning = FleetClaimText(claim.warning_id, claim);
  return tile;
}

void EarningsPage::ApplySpotTileShown() {
  spot_->SetTileShown(spotTileOffers_ && top200Card_ != nullptr && top200Card_->get_mapped());
}

void EarningsPage::OnTop200Claim() {
  // the tap is for the texts the tile shows, and its progress is on the screen
  const bool tap = spotTile_.tap && SpotTileNow() == spotTile_;
  if (OpenTop200Screen() && tap) spot_->Tap();
}

bool EarningsPage::OpenTop200Screen() {
  if (auto open = spotScreen_.lock()) {
    open->present();
    return true;
  }
  if (!CanCallApi()) {
    RefuseNoSession();
    return false;
  }
  if (sheet_ || (sheet_open && sheet_open())) {
    g_message("earnings: the top 200 screen was not opened, a modal is already open");
    return false;
  }
  if (dynamic_cast<Gtk::Window*>(get_root()) == nullptr) {
    g_warning("earnings: no window root; the top 200 screen was not opened");
    return false;
  }
  auto screen = std::make_shared<SnFleetClaimScreen>(*spot_);
  // the two that leave the screen do so once its close has run
  auto alive = alive_;
  std::weak_ptr<SnFleetClaimScreen> weakScreen = screen;
  const auto leaveFor = [this, alive, weakScreen](void (EarningsPage::*next)()) {
    if (auto open = weakScreen.lock()) open->set_visible(false);
    PostToMain([this, alive, next] {
      if (*alive) (this->*next)();
    });
  };
  screen->on_set_up_payouts = [leaveFor] { leaveFor(&EarningsPage::ShowPayoutCard); };
  screen->on_see_board = [leaveFor] { leaveFor(&EarningsPage::ShowProtocolBoard); };
  screen->on_sign_in_wallet = [this] { OnSpotSignInWallet(); };
  screen->on_open_link = [this](const std::string& url) { OpenLink(url); };
  spotScreen_ = screen;
  PresentSheet(screen);
  return true;
}

void EarningsPage::ShowPayoutCard() {
  if (consentCard_ != nullptr) ScrollPaneATo(*consentCard_);
}

// ---- the spot's key approval by a wallet

void EarningsPage::OnSpotSignInWallet() {
  if (!CanCallApi()) return;
  const urnet::SnFleetClaimSnapshot& claim = spot_->Snapshot();
  if (claim.action != urnet::SnFleetClaimActionSignInWallet || claim.wallet_message.empty()) return;
  const std::string message = claim.wallet_message;
  const std::string address = claim.wallet_address;
  const auto screen = spotScreen_.lock();
  ChooseBittensorWallet(
      [this, message, address](const std::string& walletId) {
        StartSpotSignature(walletId, message, address);
      },
      screen.get());
}

void EarningsPage::StartSpotSignature(const std::string& walletId, const std::string& message,
                                      const std::string& address) {
  SetSpotNote(ContinueInBrowserText(walletId), /*failed=*/false);
  // it waits as long as the session does, and holds up no other wallet flow: one
  // started meanwhile takes the bridge, and this one is answered as superseded
  const uint32_t generation = BeginFlow(
      spotSignFlow_, static_cast<int>(bittensor::kFleetBridgeTimeoutMs), [this] {
        SetSpotNote(T_("bittensor_error_challenge_expired",
                       "This request expired. Start again to get a new message to sign."),
                    /*failed=*/true);
      });
  // the session's epoch, not this load's: the screen outlives a visit
  auto epoch = keyedEpoch_;
  const uint64_t seen = *keyedEpoch_;
  host_.SignFleetAuthorization(
      walletId, message, address,
      [this, epoch, seen, generation](SdkHost::WalletSignature signature) {
        PostToMain([this, epoch, seen, generation, signature = std::move(signature)] {
          if (*epoch != seen) return;
          OnSpotSigned(generation, signature);
        });
      });
}

void EarningsPage::OnSpotSigned(uint32_t generation, const SdkHost::WalletSignature& signature) {
  if (!SettleFlow(spotSignFlow_, generation, "spot key approval")) return;
  if (signature.ok) {
    SetSpotNote({}, /*failed=*/false);
    spot_->SubmitWalletSignature(signature.signature);
    return;
  }
  if (bridge::IsSuperseded(signature.error)) {
    // the user started another wallet flow: the button is simply ready again
    SetSpotNote({}, /*failed=*/false);
    return;
  }
  if (consent::HasCode(signature.error, consent::kChallengeExpired)) {
    SetSpotNote(T_("bittensor_error_challenge_expired",
                   "This request expired. Start again to get a new message to sign."),
                /*failed=*/true);
    return;
  }
  SetSpotNote(signature.error.empty()
                  ? Glib::ustring(T_("wallet_connect_failed", "Failed to connect the wallet."))
                  : Glib::ustring(signature.error),
              /*failed=*/true);
}

void EarningsPage::SetSpotNote(const Glib::ustring& text, bool failed) {
  if (auto open = spotScreen_.lock()) open->SetWalletNote(text, failed);
}

// ---- Convert to TAO

void EarningsPage::OpenConvertScreen() {
  if (!CanCallApi() || sheet_ || (sheet_open && sheet_open())) return;
  if (dynamic_cast<Gtk::Window*>(get_root()) == nullptr) return;
  auto screen = std::make_shared<BittensorConvertScreen>(host_);
  convertScreen_ = screen;
  PresentSheet(screen);
  // the screen draws its loading state until the controller is here
  std::weak_ptr<BittensorConvertScreen> weakScreen = screen;
  auto alive = alive_;
  SdkHost* host = &host_;
  host_.OpenBittensorConvert(
      // the person pressed Convert, so the desktop may ask to unlock the collection
      NewBittensorKeyStore([] { return true; }),
      [this, alive, host, weakScreen](
          std::shared_ptr<urnet::BittensorConvertViewController> controller) {
        const auto open = weakScreen.lock();
        if (!open) {
          // closed while it was opening
          if (controller) controller->close();
          host->KeepClosed(std::move(controller));
          return;
        }
        if (controller) {
          open->Adopt(std::move(controller));
          return;
        }
        open->set_visible(false);
        if (*alive) {
          Notify(T_("something_went_wrong", "Something went wrong."),
                 kit::Snackbar::Severity::Error);
        }
      });
}

// ---- claims through URnetwork's relay ----------------------------------------------

void EarningsPage::LoadClaimStatus() {
  if (!CanCallApi()) return;
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  sn::FetchClaimStatus(host_, [this, epoch, seen](std::optional<urnet::SnClaimStatusResult> status) {
    PostToMain([this, epoch, seen, status = std::move(status)]() mutable {
      if (*epoch != seen) return;
      ApplyClaimStatus(std::move(status));
    });
  });
}

void EarningsPage::ApplyClaimStatus(std::optional<urnet::SnClaimStatusResult> status) {
  claimStatus_ = std::move(status);
  // URnetwork's claim went through (4d): a Claim now tap's answer is spent, and
  // the sheet draws the claim instead
  if (claimStatus_ && !claimStatus_->error && claimStatus_->shows_claimed) {
    claimNowOutcome_ = ClaimNowOutcome{};
  }
  RebuildLedgerTile();
  ApplyClaimRelaySheet();
  FeedKeyEarnings();
}

// A network with no wallet here sees the Settlement v2 tile exactly while the
// SDK's claim status says it shows (a balance claimable or pending for its
// consent, and URnetwork's claim once made). A wallet here has its own tile.
bool EarningsPage::LedgerTileShowsRelayOnly() const {
  return claimStatus_ && !claimStatus_->error && claimStatus_->shows_tile;
}

void EarningsPage::OnRelayClaimNow() {
  if (sheet_ || (sheet_open && sheet_open())) {
    g_message("earnings: claim now sheet suppressed — a modal is already open");
    return;
  }
  auto* root = dynamic_cast<Gtk::Window*>(get_root());
  if (root == nullptr) {
    g_warning("earnings: no window root; the claim now sheet was not opened");
    return;
  }
  claimNowOutcome_ = ClaimNowOutcome{};
  auto sheet = std::make_shared<ClaimRelaySheet>(*root);
  sheet->on_claim_now = [this] { StartClaimNow(); };
  sheet->on_open_link = [this](const std::string& url) { OpenLink(url); };
  auto alive = alive_;
  std::weak_ptr<ClaimRelaySheet> weakSheet = sheet;
  // the device's own claim, with its gas key: the v2 claim sheet, once this one is gone
  sheet->on_self_claim = [this, alive, weakSheet] {
    if (auto open = weakSheet.lock()) open->set_visible(false);
    PostToMain([this, alive] {
      if (*alive) OnLedgerClaim();
    });
  };
  claimRelaySheet_ = sheet;
  PresentSheet(sheet);
  ApplyClaimRelaySheet();
}

void EarningsPage::StartClaimNow() {
  if (!claimStatus_ || !claimStatus_->claim_now_available || claimingNow_) return;
  if (!CanCallApi()) {
    RefuseNoSession();
    return;
  }
  claimingNow_ = true;
  ApplyClaimRelaySheet();
  const std::string coldkey = claimStatus_->coldkey_ss58.value_or(std::string());
  // Claim now is a keyed money call: the session's epoch, so a load's answer
  // still lands (owner decision 8)
  auto epoch = keyedEpoch_;
  const uint64_t seen = *keyedEpoch_;
  sn::ClaimNow(host_, coldkey, [this, epoch, seen](ClaimNowOutcome outcome) {
    PostToMain([this, epoch, seen, outcome = std::move(outcome)]() mutable {
      if (*epoch != seen) return;
      claimingNow_ = false;
      if (outcome.kind == ClaimNowOutcome::Kind::Failed) {
        // the line for its code (ClaimNowFailure.hpp)
        g_message("earnings: Claim now failed (%s)", outcome.code.c_str());
        const claim_now::FailureText text = claim_now::FailureTextFor(outcome.code, outcome.detail);
        outcome.message = !text.detail.empty() ? text.detail : T_(text.line.key, text.line.english);
      }
      claimNowOutcome_ = std::move(outcome);
      ApplyClaimRelaySheet();
      // what the relay says now: the tap is queued, or why not
      LoadClaimStatus();
    });
  });
}

void EarningsPage::ApplyClaimRelaySheet() {
  auto sheet = claimRelaySheet_.lock();
  if (!sheet) return;
  sheet->Apply(claimStatus_, claimNowOutcome_, claimingNow_,
               keys_->FundsDisclaimerAt(urnet::BittensorFundsDisclaimerPlaceClaimSheet));
}

int64_t EarningsPage::TransferFloorRao() const {
  return claimStatus_ && !claimStatus_->error ? claimStatus_->transfer_floor_rao : 0;
}

// ---- capture the flag: the won slots' lines -------------------------------------------

void EarningsPage::LoadCtfWins() {
  if (!CanCallApi()) return;
  // Reads overlap (each visit's load, a claim's Done and the reads after it):
  // the read's number orders its answer among theirs, in place of the load's
  // epoch, which would drop an older read's good answer behind a newer read
  // that fails. A sign-out (ctfWins_.Reset) drops every read from before it,
  // and nothing lands once the page is gone.
  const uint64_t read = ctfWins_.Start();
  auto alive = alive_;
  sn::FetchCtfWins(host_, [this, alive, read](std::optional<snledger::WinsAnswer> answer) {
    PostToMain([this, alive, read, answer = std::move(answer)]() mutable {
      if (!*alive) return;
      ApplyCtfWins(read, std::move(answer));
    });
  });
}

void EarningsPage::ApplyCtfWins(uint64_t read, std::optional<snledger::WinsAnswer> answer) {
  // the newest read's good answer, a network's over a client's; a failure, an
  // older answer, or a client's once a network's has shown, changes nothing
  if (ctfWins_.Apply(read, std::move(answer))) RebuildLedgerTile();
}

// Built in the constructor's initializer list, which runs it after alive_.
snledger::WinsAfterClaim::Ports EarningsPage::WinsAfterClaimPorts() {
  snledger::WinsAfterClaim::Ports ports;
  ports.read = [this] { LoadCtfWins(); };
  // a read on the schedule: nothing once the page is gone
  ports.schedule = [alive = alive_](int delayMs, std::function<void()> fire) {
    Glib::signal_timeout().connect_once(
        [alive, fire = std::move(fire)] {
          if (*alive) fire();
        },
        delayMs);
  };
  return ports;
}

// ---- claim -------------------------------------------------------------------

void EarningsPage::OnClaim() {
  if (!wallet_) {
    Notify(T_("connect_wallet_first", "Connect a Bittensor wallet first."),
           kit::Snackbar::Severity::Error);
    return;
  }
  if (sheet_ || (sheet_open && sheet_open())) {
    g_message("earnings: claim dialog suppressed — a modal is already open");
    return;
  }
  // Between claims the sheet lists the claims as last read. While a read is
  // out (after a visit, a wallet connect or a claim's Done) that is the read
  // before it, which may still list what a claim paid, so the sheet waits for
  // it, as both Claims that open it do (snpayout::V1ClaimEnabled) and as the
  // v2 sheet does. A v1 claim in flight opens with its own rows.
  if (!claim_.InFlight() && claimsState_ == Fetch::Loading) {
    Notify(T_("loading", "Loading..."), kit::Snackbar::Severity::Info);
    return;
  }
  OpenClaimSheet(CanCallApi());
}

void EarningsPage::OpenClaimSheet(bool allowActions) {
  auto* root = dynamic_cast<Gtk::Window*>(get_root());
  if (root == nullptr || !wallet_) {
    g_warning("earnings: no window root; the claim dialog was not opened");
    return;
  }
  // the preview shows the dialog as it would be with a device that can claim;
  // the action itself is gated in StartClaim. During the v1 claim the sheet
  // lists the claim's own rows, as its press took them, whatever the claims
  // read since (it may have failed, which leaves no rows); else the claims as
  // last read
  const std::vector<SnClaimRow>& rows = claim_.InFlight() ? claimRows_ : claims_;
  auto sheet = std::make_shared<ClaimAlphaSheet>(*root, wallet_->coldkeySs58, rows, gas_,
                                                 sn::ClaimsAvailable(host_) || previewMode_);
  sheet->on_claim = [this](std::vector<int64_t> epochs) { StartClaim(std::move(epochs)); };
  // a v2 claim in flight holds this sheet's Claim: the gas key sends one claim
  // at a time; and so does the claims read its end starts, until it answers,
  // as StartClaim would refuse the press (ApplyClaims redraws the sheet)
  sheet->claim_held = [this] { return ledgerClaim_.InFlight() || claimsState_ != Fetch::Ready; };
  sheet->on_open_link = [this](const std::string& url) { OpenLink(url); };
  sheet->explorer_url = [this](const std::string& txHash) {
    return sn::ExplorerTxUrl(host_, txHash);
  };
  sheet->SetGas(gas_);  // re-renders the rows with the explorer resolver in place
  // A sheet opened during the v1 claim (the tile's Claim opens it, as the v2
  // tile's does) draws the claim in progress: its epochs sending, then every
  // answer since, as a sheet left open drew them (snledger::EpochClaimAnswers)
  if (claim_.InFlight()) {
    sheet->OnSending(claimAnswers_.Epochs());
    for (const snledger::EpochClaimAnswers::Answer& answer : claimAnswers_.Answers()) {
      switch (answer.kind) {
        case snledger::EpochClaimAnswers::Answer::Kind::Sent:
          sheet->OnSent(answer.epoch, answer.txHash);
          break;
        case snledger::EpochClaimAnswers::Answer::Kind::Confirmed:
          sheet->OnConfirmed(answer.epoch, answer.txHash, answer.amountRao);
          break;
        case snledger::EpochClaimAnswers::Answer::Kind::Failed:
          sheet->OnFailed(answer.epoch, answer.message);
          break;
      }
    }
  }
  claimSheet_ = sheet;
  PresentSheet(sheet);
  if (allowActions && !gas_) LoadGas();
}

void EarningsPage::StartClaim(std::vector<int64_t> epochs) {
  auto sheet = claimSheet_.lock();
  if (epochs.empty() || Claiming()) return;
  // No claim starts from a stale read: until the claims read since the last
  // claim's end has answered, what a sheet lists may be what that claim paid.
  // The sheet's Claim waits for it too (claim_held); a press that slips
  // through claims nothing.
  if (claimsState_ != Fetch::Ready) {
    g_message("earnings: claim refused: the claims are read again since the last claim");
    return;
  }
  if (!CanCallApi()) {
    // the sheet is modal: the refusal renders ON it
    g_warning("earnings: refusing a claim with no session");
    if (sheet) sheet->ShowError(T_("please_login_to_urnetwork", "Please login to URnetwork"));
    return;
  }
  if (!sn::ClaimsAvailable(host_)) {
    if (sheet) {
      sheet->ShowError(
          T_("claim_unavailable_linux", "Claiming is not available on this device yet."));
    }
    return;
  }
  // The claim is the session's from here, not this load's (owner,
  // 2026-11-12), as the v2 claim is: its answers count by claim_, which no
  // Load touches. Each visit to Earnings loads the page again, so a user who
  // leaves during the claim and comes back still gets its events and its
  // Done, and the tile's Claim waits for it meanwhile. Only its Done, its
  // watchdog and a sign-out end it.
  const uint64_t claim = claim_.Start();
  claimAnswers_.Start(epochs);
  // the claim's own rows, as the sheet that pressed it lists them: a sheet
  // opened during the claim is built from them
  claimRows_ = sheet ? sheet->ClaimsOf(epochs) : ClaimRowsOf(claims_, epochs);
  if (sheet) sheet->OnSending(epochs);
  RebuildPayoutLine();
  RebuildUnclaimedTile();
  RebuildLedgerTile();
  // past the SDK's own bounds for every epoch, which it claims one at a time
  const int watchdogMs = snledger::EpochClaimWatchdogMs(epochs.size());
  const uint32_t generation = BeginFlow(claimFlow_, watchdogMs, [this] {
    // the give-up is final: no later answer of the claim counts
    claim_.End();
    claimAnswers_.Clear();
    claimRows_.clear();
    if (auto open = claimSheet_.lock()) {
      open->ShowError(T_("chain_rpc_unreachable", "The chain RPC is unreachable. Try again."));
      open->OnDone();
    }
    // a v2 sheet open meanwhile offers its Claim again
    if (auto open = ledgerClaimSheet_.lock()) open->Redraw();
    RebuildPayoutLine();
    RebuildUnclaimedTile();
    RebuildLedgerTile();
    // the claim may have landed all the same: read again, as at its Done, so
    // Claim waits for a read that started after the claim ended rather than
    // following the one from before it (snledger::NewestRead)
    LoadWalletLayer();
  });
  // Each answer lands on the main loop while the page lives and the claim is
  // still the one in flight, into the page's rows and a v1 sheet open
  // meanwhile.
  auto alive = alive_;
  sn::ClaimEvents events;
  events.sent = [this, alive, claim](int64_t claimEpoch, std::string txHash) {
    PostToMain([this, alive, claim, claimEpoch, txHash = std::move(txHash)] {
      if (!*alive || !claim_.Current(claim)) return;
      claimAnswers_.Sent(claimEpoch, txHash);
      for (auto& row : claims_) {
        if (row.epoch == claimEpoch) row.txHash = txHash;
      }
      if (auto open = claimSheet_.lock()) open->OnSent(claimEpoch, txHash);
    });
  };
  events.confirmed = [this, alive, claim](int64_t claimEpoch, std::string txHash,
                                          int64_t amountRao) {
    PostToMain([this, alive, claim, claimEpoch, txHash = std::move(txHash), amountRao] {
      if (!*alive || !claim_.Current(claim)) return;
      claimAnswers_.Confirmed(claimEpoch, txHash, amountRao);
      // what the claims still list as claimable: the claim moved the rest
      int64_t claimable = 0;
      for (auto& row : claims_) {
        if (row.epoch == claimEpoch) {
          row.status = "claimed";
          if (!txHash.empty()) row.txHash = txHash;
          if (amountRao > 0) row.amountRao = amountRao;
        }
        if (row.status == "claimable") claimable += row.amountRao;
      }
      claimsTotal_.claimable_rao = claimable;
      RebuildUnclaimedTile();
      RebuildHistory();
      if (auto open = claimSheet_.lock()) open->OnConfirmed(claimEpoch, txHash, amountRao);
    });
  };
  events.failed = [this, alive, claim](int64_t claimEpoch, std::string message) {
    PostToMain([this, alive, claim, claimEpoch, message = std::move(message)] {
      if (!*alive || !claim_.Current(claim)) return;
      g_warning("earnings: claim for epoch %lld failed: %s",
                static_cast<long long>(claimEpoch), logtext::WithoutAddresses(message).c_str());
      claimAnswers_.Failed(claimEpoch, message);
      if (auto open = claimSheet_.lock()) open->OnFailed(claimEpoch, message);
    });
  };
  events.done = [this, alive, claim, generation] {
    PostToMain([this, alive, claim, generation] {
      if (!*alive || !claim_.Current(claim)) return;
      if (!SettleFlow(claimFlow_, generation, "claim")) return;
      claim_.End();
      claimAnswers_.Clear();
      claimRows_.clear();
      if (auto open = claimSheet_.lock()) open->OnDone();
      // a v2 sheet open meanwhile offers its Claim again
      if (auto open = ledgerClaimSheet_.lock()) open->Redraw();
      RebuildPayoutLine();
      RebuildUnclaimedTile();
      RebuildLedgerTile();
      LoadWalletLayer();  // the chain's answer replaces the optimistic rows
    });
  };
  sn::Claim(host_, epochs, std::move(events));
}

// ---- the settlement v2 claim -----------------------------------------------------

void EarningsPage::OnLedgerClaim() {
  auto* root = dynamic_cast<Gtk::Window*>(get_root());
  if (root == nullptr || !wallet_) {
    g_warning("earnings: no window root or wallet; the v2 claim dialog was not opened");
    return;
  }
  if (sheet_ || (sheet_open && sheet_open())) {
    g_message("earnings: v2 claim dialog suppressed — a modal is already open");
    return;
  }
  // a sheet opened during a claim draws the claim in flight, the session's,
  // whatever the page loaded since; otherwise the accounts as last read
  std::shared_ptr<snledger::ClaimProgress> rows = ledgerClaim_.Rows();
  if (!rows && ledgerLoad_ != snledger::Load::Ready) {
    // No read has answered (one is out, after a visit or a claim's Done, or
    // it failed): there are no rows to draw, and an empty sheet would read as
    // a true zero. The relay's "Claim it yourself" link reaches here while
    // the tile's own Claim waits; it says what the tile says.
    if (ledgerLoad_ == snledger::Load::Loading) {
      Notify(T_("loading", "Loading..."), kit::Snackbar::Severity::Info);
    } else {
      Notify(T_("sn_ledger_unavailable", "Unavailable"), kit::Snackbar::Severity::Error);
    }
    return;
  }
  if (!rows) {
    rows = std::make_shared<snledger::ClaimProgress>(ledgerAccounts_, ledgerUnavailable_,
                                                     TransferFloorRao());
  }
  // the preview shows the dialog as it would be with a device that can claim;
  // the action itself is gated in StartLedgerClaim
  auto sheet = std::make_shared<LedgerClaimSheet>(*root, wallet_->coldkeySs58, std::move(rows),
                                                  gas_, sn::ClaimsAvailable(host_) || previewMode_);
  sheet->on_claim = [this] { StartLedgerClaim(); };
  sheet->on_open_link = [this](const std::string& url) { OpenLink(url); };
  sheet->explorer_url = [this](const std::string& txHash) {
    return sn::ExplorerTxUrl(host_, txHash);
  };
  // a v1 claim in flight holds this sheet's Claim (the relay's "Claim it
  // yourself" opens it whatever the tiles say): the gas key sends one claim
  // at a time; and so does the accounts read its end starts, until it
  // answers, as StartLedgerClaim would refuse the press (ApplyLedger redraws
  // the sheet)
  sheet->claim_held = [this] { return claim_.InFlight() || ledgerLoad_ != snledger::Load::Ready; };
  sheet->Redraw();
  ledgerClaimSheet_ = sheet;
  PresentSheet(sheet);
  if (CanCallApi() && !gas_) LoadGas();
}

void EarningsPage::StartLedgerClaim() {
  auto sheet = ledgerClaimSheet_.lock();
  if (Claiming()) return;
  // No claim starts from a stale read: until the accounts read since the last
  // claim's end has answered, what a sheet lists may be what that claim paid.
  // The sheet's Claim waits for it too (claim_held); a press that slips
  // through claims nothing.
  if (ledgerLoad_ != snledger::Load::Ready) {
    g_message("earnings: v2 claim refused: the accounts are read again since the last claim");
    return;
  }
  if (!CanCallApi()) {
    // the sheet is modal: the refusal renders ON it
    g_warning("earnings: refusing a v2 claim with no session");
    if (sheet) sheet->ShowError(T_("please_login_to_urnetwork", "Please login to URnetwork"));
    return;
  }
  if (!sn::ClaimsAvailable(host_)) {
    if (sheet) {
      sheet->ShowError(
          T_("claim_unavailable_linux", "Claiming is not available on this device yet."));
    }
    return;
  }
  // The claim is the session's from here, not this load's (owner,
  // 2026-11-12): it takes the sheet's rows, and its answers count by
  // ledgerClaim_, which no Load touches. Each visit to Earnings loads the
  // page again, so a user who leaves during the claim and comes back still
  // gets its events and its Done; a sheet opened meanwhile draws the same
  // rows. Only its Done, its watchdog and a sign-out end it.
  const uint64_t claim = ledgerClaim_.Start(
      sheet ? sheet->Progress()
            : std::make_shared<snledger::ClaimProgress>(ledgerAccounts_, ledgerUnavailable_,
                                                        TransferFloorRao()));
  if (sheet) sheet->Redraw();
  RebuildPayoutLine();
  RebuildUnclaimedTile();
  RebuildLedgerTile();
  // past the SDK's own bounds for every account it may claim, in an unavailable
  // pool too: the SDK reads the ledger again
  const int watchdogMs = snledger::ClaimWatchdogMs(ledgerAccounts_, ledgerUnavailable_);
  const uint32_t generation = BeginFlow(ledgerClaimFlow_, watchdogMs, [this] {
    // the give-up is final: no later answer of the claim counts
    ledgerClaim_.End();
    if (auto open = ledgerClaimSheet_.lock()) {
      open->ShowError(T_("chain_rpc_unreachable", "The chain RPC is unreachable. Try again."));
      open->Redraw();
    }
    // a v1 sheet open meanwhile offers its Claim again
    if (auto open = claimSheet_.lock()) open->Redraw();
    RebuildPayoutLine();
    RebuildUnclaimedTile();
    RebuildLedgerTile();
    // the claim may have landed all the same: read again, as at its Done, so
    // Claim waits for a read that started after the claim ended rather than
    // following the one from before it (snledger::NewestRead)
    LoadWalletLayer();
  });
  // Each answer lands on the main loop while the page lives and the claim is
  // still the one in flight; a v2 sheet open meanwhile draws its rows (one
  // opened during the claim was given them), so it draws them again.
  auto alive = alive_;
  urnet::SnLedgerClaimCallback callback;
  callback.sent = [this, alive, claim](int64_t noId, int64_t index, std::string txHash) {
    PostToMain([this, alive, claim, noId, index, txHash = std::move(txHash)] {
      if (!*alive || !ledgerClaim_.Current(claim)) return;
      ledgerClaim_.Rows()->Sent(noId, index, txHash);
      if (auto open = ledgerClaimSheet_.lock()) open->Redraw();
    });
  };
  callback.confirmed = [this, alive, claim](int64_t noId, int64_t index, std::string txHash,
                                            int64_t amountRao) {
    PostToMain([this, alive, claim, noId, index, txHash = std::move(txHash), amountRao] {
      if (!*alive || !ledgerClaim_.Current(claim)) return;
      ledgerClaim_.Rows()->Confirmed(noId, index, txHash, amountRao);
      if (auto open = ledgerClaimSheet_.lock()) open->Redraw();
    });
  };
  callback.failed = [this, alive, claim](int64_t noId, int64_t index, std::string message) {
    PostToMain([this, alive, claim, noId, index, message = std::move(message)] {
      if (!*alive || !ledgerClaim_.Current(claim)) return;
      g_warning("earnings: v2 claim for pool %lld account %lld failed: %s",
                static_cast<long long>(noId), static_cast<long long>(index),
                logtext::WithoutAddresses(message).c_str());
      // a failure about no account leaves the rows as they are: the sheet says it
      const bool aboutAnAccount = ledgerClaim_.Rows()->Failed(noId, index, message);
      if (auto open = ledgerClaimSheet_.lock()) {
        if (!aboutAnAccount) {
          open->ShowError(SnErrorMessage(message, T_("something_went_wrong", "Something went wrong.")));
        }
        open->Redraw();
      }
    });
  };
  callback.done = [this, alive, claim, generation] {
    PostToMain([this, alive, claim, generation] {
      if (!*alive || !ledgerClaim_.Current(claim)) return;
      if (!SettleFlow(ledgerClaimFlow_, generation, "v2 claim")) return;
      // the press is over; whether it paid an account: claimed, or claimed
      // already by another claim, which vault2 paid to the same coldkey
      const bool paid = ledgerClaim_.End();
      if (auto open = ledgerClaimSheet_.lock()) open->Redraw();
      // a v1 sheet open meanwhile offers its Claim again
      if (auto open = claimSheet_.lock()) open->Redraw();
      RebuildPayoutLine();
      RebuildUnclaimedTile();
      RebuildLedgerTile();
      LoadWalletLayer();  // the accounts again, as the chain now has them
      // and the wins: one this claim paid reads claimed once the finalized
      // head covers the claim, so after a claim that paid they are read again
      // on the apps' schedule
      winsAfterClaim_.Done(paid);
    });
  };
  sn::LedgerClaim(host_, std::move(callback));
}

// ---- the public-leaderboard switch -------------------------------------------

void EarningsPage::SetRankingToggle(bool on) {
  // THE ECHO GUARD: the handler cannot tell a user flip from the programmatic
  // render of the server's answer, so every programmatic write goes here.
  applyingRankingToggle_ = true;
  publicToggle_->set_active(on);
  applyingRankingToggle_ = false;
}

void EarningsPage::OnLeaderboardPublicToggled() {
  if (applyingRankingToggle_) return;
  const bool requested = publicToggle_->get_active();
  if (requested == rankingPublic_) return;
  if (settingRankingPublic_) {
    SetRankingToggle(rankingPublic_);
    return;
  }
  if (!CanCallApi()) {
    SetRankingToggle(rankingPublic_);
    RefuseNoSession();
    return;
  }
  settingRankingPublic_ = true;
  kit::SetSwitchWaiting(*publicToggle_, true);
  const uint32_t generation = BeginFlow(rankingFlow_, kApiTimeoutMs, [this] {
    settingRankingPublic_ = false;
    kit::SetSwitchWaiting(*publicToggle_, false);
    SetRankingToggle(rankingPublic_);
    Notify(T_("something_went_wrong", "Something went wrong."),
           kit::Snackbar::Severity::Error);
  });

  urnet::SetNetworkRankingPublicArgs args;
  args.is_public = requested;
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  host_.api().setNetworkLeaderboardPublic(
      args, [this, epoch, seen, generation, requested](
                std::optional<urnet::SetNetworkRankingPublicResult> result,
                std::optional<std::string> err) {
        std::string detail = err.value_or(std::string());
        if (detail.empty() && result && result->error) detail = result->error->message;
        const bool ok = !err.has_value() && result.has_value() && !result->error;
        PostToMain([this, epoch, seen, generation, ok, requested, detail] {
          if (*epoch != seen) return;
          ApplyRankingPublicResult(generation, ok, requested, detail);
        });
      });
}

void EarningsPage::ApplyRankingPublicResult(uint32_t generation, bool ok, bool requested,
                                            const std::string& serverError) {
  if (!SettleFlow(rankingFlow_, generation, "leaderboard visibility set")) return;
  settingRankingPublic_ = false;
  kit::SetSwitchWaiting(*publicToggle_, false);
  if (!ok) {
    SetRankingToggle(rankingPublic_);
    Notify(serverError.empty()
               ? Glib::ustring(T_("something_went_wrong", "Something went wrong."))
               : Glib::ustring(serverError),
           kit::Snackbar::Severity::Error);
    return;
  }
  rankingPublic_ = requested;
  LoadLeaderboard();  // the board ITSELF changes: our row masks or unmasks
}

// ---- sheets ------------------------------------------------------------------

void EarningsPage::PresentSheet(const std::shared_ptr<Gtk::Window>& sheet) {
  if (!sheet) return;
  if (auto* root = dynamic_cast<Gtk::Window*>(get_root())) {
    sheet->set_transient_for(*root);
  }
  sheet->set_modal(true);
  sheet->add_css_class("ur-sheet");
  CloseOnDismiss(*sheet);
  sheet_ = sheet;
  if (on_sheet_open_changed) on_sheet_open_changed(true);
  auto alive = alive_;
  sheet->signal_hide().connect([this, alive] {
    // never destroy a window inside its own signal
    PostToMain([this, alive] {
      if (!*alive) return;
      CloseSheet();
    });
  });
  sheet->present();
}

void EarningsPage::OpenTop200SignSheet(const std::optional<std::string>& prefill, bool fromLink) {
  if (auto open = top200SignSheet_.lock()) {
    if (fromLink) open->Prefill(prefill);
    open->present();
    return;
  }
  if (sheet_ || (sheet_open && sheet_open())) {
    g_message("earnings: top 200 sign sheet suppressed — a modal is already open");
    return;
  }
  if (dynamic_cast<Gtk::Window*>(get_root()) == nullptr) {
    g_warning("earnings: no window root; the top 200 sign sheet was not opened");
    return;
  }
  auto sheet = std::make_shared<Top200SignSheet>(host_);
  if (fromLink) sheet->Prefill(prefill);
  top200SignSheet_ = sheet;
  PresentSheet(sheet);
}

void EarningsPage::CloseSheet() {
  if (!sheet_) return;
  sheet_.reset();
  claimSheet_.reset();
  ledgerClaimSheet_.reset();
  claimRelaySheet_.reset();
  top200SignSheet_.reset();
  walletDisconnectSheet_.reset();
  spotScreen_.reset();
  convertScreen_.reset();
  if (on_sheet_open_changed) on_sheet_open_changed(false);
}

// ---- preview sample ----------------------------------------------------------
// URNETWORK_PREVIEW_SAMPLE=1 on top of --preview-ui (BOTH gates; the window
// checks them). Obviously-synthetic rows flow through the SAME Apply*
// functions the server's answers do. URNETWORK_PREVIEW_WALLET=1 adds the
// attached-wallet layer; URNETWORK_PREVIEW_TOP200=bound the bound status.
void EarningsPage::ApplyPreviewSample() {
  g_warning("EarningsPage: preview sample pinned — earnings content is SYNTHETIC");
  samplePinned_ = true;

  auto point = [](const char* event, int64_t points) {
    urnet::AccountPoint out;
    out.event = event;
    out.point_value = points * 1000000;  // nano points: the helper divides by 1e6
    return out;
  };
  urnet::AccountPointsList samplePoints;
  samplePoints.push_back(point(urnet::AccountPointEventPayout, 5120));
  samplePoints.push_back(point(urnet::AccountPointEventPayoutLinkedAccount, 640));
  samplePoints.push_back(point(urnet::AccountPointEventPayoutReliability, 315));

  std::vector<AccountEpochRow> sampleEpochs;
  const int64_t epochShare[6][3] = {{42, 71, 1240}, {41, 64, 1105}, {40, 58, 990},
                                    {39, 80, 1380}, {38, 45, 760},  {37, 52, 880}};
  for (const auto& sample : epochShare) {
    AccountEpochRow row;
    row.epoch = sample[0];
    row.shareBps = sample[1];
    row.points = static_cast<double>(sample[2]);
    row.startMillis = 1756000000000LL + sample[0] * 86400000LL;
    row.endMillis = row.startMillis + 86400000LL;
    sampleEpochs.push_back(row);
  }

  urnet::ReliabilityWindow window;
  window.mean_reliability_weight = 0.72;
  window.max_total_client_count = 184;
  window.bucket_duration_seconds = 3600;
  urnet::Float64List weights;
  urnet::IntList clients;
  urnet::BoolList excused;
  for (int bucket = 0; bucket < 24; ++bucket) {
    // buckets 14 and 15: a network-wide event, filled from the bucket before
    // as the server fills it, so the preview shows the band
    const bool eventBucket = bucket == 14 || bucket == 15;
    excused.push_back(eventBucket);
    if (eventBucket) {
      weights.push_back(weights.back());
      clients.push_back(clients.back());
      continue;
    }
    weights.push_back(0.45 + 0.35 * std::sin(bucket * 0.5));
    clients.push_back(60 + (bucket * 7) % 120);
  }
  window.reliability_weights = weights;
  window.total_client_counts = clients;
  window.excused = excused;
  urnet::CountryMultiplierList multipliers;
  auto multiplier = [](const char* country, const char* code, double factor) {
    urnet::CountryMultiplier out;
    out.country = country;
    out.country_code = code;
    out.reliability_multiplier = factor;
    return out;
  };
  multipliers.push_back(multiplier("Sample Republic", "sr", 2.40));
  multipliers.push_back(multiplier("Sample Kingdom", "sk", 1.75));
  multipliers.push_back(multiplier("Sample Islands", "si", 1.10));
  multipliers.push_back(multiplier("Sample Plains", "sp", 1.00));  // proves the filter
  window.country_multipliers = multipliers;

  auto earner = [](const std::string& id, const char* name, float mib, bool isPublic,
                   bool profane) {
    urnet::LeaderboardEarner out;
    out.network_id = id;
    out.network_name = name;
    out.net_mib_count = mib;
    out.is_public = isPublic;
    out.contains_profanity = profane;
    return out;
  };
  ownNetworkId_ = "sample-network-own";
  urnet::LeaderboardEarnersList sampleEarners;
  sampleEarners.push_back(earner("sample-network-1", "sample-alpha", 4194304.f, true, false));
  sampleEarners.push_back(earner("sample-network-2", "sample-hidden", 3145728.f, false, false));
  sampleEarners.push_back(earner("sample-network-3", "sample-flagged", 2097152.f, true, true));
  sampleEarners.push_back(
      earner("sample-network-own", "sample-your-network", 786432.f, true, false));
  sampleEarners.push_back(earner("sample-network-4", "sample-omega", 524288.f, true, false));

  urnet::NetworkRanking ranking;
  ranking.leaderboard_rank = 42;
  ranking.net_mib_count = 786432.f;
  ranking.leaderboard_public = true;

  // the sample's points as the sdk sums them
  const urnet::AccountPointsSums sampleSums =
      urnet::accountPointsSumsOf(samplePoints).value_or(urnet::AccountPointsSums{});
  urnet::AccountPointsSnapshot sample;
  sample.load_state = urnet::AccountPointsLoadLoaded;
  sample.net = sampleSums.net;
  sample.payout = sampleSums.payout;
  sample.linked_account = sampleSums.linked_account;
  sample.multiplier = sampleSums.multiplier;
  sample.reliability = sampleSums.reliability;
  ApplyPoints(sample);
  // URNETWORK_PREVIEW_POINTS=1: the Leaderboard tab on its Points board, so
  // the position indicator can be looked at (ApplyPointsBoardSample)
  if (g_getenv("URNETWORK_PREVIEW_POINTS") != nullptr) {
    if (leaderboardTab_ != nullptr) leaderboardTab_->set_active(true);
    if (pointsBoardTab_ != nullptr) pointsBoardTab_->set_active(true);
  }
  ApplyEpochs(sampleEpochs, Fetch::Ready);
  ApplyReliability(window, Fetch::Ready);
  ApplyRanking(ranking, true);
  ApplyLeaderboard(sampleEarners, Fetch::Ready);
  leaderboardRequested_ = true;  // the sample IS the leaderboard answer
  // the Protocol board's sample board and own place, which the Top 200 tile
  // reads; URNETWORK_PREVIEW_PROTOCOL opens the Leaderboard tab on it
  protocol_->ApplyPreviewSample();
  if (g_getenv("URNETWORK_PREVIEW_PROTOCOL") != nullptr && leaderboardTab_ != nullptr) {
    leaderboardTab_->set_active(true);
  }

  if (g_getenv("URNETWORK_PREVIEW_WALLET") == nullptr) {
    // the sample network has no wallet at all: the no payout wallet line
    ApplySnWallet(std::nullopt, Fetch::Ready, SnWalletPayout{});
    if (g_getenv("URNETWORK_PREVIEW_MANUAL") != nullptr) {
      // the manual entry with an address that passed the syntax check and
      // came back from the validate call as a new wallet (warn, allow)
      manualEntryOpen_ = true;
      walletAddressBox_->set_text(kSampleColdkey);
      SnWalletCheck check;
      check.validSyntax = true;
      check.existsOnChain = false;
      ApplyWalletCheck(checkGeneration_, kSampleColdkey, check, std::string());
    }
    return;
  }
  // the attached-wallet layer: an obviously synthetic coldkey whose short form
  // matches the design review ("5F3s…kQ9v")
  SnWalletInfo wallet;
  wallet.coldkeySs58 = kSampleColdkey;
  wallet.clientId = "sample-client";
  wallet.setAtMillis = 1756000000000LL;
  // connected without a consent: Disconnect wallet shows
  SnWalletPayout payout;
  payout.disconnectable = true;
  payout.hasWallet = true;
  ApplySnWallet(wallet, Fetch::Ready, payout);
  auto claim = [](int64_t epoch, int64_t shareBps, int64_t rao, const char* status,
                  const char* tx) {
    SnClaimRow out;
    out.epoch = epoch;
    out.shareBps = shareBps;
    out.amountRao = rao;
    out.status = status;
    out.claimOpenBlock = 5000000 + epoch * 7200;
    out.expiryBlock = out.claimOpenBlock + 7200 * 14;
    out.txHash = tx;
    return out;
  };
  std::vector<SnClaimRow> sampleClaims;
  sampleClaims.push_back(claim(42, 71, 2031000000, "claimable", ""));
  sampleClaims.push_back(claim(41, 64, 1210000000, "claimable", ""));
  sampleClaims.push_back(
      claim(40, 58, 950000000, "claimed", "0xSAMPLEtxSAMPLEtxSAMPLEtxSAMPLEtxSAMPLEtxSAMPLE40"));
  sampleClaims.push_back(claim(39, 80, 1380000000, "expired", ""));
  // epoch 43 closes three days out on the sample's 12 s blocks: the
  // 14,400-block finalize offset, then 8 claim epochs plus 1 grace epoch
  snpayout::EpochSchedule schedule;
  schedule.epoch = 43;
  schedule.endMillis = g_get_real_time() / 1000 + 21'600LL * 12'000;
  schedule.claimOpenMillis = schedule.endMillis + 14'400LL * 12'000;
  schedule.expiryMillis = schedule.endMillis + (9LL * 50'400 - 1) * 12'000;
  ApplyClaims(sampleClaims, 2031000000LL + 1210000000LL, Fetch::Ready, {}, schedule);
  SnGasInfo gas;
  gas.address = "0x9a1cSAMPLEsampleSAMPLEsampleSAMPLEsamplee07f";
  gas.mirrorSs58 = "5GhSAMPLEsampleSAMPLEsampleSAMPLEsampleSAMPL2q";
  gas.balanceKnown = true;
  // URNETWORK_PREVIEW_GAS=low: the needs-gas state (the mirror address + top-up);
  // otherwise enough for a v1 and a v2 claim
  const char* gasPreview = g_getenv("URNETWORK_PREVIEW_GAS");
  gas.tao = (gasPreview && std::string(gasPreview) == "low") ? 0.0002 : 0.0251;
  ApplyGas(gas);
  // the settlement v2 tile: one pool account, partly paid, that a pending root raises
  snledger::Account ledger;
  ledger.vault = "0x5a3e0000000000000000000000000000000000a2";
  ledger.noId = 1;
  ledger.index = 42;
  ledger.finalizedRao = 5120000000;
  ledger.paidRao = 1879000000;
  ledger.claimableRao = 3241000000;
  ledger.pending = true;
  ledger.pendingRao = 5870000000;
  std::vector<snledger::Account> accounts = {ledger};
  std::vector<snledger::UnavailablePool> unavailable;
  // URNETWORK_PREVIEW_CTF=1: the capture the flag account beside it (Claim
  // both) and the lines of two won slots; =unavailable: that pool could not be
  // read
  const char* ctfPreview = g_getenv("URNETWORK_PREVIEW_CTF");
  if (ctfPreview && std::string(ctfPreview) == "unavailable") {
    snledger::UnavailablePool ctf;
    ctf.noId = snledger::kCtfPoolIdBase + 1;
    ctf.kind = snledger::kKindCtf;
    unavailable.push_back(ctf);
  } else if (ctfPreview && std::string(ctfPreview) == "1") {
    snledger::Account ctf;
    ctf.vault = ledger.vault;
    ctf.noId = snledger::kCtfPoolIdBase + 1;
    ctf.kind = snledger::kKindCtf;
    ctf.index = 7;
    ctf.finalizedRao = 615000000;
    ctf.claimableRao = 615000000;
    accounts.push_back(ctf);
    // two wins not claimed yet: a line each, newest first
    snledger::Win provider;
    provider.role = snledger::kRoleProvider;
    provider.country = "is";
    provider.epoch = 9;
    snledger::Win extender;
    extender.role = snledger::kRoleExtender;
    extender.country = "ke";
    extender.epoch = 8;
    ApplyCtfWins(ctfWins_.Start(), snledger::WinsAnswer(std::vector<snledger::Win>{extender, provider}));
  }
  ApplyLedger(snledger::Load::Ready, accounts, unavailable, /*claimConfigured=*/true);
}

void EarningsPage::ShowPreviewClaimDialog() {
  if (!wallet_) {
    g_warning("earnings: URNETWORK_PREVIEW_CLAIM needs URNETWORK_PREVIEW_WALLET=1");
    return;
  }
  OpenClaimSheet(/*allowActions=*/false);
}

// ---- the points board --------------------------------------------------------
//
// The all-time points leaderboard (android/POINTSLEADERBOARD.md), the Android
// screen's structure on the ledger pane: a Data | Points switch above the
// board, sort chips above the rows, rows paged in by the SDK controller as the
// list nears its end, and this network's own block beside it on pane C. The
// controller (PointsLeaderboardViewController) is the ONLY source of rows,
// ranks, sort and pages; this file only mirrors its state and forwards the
// sort, load-more and refresh intents.

namespace {

// two lines: the emoji tag over the network name
constexpr int kPointsRowHeight = 52;

EarningsPage::PointsRowUi ToPointsRowUi(const urnet::PointsLeaderboardRow& row) {
  EarningsPage::PointsRowUi out;
  out.position = row.position;
  out.networkId = row.network_id.value_or(std::string());
  out.displayName = row.display_name.value_or(std::string());
  out.emojiTag = row.emoji_tag.value_or(std::string());
  out.anonymous = row.anonymous;
  out.totalPointsText = row.total_points_text.value_or(std::string());
  out.blocksText = row.blocks_with_points_text.value_or(std::string());
  out.streakText = row.streak_text.value_or(std::string());
  out.longestStreakText = row.longest_streak_text.value_or(std::string());
  out.rankPointsText = row.rank_points_text.value_or(std::string());
  out.rankBlocksText = row.rank_blocks_text.value_or(std::string());
  out.rankStreakText = row.rank_streak_text.value_or(std::string());
  return out;
}

Gtk::ScrolledWindow* PaneScroller(Gtk::Box* content) {
  if (content == nullptr) return nullptr;
  return dynamic_cast<Gtk::ScrolledWindow*>(content->get_ancestor(GTK_TYPE_SCROLLED_WINDOW));
}

}  // namespace

void EarningsPage::BuildPointsBoard() {
  pointsHost_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  pointsHost_->set_vexpand(true);
  pointsHost_->set_visible(false);

  // the sort chips: the board re-sorts through the controller
  auto* sorts = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
  sorts->add_css_class("linked");
  sorts->set_halign(Gtk::Align::START);
  sorts->set_margin_start(kit::kPaneInset);
  sorts->set_margin_end(kit::kPaneInset);
  sorts->set_margin_bottom(8);
  const char* const sortIds[3] = {urnet::PointsLeaderboardSortPoints,
                                  urnet::PointsLeaderboardSortBlocks,
                                  urnet::PointsLeaderboardSortStreak};
  const Glib::ustring sortLabels[3] = {T_("points", "Points"), T_("blocks", "Blocks"),
                                       T_("streak", "Streak")};
  for (int i = 0; i < 3; ++i) {
    auto* tab = Gtk::make_managed<Gtk::ToggleButton>(sortLabels[i]);
    if (i > 0) tab->set_group(*pointsSortTabs_[0]);
    pointsSortTabs_[i] = tab;
    const std::string sort = sortIds[i];
    tab->signal_toggled().connect([this, tab, sort] {
      if (tab->get_active()) OnPointsSortChanged(sort);
    });
    sorts->append(*tab);
  }
  pointsSortTabs_[0]->set_active(true);
  pointsHost_->append(*sorts);

  pointsRows_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  pointsHost_->append(*pointsRows_);

  // the footer: the page spinner, or the error with its retry
  pointsFooter_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  pointsFooter_->set_margin(kit::kPaneInset);
  pointsFooter_->set_halign(Gtk::Align::CENTER);
  pointsFooterSpinner_ = Gtk::make_managed<Gtk::Spinner>();
  pointsFooterSpinner_->set_halign(Gtk::Align::CENTER);
  pointsFooterSpinner_->set_valign(Gtk::Align::CENTER);
  pointsFooterSpinner_->set_visible(false);
  pointsFooter_->append(*pointsFooterSpinner_);
  pointsFooterLabel_ = Gtk::make_managed<Gtk::Label>();
  pointsFooterLabel_->add_css_class("dim-label");
  pointsFooterLabel_->set_wrap(true);
  pointsFooterLabel_->set_justify(Gtk::Justification::CENTER);
  pointsFooterLabel_->set_visible(false);
  pointsFooter_->append(*pointsFooterLabel_);
  pointsRetryButton_ = Gtk::make_managed<Gtk::Button>(T_("try_again", "Try again"));
  pointsRetryButton_->set_halign(Gtk::Align::CENTER);
  pointsRetryButton_->set_visible(false);
  pointsRetryButton_->signal_clicked().connect([this] { OnPointsRetry(); });
  pointsFooter_->append(*pointsRetryButton_);
  pointsHost_->append(*pointsFooter_);

  pointsBoardStatus_ = kit::MakePaneEmptyLine(T_("loading", "Loading..."));
  pointsHost_->append(*pointsBoardStatus_);
  leaderboardHost_->append(*pointsHost_);

  // the next page is asked for as the pane scrolls near the end of the rows
  if (Gtk::ScrolledWindow* scroller = PaneScroller(paneB_.content)) {
    pointsScrollConn_ =
        scroller->get_vadjustment()->signal_value_changed().connect([this] { OnPointsScrolled(); });
    // the range changes as pages land and the pane resizes: the thumb re-fits
    scroller->get_vadjustment()->signal_changed().connect([this] { RefreshPointsPosition(); });
  }
}

// Pane C's block for the Points board: the group strip with the ranked count,
// the identity line (emoji tag, own name, the pencil), the three dimensions
// each with its rank chip, the longest streak, the opt-in switch with its
// hint, and what the board measures. The Android header card, on the pane's
// row rhythm.
void EarningsPage::BuildPointsNetworkBlock() {
  pointsGroup_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  pointsGroup_->set_visible(false);

  auto group = kit::MakePaneGroupHeader(T_("points", "Points"));
  pointsGroupMeta_ = group.meta;
  pointsGroup_->append(*group.root);

  // identity
  {
    auto row = MakePaddedRow(10);
    auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    pointsEmojiLabel_ = Gtk::make_managed<Gtk::Label>();
    pointsEmojiLabel_->set_valign(Gtk::Align::CENTER);
    pointsEmojiLabel_->set_visible(false);
    {
      Pango::AttrList attrs;
      auto size = Pango::Attribute::create_attr_size_absolute(26 * PANGO_SCALE);
      attrs.insert(size);
      pointsEmojiLabel_->set_attributes(attrs);
    }
    pointsEmojiLabel_->set_xalign(0);
    pointsNameLabel_ = Gtk::make_managed<Gtk::Label>();
    pointsNameLabel_->add_css_class("ur-row-title");
    pointsNameLabel_->set_xalign(0);
    pointsNameLabel_->set_hexpand(true);
    pointsNameLabel_->set_valign(Gtk::Align::CENTER);
    pointsNameLabel_->set_ellipsize(Pango::EllipsizeMode::END);
    line->append(*pointsNameLabel_);
    editEmojiButton_ = Gtk::make_managed<Gtk::Button>();
    editEmojiButton_->set_icon_name("document-edit-symbolic");
    editEmojiButton_->add_css_class("flat");
    editEmojiButton_->set_valign(Gtk::Align::CENTER);
    editEmojiButton_->signal_clicked().connect([this] { OnEditEmoji(); });
    line->append(*editEmojiButton_);
    // the name line with the pencil, the emoji tag on its own line beneath it,
    // then the ranked count, all left-aligned
    auto* identity = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
    identity->append(*line);
    identity->append(*pointsEmojiLabel_);
    pointsRankedLabel_ = Gtk::make_managed<Gtk::Label>();
    pointsRankedLabel_->add_css_class("dim-label");
    pointsRankedLabel_->set_xalign(0);
    pointsRankedLabel_->set_visible(false);
    identity->append(*pointsRankedLabel_);
    row.content->append(*identity);
    pointsGroup_->append(*row.root);
  }

  // the three dimensions, each with its own rank
  {
    auto row = MakePaddedRow(10);
    auto* tiles = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    const Glib::ustring labels[3] = {T_("points", "Points"), T_("blocks", "Blocks"),
                                     T_("streak", "Streak")};
    for (int i = 0; i < 3; ++i) {
      auto* tile = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
      tile->set_hexpand(true);
      auto* caption = Gtk::make_managed<Gtk::Label>(labels[i]);
      caption->add_css_class("ur-caption");
      caption->set_xalign(0);
      caption->set_ellipsize(Pango::EllipsizeMode::END);
      tile->append(*caption);
      pointsTiles_[i].value = MakeCondensedValue("-", 22);
      pointsTiles_[i].value->add_css_class("ur-label-faint");
      tile->append(*pointsTiles_[i].value);
      pointsTiles_[i].rank = MakeStatusChip("-");
      pointsTiles_[i].rank->set_halign(Gtk::Align::START);
      tile->append(*pointsTiles_[i].rank);
      tiles->append(*tile);
    }
    row.content->append(*tiles);
    pointsLongestLabel_ = MakeWrappedNote({}, "ur-row-note");
    pointsLongestLabel_->set_margin_top(8);
    pointsLongestLabel_->set_visible(false);
    row.content->append(*pointsLongestLabel_);
    pointsGroup_->append(*row.root);
  }

  // the opt-in switch
  {
    auto row = kit::MakePaneTwoLineRow(
        T_("show_on_points_leaderboard", "Show my network name"), {}, 44);
    pointsPublicToggle_ = Gtk::make_managed<Gtk::Switch>();
    pointsPublicToggle_->set_valign(Gtk::Align::CENTER);
    kit::SetAccessibleLabel(*pointsPublicToggle_,
                            T_("show_on_points_leaderboard", "Show my network name"));
    pointsPublicToggle_->property_active().signal_changed().connect(
        sigc::mem_fun(*this, &EarningsPage::OnPointsPublicToggled));
    row.trailing->append(*pointsPublicToggle_);
    pointsGroup_->append(*row.root);
  }
  {
    auto row = MakePaddedRow(8);
    row.content->append(*MakeWrappedNote(
        T_("points_leaderboard_private_hint",
           "Your network appears as Anonymous until you turn this on."),
        "ur-row-note"));
    pointsPrivateHintRow_ = row.root;
    pointsGroup_->append(*row.root);
  }

  // what the board measures
  {
    auto row = MakePaddedRow(8);
    row.content->append(*MakeWrappedNote(
        T_("points_leaderboard_description",
           "All-time points. A block is one week; the streak counts consecutive blocks with "
           "points, and a week whose points couldn't be awarded, or are still being awarded, "
           "doesn't break it."),
        "ur-row-note"));
    pointsGroup_->append(*row.root);
  }

  paneC_.content->append(*pointsGroup_);
}

void EarningsPage::OnBoardTabChanged() {
  const bool points = pointsBoardTab_ != nullptr && pointsBoardTab_->get_active();
  const bool protocol = protocolBoardTab_ != nullptr && protocolBoardTab_->get_active();
  const bool data = !points && !protocol;
  pointsBoardShowing_ = points;
  protocolBoardShowing_ = protocol;
  if (leaderboardDataHost_ != nullptr) leaderboardDataHost_->set_visible(data);
  if (pointsHost_ != nullptr) pointsHost_->set_visible(points);
  protocol_->ListHost().set_visible(protocol);
  protocol_->WideSide().set_visible(protocol);
  for (Gtk::Widget* widget : dataRankingWidgets_) widget->set_visible(data);
  if (pointsGroup_ != nullptr) pointsGroup_->set_visible(points);
  const bool looking = leaderboardTab_ != nullptr && leaderboardTab_->get_active();
  protocol_->SetShowing(looking && protocol);
  ApplyLedgerMeta();
  // both boards show the "Show my network name" switch, whose one source is
  // the points controller
  if (points || protocol) EnsurePointsBoard();
  // the Protocol list is asked the first time it is looked at in a load
  if (protocol && looking && !protocol_->ListRequested()) protocol_->LoadList();
  UpdatePointsIndicator();
}

// "Claim on Earnings" (binding open): the Top 200 tile in pane A, scrolled to
// and its claim button focused. While the tile isn't showing, the Top 200
// screen, with the tile's texts and its button, is the same next step.
void EarningsPage::OnProtocolClaim() {
  if (top200Card_ == nullptr || !top200Card_->get_visible()) {
    OpenTop200Screen();
    return;
  }
  ScrollPaneATo(*top200Card_);
  if (top200ClaimButton_ != nullptr) top200ClaimButton_->grab_focus();
}

void EarningsPage::ScrollPaneATo(Gtk::Widget& widget) {
  // pane B's scroller while pane A stands in it
  Gtk::ScrolledWindow* scroller = PaneScroller(paneA_.content);
  if (scroller == nullptr) return;
  graphene_rect_t bounds;
  if (gtk_widget_compute_bounds(GTK_WIDGET(widget.gobj()), GTK_WIDGET(paneA_.content->gobj()),
                                &bounds)) {
    auto adjustment = scroller->get_vadjustment();
    adjustment->set_value(std::max(adjustment->get_lower(),
                                   static_cast<double>(bounds.origin.y) - 12.0));
  }
}

void EarningsPage::ShowLedgerTab(bool leaderboard) {
  Gtk::ToggleButton* tab = leaderboard ? leaderboardTab_ : historyTab_;
  if (tab != nullptr) tab->set_active(true);
}

// The tile's "See the Protocol leaderboard": the Leaderboard tab on its
// Protocol board, from the top.
void EarningsPage::ShowProtocolBoard() {
  if (leaderboardTab_ != nullptr) leaderboardTab_->set_active(true);
  if (protocolBoardTab_ != nullptr) protocolBoardTab_->set_active(true);
  ResetBoardList(/*pointsBoard=*/false);
}

void EarningsPage::EnsurePointsBoard() {
  if (previewMode_) {
    SettlePointsBoardPreview();
    return;
  }
  // While connect commands are outstanding IsLoggedIn waits on the lock they
  // hold: the board stays as it is, and the queue's settle replays the look
  // (OnCommandsSettled).
  pointsBoardOwed_ = host_.CommandsBusy();
  if (pointsBoardOwed_) return;
  // The controller lives on the Api, one per sign-in: the board and the "Show
  // my network name" switch it is the one source of (the Protocol card's
  // too) work with no device, which this app has only while connected.
  if (!host_.IsLoggedIn()) {
    ClosePointsBoard();
    kit::SetTextOrCollapse(*pointsBoardStatus_,
                           T_("please_login_to_urnetwork", "Please login to URnetwork"));
    return;
  }
  // the same Api and network keep it; another Api (a network server switch)
  // or another network is another sign-in
  const uint64_t api = host_.api().handle();
  const std::optional<urnet::ByJwt> jwt = host_.ParseByJwt();
  const std::string network = jwt && jwt->NetworkId ? *jwt->NetworkId : std::string();
  if (pointsVc_ && pointsVcApi_ == api && pointsVcNetwork_ == network) return;
  ClosePointsBoard();
  pointsVcApi_ = api;
  pointsVcNetwork_ = network;
  try {
    pointsVc_.emplace(host_.api().openPointsLeaderboardViewController());
  } catch (const std::exception& e) {
    g_warning("points board: could not open the controller: %s", e.what());
    pointsVc_.reset();
    pointsVcApi_ = 0;
    pointsVcNetwork_.clear();
    kit::SetTextOrCollapse(*pointsBoardStatus_, T_("something_went_wrong", "Something went wrong."));
    return;
  }
  auto alive = alive_;
  // the SDK calls from its own thread; the state is read on the main loop
  pointsSub_.emplace(pointsVc_->addPointsLeaderboardListener([this, alive] {
    PostToMain([this, alive] {
      if (!*alive) return;
      ReadPointsBoard();
    });
  }));
  pointsVc_->start();
  // a sort picked before the controller existed is applied now
  if (pointsVc_->getSort() != pointsSort_) pointsVc_->setSort(pointsSort_);
  kit::SetTextOrCollapse(*pointsBoardStatus_, T_("loading", "Loading..."));
  ReadPointsBoard();
}

void EarningsPage::OnCommandsSettled() {
  if (pointsBoardOwed_ && (pointsBoardShowing_ || protocolBoardShowing_)) EnsurePointsBoard();
}

void EarningsPage::ClosePointsBoard() {
  ReleasePointsBoard();
  if (pointsRows_ != nullptr) RebuildPointsRows();
  RenderPointsHeader();
  RenderPointsFooter();
  UpdatePointsIndicator();
}

void EarningsPage::ReleasePointsBoard() {
  pointsSub_.reset();  // unsubscribes
  if (pointsVc_) {
    // opened on the Api: it closes by itself (and ends with the Api)
    try {
      pointsVc_->close();
    } catch (const std::exception& e) {
      g_warning("points board: could not close the controller: %s", e.what());
    }
    pointsVc_.reset();
  }
  pointsVcApi_ = 0;
  pointsVcNetwork_.clear();
  // the own flags were the controller's: none without it
  pointsMeKnown_ = false;
  pointsPublic_ = false;
  emojiTag_.clear();
  settingPointsPublic_ = false;
  pointsRowsUi_.clear();
  pointsHasLoaded_ = false;
  pointsLoading_ = false;
  pointsEnd_ = false;
  pointsError_.clear();
  pointsMe_.reset();
  pointsTotalRanked_ = 0;
  pointsFirstPosition_ = 1;
  pointsHasMoreBefore_ = false;
  pointsFirstVisible_ = 1;
  pointsSeekPending_ = false;
  pointsAnchorConn_.disconnect();
}

void EarningsPage::ReadPointsBoard() {
  if (!pointsVc_) return;
  std::vector<PointsRowUi> next;
  try {
    if (auto list = pointsVc_->getRows()) {
      next.reserve(list->size());
      for (const auto& row : *list) next.push_back(ToPointsRowUi(row));
    }
    pointsSort_ = pointsVc_->getSort();
    if (pointsSort_.empty()) pointsSort_ = urnet::PointsLeaderboardSortPoints;
    pointsLoading_ = pointsVc_->isLoading();
    pointsEnd_ = pointsVc_->isEndReached();
    pointsError_ = pointsVc_->getErrorMessage();
    pointsTotalRanked_ = pointsVc_->getTotalRanked();
    pointsFirstPosition_ = std::max<int64_t>(1, pointsVc_->firstLoadedPosition());
    pointsHasMoreBefore_ = pointsVc_->hasMoreBefore();
    // The own flags are the controller's, as `me` carries them: a change the
    // user made shows from the tap until a page asked after it lands, and a
    // failed one shows the server's value again (the sdk decides).
    settingPointsPublic_ = pointsVc_->isSettingPublic();
    if (auto me = pointsVc_->getMe()) {
      pointsMe_ = me->Row ? std::optional<PointsRowUi>(ToPointsRowUi(*me->Row)) : std::nullopt;
      pointsPublic_ = me->PointsLeaderboardPublic;
      emojiTag_ = pointsMe_ ? pointsMe_->emojiTag : std::string();
      pointsMeKnown_ = true;
    }
  } catch (const std::exception& e) {
    // a malformed document must never take the page down
    g_warning("points board: reading the controller failed: %s", e.what());
    return;
  }
  // the common case is the next page landing below the rows already drawn:
  // then only the new rows are appended; a sort change, a refresh, a restart
  // or a newly known own id redraws the list from the top
  const std::string ownIdNow = pointsMe_ ? pointsMe_->networkId : std::string();
  const bool sameContext = pointsRenderedSort_ == pointsSort_ && pointsRenderedOwnId_ == ownIdNow;
  const bool extends = sameContext && pointsRenderedCount_ == pointsRowsUi_.size() &&
                       next.size() > pointsRowsUi_.size() &&
                       std::equal(pointsRowsUi_.begin(), pointsRowsUi_.end(), next.begin());
  // the page before the window lands above the rows already drawn (the old
  // rows are the new list's tail): those are kept, the new ones inserted
  // above them, and the scroller moved by their height so the row in view
  // stays put
  const bool prepends = !extends && sameContext && pointsRenderedCount_ == pointsRowsUi_.size() &&
                        !pointsRowsUi_.empty() && next.size() > pointsRowsUi_.size() &&
                        std::equal(pointsRowsUi_.begin(), pointsRowsUi_.end(),
                                   next.end() - static_cast<std::ptrdiff_t>(pointsRowsUi_.size()));
  const size_t prepended = prepends ? next.size() - pointsRowsUi_.size() : 0;
  const bool rowsChanged = next != pointsRowsUi_ || !sameContext;
  const size_t renderFrom = extends ? pointsRowsUi_.size() : 0;
  if (next != pointsRowsUi_) pointsRowsUi_ = std::move(next);
  if (!pointsLoading_ && (!pointsRowsUi_.empty() || pointsEnd_ || !pointsError_.empty())) {
    pointsHasLoaded_ = true;
  }
  // a seek's window has landed once the controller is done loading: the
  // scroller goes to its first row (the rank released on)
  const bool seekLanded = pointsSeekPending_ && !pointsLoading_ && pointsError_.empty();

  // the sort chips follow the controller (a same-sort reselect is a no-op)
  const int sortIndex = pointsSort_ == urnet::PointsLeaderboardSortBlocks   ? 1
                        : pointsSort_ == urnet::PointsLeaderboardSortStreak ? 2
                                                                            : 0;
  if (pointsSortTabs_[sortIndex] != nullptr && !pointsSortTabs_[sortIndex]->get_active()) {
    pointsSortTabs_[sortIndex]->set_active(true);
  }

  if (prepends) {
    PrependPointsRows(prepended);
    AnchorPointsScroll(static_cast<double>(prepended) * kPointsRowHeight);
  } else if (rowsChanged) {
    RebuildPointsRows(renderFrom);
  }
  RenderPointsHeader();
  RenderPointsFooter();
  if (pointsBoardShowing_) ApplyLedgerMeta();
  if (seekLanded) {
    pointsSeekPending_ = false;
    ScrollPointsToFirstRow();
  }
  // the positions in view follow the new window once it is laid out
  {
    auto alive = alive_;
    Glib::signal_idle().connect_once([this, alive] {
      if (*alive) RefreshPointsPosition();
    });
  }

  // a page that does not fill the pane can never be scrolled to its end, so
  // the next one is asked for once layout has run (the controller refuses a
  // second in-flight page and a page past the end)
  if (!pointsLoading_ && !pointsEnd_ && pointsError_.empty() && !pointsRowsUi_.empty()) {
    auto alive = alive_;
    Glib::signal_idle().connect_once([this, alive] {
      if (!*alive || !pointsVc_ || pointsLoading_ || pointsEnd_ || !pointsError_.empty()) return;
      Gtk::ScrolledWindow* scroller = PaneScroller(paneB_.content);
      if (scroller == nullptr) return;
      auto adjustment = scroller->get_vadjustment();
      if (adjustment->get_upper() <= adjustment->get_page_size()) pointsVc_->loadMore();
    });
  }
}

// One continuous list: `fromIndex` > 0 appends the rows from that index below
// the ones already drawn (the next page); 0 redraws everything.
void EarningsPage::RebuildPointsRows(size_t fromIndex) {
  const std::string ownId = pointsMe_ ? pointsMe_->networkId : std::string();
  const std::vector<int> weights{1, 5, 2, 1, 1};
  if (fromIndex == 0 || fromIndex > pointsRowsUi_.size()) {
    fromIndex = 0;
    RemoveAllChildren(*pointsRows_);
    // the same table builder the data board uses; rank and network read as
    // text, the three figures read right
    if (!pointsRowsUi_.empty()) {
      pointsRows_->append(*kit::MakePaneTableHeader(
          weights,
          {T_("current_ranking", "Current Ranking"), T_("network", "Network"),
           T_("points", "Points"), T_("blocks", "Blocks"), T_("streak", "Streak")},
          2));
    }
  }
  pointsRenderedSort_ = pointsSort_;
  pointsRenderedOwnId_ = ownId;
  pointsRenderedCount_ = pointsRowsUi_.size();
  if (pointsRowsUi_.empty()) return;

  for (size_t i = fromIndex; i < pointsRowsUi_.size(); ++i) {
    pointsRows_->append(*MakePointsRow(pointsRowsUi_[i], ownId));
  }
}

// The page before the window: `count` rows now at the head of pointsRowsUi_
// go in above the rows already drawn, under the column-name strip.
void EarningsPage::PrependPointsRows(size_t count) {
  Gtk::Widget* header = pointsRows_ != nullptr ? pointsRows_->get_first_child() : nullptr;
  if (header == nullptr || count > pointsRowsUi_.size()) {
    RebuildPointsRows();
    return;
  }
  const std::string ownId = pointsMe_ ? pointsMe_->networkId : std::string();
  // inserted last-first, each straight under the header, so they end up in order
  for (size_t i = count; i-- > 0;) {
    pointsRows_->insert_child_after(*MakePointsRow(pointsRowsUi_[i], ownId), *header);
  }
  pointsRenderedCount_ = pointsRowsUi_.size();
}

// One ranked row of the table, keyed by its position.
Gtk::Widget* EarningsPage::MakePointsRow(const PointsRowUi& r, const std::string& ownId) {
  const std::vector<int> weights{1, 5, 2, 1, 1};
  const bool byBlocks = pointsSort_ == urnet::PointsLeaderboardSortBlocks;
  const bool byStreak = pointsSort_ == urnet::PointsLeaderboardSortStreak;
  const size_t activeColumn = byBlocks ? 3 : (byStreak ? 4 : 2);
  const Glib::ustring anonymous = T_("anonymous", "Anonymous");
  // an anonymous row reads "Anonymous" to everyone, its owner included: the
  // own row is what the network looks like to others, only highlighted (the
  // highlight keys on the network id, never the name; the own card carries
  // the name)
  const bool isOwn = !ownId.empty() && r.networkId == ownId;
  auto row = kit::MakePaneTableRow(weights, kPointsRowHeight, 2);
  // the name sits on its own line above the tag, so a long tag never
  // squeezes the name to a stub on a narrow pane
  auto identity = kit::MakePaneTableStack(row, 1);
  row.cells[0]->set_text(byBlocks ? r.rankBlocksText
                                  : (byStreak ? r.rankStreakText : r.rankPointsText));
  // the emoji tag shows either way; the name only when the network is not anonymous
  const bool anon = r.anonymous || r.displayName.empty();
  Glib::ustring name = anon ? anonymous : Glib::ustring(SanitizeExternalDisplayText(r.displayName));
  row.cells[1]->set_text(name);
  identity.bottom->set_text(r.emojiTag);
  identity.bottom->set_visible(!r.emojiTag.empty());
  row.cells[2]->set_text(r.totalPointsText);
  row.cells[3]->set_text(r.blocksText);
  row.cells[4]->set_text(r.streakText);
  // the sorted figure reads in the text voice; the other two step back
  for (size_t i = 2; i < row.cells.size(); ++i) {
    row.cells[i]->add_css_class(i == activeColumn ? "ur-value" : "dim-label");
  }
  if (anon) row.cells[1]->add_css_class("dim-label");
  // the account's own row is the point of the table: colour AND the pane's
  // fill step, because colour alone is never the only signal
  if (isOwn) {
    for (Gtk::Label* cell : row.cells) {
      cell->remove_css_class("dim-label");
      cell->add_css_class("ur-value-on");
    }
    row.root->add_css_class("ur-earn-own-row");
  }
  return row.root;
}

// The network's own name for the points board: the me row's, or the jwt's
// until me lands, filtered for display; empty only when signed out.
std::string EarningsPage::OwnPointsName() {
  if (pointsMe_ && !pointsMe_->displayName.empty()) {
    return SanitizeExternalDisplayText(pointsMe_->displayName);
  }
  if (auto jwt = host_.ParseByJwt(); jwt && !jwt->NetworkName.empty()) {
    return SanitizeExternalDisplayText(jwt->NetworkName);
  }
  return std::string();
}

void EarningsPage::RenderPointsHeader() {
  if (pointsNameLabel_ == nullptr) return;  // not built yet
  const bool hasMe = pointsMe_.has_value();

  pointsEmojiLabel_->set_text(emojiTag_);
  pointsEmojiLabel_->set_visible(!emojiTag_.empty());
  // the caller always sees their own name: the me row's, or the jwt's until
  // me lands
  pointsNameLabel_->set_text(OwnPointsName());
  const Glib::ustring editName =
      emojiTag_.empty() ? T_("add_emoji", "Add emoji") : T_("edit_emoji", "Edit emoji");
  editEmojiButton_->set_tooltip_text(editName);
  kit::SetAccessibleLabel(*editEmojiButton_, editName);
  kit::SetTextOrCollapse(*pointsGroupMeta_, Glib::ustring());
  kit::SetTextOrCollapse(
      *pointsRankedLabel_,
      pointsTotalRanked_ > 0
          ? Glib::ustring(Format(T_("ranked_networks_count", "{} ranked networks"),
                                 urnet::formatPoints(static_cast<double>(pointsTotalRanked_))))
          : Glib::ustring());

  const std::string values[3] = {hasMe ? pointsMe_->totalPointsText : std::string(),
                                 hasMe ? pointsMe_->blocksText : std::string(),
                                 hasMe ? pointsMe_->streakText : std::string()};
  const std::string ranks[3] = {hasMe ? pointsMe_->rankPointsText : std::string(),
                                hasMe ? pointsMe_->rankBlocksText : std::string(),
                                hasMe ? pointsMe_->rankStreakText : std::string()};
  const bool emphasized[3] = {pointsSort_ == urnet::PointsLeaderboardSortPoints,
                              pointsSort_ == urnet::PointsLeaderboardSortBlocks,
                              pointsSort_ == urnet::PointsLeaderboardSortStreak};
  for (int i = 0; i < 3; ++i) {
    pointsTiles_[i].value->set_text(values[i].empty() ? std::string("-") : values[i]);
    if (values[i].empty()) {
      pointsTiles_[i].value->add_css_class("ur-label-faint");
    } else {
      pointsTiles_[i].value->remove_css_class("ur-label-faint");
    }
    pointsTiles_[i].rank->set_text(ranks[i].empty() ? std::string("-") : ranks[i]);
    if (emphasized[i]) {
      pointsTiles_[i].rank->add_css_class("ur-value-on");
    } else {
      pointsTiles_[i].rank->remove_css_class("ur-value-on");
    }
  }
  if (hasMe) {
    pointsLongestLabel_->set_text(Glib::ustring(T_("longest_streak", "Longest streak")) + ": " +
                                  pointsMe_->longestStreakText);
  }
  pointsLongestLabel_->set_visible(hasMe);

  SetPointsToggle(pointsPublic_);
  pointsPublicToggle_->set_sensitive(PointsSwitchSensitive());
  if (pointsPrivateHintRow_ != nullptr) pointsPrivateHintRow_->set_visible(!pointsPublic_);
}

void EarningsPage::RenderPointsFooter() {
  if (pointsFooter_ == nullptr) return;  // not built yet
  const bool showError = !pointsLoading_ && !pointsError_.empty();
  // the page spinner only once there are rows to page after; before the first
  // page the centred status line says "Loading..." on its own
  const bool paging = pointsLoading_ && !pointsRowsUi_.empty();
  pointsFooterSpinner_->set_visible(paging);
  if (paging) {
    pointsFooterSpinner_->start();
  } else {
    pointsFooterSpinner_->stop();
  }
  kit::SetTextOrCollapse(*pointsFooterLabel_, showError ? Glib::ustring(pointsError_) : Glib::ustring());
  pointsRetryButton_->set_visible(showError);
  if (!pointsVc_) return;  // the status line already says why there is no board
  if (pointsRowsUi_.empty() && !showError) {
    kit::SetTextOrCollapse(
        *pointsBoardStatus_,
        pointsHasLoaded_
            ? Glib::ustring(T_("points_leaderboard_empty", "No one is on the points leaderboard yet."))
            : Glib::ustring(T_("loading", "Loading...")));
  } else {
    kit::SetTextOrCollapse(*pointsBoardStatus_, {});
  }
}

// ---- the position indicator ---------------------------------------------------
// A slider over ranks 1..N floating at the pane's right edge while the points
// board is longer than the pane (mmm/DESIGNSTYLE.md "Long ranked lists: tab
// reset and a draggable position indicator"). The thumb sits at the first row
// in view over the total and is as long as the loaded window over the total;
// dragging it shows the rank and tier beside it and, on release, asks the
// controller for the window at that rank. The math is LeaderboardIndicator.hpp.

namespace {
constexpr double kIndicatorWidth = 32.0;  // the 24px thumb with 4px of air each side
constexpr double kIndicatorPad = 8.0;     // the track stops short of the pane's ends
constexpr double kIndicatorTrackWidth = 6.0;

void RoundedRectPath(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y, double w,
                     double h, double r) {
  r = std::min(r, std::min(w, h) / 2.0);
  cr->begin_new_sub_path();
  cr->arc(x + w - r, y + r, r, -M_PI / 2, 0);
  cr->arc(x + w - r, y + h - r, r, 0, M_PI / 2);
  cr->arc(x + r, y + h - r, r, M_PI / 2, M_PI);
  cr->arc(x + r, y + r, r, M_PI, 3 * M_PI / 2);
  cr->close_path();
}
}  // namespace

void EarningsPage::BuildPointsIndicator() {
  if (paneBOverlay_ == nullptr) return;
  // a slider to assistive tech; the role is construct-only, so the area comes
  // from the C constructor
  GtkWidget* raw = GTK_WIDGET(g_object_new(GTK_TYPE_DRAWING_AREA, "accessible-role",
                                           GTK_ACCESSIBLE_ROLE_SLIDER, nullptr));
  pointsIndicator_ = Gtk::manage(Glib::wrap(GTK_DRAWING_AREA(raw)));
  pointsIndicator_->set_content_width(static_cast<int>(kIndicatorWidth));
  pointsIndicator_->set_halign(Gtk::Align::END);
  pointsIndicator_->set_valign(Gtk::Align::FILL);
  pointsIndicator_->set_visible(false);
  pointsIndicator_->set_focusable(true);
  pointsIndicator_->set_cursor("grab");
  kit::SetAccessibleLabel(*pointsIndicator_,
                          T_("leaderboard_position_indicator", "Leaderboard position"));
  pointsIndicator_->set_draw_func(sigc::mem_fun(*this, &EarningsPage::DrawPointsIndicator));
  paneBOverlay_->add_overlay(*pointsIndicator_);
  paneBOverlay_->set_measure_overlay(*pointsIndicator_, false);

  auto drag = Gtk::GestureDrag::create();
  drag->set_button(GDK_BUTTON_PRIMARY);
  drag->signal_drag_begin().connect(
      [this, drag](double x, double y) { OnPointsDragBegin(x, y, drag); });
  drag->signal_drag_update().connect([this](double, double dy) { OnPointsDragUpdate(dy); });
  drag->signal_drag_end().connect([this](double, double dy) { OnPointsDragEnd(dy); });
  pointsIndicator_->add_controller(drag);

  // the keyboard moves the thumb and seeks: arrows by a window, page keys by
  // a tenth of the list, Home and End to the ends
  auto key = Gtk::EventControllerKey::create();
  key->signal_key_pressed().connect(
      [this](guint keyval, guint, Gdk::ModifierType) -> bool { return OnPointsIndicatorKey(keyval); },
      false);
  pointsIndicator_->add_controller(key);

  // the floating label beside the thumb: the rank, the tier beneath
  pointsIndicatorLabel_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  pointsIndicatorLabel_->add_css_class("ur-earn-scrub");
  pointsIndicatorLabel_->set_halign(Gtk::Align::END);
  pointsIndicatorLabel_->set_valign(Gtk::Align::START);
  pointsIndicatorLabel_->set_margin_end(static_cast<int>(kIndicatorWidth) + 8);
  pointsIndicatorLabel_->set_visible(false);
  pointsIndicatorLabel_->set_can_target(false);
  kit::MarkDecorative(*pointsIndicatorLabel_);  // the slider's value text says the same
  pointsIndicatorRank_ = Gtk::make_managed<Gtk::Label>();
  pointsIndicatorRank_->add_css_class("ur-value");
  pointsIndicatorRank_->set_halign(Gtk::Align::END);
  pointsIndicatorTier_ = Gtk::make_managed<Gtk::Label>();
  pointsIndicatorTier_->add_css_class("dim-label");
  pointsIndicatorTier_->add_css_class("caption");
  pointsIndicatorTier_->set_halign(Gtk::Align::END);
  pointsIndicatorLabel_->append(*pointsIndicatorRank_);
  pointsIndicatorLabel_->append(*pointsIndicatorTier_);
  paneBOverlay_->add_overlay(*pointsIndicatorLabel_);
  paneBOverlay_->set_measure_overlay(*pointsIndicatorLabel_, false);
}

urnw::leaderboard::Thumb EarningsPage::PointsThumb(double& trackTop, double& trackHeight) const {
  trackTop = 0;
  trackHeight = 0;
  Gtk::ScrolledWindow* scroller = PaneScroller(paneB_.content);
  if (scroller == nullptr || pointsIndicator_ == nullptr) return {};
  // the track spans the scroller, not the pane's header above it
  graphene_rect_t bounds;
  if (!gtk_widget_compute_bounds(GTK_WIDGET(scroller->gobj()), GTK_WIDGET(pointsIndicator_->gobj()),
                                 &bounds)) {
    return {};
  }
  trackTop = bounds.origin.y + kIndicatorPad;
  trackHeight = bounds.size.height - 2 * kIndicatorPad;
  auto adjustment = scroller->get_vadjustment();
  auto thumb = urnw::leaderboard::ThumbFor(pointsFirstVisible_,
                                           static_cast<int64_t>(pointsRowsUi_.size()),
                                           pointsTotalRanked_, trackHeight, adjustment->get_upper(),
                                           adjustment->get_page_size());
  if (thumb.visible && pointsDragging_) thumb.top = pointsDragTop_;
  return thumb;
}

void EarningsPage::DrawPointsIndicator(const Cairo::RefPtr<Cairo::Context>& cr, int width, int) {
  double trackTop = 0;
  double trackHeight = 0;
  const auto thumb = PointsThumb(trackTop, trackHeight);
  if (!thumb.visible) return;
  const double centre = width / 2.0;
  // the faint track
  RoundedRectPath(cr, centre - kIndicatorTrackWidth / 2, trackTop, kIndicatorTrackWidth, trackHeight,
                  kIndicatorTrackWidth / 2);
  SetSourceRgba(cr, kUrTextMuted, 0.22);
  cr->fill();
  // the accent thumb, brighter in hand
  const double x = centre - urnw::leaderboard::kThumbWidth / 2;
  RoundedRectPath(cr, x, trackTop + thumb.top, urnw::leaderboard::kThumbWidth, thumb.height, 6.0);
  SetSourceRgba(cr, kUrAccent, pointsDragging_ ? 1.0 : 0.85);
  cr->fill();
  // a grip: three short lines across the thumb's middle, dark on the dark
  // scheme's pale thumb and light on the light scheme's deep one
  SetSourceRgba(cr, ThemedRgba{RgbHex(0x000000), RgbHex(0xFFFFFF)}, 0.35);
  cr->set_line_width(1.5);
  const double gripY = trackTop + thumb.top + thumb.height / 2;
  for (int line = -1; line <= 1; ++line) {
    cr->move_to(centre - 5, gripY + line * 4);
    cr->line_to(centre + 5, gripY + line * 4);
  }
  cr->stroke();
}

// The first row in view, from the scroller; the thumb follows it (queue_draw
// coalesces to the frame clock).
void EarningsPage::RefreshPointsPosition() {
  Gtk::ScrolledWindow* scroller = PaneScroller(paneB_.content);
  if (scroller != nullptr && !pointsRowsUi_.empty()) {
    auto adjustment = scroller->get_vadjustment();
    pointsFirstVisible_ = urnw::leaderboard::FirstVisiblePosition(
        adjustment->get_value(), PointsRowsTop(), kPointsRowHeight, pointsFirstPosition_,
        static_cast<int64_t>(pointsRowsUi_.size()));
  } else {
    pointsFirstVisible_ = pointsFirstPosition_;
  }
  UpdatePointsIndicator();
}

// Pane B's own scrollbar steps aside while a board's position indicator shows
// (the Points board's or the Protocol board's): the indicator is the list's
// scrollbar then. One owner, so neither board's indicator hiding brings the
// scrollbar back under the other's.
void EarningsPage::ApplyPaneBScrollPolicy() {
  Gtk::ScrolledWindow* scroller = PaneScroller(paneB_.content);
  if (scroller == nullptr) return;
  const bool indicator = (pointsIndicator_ != nullptr && pointsIndicator_->get_visible()) ||
                         (protocol_ && protocol_->IndicatorShowing());
  scroller->set_policy(Gtk::PolicyType::NEVER,
                       indicator ? Gtk::PolicyType::EXTERNAL : Gtk::PolicyType::AUTOMATIC);
}

void EarningsPage::UpdatePointsIndicator() {
  if (pointsIndicator_ == nullptr) return;
  const bool boardShowing = pointsBoardShowing_ && leaderboardTab_ != nullptr &&
                            leaderboardTab_->get_active() && !pointsRowsUi_.empty();
  double trackTop = 0;
  double trackHeight = 0;
  const auto thumb = boardShowing ? PointsThumb(trackTop, trackHeight) : urnw::leaderboard::Thumb{};
  const bool show = boardShowing && thumb.visible;
  if (show != pointsIndicator_->get_visible()) {
    pointsIndicator_->set_visible(show);
    // the indicator is the list's scrollbar while it shows, and the table
    // steps in from under its strip
    ApplyPaneBScrollPolicy();
    if (pointsHost_ != nullptr) {
      pointsHost_->set_margin_end(show ? static_cast<int>(kIndicatorWidth) : 0);
    }
    if (!show) {
      pointsDragging_ = false;
      HidePointsDragLabel(/*fade=*/false);
    }
  }
  if (!show) return;
  const int64_t rank = pointsDragging_ ? pointsDragRank_ : pointsFirstVisible_;
  std::string valueText = "#" + urnw::leaderboard::GroupedRank(rank);
  if (auto parts = urnet::pointsLeaderboardScrollLabel(rank, pointsTotalRanked_)) {
    if (!parts->rank_text.empty()) valueText = parts->rank_text;
    const char* tierKey = urnw::leaderboard::TierLabelKey(parts->tier);
    if (std::string(tierKey) == "leaderboard_tier_top") {
      valueText += ", " + urnw::Format(T_("leaderboard_tier_top", "Top {}%"), parts->tier_percent);
    } else if (std::string(tierKey) == "leaderboard_tier_rest") {
      valueText += std::string(", ") + T_("leaderboard_tier_rest", "Everyone else");
    }
  }
  gtk_accessible_update_property(GTK_ACCESSIBLE(pointsIndicator_->gobj()),
                                 GTK_ACCESSIBLE_PROPERTY_VALUE_MIN, 1.0,
                                 GTK_ACCESSIBLE_PROPERTY_VALUE_MAX,
                                 static_cast<double>(pointsTotalRanked_),
                                 GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, static_cast<double>(rank),
                                 GTK_ACCESSIBLE_PROPERTY_VALUE_TEXT, valueText.c_str(), -1);
  pointsIndicator_->queue_draw();
}

void EarningsPage::OnPointsDragBegin(double, double y, const Glib::RefPtr<Gtk::GestureDrag>& drag) {
  double trackTop = 0;
  double trackHeight = 0;
  const auto thumb = PointsThumb(trackTop, trackHeight);
  if (!thumb.visible || y < trackTop || y > trackTop + trackHeight) {
    drag->set_state(Gtk::EventSequenceState::DENIED);
    return;
  }
  drag->set_state(Gtk::EventSequenceState::CLAIMED);
  pointsIndicator_->grab_focus();
  pointsDragging_ = true;
  // a press on the thumb picks it up where it is; a press on the track
  // brings the thumb under the pointer
  const double pressed = y - trackTop;
  const bool onThumb = pressed >= thumb.top && pressed <= thumb.top + thumb.height;
  pointsDragStartTop_ = onThumb ? thumb.top
                                : std::clamp(pressed - thumb.height / 2, 0.0,
                                             std::max(0.0, trackHeight - thumb.height));
  pointsDragTop_ = pointsDragStartTop_;
  pointsIndicator_->set_cursor("grabbing");
  OnPointsDragUpdate(0);
}

void EarningsPage::OnPointsDragUpdate(double dy) {
  if (!pointsDragging_) return;
  double trackTop = 0;
  double trackHeight = 0;
  const auto thumb = PointsThumb(trackTop, trackHeight);
  if (!thumb.visible) return;
  pointsDragTop_ = std::clamp(pointsDragStartTop_ + dy, 0.0, std::max(0.0, trackHeight - thumb.height));
  pointsDragRank_ = urnw::leaderboard::RankForThumbTop(pointsDragTop_, thumb.height, trackHeight,
                                                       pointsTotalRanked_);
  ShowPointsDragLabel(pointsDragRank_);
  UpdatePointsIndicator();
}

void EarningsPage::OnPointsDragEnd(double dy) {
  if (!pointsDragging_) return;
  OnPointsDragUpdate(dy);
  pointsDragging_ = false;
  if (pointsIndicator_ != nullptr) pointsIndicator_->set_cursor("grab");
  HidePointsDragLabel(/*fade=*/true);
  SeekPoints(pointsDragRank_);
  UpdatePointsIndicator();
}

bool EarningsPage::OnPointsIndicatorKey(guint keyval) {
  using urnw::leaderboard::Step;
  std::optional<Step> step;
  switch (keyval) {
    case GDK_KEY_Up: case GDK_KEY_KP_Up: step = Step::Up; break;
    case GDK_KEY_Down: case GDK_KEY_KP_Down: step = Step::Down; break;
    case GDK_KEY_Page_Up: case GDK_KEY_KP_Page_Up: step = Step::PageUp; break;
    case GDK_KEY_Page_Down: case GDK_KEY_KP_Page_Down: step = Step::PageDown; break;
    case GDK_KEY_Home: case GDK_KEY_KP_Home: step = Step::Home; break;
    case GDK_KEY_End: case GDK_KEY_KP_End: step = Step::End; break;
    default: break;
  }
  if (!step || pointsTotalRanked_ <= 0) return false;
  const int64_t rank = urnw::leaderboard::StepRank(
      pointsFirstVisible_, *step, static_cast<int64_t>(pointsRowsUi_.size()), pointsTotalRanked_);
  ShowPointsDragLabel(rank);
  HidePointsDragLabel(/*fade=*/true);
  SeekPoints(rank);
  return true;
}

// A rank inside the loaded window is a scroll; any other asks the controller
// for the window at that rank, and the scroller goes to its first row when it
// lands (ReadPointsBoard).
void EarningsPage::SeekPoints(int64_t rank) {
  if (pointsRowsUi_.empty() || pointsTotalRanked_ <= 0) return;
  rank = std::clamp<int64_t>(rank, 1, pointsTotalRanked_);
  const int64_t last = pointsFirstPosition_ + static_cast<int64_t>(pointsRowsUi_.size()) - 1;
  if (rank >= pointsFirstPosition_ && rank <= last) {
    if (Gtk::ScrolledWindow* scroller = PaneScroller(paneB_.content)) {
      scroller->get_vadjustment()->set_value(
          PointsRowsTop() + static_cast<double>(rank - pointsFirstPosition_) * kPointsRowHeight);
    }
    return;
  }
  if (!pointsVc_) return;
  pointsSeekPending_ = true;
  pointsVc_->seekToRank(rank);
}

void EarningsPage::ShowPointsDragLabel(int64_t rank) {
  if (pointsIndicatorLabel_ == nullptr) return;
  ++pointsLabelGen_;  // overtakes a fade in progress
  std::string rankText = "#" + urnw::leaderboard::GroupedRank(rank);
  Glib::ustring tier;
  if (auto parts = urnet::pointsLeaderboardScrollLabel(rank, pointsTotalRanked_)) {
    if (!parts->rank_text.empty()) rankText = parts->rank_text;
    const std::string tierKey = urnw::leaderboard::TierLabelKey(parts->tier);
    if (tierKey == "leaderboard_tier_top") {
      tier = urnw::Format(T_("leaderboard_tier_top", "Top {}%"), parts->tier_percent);
    } else if (tierKey == "leaderboard_tier_rest") {
      tier = T_("leaderboard_tier_rest", "Everyone else");
    }
  }
  pointsIndicatorRank_->set_text(rankText);
  kit::SetTextOrCollapse(*pointsIndicatorTier_, tier);
  pointsIndicatorLabel_->set_visible(true);  // a hidden widget measures as nothing
  // beside the thumb's middle
  double trackTop = 0;
  double trackHeight = 0;
  const auto thumb = PointsThumb(trackTop, trackHeight);
  int minimum = 0, natural = 0, minimumBaseline = 0, naturalBaseline = 0;
  pointsIndicatorLabel_->measure(Gtk::Orientation::VERTICAL, -1, minimum, natural, minimumBaseline,
                                 naturalBaseline);
  const double middle = trackTop + thumb.top + thumb.height / 2;
  pointsIndicatorLabel_->set_margin_top(
      static_cast<int>(std::max(0.0, middle - natural / 2.0)));
  pointsIndicatorLabel_->set_opacity(1.0);
  pointsIndicatorLabel_->set_visible(true);
}

// The label leaves after a beat: a short hold, then a fade.
void EarningsPage::HidePointsDragLabel(bool fade) {
  if (pointsIndicatorLabel_ == nullptr) return;
  if (!fade) {
    ++pointsLabelGen_;
    pointsIndicatorLabel_->set_visible(false);
    return;
  }
  const uint64_t gen = pointsLabelGen_;
  auto alive = alive_;
  Glib::signal_timeout().connect_once(
      [this, alive, gen] {
        if (!*alive || gen != pointsLabelGen_ || pointsIndicatorLabel_ == nullptr) return;
        const gint64 start = g_get_monotonic_time();
        pointsIndicatorLabel_->add_tick_callback(
            [this, alive, gen, start](const Glib::RefPtr<Gdk::FrameClock>& clock) -> bool {
              if (!*alive || gen != pointsLabelGen_) return false;
              const double t = static_cast<double>(clock->get_frame_time() - start) / 250000.0;
              if (t >= 1.0) {
                pointsIndicatorLabel_->set_visible(false);
                pointsIndicatorLabel_->set_opacity(1.0);
                return false;
              }
              pointsIndicatorLabel_->set_opacity(1.0 - t);
              return true;
            });
      },
      600);
}

// After a seek: the window's first row to the top of the pane, once the new
// rows are laid out.
void EarningsPage::ScrollPointsToFirstRow() {
  auto alive = alive_;
  Glib::signal_idle().connect_once([this, alive] {
    if (!*alive) return;
    Gtk::ScrolledWindow* scroller = PaneScroller(paneB_.content);
    if (scroller == nullptr || pointsRowsUi_.empty()) return;
    scroller->get_vadjustment()->set_value(PointsRowsTop());
    RefreshPointsPosition();
  });
}

// Rows went in above the view: the scroller moves by their height once the
// range has grown to hold them, so the row in view stays where it is.
void EarningsPage::AnchorPointsScroll(double prependedHeight) {
  Gtk::ScrolledWindow* scroller = PaneScroller(paneB_.content);
  if (scroller == nullptr || prependedHeight <= 0) return;
  auto adjustment = scroller->get_vadjustment();
  const double target = adjustment->get_value() + prependedHeight;
  pointsAnchorConn_.disconnect();
  pointsAnchorConn_ = adjustment->signal_changed().connect([this, adjustment, target] {
    pointsAnchorConn_.disconnect();
    adjustment->set_value(target);
  });
}

double EarningsPage::PointsRowsTop() const {
  if (pointsRows_ == nullptr || paneB_.content == nullptr) return 0.0;
  // the first row is the child after the column-name strip
  Gtk::Widget* header = pointsRows_->get_first_child();
  Gtk::Widget* first = header != nullptr ? header->get_next_sibling() : nullptr;
  Gtk::Widget* anchor = first != nullptr ? first : pointsRows_;
  graphene_rect_t bounds;
  if (!gtk_widget_compute_bounds(GTK_WIDGET(anchor->gobj()), GTK_WIDGET(paneB_.content->gobj()),
                                 &bounds)) {
    return 0.0;
  }
  double top = bounds.origin.y;
  if (first == nullptr && header != nullptr) top += header->get_height();
  return top;
}

// A board tab activated (the active one included): its list to the top; the
// points board also reloads from the top when its window moved away from it.
void EarningsPage::ResetBoardList(bool pointsBoard) {
  const auto reset =
      urnw::leaderboard::TabResetFor(pointsBoard, pointsVc_.has_value(), pointsFirstPosition_);
  if (reset.scrollToTop) {
    if (Gtk::ScrolledWindow* scroller = PaneScroller(paneB_.content)) {
      auto adjustment = scroller->get_vadjustment();
      // the list to its top; in one column a view still above it stays
      adjustment->set_value(std::min(adjustment->get_value(),
                                     std::max(adjustment->get_lower(), LedgerTop())));
    }
  }
  if (reset.reloadFromTop && pointsVc_) {
    pointsSeekPending_ = false;
    pointsVc_->reloadFromTop();
  }
  RefreshPointsPosition();
}

// URNETWORK_PREVIEW_SAMPLE: a long synthetic window so the indicator, its label
// and a deep jump can be looked at without an account. URNETWORK_PREVIEW_POINTS_FROM
// starts the window at that position (a jumped-to window, with rows above it).
void EarningsPage::ApplyPointsBoardSample() {
  int64_t from = 1;
  if (const char* env = g_getenv("URNETWORK_PREVIEW_POINTS_FROM")) {
    from = std::max<int64_t>(1, g_ascii_strtoll(env, nullptr, 10));
  }
  pointsTotalRanked_ = 12480;
  pointsFirstPosition_ = from;
  pointsHasMoreBefore_ = from > 1;
  pointsHasLoaded_ = true;
  pointsEnd_ = false;
  pointsRowsUi_.clear();
  const char* tags[] = {"🐸", "🦊🌵", "", "🍋", "🚀🌙", "🧊", "", "🐙🐙"};
  for (int64_t i = 0; i < 60; ++i) {
    PointsRowUi row;
    row.position = from + i;
    row.networkId = "sample-" + std::to_string(row.position);
    row.anonymous = (i % 5) == 3;
    row.displayName = row.anonymous ? std::string() : "sample-net-" + std::to_string(row.position);
    row.emojiTag = tags[i % 8];
    const int64_t points = std::max<int64_t>(1, 90000 - row.position * 7);
    row.totalPointsText = urnw::leaderboard::GroupedRank(points);
    row.blocksText = std::to_string(std::max<int64_t>(1, 40 - row.position / 400));
    row.streakText = std::to_string(std::max<int64_t>(0, 12 - (row.position % 13)));
    row.longestStreakText = row.streakText;
    row.rankPointsText = "#" + urnw::leaderboard::GroupedRank(row.position);
    row.rankBlocksText = row.rankPointsText;
    row.rankStreakText = row.rankPointsText;
    pointsRowsUi_.push_back(std::move(row));
  }
  if (pointsRows_ != nullptr) RebuildPointsRows();
  RenderPointsHeader();
  RenderPointsFooter();
  if (pointsBoardStatus_ != nullptr) kit::SetTextOrCollapse(*pointsBoardStatus_, {});
  auto alive = alive_;
  Glib::signal_idle().connect_once([this, alive] {
    if (*alive) RefreshPointsPosition();
  });
  // URNETWORK_PREVIEW_POINTS_DRAG=<rank>: the thumb held mid-drag at that
  // rank with its label, once the pane has laid out
  if (const char* env = g_getenv("URNETWORK_PREVIEW_POINTS_DRAG")) {
    const int64_t rank = std::clamp<int64_t>(g_ascii_strtoll(env, nullptr, 10), 1, pointsTotalRanked_);
    Glib::signal_timeout().connect_once(
        [this, alive, rank] {
          if (!*alive) return;
          double trackTop = 0;
          double trackHeight = 0;
          const auto thumb = PointsThumb(trackTop, trackHeight);
          if (!thumb.visible) return;
          pointsDragging_ = true;
          pointsDragRank_ = rank;
          pointsDragTop_ = std::clamp(static_cast<double>(rank - 1) / pointsTotalRanked_ * trackHeight,
                                      0.0, trackHeight - thumb.height);
          pointsDragStartTop_ = pointsDragTop_;
          ShowPointsDragLabel(rank);
          UpdatePointsIndicator();
        },
        400);
  }
}

// Switches the sort; the controller clears its rows and reloads.
void EarningsPage::OnPointsSortChanged(const std::string& sort) {
  if (sort == pointsSort_ || !urnet::isPointsLeaderboardSort(sort)) return;
  // reflect the chip immediately; the controller confirms on its event
  pointsSort_ = sort;
  if (pointsVc_) pointsVc_->setSort(sort);
  if (pointsRows_ != nullptr) RebuildPointsRows();
  RenderPointsHeader();
}

// Asks for the next page when the last visible row is within reach of the end.
void EarningsPage::OnPointsScrolled() {
  if (!pointsVc_ || !pointsBoardShowing_ || leaderboardTab_ == nullptr ||
      !leaderboardTab_->get_active()) {
    return;
  }
  Gtk::ScrolledWindow* scroller = PaneScroller(paneB_.content);
  if (scroller == nullptr) return;
  auto adjustment = scroller->get_vadjustment();
  const double remainingBelow =
      adjustment->get_upper() - (adjustment->get_value() + adjustment->get_page_size());
  // the rows end at the footer, so the rows still below the fold are the
  // remaining height less the footer, in whole rows
  const double footer = pointsFooter_ != nullptr ? pointsFooter_->get_height() : 0.0;
  const int64_t rowCount = static_cast<int64_t>(pointsRowsUi_.size());
  const int64_t hiddenRows =
      static_cast<int64_t>(std::max(0.0, remainingBelow - footer) / kPointsRowHeight);
  const int64_t lastVisible = rowCount - 1 - hiddenRows;
  RefreshPointsPosition();
  // near the window's first row with rows above it (after a seek): the page
  // before; otherwise near its last row: the page after
  const int64_t firstVisibleRow = pointsFirstVisible_ - pointsFirstPosition_;
  if (urnw::leaderboard::ShouldLoadMoreBefore(firstVisibleRow, pointsLoading_, pointsHasMoreBefore_,
                                              !pointsError_.empty())) {
    pointsVc_->loadMoreBefore();
  } else if (emoji::ShouldLoadMore(lastVisible, rowCount, pointsLoading_, pointsEnd_,
                                   !pointsError_.empty())) {
    pointsVc_->loadMore();
  }
}

// Retries after an error: the controller re-requests the same page.
void EarningsPage::OnPointsRetry() {
  if (!pointsVc_) {
    EnsurePointsBoard();
    return;
  }
  if (pointsRowsUi_.empty()) {
    pointsVc_->refresh();
  } else {
    pointsVc_->loadMore();
  }
}

// The switch takes a change once the controller's `me` has said what it is,
// and none while a change is out (the controller's IsSettingPublic).
bool EarningsPage::PointsSwitchSensitive() const {
  // a change on its way does not dim it (kit::SetSwitchWaiting)
  return pointsVc_.has_value() && pointsMeKnown_;
}

void EarningsPage::SetPointsToggle(bool on) {
  // the Protocol card carries the same switch (one setting, Q12)
  if (protocol_) protocol_->SetPublic(on, PointsSwitchSensitive());
  if (protocol_) protocol_->SetPublicWaiting(settingPointsPublic_);
  if (pointsPublicToggle_ == nullptr) return;
  kit::SetSwitchWaiting(*pointsPublicToggle_, settingPointsPublic_);
  // THE ECHO GUARD: the handler cannot tell a user flip from the programmatic
  // render of the server's answer, so every programmatic write goes here
  applyingPointsToggle_ = true;
  pointsPublicToggle_->set_active(on);
  applyingPointsToggle_ = false;
}

void EarningsPage::OnPointsPublicToggled() {
  if (applyingPointsToggle_) return;
  RequestPointsPublic(pointsPublicToggle_->get_active());
}

void EarningsPage::RequestPointsPublic(bool requested) {
  if (requested == pointsPublic_) return;
  if (!CanCallApi()) {
    SetPointsToggle(pointsPublic_);
    RefuseNoSession();
    return;
  }
  // The points controller holds the requested value in `me` from now until a
  // page asked after the change lands, reads the rows again on success, puts
  // the server's value back on failure, and takes one change at a time. Its
  // change event repaints both switches; the answer is only for the error's
  // snackbar and the Protocol board's own place.
  bool sent = false;
  if (pointsVc_) {
    auto epoch = epoch_;
    const uint64_t seen = *epoch_;
    try {
      sent = pointsVc_->setPublic(
          requested, [this, epoch, seen](std::optional<urnet::SetPointsLeaderboardPublicResult> result,
                                         std::optional<std::string> err) {
            std::string detail = err.value_or(std::string());
            if (detail.empty() && result && result->error) detail = result->error->message;
            const bool ok = !err.has_value() && result.has_value() && !result->error;
            PostToMain([this, epoch, seen, ok, detail] {
              if (*epoch != seen) return;
              if (ok) {
                // the Protocol board's own row and place show or hide the name too
                protocol_->Reload();
                return;
              }
              Notify(detail.empty()
                         ? Glib::ustring(T_("something_went_wrong", "Something went wrong."))
                         : Glib::ustring(detail),
                     kit::Snackbar::Severity::Error);
            });
          });
    } catch (const std::exception& e) {
      g_warning("points board: the switch could not be set: %s", e.what());
    }
  }
  if (sent) {
    // both switches show the request, and take no other change, from now
    ReadPointsBoard();
  } else {
    // one change already out, or no controller: the switches show its value
    SetPointsToggle(pointsPublic_);
  }
}

void EarningsPage::OnEditEmoji() {
  if (sheet_ || (sheet_open && sheet_open())) {
    g_message("earnings: emoji sheet suppressed — a modal is already open");
    return;
  }
  if (!CanCallApi()) {
    RefuseNoSession();
    return;
  }
  auto* root = dynamic_cast<Gtk::Window*>(get_root());
  if (root == nullptr) {
    g_warning("earnings: no window root; the emoji sheet was not opened");
    return;
  }
  auto alive = alive_;
  auto sheet = std::make_shared<EmojiTagSheet>(
      *root, [this, alive](std::string tag, std::function<void(std::string)> done) {
        if (!*alive) return;
        SaveEmojiTag(std::move(tag), std::move(done));
      });
  sheet->Open(emojiTag_);
  PresentSheet(sheet);
}

// Stores the tag (already normalized by the SDK), or an empty string to clear
// it, through the points controller, which shows the new tag in `me` until a
// page asked after the save lands and puts the server's back on failure;
// `done` gets the server's message on failure, on the main loop. A save while
// one is out is refused (no request, no answer), as it was.
void EarningsPage::SaveEmojiTag(std::string tag, std::function<void(std::string)> done) {
  if (!CanCallApi()) {
    RefuseNoSession();
    if (done) done(T_("please_login_to_urnetwork", "Please login to URnetwork"));
    return;
  }
  if (!pointsVc_) {
    if (done) done(T_("something_went_wrong", "Something went wrong."));
    return;
  }
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  auto alive = alive_;
  try {
    pointsVc_->setEmojiTag(tag, [epoch, seen, alive, done](std::optional<urnet::SetEmojiTagResult> result,
                                                          std::optional<std::string> err) {
      std::string error = err.value_or(std::string());
      if (error.empty() && result && result->error) error = result->error->message;
      if (error.empty() && !result) error = "set emoji tag: no result";
      if (!error.empty()) g_warning("points board: setEmojiTag failed: %s",
                                    logtext::WithoutAddresses(error).c_str());
      PostToMain([epoch, seen, alive, done, error] {
        if (!*alive) return;
        if (*epoch != seen) return;  // the session moved on; the sheet is gone with it
        if (done) done(error);
      });
    });
  } catch (const std::exception& e) {
    g_warning("points board: the emoji tag could not be saved: %s", e.what());
    if (done) done(T_("something_went_wrong", "Something went wrong."));
  }
}

// --preview-ui: the board on its real empty state, with no controller
void EarningsPage::SettlePointsBoardPreview() {
  ClosePointsBoard();
  if (samplePinned_) {
    ApplyPointsBoardSample();
    return;
  }
  pointsHasLoaded_ = true;
  if (pointsBoardStatus_ != nullptr) {
    kit::SetTextOrCollapse(
        *pointsBoardStatus_,
        T_("points_leaderboard_empty", "No one is on the points leaderboard yet."));
  }
}

void EarningsPage::ApplyProvideState(const LiveStats& stats) {
  const auto visual = ProvideModeGlyphFor(stats.provideMode, stats.providePaused);
  provideModeDot_.set_markup(std::string("<span foreground='") + HexForMarkup(*visual.color) + "'>" +
                             visual.glyph + "</span>");
  controlMode_ = host_.GetProvideControlMode();
  if (provideModeValue_) provideModeValue_->set_text(ProvideModeValueText(controlMode_));
  // the line under the row follows the live provide state on every push, so
  // it is applied before the gate's early return below (P008)
  liveProvideMode_ = stats.provideMode;
  providePaused_ = stats.providePaused;
  ApplyStatusLine();
  // the gate reads the same value the row shows: the provide mode the user
  // picked. Never hides every provider plot behind the disabled message,
  // whatever the device's live provide state says.
  const bool enabled = controlMode_ != "never";
  if (enabled == providingEnabled_) return;
  providingEnabled_ = enabled;
  ApplyReliability(lastReliability_, lastReliabilityState_);  // repaint under the new gate
  ApplyStatsSections();  // the provider statistics share the gate (O8)
}

// ---- the extender and provider statistics (EXTENDER.md N7, O5, O8) ------------

void EarningsPage::OnHostEvent(DrawerEvent event) {
  switch (event) {
    case DrawerEvent::DeviceLifecycle:
      // a device arriving or leaving, or the window coming back: the status
      // listener fires nothing on registration and the series controller is
      // new, so both are re-read, and so is the provider status controller
      // that opened (or closed) with the presentation
      ApplyExtenderProvideState(host_.ProviderExtenderProvideStatus());
      PullProviderThroughput(/*forced=*/true);
      ApplyProviderStatus();
      break;
    case DrawerEvent::Throughput:
      PullProviderThroughput(/*forced=*/false);
      break;
    case DrawerEvent::ExtenderProvideStatus:
      ApplyExtenderProvideState(host_.ToldProviderExtenderProvideStatus());
      break;
    case DrawerEvent::ProviderStatus:
      ApplyProviderStatus();
      break;
    case DrawerEvent::ProviderTransportSettings:
      // the enabled flags behind the provider bar's unused footer follow the
      // policy; re-read the distribution so the footer does not wait for a tick
      if (providerTransportBar_) {
        providerTransportBar_->SetDistribution(host_.ProviderTransportDistribution());
      }
      break;
    case DrawerEvent::BlockActions:
    case DrawerEvent::BlockStats:
    case DrawerEvent::Overrides:
    case DrawerEvent::DnsSettings:
    case DrawerEvent::DnsStatus:
    case DrawerEvent::DnsLookups:
    case DrawerEvent::TransportSettings:
    case DrawerEvent::Blocker:
    case DrawerEvent::RouteLocal:
    case DrawerEvent::Contracts:
    case DrawerEvent::Location:
    case DrawerEvent::Profile:
    case DrawerEvent::Locations:
    case DrawerEvent::Peers:
    case DrawerEvent::ProviderIdentities:
    case DrawerEvent::ProviderLocations:
    case DrawerEvent::ProviderSelection:
    case DrawerEvent::ExtenderStatus:
    case DrawerEvent::ProvideShareStatus:
    case DrawerEvent::HotspotProxyStatus:
    case DrawerEvent::HotspotProxyDevices:
    case DrawerEvent::AdvancedSettings:
    case DrawerEvent::AdvancedPanel:
    case DrawerEvent::Optimize:
    case DrawerEvent::SplitRules:
    case DrawerEvent::AppSplit:
      // the connect page's, the settings page's and the window's surfaces
      break;
  }
}

void EarningsPage::SetPresentationActive(bool active) {
  if (!active) {
    // a sheet may not outlive the surface that feeds it
    // (ConnectPage::SetPresentationActive): the window only hides to the tray
    if (providerTransportSheet_) providerTransportSheet_->hide();
    return;
  }
  // every drawer event was dropped while hidden, and with no device the host
  // announces nothing on re-show. With connect commands outstanding (the
  // re-show queues the controllers' open behind them) the reads would wait on
  // the lock they hold, and the window replays this once the queue settles
  // (MainWindow::OnCommandsSettled).
  if (host_.CommandsBusy()) return;
  OnHostEvent(DrawerEvent::DeviceLifecycle);
}

// One pull per throughput tick, the shape of ConnectPage::PullThroughput: the
// provider series feeds the Local and Blocked charts, the extender series the
// extender chart, the distribution the bar, and the provider stats flag the
// gate. The charts redraw on their own timers.
void EarningsPage::PullProviderThroughput(bool forced) {
  const double window = static_cast<double>(host_.ThroughputWindowSeconds());
  auto providerPoints = std::make_shared<const urnet::ThroughputPointList>(
      host_.ProviderThroughputPoints().value_or(urnet::ThroughputPointList()));
  auto extenderPoints = std::make_shared<const urnet::ThroughputPointList>(
      host_.ExtenderThroughputPoints().value_or(urnet::ThroughputPointList()));
  if (localChart_) localChart_->SetPoints(providerPoints, window);
  if (blockedChart_) blockedChart_->SetPoints(providerPoints, window);
  if (extenderChart_) extenderChart_->SetPoints(extenderPoints, window);
  const std::optional<urnet::TransportDistribution> distribution =
      host_.ProviderTransportDistribution();
  providerDistributionKnown_ = distribution.has_value();
  if (providerTransportBar_) providerTransportBar_->SetDistribution(distribution);
  // the provider bytes of the window, which tell the idle line that a public
  // provider has carried no traffic yet (P008); none read, nothing is said
  const std::optional<int64_t> recentBytes =
      distribution ? std::optional<int64_t>(distribution->ByteCount) : std::nullopt;
  if (recentBytes != recentProviderBytes_) {
    recentProviderBytes_ = recentBytes;
    ApplyStatusLine();
  }
  // A forced re-read follows a device arriving or the window coming back; either
  // way SdkHost has just opened a new contract view controller, whose provider
  // stats stay nil until its first sample and whose first throughput tick lands
  // after its second. The device answers now; the tick reads the controller,
  // which has sampled by then.
  const bool hasStats = forced ? host_.DeviceHasProviderStats() : host_.HasProviderStats();
  if (hasStats != hasProviderStats_) {
    hasProviderStats_ = hasStats;
    ApplyStatsSections();
  }
}

// The read-only row's reading (N7) and the running state of the role (O4),
// both from the pushed status of the device that provides: the session's, or
// while disconnected the daemon's provider-only device's. This row draws no
// switch, so the setting is not read here.
void EarningsPage::ApplyExtenderProvideState(
    const std::optional<urnet::ExtenderProvideStatus>& status) {
  DrawExtenderRow(extender::ProvideRowOf(status, [] { return false; }));
  const bool running = status && status->Enabled;
  if (running != extenderRunning_) {
    extenderRunning_ = running;
    ApplyStatsSections();
  }
}

void EarningsPage::DrawExtenderRow(const extender::ProvideRow& row) {
  if (!extenderRow_) return;
  // a push that changes nothing is dropped
  if (extenderRowApplied_ && row == extenderRowDrawn_) return;
  extenderRowApplied_ = true;
  extenderRowDrawn_ = row;
  extenderRow_->set_visible(row.visible);
  if (!row.visible) return;
  const std::string text = PaintExtenderProvideRow(*extenderDot_, *extenderState_, row);
  // one element for a screen reader, named the way ExtenderPanel names itself
  kit::SetAccessibleLabel(*extenderRow_, std::string(T_("extender", "Extender")) + ": " + text);
}

// O8 over its three inputs: the provide control mode's gate, the provider
// packet stats of the throughput tick, and the role's running state from the
// pushed status. Each input re-applies it when it flips.
void EarningsPage::ApplyStatsSections() {
  if (!extenderStatsHeader_.root || !providerStatsHeader_.meta) return;
  const extender::StatsSections sections =
      extender::StatsSectionsFor(providingEnabled_, hasProviderStats_, extenderRunning_);
  if (statsSectionsApplied_ && sections == statsSections_) return;
  const bool providerRowsAppear =
      sections.providerVisible && !(statsSectionsApplied_ && statsSections_.providerVisible);
  statsSectionsApplied_ = true;
  statsSections_ = sections;
  extenderStatsHeader_.root->set_visible(sections.extenderVisible);
  extenderChartRow_->set_visible(sections.extenderVisible);
  kit::SetTextOrCollapse(*providerStatsHeader_.meta,
                         sections.disabledMeta
                             ? Glib::ustring(T_("providing_disabled", "Providing is disabled"))
                             : Glib::ustring());
  localChartRow_->set_visible(sections.providerVisible);
  providerTransportRow_->set_visible(sections.providerVisible);
  blockedChartRow_->set_visible(sections.providerVisible);
  // the demand histogram and its "Why?" sit with the plots, under the same
  // gate (P008, the owner's placement rule)
  demandChartRow_->set_visible(sections.providerVisible);
  ApplyWhyVisibility();
  // the bar's legend line is a skeleton while its row shows before the first
  // distribution, and settles when the row hides
  if (!sections.providerVisible) {
    providerTransportBar_->SettleEmpty();
  } else if (providerRowsAppear && !providerDistributionKnown_) {
    providerTransportBar_->BeginLoading();
  }
}

void EarningsPage::OpenProviderTransportSheet() {
  auto* parent = dynamic_cast<Gtk::Window*>(get_root());
  if (!parent) return;
  if (!providerTransportSheet_) {
    providerTransportSheet_ =
        std::make_unique<TransportSheet>(*parent, host_, TransportSheet::Kind::Provider);
  }
  // always presentable: with no device the draft comes from the GUI's mirror
  // or the SDK default, and the edit applies at the next tunnel start
  providerTransportSheet_->Open();
}

// ---- the provider status (support part P008) ------------------------------------

// The local reason comes from the live stats and the throughput window and is
// immediate; the server's reason joins it once the controller has a status
// for this device. The desktop has no Wi-Fi-only setting, and Linux derives a
// reason only while a provider device runs: the tunnel session's, or the
// daemon's provider-only device while disconnected (SessionIdleReasonFor).
void EarningsPage::ApplyStatusLine() {
  if (statusLineRow_ == nullptr) return;
  const providerstatus::ProviderIdleReason idle =
      providerstatus::SessionIdleReasonFor(host_.ProviderRuns(), controlMode_, liveProvideMode_,
                                           providePaused_, recentProviderBytes_);
  const providerstatus::StatusLine line =
      providerstatus::StatusLineFor(idle, providerStatus_.reason, providerStatus_.reasonText);
  const bool shown = controlMode_ != "never" && line.kind != providerstatus::LineKind::Hidden;
  statusLineRow_->set_visible(shown);
  if (!shown) return;
  switch (line.kind) {
    case providerstatus::LineKind::Hidden:
      break;
    case providerstatus::LineKind::Idle:
      statusLineText_->set_text(IdleReasonText(line.idle));
      break;
    case providerstatus::LineKind::Server:
      statusLineText_->set_text(ServerReasonText(line.server));
      break;
    case providerstatus::LineKind::ServerText:
      // a code this app does not know yet: the server's English text
      statusLineText_->set_text(line.text);
      break;
  }
}

void EarningsPage::ApplyProviderStatus() {
  if (demandChart_ == nullptr) return;
  providerStatus_ = ProviderStatusPollOf(host_.ProviderStatusNow());
  providerStatusView_ = providerstatus::StatusViewFor(providerStatus_);
  switch (providerStatusView_.chart) {
    case providerstatus::ChartState::Loading:
      demandChart_->ShowMessage(T_("loading", "Loading..."));
      break;
    case providerstatus::ChartState::Unavailable:
      demandChart_->ShowMessage(
          T_("provider_status_unavailable", "Provider status isn't available right now."));
      break;
    case providerstatus::ChartState::Empty:
    case providerstatus::ChartState::Bars: {
      providerstatus::Histogram histogram =
          providerstatus::HistogramFor(providerStatus_.appearancesPerMinute);
      const Glib::ustring total = Format(
          TN_("provider_status_histogram_total", "{} time in the last hour",
              "{} times in the last hour", static_cast<unsigned long>(histogram.total)),
          histogram.total);
      const Glib::ustring emptyLine =
          histogram.empty ? Glib::ustring(T_("provider_status_histogram_empty",
                                             "Not offered to clients in the last hour"))
                          : Glib::ustring();
      demandChart_->ShowBars(std::move(histogram.fractions), total, emptyLine);
      break;
    }
  }
  RebuildWhyRows();
  ApplyWhyVisibility();
  ApplyStatusLine();
  ApplyProvidedLines();
}

// What SN25 counted in its newest settled epoch (feature 14), from the reading
// ApplyProviderStatus just took. A poll a minute that repeats the figures
// redraws nothing.
void EarningsPage::ApplyProvidedLines() {
  if (providedRow_ == nullptr || unpaidRow_ == nullptr) return;
  const providerstatus::ProvidedView view = providerstatus::ProvidedViewFor(providerStatus_);
  if (providedApplied_ && view == providedDrawn_) return;
  providedApplied_ = true;
  providedDrawn_ = view;
  providedRow_->set_visible(view.provided);
  if (view.provided) {
    providedText_->set_text(Format(T_("provided_in_epoch", "Provided in epoch {0}: {1}"),
                                   view.epoch, FormatByteCountCompact(view.byteCount)));
    providedNotPaidText_->set_visible(view.notPaid);
  }
  unpaidRow_->set_visible(view.unpaid);
  if (view.unpaid) {
    const std::string value = FormatByteCountCompact(view.unpaidByteCount);
    unpaidValue_->set_text(value);
    kit::SetAccessibleLabel(
        *unpaidValue_,
        Glib::ustring(T_("unpaid_data_provided", "Unpaid data provided")) + ", " + value);
    unpaidHelpText_->set_text(Format(T_("unpaid_data_provided_help",
                                        "Data SN25 counted in epoch {} but did not pay, because "
                                        "no payout wallet was connected. This is data, not money "
                                        "owed."),
                                     view.unpaidEpoch));
  }
}

void EarningsPage::RebuildWhyRows() {
  if (whyRows_ == nullptr) return;
  std::vector<providerstatus::NumberRow> rows;
  if (providerStatusView_.showWhy) {
    rows = providerstatus::NumberRowsFor(providerStatus_.ranking, providerStatus_.country,
                                         ProviderStatusNumberWords());
  }
  // a poll a minute that repeats the numbers redraws nothing
  if (whyRowsApplied_ && rows == whyRowsDrawn_) return;
  whyRowsApplied_ = true;
  whyRowsDrawn_ = rows;
  RemoveAllChildren(*whyRows_);
  for (const providerstatus::NumberRow& number : rows) {
    auto row = MakePaddedRow(8);
    row.content->set_spacing(4);
    auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    const Glib::ustring labelText = NumberLabelText(number.label);
    auto* label = Gtk::make_managed<Gtk::Label>(labelText);
    label->add_css_class("ur-key");
    label->set_xalign(0);
    label->set_hexpand(true);
    label->set_wrap(true);
    kit::MarkDecorative(*label);  // the value carries "Label, value"
    line->append(*label);
    auto* value = Gtk::make_managed<Gtk::Label>();
    value->add_css_class("ur-value");
    value->set_xalign(1.f);
    value->set_wrap(true);
    value->set_justify(Gtk::Justification::RIGHT);
    if (number.passes) {
      value->set_text(number.value);
    } else {
      // a number that holds this device back is tinted amber (a pango
      // attribute, so it outranks the value class's own colour)
      value->set_markup("<span foreground='" + HexForMarkup(kUrAmber) + "'>" +
                        Glib::Markup::escape_text(number.value) + "</span>");
    }
    kit::SetAccessibleLabel(*value, labelText + ", " + number.value);
    line->append(*value);
    row.content->append(*line);
    row.content->append(*MakeWrappedNote(NumberHelpText(number.label), "ur-row-note"));
    // why the network checks downgraded this device, in the reader's language
    for (const std::string& reason : number.reasons) {
      row.content->append(*MakeWrappedNote(reason, "ur-row-note"));
    }
    whyRows_->append(*row.root);
  }
}

void EarningsPage::ApplyWhyVisibility() {
  if (whyRow_ == nullptr || whyRows_ == nullptr) return;
  const bool shown = statsSectionsApplied_ && statsSections_.providerVisible &&
                     providerStatusView_.showWhy && !whyRowsDrawn_.empty();
  whyRow_->set_visible(shown);
  whyRows_->set_visible(shown && whyExpanded_);
}

void EarningsPage::OnWhyToggled() {
  whyExpanded_ = !whyExpanded_;
  whyChevron_->set_from_icon_name(whyExpanded_ ? "go-down-symbolic" : "go-next-symbolic");
  gtk_accessible_update_state(GTK_ACCESSIBLE(whyRow_->gobj()), GTK_ACCESSIBLE_STATE_EXPANDED,
                              whyExpanded_ ? TRUE : FALSE, -1);
  ApplyWhyVisibility();
}

}  // namespace urnw
