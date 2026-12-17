// Settings > Hotspot proxy's devices (HotspotProxyPresentation.hpp; sdk
// PROXY-DEVICES.md): the sections shown only while the proxy is on and its
// controller answered; the count, and "N of 64 devices" once full; a row's
// name, address, connected time, data and, while it moves data, its rate; the
// empty state; Blocked devices with Allow; the enabled states; the device
// dialog and the Disconnect confirmation (nothing disconnects without the
// confirmation, Cancel does nothing, the confirmation disconnects once); the
// switches that hold a tap until the controller reads it back; and the join
// notification, exactly for a join the sdk says to post and once, under the
// event's tag; a link's device first and marked; the line, from the
// controller, that the system blocks the notifications, with Open Settings
// where the desktop's settings are known (DesktopNotifications.hpp). The sheet,
// SdkHost and the window need GTK and the SDK, so the last cases read their
// sources: the controller open while the sheet shows, every write through it
// on the command queue, the device's event listener once per device for the
// session's life, the window's notification and the link its click opens, and
// what the app tells the controller about the system's notifications.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <optional>
#include <string>
#include <vector>

#include "DesktopNotifications.hpp"
#include "HotspotProxyPresentation.hpp"
#include "WiringSource.hpp"

using urnw::hotspot_proxy::BlockedDevice;
using urnw::hotspot_proxy::BlockedRow;
using urnw::hotspot_proxy::ConnectedFor;
using urnw::hotspot_proxy::Count;
using urnw::hotspot_proxy::CountFor;
using urnw::hotspot_proxy::Device;
using urnw::hotspot_proxy::DeviceDetail;
using urnw::hotspot_proxy::DeviceEvent;
using urnw::hotspot_proxy::DeviceFlow;
using urnw::hotspot_proxy::DeviceRow;
using urnw::hotspot_proxy::Devices;
using urnw::hotspot_proxy::DevicesScreen;
using urnw::hotspot_proxy::DevicesScreenFor;
using urnw::hotspot_proxy::Duration;
using urnw::hotspot_proxy::DurationUnit;
using urnw::hotspot_proxy::HeldSwitch;
using urnw::hotspot_proxy::JoinNotice;
using urnw::hotspot_proxy::JoinNotices;
using urnw::hotspot_proxy::kDeviceEventJoined;
using urnw::hotspot_proxy::kErrorClosed;
using urnw::hotspot_proxy::kErrorNoHotspot;
using urnw::hotspot_proxy::kErrorNotRunning;
using urnw::hotspot_proxy::NamePlaceholder;
using urnw::hotspot_proxy::Status;
using urnw::hotspot_proxy::UpDown;
using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

namespace {

// A synthetic clock, unix ms.
constexpr int64_t kNow = 1'000'000'000'000;

// On and listening, with a device process that runs the proxy.
Status OnStatus() {
  Status status;
  status.available = true;
  status.enabled = true;
  status.listening = true;
  return status;
}

// A device on a documentation address that joined `secondsAgo` before kNow.
Device TestDevice(const std::string& address, int64_t secondsAgo) {
  Device device;
  device.deviceId = address;
  device.displayName = address;
  device.address = address;
  device.firstSeenTime = kNow - secondsAgo * 1000;
  return device;
}

Devices TwoDevices() {
  Devices devices;
  devices.maxDeviceCount = 64;
  Device laptop = TestDevice("192.0.2.20", 125);
  laptop.displayName = "test-laptop";
  laptop.label = "test-laptop";
  laptop.bytesUp = 2048;
  laptop.bytesDown = 4096;
  laptop.rateUp = 10;
  devices.connected.push_back(laptop);
  Device phone = TestDevice("192.0.2.21", 30);
  phone.displayName = "test-phone.example";
  phone.hostName = "test-phone.example";
  devices.connected.push_back(phone);
  devices.totalBytesUp = 9000;
  devices.totalBytesDown = 18000;
  return devices;
}

// Formatters that show what was asked of them.
std::string FakeBytes(int64_t bytes) { return std::to_string(bytes) + "B"; }
std::string FakeDuration(const Duration& duration) {
  switch (duration.unit) {
    case DurationUnit::None:
      return "none";
    case DurationUnit::Seconds:
      return std::to_string(duration.seconds) + "s";
    case DurationUnit::Minutes:
      return std::to_string(duration.minutes) + "m";
    case DurationUnit::Hours:
      return std::to_string(duration.hours) + "h" + std::to_string(duration.minutes) + "m";
  }
  return "?";
}

DeviceRow OpenRow(const std::string& deviceId, const std::string& title) {
  DeviceRow row;
  row.deviceId = deviceId;
  row.title = title;
  row.address = deviceId;
  row.opens = true;
  return row;
}

DeviceEvent Join(const std::string& deviceId, int64_t firstSeenTime, bool notify) {
  DeviceEvent event;
  event.eventType = kDeviceEventJoined;
  event.notify = notify;
  event.link = "urnetwork://hotspot-proxy/devices?device_id=" + deviceId;
  event.notificationTag = "test-tag-" + deviceId;
  event.deviceId = deviceId;
  event.displayName = "test-laptop";
  event.address = deviceId;
  event.firstSeenTime = firstSeenTime;
  event.time = firstSeenTime;
  return event;
}

}  // namespace

// ---- the sections ---------------------------------------------------------------

UR_TEST(HotspotProxyDevicesShowOnlyWhileOnAndAnswered) {
  // no device, off, or no controller yet: nothing, not even "No devices"
  UR_EXPECT_FALSE(DevicesScreenFor(std::nullopt, TwoDevices(), kNow).shown);
  Status off = OnStatus();
  off.enabled = false;
  UR_EXPECT_FALSE(DevicesScreenFor(off, TwoDevices(), kNow).shown);
  const DevicesScreen unanswered = DevicesScreenFor(OnStatus(), std::nullopt, kNow);
  UR_EXPECT_FALSE(unanswered.shown);
  UR_EXPECT_FALSE(unanswered.emptyShown);
  // on, and the controller answered
  const DevicesScreen screen = DevicesScreenFor(OnStatus(), TwoDevices(), kNow);
  UR_EXPECT_TRUE(screen.shown);
  UR_EXPECT_EQ(2u, screen.rows.size());
  UR_EXPECT_FALSE(screen.emptyShown);
  UR_EXPECT_EQ(9000, screen.totalBytesUp);
  UR_EXPECT_EQ(18000, screen.totalBytesDown);
  // waiting for a hotspot is still on: the devices sections show, empty
  Status waiting = OnStatus();
  waiting.listening = false;
  waiting.errorId = kErrorNoHotspot;
  const DevicesScreen empty = DevicesScreenFor(waiting, Devices{}, kNow);
  UR_EXPECT_TRUE(empty.shown);
  UR_EXPECT_TRUE(empty.emptyShown);
  UR_EXPECT_TRUE(empty.rows.empty());
}

