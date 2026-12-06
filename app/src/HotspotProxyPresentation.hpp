// Settings > Connections > Hotspot proxy (HotspotProxySheet.hpp), decided in
// pure steps the sheet only draws, as the android screen decides them
// (HotspotProxyScreen.kt). The sdk owns the proxy and every rule of its
// safety (sdk hotspot_proxy.go, sdk/hotspot): off until the owner turns it
// on, listening only on the private address of a hotspot or shared
// connection for that subnet, the generated credentials on every request,
// and dials only through the tunnel. The daemon runs it next to the tunnel
// session's device (daemon/TunnelHost.cpp), which this app reaches through
// the device rpc, so only while a device is bound.
//
//   * The switch shows the owner's choice, sensitive only while the device
//     answers for a proxy (available): a daemon older than the proxy drops
//     the choice, so it is not offered.
//   * With the proxy on, the line under it says what keeps it from
//     listening: no hotspot or shared connection to listen on, a listen that
//     failed (in the error tone), or the daemon out of reach. A proxy closed
//     with its device reads as out of reach, and so does no device at all,
//     whatever the choice: connecting is what brings the proxy back.
//   * With the proxy on, each address it listens on is offered to copy as
//     host:port, HTTP then SOCKS5, then the credentials once there are any.
//     Copy connection details shows while it listens; New password takes
//     only a running proxy, since the sdk does not queue it.
//   * The connection details are every address's proxy urls with the
//     credentials, one a line: the same text in every language, since tools
//     read them.
//   * With the proxy on, and once the sheet's controller (sdk
//     ProxyViewController, PROXY-DEVICES.md) answers, the devices as a
//     phone's hotspot screen lists them: Connected devices with their count,
//     a row each with its address, how long it has been connected, its data
//     and, while it moves data, its rate; Data usage for the session; Blocked
//     devices with Allow, and the note that a block is on the address; and
//     the Notify when a device joins switch. A row opens the device's dialog
//     (rename, Disconnect), and Disconnect confirms first (DeviceFlow).
//   * A join event with Notify on is notified once (JoinNotices), under the
//     event's tag, and its click opens the event's link: the sheet, its device
//     first and marked (the controller's focus).
//   * While the controller says the system blocks the notifications it would
//     post, a line under the switch says so, with the button to the desktop's
//     settings where they are known (DesktopNotifications.hpp).
//
// Free of GTK, gettext and the SDK so tests/HotspotProxyPresentationTest.cpp
// and tests/HotspotProxyDevicesTest.cpp run anywhere; SdkHost copies the sdk's
// status, devices and events in, and the sheet and the window look the words
// up.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace urnw::hotspot_proxy {

// The status error ids (sdk hotspot_proxy.go); SdkHost.cpp holds them to the
// generated header's.
inline constexpr const char* kErrorNoHotspot = "hotspot_proxy_error_no_hotspot";
inline constexpr const char* kErrorListenFailed = "hotspot_proxy_error_listen_failed";
inline constexpr const char* kErrorClosed = "hotspot_proxy_error_closed";
inline constexpr const char* kErrorNotRunning = "hotspot_proxy_error_not_running";

// One hotspot address the proxy listens on (sdk HotspotProxyEndpoint).
struct Endpoint {
  std::string host;
  int64_t httpPort = 0;
  int64_t socksPort = 0;
  // the proxies with the credentials, http://user:password@host:port and
  // socks5h://user:password@host:port
  std::string httpProxyUrl;
  std::string socksProxyUrl;
};

// The device's proxy (sdk HotspotProxyStatus).
struct Status {
  bool available = false;
  bool enabled = false;
  bool listening = false;
  // one of the kError ids, empty for none
  std::string errorId;
  // kept while the proxy is off; empty until it was first turned on
  std::string username;
  std::string password;
  // empty while not listening
  std::vector<Endpoint> endpoints;
};

