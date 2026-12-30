// The device list's words (ManageDevicesSheet; owner, 2026-11-08: the linux app
// at parity with apple, android and windows). The list is the sdk's
// ManageDevicesViewController (client limit SDK-API.md): every client that takes
// a slot of the network's concurrent client limit, this device first, then the
// connected ones, then by the time last seen, and a removal that frees a slot
// adds this device again (it ends the device's client limit hold, or runs a
// refused sign-in's registration again). Which devices there are, their order,
// what can be removed and what happens after are the sdk's. This header holds
// only how a snapshot reads: each row's title and the line under it, what the
// sheet says about the list's state, and the store's words for it, as the
// windows app's ManageDevicesPresentation.h and the apple app's
// ManageDevicesLabels word them.
//
// Pure, with no GTK or sdk header, so tests/ManageDevicesPresentationTest.cpp
// runs it anywhere; ManageDevicesSheet.cpp copies the sdk's snapshot into the
// plain values below, reading the sdk's own spellings of its kinds and errors.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "ProFeaturesNotice.hpp"

namespace urnw {
namespace manage_devices {

// A line the sheet shows: a store key and its English (the gettext msgid).
struct Text {
  const char* key;
  const char* english;
};

// A count's words, in the plural forms of each language.
struct CountedText {
  const char* key;
  const char* one;
  const char* other;
};

inline constexpr Text kTitleText{"manage_devices", "Manage devices"};
inline constexpr Text kHelpText{
    "manage_devices_help",
    "Each connected device or proxy uses a slot of your plan. Remove one you no longer use to "
    "free its slot."};
inline constexpr Text kNewestOnlyText{
    "manage_devices_newest_only",
    "You have too many devices and providers to list them all. These are your newest devices; "
    "providers aren't shown."};
inline constexpr Text kThisDeviceText{"manage_devices_this_device", "This device"};
inline constexpr Text kProxyText{"manage_devices_proxy", "Hosted proxy"};
inline constexpr Text kUnknownDeviceText{"sessions_device_unknown", "Unknown device"};
inline constexpr Text kConnectedText{"connected", "Connected"};
// {} is how long ago (Formatters.hpp RelativeTime), as the sessions screen says it
inline constexpr Text kLastSeenText{"manage_devices_last_seen", "Last seen {}"};
inline constexpr Text kConnectingText{"manage_devices_connecting", "Connecting this device…"};
inline constexpr Text kRemoveTitleText{"manage_devices_remove_title", "Remove this device?"};
// {} is the row's title
inline constexpr Text kRemoveBodyText{"sessions_confirm_body_no_place", "{} will be signed out."};
inline constexpr Text kSignInRequiredText{"manage_devices_sign_in_required",
                                          "Sign in again to manage devices."};
inline constexpr Text kLoadFailedText{"manage_devices_load_failed", "Couldn't load your devices."};
inline constexpr Text kRemoveFailedText{"manage_devices_remove_failed",
                                        "Couldn't remove the device. Try again."};
// another person's device, whose removal this one couldn't sign for the Team
inline constexpr Text kRemoveUnsignedText{
    "manage_devices_remove_unsigned",
    "The device wasn’t removed. It isn’t yours, and this device couldn’t confirm the removal. Try "
    "again, or ask an Owner or Admin."};
// the search and the two filters, once there are more devices than fit; {} is a
// count, and the ones ending in _more say that the server counts no further
inline constexpr Text kSearchText{"manage_devices_search", "Search devices"};
inline constexpr Text kFilterAllText{"manage_devices_filter_all", "All ({})"};
inline constexpr Text kFilterAllMoreText{"manage_devices_filter_all_more", "All (over {})"};
inline constexpr Text kFilterConnectedText{"manage_devices_filter_connected", "Connected ({})"};
inline constexpr Text kFilterConnectedMoreText{"manage_devices_filter_connected_more",
                                               "Connected (over {})"};
inline constexpr CountedText kMatchCountText{"manage_devices_match_count", "{} device matches",
                                             "{} devices match"};
inline constexpr CountedText kMatchCountMoreText{"manage_devices_match_count_more",
                                                 "Over {} device matches",
                                                 "Over {} devices match"};
// in the rows' place; {} is the search
inline constexpr Text kNoMatchText{"manage_devices_no_match", "No device matches “{}”."};
inline constexpr Text kNoneConnectedText{"manage_devices_none_connected",
                                         "No device is connected."};
inline constexpr Text kNoneText{"manage_devices_none", "This network has no devices."};
// after the last row
inline constexpr Text kLoadMoreFailedText{"manage_devices_load_more_failed",
                                          "Couldn't load more devices."};
// The SMTP warning: its title; {0} is when it was recorded and {1} a day later,
// from when another try suspends the network; then {0} is that start and {1}
// 30 days after the warning, until when (Formatters.hpp LocalDateTime)
inline constexpr Text kSmtpWarningTitleText{"hosted_proxy_smtp_warning_title",
                                            "Port 25 is blocked on hosted proxies"};
inline constexpr Text kSmtpWarningMessageText{
    "hosted_proxy_smtp_warning_message",
    "Hosted proxies block SMTP port 25, the port mail servers use to deliver to each other. On "
    "{0}, a hosted proxy on this network hit this block. This is a warning: your network is not "
    "suspended. The block checks only the port number, and we keep only the time of this "
    "warning. To send email through a hosted proxy, use your email provider's submission port "
    "(587 or 465) or an email service. Please make that change before {1}."};
inline constexpr Text kSmtpWarningRepeatText{
    "hosted_proxy_smtp_warning_repeat",
    "If a hosted proxy on this network hits the block again between {0} and {1}, the network "
    "will be suspended. From {1}, the next one gets a new warning instead."};

// The separator between a line's parts, the sessions screen's.
inline constexpr const char* kSeparator = " · ";

// The snapshot's ErrorId (the sdk's ManageDevicesError*).
enum class Error {
  None,
  SignInRequired,
  LoadFailed,
  LoadMoreFailed,
  RemoveFailed,
  RemoveUnsigned
};

// Why there are no rows (the sdk's ManageDevicesEmpty*).
enum class Empty { None, NoMatch, NoneConnected, NoDevices };

// One ManagedDevice in plain values.
struct Device {
  std::string clientId;
  // Kind is ManagedDeviceKindProxy: a hosted proxy, which takes a slot while
  // connected
  bool proxy = false;
  // the device's name, else its description; may be empty
  std::string name;
  // its system and model; may be empty
  std::string spec;
  bool thisDevice = false;
  bool connected = false;
  // its last sign-in or renewal, unix epoch milliseconds; 0 when unknown
  int64_t lastSeenMillis = 0;
};

// One ManageDevicesSnapshot in plain values.
struct Snapshot {
  // the part of the list that is loaded, of which more is read as it scrolls
  std::vector<Device> devices;
  bool hasMore = false;
  bool hasBefore = false;
  bool loadingMore = false;
  // the search and the filters, where the sdk says that the list has them
  bool showsSearch = false;
  std::string search;
  bool connectedOnly = false;
  int64_t totalCount = 0;
  int64_t connectedCount = 0;
  int64_t matchCount = 0;
  bool countsMore = false;
  Empty empty = Empty::None;
  // the network has too many clients to list them all: these devices are its
  // newest ones, without its providers (the sdk's NewestDevicesOnly)
  bool newestDevicesOnly = false;
  bool loaded = false;
  bool loading = false;
  // the client a removal is in flight for, "" with none
  std::string removingClientId;
  Error error = Error::None;
  // the sdk's ConnectingThisDevice: a removal that freed a slot just added
  // this device again, and for the sdk's time after it (10 s) the sheet says
  // it is connecting this device
  bool connectingThisDevice = false;
  // the network's Pro features in use, read from the same proxies list
  // (ProFeaturesStatus.Prompt): what the sheet says above the rows
  // (ProFeaturesNotice.hpp)
  pro_features::Prompt proFeatures = pro_features::Prompt::None;
  // the date that prompt's words name, unix epoch milliseconds; 0 for none
  int64_t hostedProxiesEndMillis = 0;
  // a hosted proxy of the network tried to send email over SMTP port 25: the
  // sdk shows the warning (SmtpWarning.Show), with its times in unix epoch
  // milliseconds: the warning, from when another try suspends the network,
  // and until when. The sheet says it above the rows.
  bool smtpWarningShown = false;
  int64_t smtpWarnMillis = 0;
  int64_t smtpRepeatBanStartMillis = 0;
  int64_t smtpRepeatBanEndMillis = 0;
};

// What the platform lends the words: the catalog (T_), the store's {}
// substitution (I18n.hpp FormatArgs), and how long ago a time was (Formatters.hpp
// RelativeTime, against the time the sheet renders at).
struct Words {
  std::function<std::string(const Text&)> lookup;
  std::function<std::string(const CountedText&, int64_t count)> lookupCounted;
  std::function<std::string(const std::string& pattern, const std::string& arg)> format;
  std::function<std::string(int64_t unixMillis)> relative;
};

// The row's first line: the device's name, else what it is.
inline std::string TitleOf(const Device& device, const Words& words) {
  if (!device.name.empty()) return device.name;
  return words.lookup(device.proxy ? kProxyText : kUnknownDeviceText);
}

// The line under it: "This device · Ubuntu 24.04 x86_64 · Connected", or
// "Last seen 5m ago". Parts that say nothing are left out.
inline std::string DetailOf(const Device& device, const Words& words) {
  std::vector<std::string> parts;
  if (device.thisDevice) parts.push_back(words.lookup(kThisDeviceText));
  // a proxy with a name says what it is here; without one its title does
  if (device.proxy && !device.name.empty()) parts.push_back(words.lookup(kProxyText));
  if (!device.spec.empty()) parts.push_back(device.spec);
  if (device.connected) {
    parts.push_back(words.lookup(kConnectedText));
  } else if (0 < device.lastSeenMillis) {
    parts.push_back(
        words.format(words.lookup(kLastSeenText), words.relative(device.lastSeenMillis)));
  }
  std::string detail;
  for (const std::string& part : parts) {
    if (!detail.empty()) detail += kSeparator;
    detail += part;
  }
  return detail;
}

// What the sheet shows about the list's state, above the rows.
struct Status {
  // the line under the help: a failure, or "Connecting this device…"; null for
  // none
  const Text* line = nullptr;
  // the line is a failure
  bool error = false;
  // Retry (Refresh) beside it: the list failed to load
  bool offersRetry = false;
  // the first load is in flight: a spinner in the list's place
  bool loading = false;
  // the rows, or none while there is no credential to show them with
  bool showsRows = true;
  // above the rows: the devices are the network's newest ones, not all
  bool saysNewestOnly = false;
  // Remove is offered: no removal is in flight (one at a time)
  bool removeEnabled = true;
};

// "3 devices match", over the rows of a search; "" for none.
inline std::string MatchOf(const Snapshot& snapshot, const Words& words) {
  if (snapshot.search.empty() || snapshot.empty != Empty::None) return {};
  return words.format(
      words.lookupCounted(snapshot.countsMore ? kMatchCountMoreText : kMatchCountText,
                          snapshot.matchCount),
      std::to_string(snapshot.matchCount));
}

// What stands in the rows' place; "" where there are rows, or none to tell of.
inline std::string EmptyOf(const Snapshot& snapshot, const Words& words) {
  switch (snapshot.empty) {
    case Empty::NoMatch:
      return words.format(words.lookup(kNoMatchText), snapshot.search);
    case Empty::NoneConnected:
      return words.lookup(kNoneConnectedText);
    case Empty::NoDevices:
      return words.lookup(kNoneText);
    case Empty::None:
      break;
  }
  return {};
}

inline std::string AllOf(const Snapshot& snapshot, const Words& words) {
  return words.format(words.lookup(snapshot.countsMore ? kFilterAllMoreText : kFilterAllText),
                      std::to_string(snapshot.totalCount));
}

inline std::string ConnectedOf(const Snapshot& snapshot, const Words& words) {
  return words.format(
      words.lookup(snapshot.countsMore ? kFilterConnectedMoreText : kFilterConnectedText),
      std::to_string(snapshot.connectedCount));
}

inline Status StatusOf(const Snapshot& snapshot, bool canManage) {
  Status status;
  status.removeEnabled = snapshot.removingClientId.empty();
  if (!canManage || snapshot.error == Error::SignInRequired) {
    // no network credential, or the server refused it: sign in again
    status.line = &kSignInRequiredText;
    status.error = true;
    status.showsRows = false;
    return status;
  }
  if (snapshot.error == Error::LoadFailed) {
    status.line = &kLoadFailedText;
    status.error = true;
    status.offersRetry = true;
  } else if (snapshot.error == Error::RemoveFailed) {
    status.line = &kRemoveFailedText;
    status.error = true;
  } else if (snapshot.error == Error::RemoveUnsigned) {
    status.line = &kRemoveUnsignedText;
    status.error = true;
  } else if (snapshot.connectingThisDevice) {
    status.line = &kConnectingText;
  }
  status.loading = !snapshot.loaded && snapshot.loading;
  status.saysNewestOnly = snapshot.newestDevicesOnly;
  return status;
}

// A row offers Remove: never this device (it signs out instead), and only with
// a client to name.
inline bool Removable(const Device& device) {
  return !device.thisDevice && !device.clientId.empty();
}

}  // namespace manage_devices
}  // namespace urnw