UR_TEST(HotspotProxyDevicesCountSaysFullAtTheLimit) {
  Devices devices;
  devices.maxDeviceCount = 3;
  for (int i = 0; i < 2; ++i) devices.connected.push_back(TestDevice("192.0.2." + std::to_string(i), 1));
  Count count = CountFor(devices);
  UR_EXPECT_EQ(2, count.count);
  UR_EXPECT_FALSE(count.full);
  devices.connected.push_back(TestDevice("192.0.2.9", 1));
  count = CountFor(devices);
  UR_EXPECT_EQ(3, count.count);
  UR_EXPECT_EQ(3, count.max);
  UR_EXPECT_TRUE(count.full);
  // a controller that names no limit is never full
  devices.maxDeviceCount = 0;
  UR_EXPECT_FALSE(CountFor(devices).full);
  UR_EXPECT_FALSE(CountFor(Devices{}).full);
}

UR_TEST(HotspotProxyDeviceRowSaysAddressTimeAndData) {
  const DevicesScreen screen = DevicesScreenFor(OnStatus(), TwoDevices(), kNow);
  const DeviceRow& laptop = screen.rows[0];
  UR_EXPECT_TRUE(laptop.deviceId == "192.0.2.20");
  UR_EXPECT_TRUE(laptop.title == "test-laptop");
  UR_EXPECT_TRUE(DeviceDetail(laptop, FakeBytes, FakeDuration) ==
                 "192.0.2.20 · 2m · ↑ 2048B ↓ 4096B");
  // the rows keep the controller's order: the order they joined
  UR_EXPECT_TRUE(screen.rows[1].deviceId == "192.0.2.21");
  // a device with no join time says no time, and the formatter is not asked
  DeviceRow untimed = laptop;
  untimed.connectedFor = ConnectedFor(0, kNow);
  UR_EXPECT_TRUE(DeviceDetail(untimed, FakeBytes, [](const Duration&) {
                   return std::string("asked");
                 }) == "192.0.2.20 · ↑ 2048B ↓ 4096B");
  UR_EXPECT_TRUE(UpDown(1, 2, FakeBytes) == "↑ 1B ↓ 2B");
}