// The line under the switch.
enum class Line {
  None,
  WaitingForHotspot,  // hotspot_proxy_waiting_for_computer_hotspot
  ConnectToShare,     // hotspot_proxy_connect_to_share
  ListenFailed,       // hotspot_proxy_listen_failed, in the error tone
};

// What a value offered to copy is, which names its row.
enum class Field {
  Http,      // hotspot_proxy_http
  Socks,     // hotspot_proxy_socks
  Username,  // hotspot_proxy_username
  Password,  // password_label
};

struct CopyRow {
  Field field = Field::Http;
  std::string value;

  bool operator==(const CopyRow& other) const {
    return field == other.field && value == other.value;
  }
  bool operator!=(const CopyRow& other) const { return !(*this == other); }
};

// The sheet as drawn.
struct Screen {
  bool switchOn = false;
  bool switchSensitive = false;
  Line line = Line::None;
  // the values to copy and the buttons under the line, while the proxy is on
  bool detailsShown = false;
  std::vector<CopyRow> rows;
  bool copyDetailsShown = false;
  bool newPasswordSensitive = false;
};

// host:port, with an IPv6 host in brackets.
inline std::string HostPort(const std::string& host, int64_t port) {
  const std::string shown = host.find(':') == std::string::npos ? host : "[" + host + "]";
  return shown + ":" + std::to_string(port);
}

// Every address's HTTP then SOCKS5 proxy url, one a line.
inline std::string ConnectionDetails(const Status& status) {
  std::string details;
  bool first = true;
  for (const Endpoint& endpoint : status.endpoints) {
    for (const std::string* url : {&endpoint.httpProxyUrl, &endpoint.socksProxyUrl}) {
      if (!first) details += '\n';
      details += *url;
      first = false;
    }
  }
  return details;
}

// Whether the proxy can take a write that is not queued: New password, and a
// device's rename, Disconnect and Allow. The remote drops them while the
// daemon is out of reach, and a proxy closed with its device drops them too.
inline bool ActionsAvailable(const Status& status) {
  return status.available && status.errorId != kErrorNotRunning && status.errorId != kErrorClosed;
}

// The line for a status; nullopt is no device.
inline Line LineFor(const std::optional<Status>& status) {
  // this app reaches the proxy only through a connected session's device
  if (!status) return Line::ConnectToShare;
  if (!status->enabled) return Line::None;
  const std::string& errorId = status->errorId;
  if (errorId == kErrorNoHotspot) return Line::WaitingForHotspot;
  if (errorId == kErrorListenFailed) return Line::ListenFailed;
  if (errorId == kErrorNotRunning || errorId == kErrorClosed) return Line::ConnectToShare;
  // no error, or one this build does not know: nothing to say
  return Line::None;
}

// The sheet for a status; nullopt is no device.
inline Screen ScreenFor(const std::optional<Status>& status) {
  Screen screen;
  screen.line = LineFor(status);
  if (!status) return screen;
  screen.switchOn = status->enabled;
  screen.switchSensitive = status->available;
  if (!status->enabled) return screen;
  screen.detailsShown = true;
  for (const Endpoint& endpoint : status->endpoints) {
    screen.rows.push_back(CopyRow{Field::Http, HostPort(endpoint.host, endpoint.httpPort)});
    screen.rows.push_back(CopyRow{Field::Socks, HostPort(endpoint.host, endpoint.socksPort)});
  }
  if (!status->username.empty()) {
    screen.rows.push_back(CopyRow{Field::Username, status->username});
    screen.rows.push_back(CopyRow{Field::Password, status->password});
  }
  screen.copyDetailsShown = status->listening;
  // new credentials are not queued: a proxy out of reach or closed drops them
  screen.newPasswordSensitive = ActionsAvailable(*status);
  return screen;
}

// ---- the devices (sdk ProxyViewController, PROXY-DEVICES.md) ------------------

// The join event's type (sdk HotspotProxyDeviceEventJoined); SdkHost.cpp holds
// it to the generated header's. A leave is any other type.
inline constexpr const char* kDeviceEventJoined = "joined";