UR_TEST(HotspotProxyConnectedTimeTakesTheProviderRowsUnits) {
  UR_EXPECT_TRUE(ConnectedFor(0, kNow) == Duration{});
  UR_EXPECT_TRUE(ConnectedFor(kNow - 59'999, kNow).unit == DurationUnit::Seconds);
  UR_EXPECT_EQ(59, ConnectedFor(kNow - 59'999, kNow).seconds);
  const Duration minute = ConnectedFor(kNow - 60'000, kNow);
  UR_EXPECT_TRUE(minute.unit == DurationUnit::Minutes);
  UR_EXPECT_EQ(1, minute.minutes);
  UR_EXPECT_EQ(59, ConnectedFor(kNow - 3'599'000, kNow).minutes);
  const Duration hours = ConnectedFor(kNow - (2 * 3600 + 5 * 60 + 7) * 1000, kNow);
  UR_EXPECT_TRUE(hours.unit == DurationUnit::Hours);
  UR_EXPECT_EQ(2, hours.hours);
  UR_EXPECT_EQ(5, hours.minutes);
  // a clock behind the join reads as just joined
  const Duration ahead = ConnectedFor(kNow + 5'000, kNow);
  UR_EXPECT_TRUE(ahead.unit == DurationUnit::Seconds);
  UR_EXPECT_EQ(0, ahead.seconds);
}

UR_TEST(HotspotProxyRateShowsOnlyWhileItMovesData) {
  const DevicesScreen screen = DevicesScreenFor(OnStatus(), TwoDevices(), kNow);
  UR_EXPECT_TRUE(screen.rows[0].rateShown);
  UR_EXPECT_EQ(10, screen.rows[0].rateUp);
  UR_EXPECT_FALSE(screen.rows[1].rateShown);
  Devices downOnly = TwoDevices();
  downOnly.connected[1].rateDown = 1;
  UR_EXPECT_TRUE(DevicesScreenFor(OnStatus(), downOnly, kNow).rows[1].rateShown);
}

UR_TEST(HotspotProxyBlockedDevicesShowWhileAnyIsBlocked) {
  Devices devices = TwoDevices();
  UR_EXPECT_FALSE(DevicesScreenFor(OnStatus(), devices, kNow).blockedShown);
  BlockedDevice blocked;
  blocked.deviceId = "192.0.2.30";
  blocked.displayName = "test-tablet";
  blocked.address = "192.0.2.30";
  devices.blocked.push_back(blocked);
  // a name the sdk did not give reads as the address
  BlockedDevice unnamed;
  unnamed.deviceId = "192.0.2.31";
  unnamed.address = "192.0.2.31";
  devices.blocked.push_back(unnamed);
  const DevicesScreen screen = DevicesScreenFor(OnStatus(), devices, kNow);
  UR_EXPECT_TRUE(screen.blockedShown);
  UR_EXPECT_EQ(2u, screen.blocked.size());
  UR_EXPECT_TRUE(screen.blocked[0].title == "test-tablet");
  UR_EXPECT_TRUE(screen.blocked[0].address == "192.0.2.30");
  UR_EXPECT_TRUE(screen.blocked[1].title == "192.0.2.31");
  UR_EXPECT_TRUE(screen.blocked[0].allowSensitive);
  // blocked, with no device connected: both sections show
  devices.connected.clear();
  const DevicesScreen alone = DevicesScreenFor(OnStatus(), devices, kNow);
  UR_EXPECT_TRUE(alone.emptyShown);
  UR_EXPECT_TRUE(alone.blockedShown);
}

UR_TEST(HotspotProxyDeviceActionsNeedARunningProxy) {
  Devices devices = TwoDevices();
  BlockedDevice blocked;
  blocked.deviceId = "192.0.2.30";
  blocked.address = "192.0.2.30";
  devices.blocked.push_back(blocked);
  const DevicesScreen running = DevicesScreenFor(OnStatus(), devices, kNow);
  UR_EXPECT_TRUE(running.rows[0].opens);
  UR_EXPECT_TRUE(running.blocked[0].allowSensitive);
  UR_EXPECT_TRUE(running.notifySensitive);
  // the daemon out of reach drops a device's actions, and queues the setting
  for (const char* errorId : {kErrorNotRunning, kErrorClosed}) {
    Status away = OnStatus();
    away.listening = false;
    away.errorId = errorId;
    const DevicesScreen screen = DevicesScreenFor(away, devices, kNow);
    UR_EXPECT_FALSE(screen.rows[0].opens);
    UR_EXPECT_FALSE(screen.blocked[0].allowSensitive);
  }
  Status notRunning = OnStatus();
  notRunning.errorId = kErrorNotRunning;
  UR_EXPECT_TRUE(DevicesScreenFor(notRunning, devices, kNow).notifySensitive);
  // a device process with no proxy takes none of them
  Status unavailable = OnStatus();
  unavailable.available = false;
  const DevicesScreen none = DevicesScreenFor(unavailable, devices, kNow);
  UR_EXPECT_FALSE(none.rows[0].opens);
  UR_EXPECT_FALSE(none.notifySensitive);
}

UR_TEST(HotspotProxyNotifySwitchShowsTheSetting) {
  Devices devices = TwoDevices();
  UR_EXPECT_FALSE(DevicesScreenFor(OnStatus(), devices, kNow).notifyOn);
  devices.notifyOnJoin = true;
  UR_EXPECT_TRUE(DevicesScreenFor(OnStatus(), devices, kNow).notifyOn);
}

UR_TEST(HotspotProxyNameFieldOffersTheNameWithoutALabel) {
  const DevicesScreen screen = DevicesScreenFor(OnStatus(), TwoDevices(), kNow);
  // the field holds the label; its placeholder is the host name, else the address
  UR_EXPECT_TRUE(screen.rows[0].label == "test-laptop");
  UR_EXPECT_TRUE(NamePlaceholder(screen.rows[0]) == "192.0.2.20");
  UR_EXPECT_TRUE(NamePlaceholder(screen.rows[1]) == "test-phone.example");
}

// ---- the device dialog and its confirmation -----------------------------------------

UR_TEST(HotspotProxyDisconnectOnlyAfterTheConfirmation) {
  DeviceFlow flow;
  UR_EXPECT_TRUE(flow.Open(OpenRow("192.0.2.20", "test-laptop")));
  UR_EXPECT_TRUE(flow.stage() == DeviceFlow::Stage::Dialog);
  // nothing to confirm before the dialog's Disconnect asked
  UR_EXPECT_FALSE(flow.Confirm().has_value());
  UR_EXPECT_TRUE(flow.AskDisconnect());
  UR_EXPECT_TRUE(flow.stage() == DeviceFlow::Stage::Confirm);
  // the confirmation names the device as the dialog opened on it
  UR_EXPECT_TRUE(flow.name() == "test-laptop");
  const std::optional<std::string> confirmed = flow.Confirm();
  UR_EXPECT_TRUE(confirmed.has_value() && *confirmed == "192.0.2.20");
  // once: a second answer disconnects nothing
  UR_EXPECT_FALSE(flow.Confirm().has_value());
  UR_EXPECT_TRUE(flow.stage() == DeviceFlow::Stage::Closed);
}

UR_TEST(HotspotProxyCancelDisconnectsNothing) {
  DeviceFlow flow;
  UR_EXPECT_TRUE(flow.Open(OpenRow("192.0.2.20", "test-laptop")));
  UR_EXPECT_TRUE(flow.AskDisconnect());
  flow.CancelConfirm();
  UR_EXPECT_TRUE(flow.stage() == DeviceFlow::Stage::Closed);
  UR_EXPECT_FALSE(flow.Confirm().has_value());
  // the dialog's own Cancel
  UR_EXPECT_TRUE(flow.Open(OpenRow("192.0.2.20", "test-laptop")));
  flow.CancelDialog();
  UR_EXPECT_FALSE(flow.AskDisconnect());
  UR_EXPECT_FALSE(flow.Confirm().has_value());
}

UR_TEST(HotspotProxyDialogClosingAfterItAskedKeepsTheConfirmation) {
  // the dialog closes after its Disconnect answer: that close is no Cancel
  DeviceFlow flow;
  UR_EXPECT_TRUE(flow.Open(OpenRow("192.0.2.20", "test-laptop")));
  UR_EXPECT_TRUE(flow.AskDisconnect());
  flow.CancelDialog();
  UR_EXPECT_TRUE(flow.stage() == DeviceFlow::Stage::Confirm);
  const std::optional<std::string> confirmed = flow.Confirm();
  UR_EXPECT_TRUE(confirmed.has_value() && *confirmed == "192.0.2.20");
}

UR_TEST(HotspotProxyRenameWritesTheFieldOnce) {
  DeviceFlow flow;
  UR_EXPECT_TRUE(flow.Open(OpenRow("192.0.2.20", "test-laptop")));
  const auto rename = flow.RenameTo("test-desk");
  UR_EXPECT_TRUE(rename.has_value() && rename->deviceId == "192.0.2.20" &&
                 rename->label == "test-desk");
  UR_EXPECT_FALSE(flow.RenameTo("again").has_value());
  // an empty name removes the label
  UR_EXPECT_TRUE(flow.Open(OpenRow("192.0.2.20", "test-desk")));
  const auto cleared = flow.RenameTo("");
  UR_EXPECT_TRUE(cleared.has_value() && cleared->label.empty());
  // a rename after the dialog asked is no rename
  UR_EXPECT_TRUE(flow.Open(OpenRow("192.0.2.20", "test-desk")));
  UR_EXPECT_TRUE(flow.AskDisconnect());
  UR_EXPECT_FALSE(flow.RenameTo("late").has_value());
}

UR_TEST(HotspotProxyDialogOpensOnlyForARowThatOpens) {
  DeviceFlow flow;
  DeviceRow away = OpenRow("192.0.2.20", "test-laptop");
  away.opens = false;
  UR_EXPECT_FALSE(flow.Open(away));
  UR_EXPECT_TRUE(flow.stage() == DeviceFlow::Stage::Closed);
  // one dialog at a time
  UR_EXPECT_TRUE(flow.Open(OpenRow("192.0.2.20", "test-laptop")));
  UR_EXPECT_FALSE(flow.Open(OpenRow("192.0.2.21", "test-phone")));
  UR_EXPECT_TRUE(flow.deviceId() == "192.0.2.20");
}

UR_TEST(HotspotProxyDialogClosesWhenItsDeviceLeaves) {
  DeviceFlow flow;
  UR_EXPECT_TRUE(flow.Open(OpenRow("192.0.2.20", "test-laptop")));
  const std::vector<DeviceRow> both = {OpenRow("192.0.2.20", "test-laptop"),
                                       OpenRow("192.0.2.21", "test-phone")};
  UR_EXPECT_FALSE(flow.Follow(both));
  UR_EXPECT_TRUE(flow.stage() == DeviceFlow::Stage::Dialog);
  // renamed meanwhile: still its device
  UR_EXPECT_FALSE(flow.Follow({OpenRow("192.0.2.20", "test-desk")}));
  UR_EXPECT_TRUE(flow.name() == "test-laptop");
  UR_EXPECT_TRUE(flow.AskDisconnect());
  // it left before the confirmation's answer: the answer disconnects nothing
  UR_EXPECT_TRUE(flow.Follow({OpenRow("192.0.2.21", "test-phone")}));
  UR_EXPECT_FALSE(flow.Confirm().has_value());
  // nothing open: nothing to close
  UR_EXPECT_FALSE(flow.Follow({}));
}

// ---- the switches -------------------------------------------------------------

UR_TEST(HotspotProxySwitchHoldsATapUntilTheControllerReadsIt) {
  HeldSwitch notify;
  UR_EXPECT_FALSE(notify.Shown(false));
  notify.Tap(true);
  // a reading taken before the write applied does not turn it back
  notify.Read(false);
  UR_EXPECT_TRUE(notify.Shown(false));
  // the reading that agrees ends the hold, and readings are followed again
  notify.Read(true);
  UR_EXPECT_FALSE(notify.held.has_value());
  UR_EXPECT_FALSE(notify.Shown(false));
  // the latest tap wins
  notify.Tap(true);
  notify.Tap(false);
  UR_EXPECT_FALSE(notify.Shown(true));
  notify.Release();
  UR_EXPECT_TRUE(notify.Shown(true));
}

// ---- the join notification -------------------------------------------------------

UR_TEST(HotspotProxyJoinNotifiesOnce) {
  JoinNotices notices;
  const std::optional<JoinNotice> notice = notices.Take(Join("192.0.2.20", kNow, true));
  UR_EXPECT_TRUE(notice.has_value());
  // the event's tag and link, as the sdk names them
  UR_EXPECT_TRUE(notice->notificationId == "test-tag-192.0.2.20");
  UR_EXPECT_TRUE(notice->link == "urnetwork://hotspot-proxy/devices?device_id=192.0.2.20");
  UR_EXPECT_TRUE(notice->name == "test-laptop");
  // the same join told again (a listener added twice, a replay): nothing
  UR_EXPECT_FALSE(notices.Take(Join("192.0.2.20", kNow, true)).has_value());
  // another device's join is its own notification
  const std::optional<JoinNotice> other = notices.Take(Join("192.0.2.21", kNow, true));
  UR_EXPECT_TRUE(other.has_value() && other->notificationId == "test-tag-192.0.2.21");
}

UR_TEST(HotspotProxyJoinPostsExactlyWhenTheSdkSays) {
  // Notify is the sdk's word: off for the setting off and for a rejoin (after
  // New password, a proxy restart), which the app never decides itself
  JoinNotices notices;
  UR_EXPECT_FALSE(notices.Take(Join("192.0.2.20", kNow, false)).has_value());
  UR_EXPECT_TRUE(notices.Take(Join("192.0.2.20", kNow + 1, true)).has_value());
  UR_EXPECT_FALSE(notices.Take(Join("192.0.2.20", kNow + 2, false)).has_value());
}

UR_TEST(HotspotProxyLeaveAndSettingOffNotifyNothing) {
  JoinNotices notices;
  DeviceEvent left = Join("192.0.2.20", kNow, true);
  left.eventType = "left";
  UR_EXPECT_FALSE(notices.Take(left).has_value());
  UR_EXPECT_FALSE(notices.Take(Join("192.0.2.20", kNow, false)).has_value());
  // the setting as it was at the join decides, not the one after
  UR_EXPECT_TRUE(notices.Take(Join("192.0.2.20", kNow, true)).has_value());
  DeviceEvent nobody = Join("", kNow, true);
  UR_EXPECT_FALSE(notices.Take(nobody).has_value());
}

UR_TEST(HotspotProxyRejoinReplacesItsNotification) {
  JoinNotices notices;
  const auto first = notices.Take(Join("192.0.2.20", kNow, true));
  // left and joined again: a new join, under the same id, so it replaces
  const auto again = notices.Take(Join("192.0.2.20", kNow + 60'000, true));
  UR_EXPECT_TRUE(first.has_value() && again.has_value());
  UR_EXPECT_TRUE(first->notificationId == again->notificationId);
  UR_EXPECT_FALSE(notices.Take(Join("192.0.2.20", kNow + 60'000, true)).has_value());
  // a name the sdk did not give reads as the address
  DeviceEvent unnamed = Join("192.0.2.22", kNow, true);
  unnamed.displayName.clear();
  const auto byAddress = notices.Take(unnamed);
  UR_EXPECT_TRUE(byAddress.has_value() && byAddress->name == "192.0.2.22");
  // a join with no time cannot be told from the one before: each is told
  JoinNotices untimed;
  UR_EXPECT_TRUE(untimed.Take(Join("192.0.2.23", 0, true)).has_value());
  UR_EXPECT_TRUE(untimed.Take(Join("192.0.2.23", 0, true)).has_value());
}

UR_TEST(HotspotProxyLinkDeviceComesFirstAndMarked) {
  const Devices devices = TwoDevices();
  // a link named the second device: it comes first, marked; the rest keep
  // the order they joined
  const DevicesScreen focused = DevicesScreenFor(OnStatus(), devices, kNow, "192.0.2.21");
  UR_EXPECT_EQ(2u, focused.rows.size());
  UR_EXPECT_TRUE(focused.rows[0].deviceId == "192.0.2.21" && focused.rows[0].focused);
  UR_EXPECT_TRUE(focused.rows[1].deviceId == "192.0.2.20" && !focused.rows[1].focused);
  // a device no longer connected, or none: the join order, unmarked
  for (const char* focus : {"192.0.2.99", ""}) {
    const DevicesScreen plain = DevicesScreenFor(OnStatus(), devices, kNow, focus);
    UR_EXPECT_TRUE(plain.rows[0].deviceId == "192.0.2.20");
    UR_EXPECT_FALSE(plain.rows[0].focused || plain.rows[1].focused);
  }
}

UR_TEST(HotspotProxyBlockedNotificationsLineIsTheControllers) {
  Devices devices = TwoDevices();
  UR_EXPECT_FALSE(DevicesScreenFor(OnStatus(), devices, kNow, "", true).notificationsBlockedShown);
  // the controller's answer alone: the setting on and the system blocking
  devices.notificationsBlocked = true;
  const DevicesScreen blocked = DevicesScreenFor(OnStatus(), devices, kNow, "", true);
  UR_EXPECT_TRUE(blocked.notificationsBlockedShown);
  UR_EXPECT_TRUE(blocked.notificationSettingsShown);
  // no settings known: the line alone
  const DevicesScreen alone = DevicesScreenFor(OnStatus(), devices, kNow, "", false);
  UR_EXPECT_TRUE(alone.notificationsBlockedShown);
  UR_EXPECT_FALSE(alone.notificationSettingsShown);
  // the sections hidden: nothing
  Status off = OnStatus();
  off.enabled = false;
  UR_EXPECT_FALSE(DevicesScreenFor(off, devices, kNow, "", true).notificationsBlockedShown);
}

UR_TEST(HotspotProxySystemNotificationsAllowedOnlyWithAServer) {
  using urnw::desktop_notifications::Allowed;
  using urnw::desktop_notifications::CanOpenSettings;
  using urnw::desktop_notifications::GnomeAppPath;
  using urnw::desktop_notifications::IsGnome;
  using urnw::desktop_notifications::State;
  // a server answers, and GNOME's own switch for the app, where read, is on
  UR_EXPECT_TRUE(Allowed(true, State::Allowed));
  UR_EXPECT_TRUE(Allowed(true, State::Unknown));
  UR_EXPECT_FALSE(Allowed(true, State::Blocked));
  UR_EXPECT_FALSE(Allowed(false, State::Unknown));
  UR_EXPECT_FALSE(Allowed(false, State::Allowed));
  UR_EXPECT_TRUE(IsGnome("GNOME"));
  UR_EXPECT_TRUE(IsGnome("ubuntu:GNOME"));
  UR_EXPECT_TRUE(IsGnome("gnome"));
  UR_EXPECT_FALSE(IsGnome("KDE"));
  UR_EXPECT_FALSE(IsGnome("GNOME-Flashback"));
  UR_EXPECT_FALSE(IsGnome(""));
  // gnome-shell's name for the app's settings path
  UR_EXPECT_TRUE(GnomeAppPath("com.bringyour.network") ==
                 "/org/gnome/desktop/notifications/application/com-bringyour-network/");
  UR_EXPECT_TRUE(GnomeAppPath("Org.Example.App_2") ==
                 "/org/gnome/desktop/notifications/application/org-example-app-2/");
  UR_EXPECT_TRUE(GnomeAppPath("a..b--c") == "/org/gnome/desktop/notifications/application/a-b-c/");
  // the settings open only on GNOME, with GNOME Settings installed
  UR_EXPECT_TRUE(CanOpenSettings(true, true));
  UR_EXPECT_FALSE(CanOpenSettings(true, false));
  UR_EXPECT_FALSE(CanOpenSettings(false, true));
}

UR_TEST(HotspotProxyJoinsRememberMoreDevicesThanTheProxyTakes) {
  JoinNotices notices;
  for (size_t i = 0; i < JoinNotices::kMaxDevices; ++i) {
    UR_EXPECT_TRUE(notices.Take(Join("device-" + std::to_string(i), kNow, true)).has_value());
  }
  // all of them still remembered
  UR_EXPECT_FALSE(notices.Take(Join("device-0", kNow, true)).has_value());
  // one more forgets the oldest, and only it
  UR_EXPECT_TRUE(notices.Take(Join("device-new", kNow, true)).has_value());
  UR_EXPECT_TRUE(notices.Take(Join("device-0", kNow, true)).has_value());
  UR_EXPECT_FALSE(notices.Take(Join("device-2", kNow, true)).has_value());
  UR_EXPECT_TRUE(64 < JoinNotices::kMaxDevices);
}

// ---- the wiring ---------------------------------------------------------------------

UR_TEST(HotspotProxyDevicesControllerFollowsTheSheet) {
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string open = FunctionBody(host, "void SdkHost::OpenHotspotProxyDevicesLocked() {");
  UR_EXPECT_TRUE(Before(open, "!proxyDevicesShown_ || !presentationActive_ || !device_ || proxyVc_",
                        "proxyVc_ = device_->openProxyViewController();"));
  UR_EXPECT_TRUE(Before(open, "proxyVc_ = device_->openProxyViewController();",
                        "proxyVc_->addProxyDevicesListener("));
  UR_EXPECT_TRUE(Before(open, "EmitDrawerEvent(DrawerEvent::HotspotProxyDevices);",
                        "proxyVc_->start();"));
  const std::string close = FunctionBody(host, "void SdkHost::CloseHotspotProxyDevicesLocked() {");
  UR_EXPECT_TRUE(Before(close, "proxyDevicesSub_.reset();",
                        "device_->closeProxyViewController(*proxyVc_);"));
  UR_EXPECT_TRUE(Contains(close, "proxyVc_.reset();"));
  // with the presentation: opened by SubscribeDrawer, closed with the rest
  UR_EXPECT_TRUE(Contains(FunctionBody(host, "void SdkHost::SubscribeDrawer() {"),
                          "OpenHotspotProxyDevicesLocked();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(host, "void SdkHost::ClosePresentationLocked() {"),
                          "CloseHotspotProxyDevicesLocked();"));
  // as the sheet shows and hides, behind the commands; the show's event once
  // the open settled
  const std::string shown =
      FunctionBody(host, "void SdkHost::SetHotspotProxyDevicesShown(bool shown) {");
  UR_EXPECT_TRUE(Before(shown, "ConnectCommandQueue::Kind::Device", "OpenHotspotProxyDevicesLocked();"));
  UR_EXPECT_TRUE(Before(shown, "ConnectCommandQueue::Kind::Device", "CloseHotspotProxyDevicesLocked();"));
  UR_EXPECT_TRUE(Before(shown, "OpenHotspotProxyDevicesLocked();",
                        "if (shown) EmitDrawerEvent(DrawerEvent::HotspotProxyDevices);"));
  const std::string sheet = ReadCode("HotspotProxySheet.cpp");
  UR_EXPECT_TRUE(Contains(sheet, "signal_show().connect([this] { OnShown(); });"));
  UR_EXPECT_TRUE(Contains(sheet, "signal_hide().connect([this] { OnHidden(); });"));
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void HotspotProxySheet::OnShown() {"),
                          "host_.SetHotspotProxyDevicesShown(true);"));
  const std::string hidden = FunctionBody(sheet, "void HotspotProxySheet::OnHidden() {");
  UR_EXPECT_TRUE(Before(hidden, "host_.SetHotspotProxyDevicesShown(false);", "CloseFlowDialogs();"));
  UR_EXPECT_TRUE(Contains(hidden, "reading_.devices.reset();"));
  // a sheet going while it shows hands its controller back
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "HotspotProxySheet::~HotspotProxySheet() {"),
                          "if (get_visible()) host_.SetHotspotProxyDevicesShown(false);"));
  // the controller's events reach the open sheet, and a settled queue too
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(Before(window, "event == DrawerEvent::HotspotProxyDevices",
                        "settingsPage_->OnHotspotProxyEvent();"));
}

UR_TEST(HotspotProxyDevicesReadTheControllersCopy) {
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string read =
      FunctionBody(host, "SdkHost::HotspotProxyReading SdkHost::ReadHotspotProxy() {");
  UR_EXPECT_TRUE(Contains(read, "ReadOnMain<HotspotProxyReading>("));
  UR_EXPECT_TRUE(Before(read, "if (!device_) return reading;", "status = proxyVc_->getStatus();"));
  UR_EXPECT_TRUE(Before(read, "status = proxyVc_->getStatus();",
                        "reading.devices = ToHotspotProxyDevices(*proxyVc_);"));
  // the device's status only while no controller answers it
  UR_EXPECT_TRUE(Contains(read, "if (!status) status = device_->getHotspotProxyStatus();"));
  const std::string devices = FunctionBody(
      host, "hotspot_proxy::Devices ToHotspotProxyDevices(const urnet::ProxyViewController& controller) {");
  for (const char* getter : {"controller.getDevices()", "controller.getBlockedDevices()",
                             "controller.getMaxDeviceCount()", "controller.getTotalBytesUp()",
                             "controller.getTotalBytesDown()", "controller.getNotifyOnJoin()",
                             "controller.getFocusDeviceId()", "controller.getNotificationsBlocked()"}) {
    UR_EXPECT_TRUE_MSG(getter, Contains(devices, getter));
  }
  // the sheet reads only once the commands settled
  const std::string sheet = ReadCode("HotspotProxySheet.cpp");
  UR_EXPECT_TRUE(Before(FunctionBody(sheet, "void HotspotProxySheet::Refresh() {"),
                        "if (host_.CommandsBusy()) return;", "Apply(host_.ReadHotspotProxy());"));
}

UR_TEST(HotspotProxyDeviceWritesGoThroughTheController) {
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string run = FunctionBody(host, "void SdkHost::RunHotspotProxyDevicesAction(");
  UR_EXPECT_TRUE(Before(run, "RunCommand(ConnectCommandQueue::Kind::Device,", "std::scoped_lock lock(mutex_);"));
  UR_EXPECT_TRUE(Before(run, "if (!proxyVc_) {", "action(*proxyVc_);"));
  const struct {
    const char* signature;
    const char* write;
  } writes[] = {
      {"void SdkHost::DisconnectHotspotProxyDevice(", "vc.disconnectDevice(deviceId);"},
      {"void SdkHost::AllowHotspotProxyDevice(", "vc.allowDevice(deviceId);"},
      {"void SdkHost::SetHotspotProxyDeviceLabel(", "vc.setDeviceLabel(deviceId, label);"},
      {"void SdkHost::SetHotspotProxyNotifyOnJoin(", "vc.setNotifyOnJoin(notifyOnJoin);"},
      {"void SdkHost::OpenHotspotProxyLink(", "vc.openLink(link);"},
      {"void SdkHost::SetHotspotProxySystemNotificationsAllowed(",
       "vc.setSystemNotificationsAllowed(allowed);"},
      {"void SdkHost::SetHotspotProxyEnabled(", "vc.setEnabled(enabled);"},
      {"void SdkHost::RegenerateHotspotProxyCredentials(", "vc.regenerateCredentials();"},
  };
  for (const auto& w : writes) {
    const std::string body = FunctionBody(host, w.signature);
    UR_EXPECT_TRUE_MSG(w.signature, Before(body, "RunHotspotProxyDevicesAction(", w.write));
  }
}

UR_TEST(HotspotProxySheetDisconnectsOnlyFromTheConfirmation) {
  const std::string sheet = ReadCode("HotspotProxySheet.cpp");
  // one disconnect, in the confirmation's answer, for the device the flow hands out
  UR_EXPECT_EQ(1u, CountOf(sheet, "host_.DisconnectHotspotProxyDevice("));
  const std::string confirm = FunctionBody(sheet, "void HotspotProxySheet::OpenDisconnectConfirm() {");
  UR_EXPECT_TRUE(Before(confirm, "T_(\"hotspot_proxy_disconnect_confirm\"", "flow_.name()"));
  UR_EXPECT_TRUE(Before(confirm, "if (const auto deviceId = self->flow_.Confirm()) {",
                        "self->host_.DisconnectHotspotProxyDevice(*deviceId);"));
  UR_EXPECT_TRUE(Contains(confirm, "self->flow_.CancelConfirm();"));
  UR_EXPECT_TRUE(Contains(confirm, "adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), \"cancel\");"));
  UR_EXPECT_TRUE(Contains(confirm, "ADW_RESPONSE_DESTRUCTIVE"));
  // the device's dialog only asks, and renames through the flow
  const std::string dialog = FunctionBody(sheet, "void HotspotProxySheet::OpenDeviceDialog(");
  UR_EXPECT_TRUE(Before(dialog, "!flow_.Open(*row)", "adw_message_dialog_new("));
  UR_EXPECT_TRUE(Before(dialog, "if (self->flow_.AskDisconnect()) self->OpenDisconnectConfirm();",
                        "self->flow_.CancelDialog();"));
  UR_EXPECT_FALSE(Contains(dialog, "DisconnectHotspotProxyDevice"));
  UR_EXPECT_TRUE(Before(dialog, "self->flow_.RenameTo(ctx->field->get_text())",
                        "self->host_.SetHotspotProxyDeviceLabel(rename->deviceId, rename->label);"));
  // a dialog whose device left closes; Allow is the blocked row's
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void HotspotProxySheet::RenderDevices() {"),
                          "if (flow_.Follow(screen.rows)) CloseFlowDialogs();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void HotspotProxySheet::RenderBlocked("),
                          "host_.AllowHotspotProxyDevice(deviceId);"));
}

UR_TEST(HotspotProxyNotifySwitchWritesTheSetting) {
  const std::string sheet = ReadCode("HotspotProxySheet.cpp");
  // the owner's tap only, never the value drawn on it, and held until read back
  UR_EXPECT_TRUE(Before(sheet, "if (applyingNotify_) return;", "notifyHold_.Tap(notify_->get_active());"));
  UR_EXPECT_TRUE(Before(sheet, "notifyHold_.Tap(notify_->get_active());",
                        "host_.SetHotspotProxyNotifyOnJoin(notify_->get_active());"));
  UR_EXPECT_EQ(1u, CountOf(sheet, "host_.SetHotspotProxyNotifyOnJoin("));
  const std::string render = FunctionBody(sheet, "void HotspotProxySheet::RenderDevices() {");
  UR_EXPECT_TRUE(Before(render, "notifyHold_.Read(screen.notifyOn);", "applyingNotify_ = true;"));
  UR_EXPECT_TRUE(Before(render, "applyingNotify_ = true;",
                        "notify_->set_active(notifyHold_.Shown(screen.notifyOn));"));
  UR_EXPECT_TRUE(Before(render, "notify_->set_active(notifyHold_.Shown(screen.notifyOn));",
                        "applyingNotify_ = false;"));
  UR_EXPECT_TRUE(Contains(render, "notify_->set_sensitive(screen.notifySensitive);"));
  // the share switch holds a tap the same way
  UR_EXPECT_TRUE(Before(sheet, "shareHold_.Tap(share_->get_active());",
                        "host_.SetHotspotProxyEnabled(share_->get_active());"));
}

UR_TEST(HotspotProxyJoinsAreNotifiedForTheSessionsLife) {
  const std::string host = ReadCode("SdkHost.cpp");
  // one listener, added per device with its other device-lifetime feeds and
  // dropped with subs_ at the device's teardown
  UR_EXPECT_EQ(1u, CountOf(host, "addHotspotProxyDeviceEventListener("));
  const std::string bind = FunctionBody(host, "void SdkHost::BindHotspotProxyDeviceEventsLocked() {");
  UR_EXPECT_TRUE(Before(bind, "subs_.push_back(device_->addHotspotProxyDeviceEventListener(",
                        "onHotspotProxyDeviceEvent_(ToHotspotProxyDeviceEvent(*event));"));
  UR_EXPECT_FALSE(Contains(bind, "presentationSubs_"));
  const std::string device = FunctionBody(host, "TunnelStartResult SdkHost::BindRemoteDeviceLocked(");
  UR_EXPECT_EQ(1u, CountOf(device, "BindHotspotProxyDeviceEventsLocked();"));
  UR_EXPECT_TRUE(Before(FunctionBody(host, "void SdkHost::TeardownDeviceLocked() {"), "subs_.clear();",
                        "device_.reset();"));
  // the window marshals each event and posts once per join, under the
  // device's id, through the default application
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(Contains(window, "host_.SetHotspotProxyDeviceEventHandler([this](hotspot_proxy::DeviceEvent event) {"));
  UR_EXPECT_TRUE(Contains(window, "PostToMain([this, event] { OnHotspotProxyDeviceEvent(event); });"));
  const std::string post = FunctionBody(
      window, "void MainWindow::OnHotspotProxyDeviceEvent(const hotspot_proxy::DeviceEvent& event) {");
  UR_EXPECT_TRUE(Before(post, "hotspotProxyJoins_.Take(event)", "auto app = NotifyingApp();"));
  UR_EXPECT_TRUE(Before(post, "T_(\"hotspot_proxy_device_joined_title\", \"Device joined your proxy\")",
                        "app->send_notification(notice->notificationId, notification);"));
  UR_EXPECT_TRUE(Contains(post, "T_(\"hotspot_proxy_device_joined_body\", \"{} is using your hotspot proxy.\")"));
  UR_EXPECT_TRUE(Contains(post, "notice->name"));
  UR_EXPECT_EQ(1u, CountOf(post, "send_notification("));
  UR_EXPECT_FALSE(Contains(post, "get_application()"));
}

UR_TEST(HotspotProxyJoinNotificationOpensItsLink) {
  const std::string host = ReadCode("SdkHost.cpp");
  // the event's link and tag, the sdk's names for the device when it gives none
  const std::string event = FunctionBody(
      host, "hotspot_proxy::DeviceEvent ToHotspotProxyDeviceEvent(const urnet::HotspotProxyDeviceEvent& sdkEvent) {");
  UR_EXPECT_TRUE(Contains(event, "event.link = sdkEvent.link;"));
  UR_EXPECT_TRUE(Contains(event, "event.notificationTag = sdkEvent.notification_tag;"));
  UR_EXPECT_TRUE(Contains(event, "urnet::hotspotProxyDeviceLink(event.deviceId)"));
  UR_EXPECT_TRUE(Contains(event, "urnet::hotspotProxyDeviceNotificationTag(event.deviceId)"));
  UR_EXPECT_FALSE(Contains(event, "rejoin"));
  UR_EXPECT_TRUE(Contains(FunctionBody(host, "bool SdkHost::IsHotspotProxyDevicesLink(const std::string& link) {"),
                          "urnet::parseHotspotProxyDevicesLink(link).has_value()"));
  // the click's action carries the link, and its handler opens the sheet, then
  // tells the controller; nothing else
  const std::string window = ReadCode("MainWindow.cpp");
  const std::string post = FunctionBody(
      window, "void MainWindow::OnHotspotProxyDeviceEvent(const hotspot_proxy::DeviceEvent& event) {");
  UR_EXPECT_TRUE(Before(post, "g_notification_set_default_action_and_target_value(",
                        "app->send_notification(notice->notificationId, notification);"));
  UR_EXPECT_TRUE(Contains(post, "kHotspotProxyLinkAction"));
  UR_EXPECT_TRUE(Contains(post, "g_variant_new_string(notice->link.c_str())"));
  const std::string open = FunctionBody(window, "void MainWindow::OpenHotspotProxyLink(");
  UR_EXPECT_TRUE(Before(open, "g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)",
                        "if (!SdkHost::IsHotspotProxyDevicesLink(link)) return;"));
  UR_EXPECT_TRUE(Before(open, "if (!SdkHost::IsHotspotProxyDevicesLink(link)) return;", "present();"));
  UR_EXPECT_TRUE(Before(open, "shell_->Navigate(\"settings\");", "settingsPage_->OpenHotspotProxySheet();"));
  UR_EXPECT_TRUE(Before(open, "settingsPage_->OpenHotspotProxySheet();", "host_.OpenHotspotProxyLink(link);"));
  for (const char* act : {"Disconnect", "Allow", "SetHotspotProxyDeviceLabel", "SetHotspotProxyNotifyOnJoin",
                          "SetHotspotProxyEnabled"}) {
    UR_EXPECT_TRUE_MSG(act, !Contains(open, act));
  }
  const std::string app = ReadCode("main.cpp");
  UR_EXPECT_TRUE(Before(app, "urnw::MainWindow::kHotspotProxyLinkAction,",
                        "Glib::VariantType(urnw::MainWindow::kHotspotProxyLinkTargetType),"));
  UR_EXPECT_TRUE(Before(app, "urnw::MainWindow::kHotspotProxyLinkAction,",
                        "window->OpenHotspotProxyLink(target);"));
  UR_EXPECT_TRUE(Contains(ReadCode("MainWindow.hpp"),
                          "kHotspotProxyLinkAction = \"hotspot-proxy-link\";"));
  UR_EXPECT_TRUE(Contains(ReadCode("SettingsPage.hpp"),
                          "void OpenHotspotProxySheet() { ShowHotspotProxySheet(); }"));
  // the sheet marks the controller's focus
  const std::string sheet = ReadCode("HotspotProxySheet.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void HotspotProxySheet::UpdateDeviceRow("),
                          "view.marker->set_opacity(row.focused ? 1.0 : 0.0);"));
}

// The focus is the controller's, one rule for every app (owner, 2026-12-08:
// "Fix now, through the SDK"): the sdk's ProxyViewController clears it when
// the showing that showed it ends, and the sheet's controller closes with the
// sheet. The sheet cleared the controller's focus on its first draw and kept
// its own copy for the showing; android cleared it as its screen hid or the
// device's sheet opened, and apple 4 s after it showed.
UR_TEST(HotspotProxyFocusIsTheControllers) {
  const std::string sheet = ReadCode("HotspotProxySheet.cpp");
  const std::string render = FunctionBody(sheet, "void HotspotProxySheet::RenderDevices() {");
  UR_EXPECT_TRUE(Contains(render, "reading_.devices ? reading_.devices->focusDeviceId : std::string()"));
  UR_EXPECT_TRUE(Contains(render, "focusDeviceId, canOpenNotificationSettings_);"));
  // no copy of its own, and no clear of the controller's
  UR_EXPECT_FALSE(Contains(sheet, "focusDeviceId_"));
  UR_EXPECT_FALSE(Contains(ReadCode("HotspotProxySheet.hpp"), "focusDeviceId_"));
  UR_EXPECT_FALSE(Contains(sheet, "ClearHotspotProxyFocus"));
  const std::string host = ReadCode("SdkHost.cpp");
  UR_EXPECT_FALSE(Contains(host, "ClearHotspotProxyFocus"));
  UR_EXPECT_FALSE(Contains(host, "setFocusDeviceId("));
  // the focus the sheet draws is the controller's, read with the devices
  UR_EXPECT_TRUE(Contains(host, "devices.focusDeviceId = controller.getFocusDeviceId();"));
}

UR_TEST(HotspotProxySystemNotificationsAreReportedToTheController) {
  const std::string sheet = ReadCode("HotspotProxySheet.cpp");
  // as the sheet opens, after its controller's open, and each time it is in front again
  UR_EXPECT_TRUE(Before(FunctionBody(sheet, "void HotspotProxySheet::OnShown() {"),
                        "host_.SetHotspotProxyDevicesShown(true);", "ReportSystemNotifications();"));
  UR_EXPECT_TRUE(Before(sheet, "property_is_active().signal_changed().connect(",
                        "if (is_active()) ReportSystemNotifications();"));
  const std::string report = FunctionBody(sheet, "void HotspotProxySheet::ReportSystemNotifications() {");
  UR_EXPECT_TRUE(Before(report, "ReadGnomeAppNotifications()", "AskNotificationServer("));
  UR_EXPECT_TRUE(Contains(report, "host_.SetHotspotProxySystemNotificationsAllowed(\n        "
                                  "desktop_notifications::Allowed(answers, gnomeApp));"));
  UR_EXPECT_TRUE(Contains(report, "if (!*alive) return;"));
  // a server: the desktop's own, owned or started by the bus, or the portal in a sandbox
  const std::string ask = FunctionBody(sheet, "void AskNotificationServer(std::function<void(bool)> done) {");
  UR_EXPECT_TRUE(Contains(ask, "sandboxed ? desktop_notifications::kPortalName"));
  UR_EXPECT_TRUE(Before(ask, "\"NameHasOwner\"", "\"ListActivatableNames\""));
  // GNOME's switch, only on GNOME and with its schema looked up first
  const std::string read = FunctionBody(sheet, "desktop_notifications::State ReadGnomeAppNotifications() {");
  UR_EXPECT_TRUE(Before(read, "desktop_notifications::IsGnome(currentDesktop)", "g_settings_schema_source_lookup("));
  UR_EXPECT_TRUE(Before(read, "if (schema == nullptr) return State::Unknown;",
                        "g_settings_new_full(schema, nullptr, path.c_str())"));
  UR_EXPECT_FALSE(Contains(read, "g_settings_new("));
  // the line and the button from the screen, which reads the controller
  const std::string render = FunctionBody(sheet, "void HotspotProxySheet::RenderDevices() {");
  UR_EXPECT_TRUE(Contains(render, "notifyBlocked_->set_visible(screen.notificationsBlockedShown);"));
  UR_EXPECT_TRUE(Contains(render, "notificationSettings_->set_visible(screen.notificationSettingsShown);"));
  UR_EXPECT_TRUE(Contains(sheet, "notificationSettings_->signal_clicked().connect([] { OpenNotificationSettings(); });"));
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void OpenNotificationSettings() {"),
                          "desktop_notifications::kGnomeSettingsCommand"));
  UR_EXPECT_TRUE(Contains(report, "desktop_notifications::CanOpenSettings("));
}

UR_TEST(HotspotProxyDevicesStringsAreTheStores) {
  // every string of the devices, where it shows; the catalog test holds each
  // lookup's English to po/
  const std::string sheet = ReadCode("HotspotProxySheet.cpp");
  for (const char* lookup : {
           "T_(\"hotspot_proxy_connected_devices\", \"Connected devices\")",
           "T_(\"hotspot_proxy_no_devices\", \"No devices connected\")",
           "T_(\"hotspot_proxy_device_count_full\", \"{0} of {1} devices\")",
           "T_(\"hotspot_proxy_data_usage\", \"Data usage\")",
           "T_(\"hotspot_proxy_blocked_devices\", \"Blocked devices\")",
           "T_(\"hotspot_proxy_disconnect\", \"Disconnect\")",
           "T_(\"hotspot_proxy_allow\", \"Allow\")",
           "T_(\"hotspot_proxy_rename_device\", \"Rename\")",
           "T_(\"hotspot_proxy_notify_on_join\", \"Notify when a device joins\")",
           "T_(\"hotspot_proxy_open_notification_settings\", \"Open Settings\")",
       }) {
    UR_EXPECT_TRUE_MSG(lookup, Contains(sheet, lookup));
  }
  UR_EXPECT_TRUE(Contains(sheet, "T_(\"hotspot_proxy_disconnect_confirm\",\n"));
  UR_EXPECT_TRUE(Contains(sheet, "\"Disconnect {}? It can't reconnect until you allow it.\")"));
  UR_EXPECT_TRUE(Contains(sheet, "T_(\"hotspot_proxy_blocked_note\",\n"));
  UR_EXPECT_TRUE(Contains(sheet, "T_(\"hotspot_proxy_notify_on_join_help\",\n"));
  UR_EXPECT_TRUE(Contains(sheet, "T_(\"hotspot_proxy_notifications_blocked\",\n"));
  // the connected time in the provider rows' words
  for (const char* key : {"provider_connected_duration_seconds",
                          "provider_connected_duration_minutes",
                          "provider_connected_duration_hours"}) {
    UR_EXPECT_TRUE_MSG(key, Contains(sheet, std::string("T_(\"") + key + "\""));
  }
}