// A device using the proxy: one source address on the hotspot (sdk
// HotspotProxyDevice).
struct Device {
  // opaque, passed back to the actions
  std::string deviceId;
  // the owner's label, else the host name, else the address
  std::string displayName;
  // "" for none
  std::string label;
  // "" when not cheaply known
  std::string hostName;
  std::string address;
  // when it joined, unix ms; 0 for none
  int64_t firstSeenTime = 0;
  // since it joined
  int64_t bytesUp = 0;
  int64_t bytesDown = 0;
  // bytes per second over the last second
  int64_t rateUp = 0;
  int64_t rateDown = 0;
};

// A blocked address, kept until Allow (sdk HotspotProxyBlockedDevice).
struct BlockedDevice {
  std::string deviceId;
  std::string displayName;
  std::string address;
};

// What the sheet's controller answers.
struct Devices {
  // in the order they joined
  std::vector<Device> connected;
  // oldest block first
  std::vector<BlockedDevice> blocked;
  // the most devices at once
  int64_t maxDeviceCount = 0;
  // since the proxy was turned on, the devices that left included
  int64_t totalBytesUp = 0;
  int64_t totalBytesDown = 0;
  bool notifyOnJoin = false;
  // the device a join notification's link named, "" for none
  std::string focusDeviceId;
  // the notify setting is on and the system blocks the notifications
  bool notificationsBlocked = false;
};

// How long a device has been connected, in the units its row says it with
// (provider_connected_duration_*): seconds under a minute, minutes under an
// hour, else hours and minutes.
enum class DurationUnit {
  None,  // no join time: the row leaves it out
  Seconds,
  Minutes,
  Hours,
};

struct Duration {
  DurationUnit unit = DurationUnit::None;
  // whole hours for Hours
  int64_t hours = 0;
  // the minutes within the hour for Hours, else the whole minutes
  int64_t minutes = 0;
  int64_t seconds = 0;

  bool operator==(const Duration& other) const {
    return unit == other.unit && hours == other.hours && minutes == other.minutes &&
           seconds == other.seconds;
  }
  bool operator!=(const Duration& other) const { return !(*this == other); }
};

// A clock behind the join reads as just joined.
inline Duration ConnectedFor(int64_t firstSeenMillis, int64_t nowMillis) {
  Duration duration;
  if (firstSeenMillis <= 0) return duration;
  const int64_t elapsed = nowMillis < firstSeenMillis ? 0 : (nowMillis - firstSeenMillis) / 1000;
  if (elapsed < 60) {
    duration.unit = DurationUnit::Seconds;
    duration.seconds = elapsed;
  } else if (elapsed < 60 * 60) {
    duration.unit = DurationUnit::Minutes;
    duration.minutes = elapsed / 60;
  } else {
    duration.unit = DurationUnit::Hours;
    duration.hours = elapsed / (60 * 60);
    duration.minutes = elapsed % (60 * 60) / 60;
  }
  return duration;
}

// Beside the Connected devices heading: the count, and once the list is full
// hotspot_proxy_device_count_full, "count of max devices".
struct Count {
  int64_t count = 0;
  int64_t max = 0;
  bool full = false;
};

inline Count CountFor(const Devices& devices) {
  Count count;
  count.count = static_cast<int64_t>(devices.connected.size());
  count.max = devices.maxDeviceCount;
  count.full = 0 < count.max && count.max <= count.count;
  return count;
}

// A connected device as its row shows it.
struct DeviceRow {
  std::string deviceId;
  // the display name
  std::string title;
  std::string address;
  Duration connectedFor;
  int64_t bytesUp = 0;
  int64_t bytesDown = 0;
  // the rate on the right, only while it moves data
  bool rateShown = false;
  int64_t rateUp = 0;
  int64_t rateDown = 0;
  // a click opens the device's dialog, only while the proxy can take its
  // actions
  bool opens = false;
  // the device a link opened the sheet on: first, and marked
  bool focused = false;
  // for the dialog: the name field's text and its placeholder
  std::string label;
  std::string hostName;

  bool operator==(const DeviceRow& other) const {
    return deviceId == other.deviceId && title == other.title && address == other.address &&
           connectedFor == other.connectedFor && bytesUp == other.bytesUp &&
           bytesDown == other.bytesDown && rateShown == other.rateShown &&
           rateUp == other.rateUp && rateDown == other.rateDown && opens == other.opens &&
           focused == other.focused && label == other.label && hostName == other.hostName;
  }
  bool operator!=(const DeviceRow& other) const { return !(*this == other); }
};

// A blocked device as its row shows it.
struct BlockedRow {
  std::string deviceId;
  std::string title;
  std::string address;
  bool allowSensitive = false;

  bool operator==(const BlockedRow& other) const {
    return deviceId == other.deviceId && title == other.title && address == other.address &&
           allowSensitive == other.allowSensitive;
  }
  bool operator!=(const BlockedRow& other) const { return !(*this == other); }
};

// The device sections as drawn.
struct DevicesScreen {
  // Connected devices, Data usage, Blocked devices and the notify switch: only
  // while the proxy is on, since off it runs nothing, and only once the
  // controller answered, so its empty list is never shown as no devices
  bool shown = false;
  Count count;
  std::vector<DeviceRow> rows;
  // hotspot_proxy_no_devices
  bool emptyShown = false;
  int64_t totalBytesUp = 0;
  int64_t totalBytesDown = 0;
  // the section, its rows and its note, while any address is blocked
  bool blockedShown = false;
  std::vector<BlockedRow> blocked;
  bool notifyOn = false;
  // the remote queues the setting while the daemon is out of reach
  bool notifySensitive = false;
  // hotspot_proxy_notifications_blocked, from the controller alone, and the
  // button to the desktop's settings (hotspot_proxy_open_notification_settings)
  // where they are known
  bool notificationsBlockedShown = false;
  bool notificationSettingsShown = false;
};

// The sections for a status (nullopt: no device) and the controller's answer
// (nullopt: no controller open yet). focusDeviceId is the device a link opened
// this showing on, which comes first and marked; the sheet keeps it for the
// showing, since the controller forgets it once it was seen.
inline DevicesScreen DevicesScreenFor(const std::optional<Status>& status,
                                      const std::optional<Devices>& devices, int64_t nowMillis,
                                      const std::string& focusDeviceId = {},
                                      bool canOpenNotificationSettings = false) {
  DevicesScreen screen;
  if (!status || !status->enabled || !devices) return screen;
  screen.shown = true;
  const bool actions = ActionsAvailable(*status);
  screen.count = CountFor(*devices);
  for (const Device& device : devices->connected) {
    DeviceRow row;
    row.deviceId = device.deviceId;
    row.title = device.displayName.empty() ? device.address : device.displayName;
    row.address = device.address;
    row.connectedFor = ConnectedFor(device.firstSeenTime, nowMillis);
    row.bytesUp = device.bytesUp;
    row.bytesDown = device.bytesDown;
    row.rateShown = 0 < device.rateUp || 0 < device.rateDown;
    row.rateUp = device.rateUp;
    row.rateDown = device.rateDown;
    row.opens = actions && !device.deviceId.empty();
    row.label = device.label;
    row.hostName = device.hostName;
    row.focused = !focusDeviceId.empty() && device.deviceId == focusDeviceId;
    // the focused device first, the rest in the order they joined
    if (row.focused) {
      screen.rows.insert(screen.rows.begin(), std::move(row));
    } else {
      screen.rows.push_back(std::move(row));
    }
  }
  screen.emptyShown = screen.rows.empty();
  screen.totalBytesUp = devices->totalBytesUp;
  screen.totalBytesDown = devices->totalBytesDown;
  for (const BlockedDevice& device : devices->blocked) {
    BlockedRow row;
    row.deviceId = device.deviceId;
    row.title = device.displayName.empty() ? device.address : device.displayName;
    row.address = device.address;
    row.allowSensitive = actions && !device.deviceId.empty();
    screen.blocked.push_back(std::move(row));
  }
  screen.blockedShown = !screen.blocked.empty();
  screen.notifyOn = devices->notifyOnJoin;
  screen.notifySensitive = status->available;
  screen.notificationsBlockedShown = devices->notificationsBlocked;
  screen.notificationSettingsShown =
      screen.notificationsBlockedShown && canOpenNotificationSettings;
  return screen;
}

// "↑ up ↓ down", each formatted by `format` (bytes, or a rate).
template <typename Format>
std::string UpDown(int64_t up, int64_t down, Format format) {
  return std::string("↑ ") + format(up) + " ↓ " + format(down);
}

// The line under a row's name: its address, how long it has been connected,
// and its data since it joined ("192.0.2.20 · 12m · ↑ 1.2 KiB ↓ 3.4 MiB").
// formatDuration is not called for a row with no join time.
template <typename FormatBytes, typename FormatDuration>
std::string DeviceDetail(const DeviceRow& row, FormatBytes formatBytes,
                         FormatDuration formatDuration) {
  std::string detail = row.address;
  const auto add = [&detail](const std::string& part) {
    if (part.empty()) return;
    if (!detail.empty()) detail += " · ";
    detail += part;
  };
  if (row.connectedFor.unit != DurationUnit::None) add(formatDuration(row.connectedFor));
  add(UpDown(row.bytesUp, row.bytesDown, formatBytes));
  return detail;
}

// What the name field of a device's dialog offers when empty: the name the
// device goes by without a label.
inline std::string NamePlaceholder(const DeviceRow& row) {
  return row.hostName.empty() ? row.address : row.hostName;
}

// A switch the sheet writes and then reads back from the controller, which
// shows a write a moment after it returns: a tap shows at once and holds until
// a reading agrees, so a reading taken before the write applied does not turn
// it back.
struct HeldSwitch {
  std::optional<bool> held;

  bool Shown(bool reading) const { return held.value_or(reading); }
  void Tap(bool on) { held = on; }
  // a reading that agrees ends the hold
  void Read(bool reading) {
    if (held && *held == reading) held.reset();
  }
  void Release() { held.reset(); }
};

// The device dialog and its Disconnect confirmation. A row that opens starts
// the flow for its device; the dialog's Disconnect only asks; the
// confirmation's Disconnect hands out the device to disconnect, once, and its
// Cancel nothing. The confirmation names the device as the dialog opened on
// it. The flow ends when its device leaves the list.
class DeviceFlow {
 public:
  enum class Stage {
    Closed,
    Dialog,   // the device's dialog: its name field, Rename, Disconnect, Cancel
    Confirm,  // hotspot_proxy_disconnect_confirm, Disconnect and Cancel
  };

  // A label the dialog's Rename writes.
  struct Rename {
    std::string deviceId;
    std::string label;
  };

  Stage stage() const { return stage_; }
  const std::string& deviceId() const { return deviceId_; }
  // the device's name as the dialog opened on it
  const std::string& name() const { return name_; }

  // The row's dialog; false (and nothing opened) for a row that does not open
  // or while another dialog of the flow is open.
  bool Open(const DeviceRow& row) {
    if (!row.opens || stage_ != Stage::Closed) return false;
    stage_ = Stage::Dialog;
    deviceId_ = row.deviceId;
    name_ = row.title;
    return true;
  }

  // The dialog's Rename, with the name field's text: an empty one removes the
  // label (the sdk trims and cuts it).
  std::optional<Rename> RenameTo(const std::string& text) {
    if (stage_ != Stage::Dialog) return std::nullopt;
    Rename rename{deviceId_, text};
    Close();
    return rename;
  }

  // The dialog's Disconnect: asks, and disconnects nothing.
  bool AskDisconnect() {
    if (stage_ != Stage::Dialog) return false;
    stage_ = Stage::Confirm;
    return true;
  }

  // The confirmation's Disconnect: the device to disconnect, once.
  std::optional<std::string> Confirm() {
    if (stage_ != Stage::Confirm) return std::nullopt;
    std::string deviceId = deviceId_;
    Close();
    return deviceId;
  }

  // The dialog's Cancel, or the dialog closed any other way: ends a flow still
  // at its dialog, so the dialog closing after its Disconnect asked leaves the
  // confirmation open.
  void CancelDialog() {
    if (stage_ == Stage::Dialog) Close();
  }
  // The confirmation's Cancel, or the confirmation closed any other way.
  void CancelConfirm() {
    if (stage_ == Stage::Confirm) Close();
  }
  // Ends the flow at any stage: the sheet hid.
  void Cancel() { Close(); }

  // The connected devices changed: true, and the flow ends, when its device is
  // no longer among them.
  bool Follow(const std::vector<DeviceRow>& rows) {
    if (stage_ == Stage::Closed) return false;
    for (const DeviceRow& row : rows) {
      if (row.deviceId == deviceId_) return false;
    }
    Close();
    return true;
  }

 private:
  void Close() {
    stage_ = Stage::Closed;
    deviceId_.clear();
    name_.clear();
  }

  Stage stage_ = Stage::Closed;
  std::string deviceId_;
  std::string name_;
};

// ---- the join notification ----------------------------------------------------

// A device joining or leaving the proxy (sdk HotspotProxyDeviceEvent).
struct DeviceEvent {
  // kDeviceEventJoined for a join
  std::string eventType;
  // the sdk's word: post for this join (the setting at the join, and off for
  // a rejoin, which the app never decides itself)
  bool notify = false;
  // what the notification's click opens: the devices screen on this device
  std::string link;
  // the notification's id, one per device
  std::string notificationTag;
  std::string deviceId;
  std::string displayName;
  std::string address;
  // when it joined, unix ms: with the device, what names the join
  int64_t firstSeenTime = 0;
  int64_t time = 0;
};

// The notification for one join.
struct JoinNotice {
  // the event's tag, the device's own, so a device that leaves and joins
  // again replaces its notification rather than stacking a second
  std::string notificationId;
  // hotspot_proxy_device_joined_body's name
  std::string name;
  // its click's target
  std::string link;
};

// The joins notified: exactly a join event with Notify on posts, once. A join
// is named by its device and its join time, so the same join told again (a
// listener added twice, an event replayed) posts nothing; a leave, and a join
// the sdk says not to post (the setting off, a rejoin), post nothing. Keeps
// the newest join of at most kMaxDevices devices: more than the proxy takes at
// once, so a device still connected is not forgotten.
class JoinNotices {
 public:
  static constexpr size_t kMaxDevices = 256;

  std::optional<JoinNotice> Take(const DeviceEvent& event) {
    if (event.eventType != kDeviceEventJoined || !event.notify || event.deviceId.empty()) {
      return std::nullopt;
    }
    const int64_t joinTime = 0 < event.firstSeenTime ? event.firstSeenTime : event.time;
    for (size_t i = 0; i < joins_.size(); ++i) {
      if (joins_[i].first != event.deviceId) continue;
      // a join without a time cannot be told from the one before: notified
      if (0 < joinTime && joins_[i].second == joinTime) return std::nullopt;
      joins_.erase(joins_.begin() + static_cast<std::ptrdiff_t>(i));
      break;
    }
    if (kMaxDevices <= joins_.size()) joins_.erase(joins_.begin());
    joins_.emplace_back(event.deviceId, joinTime);
    JoinNotice notice;
    notice.notificationId = event.notificationTag;
    notice.name = !event.displayName.empty() ? event.displayName : event.address;
    notice.link = event.link;
    return notice;
  }

 private:
  // device id and join time, the oldest first
  std::vector<std::pair<std::string, int64_t>> joins_;
};

}  // namespace urnw::hotspot_proxy
