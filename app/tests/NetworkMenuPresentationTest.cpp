// The tray menu's network rows (NetworkMenuPresentation.hpp): this device, the
// Devices submenu and the Listeners submenu, as the windows app's
// NetworkMenuPresentation.h and the apple app's NetworkMenuSection say them.
// What is listed, its order, what a row copies and when the devices are read
// are the sdk's (network_menu_view_controller_test.go).
//
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "NetworkMenuPresentation.hpp"
#include "TestHarness.hpp"

namespace nm = urnw::networkmenu;

namespace {

// The store's English for every key, the count filled in.
nm::Words EnglishWords() {
  nm::Words words;
  words.lookup = [](const nm::Text& text) { return std::string(text.english); };
  words.more = [](int64_t count) { return std::to_string(count) + " more"; };
  return words;
}

std::vector<std::string> Labels(const std::vector<nm::Row>& rows) {
  std::vector<std::string> labels;
  for (const nm::Row& row : rows) labels.push_back(row.kind == nm::RowKind::Separator ? "---" : row.label);
  return labels;
}

nm::Device MakeDevice(const std::string& name, const std::string& platform, bool online) {
  nm::Device device;
  device.name = name;
  device.platform = platform;
  device.online = online;
  device.copyText = "id-" + name;
  return device;
}

}  // namespace

// Signed out, the menu has no network rows and no submenus.
UR_TEST(NetworkMenuPresentation_SignedOutShowsNothing) {
  const nm::Menu menu = nm::MenuOf(nm::Snapshot{}, EnglishWords());
  UR_EXPECT_FALSE(menu.active);
  UR_EXPECT_TRUE(menu.top.empty() && menu.devices.empty() && !menu.showsListeners);
}

// This device's header and row, then the Devices submenu: online devices,
// then Offline and the offline ones, then how many more; each row copies.
UR_TEST(NetworkMenuPresentation_ThisDeviceAndPeers) {
  nm::Snapshot snapshot;
  snapshot.active = true;
  snapshot.loaded = true;
  snapshot.hasThisDevice = true;
  snapshot.thisDevice = MakeDevice("Desk", "Linux", true);
  snapshot.peers = {MakeDevice("Laptop", "macOS", true), MakeDevice("Phone", "", true),
                    MakeDevice("Tablet", "iPadOS", false)};
  snapshot.peerOverflowCount = 3;
  const nm::Menu menu = nm::MenuOf(snapshot, EnglishWords());

  UR_EXPECT_TRUE(menu.active);
  UR_EXPECT_TRUE(Labels(menu.top) == std::vector<std::string>({"This device", "Desk — Linux"}));
  UR_EXPECT_TRUE(menu.top[1].kind == nm::RowKind::Copy && menu.top[1].copyText == "id-Desk");
  UR_EXPECT_TRUE(menu.devicesTitle == "Devices");
  UR_EXPECT_TRUE(Labels(menu.devices) ==
                 std::vector<std::string>({"Laptop — macOS", "Phone", "---", "Offline",
                                           "Tablet — iPadOS", "---", "3 more"}));
  UR_EXPECT_TRUE(menu.devices[0].kind == nm::RowKind::Copy && menu.devices[0].copyText == "id-Laptop");
  UR_EXPECT_TRUE(menu.devices[3].kind == nm::RowKind::Label);
  UR_EXPECT_FALSE(menu.showsListeners);
}

// Before the first read the Devices submenu says Loading, or why it has no
// list; once read with no other device, None.
UR_TEST(NetworkMenuPresentation_DevicesStates) {
  nm::Snapshot snapshot;
  snapshot.active = true;
  UR_EXPECT_TRUE(Labels(nm::MenuOf(snapshot, EnglishWords()).devices) ==
                 std::vector<std::string>({"Loading..."}));
  snapshot.errorId = nm::kErrorSignInRequired;
  UR_EXPECT_TRUE(Labels(nm::MenuOf(snapshot, EnglishWords()).devices) ==
                 std::vector<std::string>({"Sign in again to manage devices."}));
  snapshot.errorId = "load_failed";
  UR_EXPECT_TRUE(Labels(nm::MenuOf(snapshot, EnglishWords()).devices) ==
                 std::vector<std::string>({"Couldn't load your devices."}));
  snapshot.loaded = true;
  UR_EXPECT_TRUE(Labels(nm::MenuOf(snapshot, EnglishWords()).devices) ==
                 std::vector<std::string>({"None"}));
  UR_EXPECT_TRUE(nm::MenuOf(snapshot, EnglishWords()).top.empty());
}

// Until the person acknowledges listeners:publish, and when the list can't be
// read, the Listeners submenu is Review in app, which opens the window, never
// an empty list.
UR_TEST(NetworkMenuPresentation_ListenersReviewInApp) {
  nm::Snapshot snapshot;
  snapshot.active = true;
  snapshot.loaded = true;
  snapshot.listenersState = nm::kListenersReviewInApp;
  nm::Menu menu = nm::MenuOf(snapshot, EnglishWords());
  UR_EXPECT_TRUE(menu.showsListeners && menu.listenersTitle == "Listeners");
  UR_EXPECT_TRUE(Labels(menu.listeners) == std::vector<std::string>({"Review in app"}));
  UR_EXPECT_TRUE(menu.listeners[0].kind == nm::RowKind::OpenApp);
  snapshot.listenersState = nm::kListenersFailed;
  UR_EXPECT_TRUE(Labels(nm::MenuOf(snapshot, EnglishWords()).listeners) ==
                 std::vector<std::string>({"Review in app"}));
  snapshot.listenersState = nm::kListenersLoading;
  UR_EXPECT_TRUE(Labels(nm::MenuOf(snapshot, EnglishWords()).listeners) ==
                 std::vector<std::string>({"Loading..."}));
}

// Each device's header and its entries, a badge with the rule a blocked one
// names, this desktop's unconfirmed list as Review in app.
UR_TEST(NetworkMenuPresentation_ListenersShown) {
  nm::Snapshot snapshot;
  snapshot.active = true;
  snapshot.loaded = true;
  snapshot.listenersState = nm::kListenersShown;
  nm::ListenerGroup self;
  self.deviceName = "desk";
  self.thisDevice = true;
  self.reviewInApp = true;
  nm::ListenerGroup phone;
  phone.deviceName = "phone";
  phone.badge = nm::kBadgeWaiting;
  nm::ListenerGroup laptop;
  laptop.deviceName = "laptop";
  nm::ListenerEntry postgres;
  postgres.address = "192.0.2.20:5432";
  postgres.description = "postgres";
  postgres.badge = "reachable";
  postgres.copyText = "192.0.2.20:5432";
  nm::ListenerEntry ssh;
  ssh.address = "198.51.100.7:22";
  ssh.badge = nm::kBadgeBlocked;
  ssh.rule = "grant ssh-admins";
  ssh.copyText = "198.51.100.7:22";
  laptop.entries = {postgres, ssh};
  snapshot.listenerGroups = {self, phone, laptop};
  snapshot.listenerOverflowCount = 1;
  const nm::Menu menu = nm::MenuOf(snapshot, EnglishWords());

  UR_EXPECT_TRUE(Labels(menu.listeners) ==
                 std::vector<std::string>({"This device", "Review in app", "---", "phone · Waiting", "---",
                                           "laptop", "192.0.2.20:5432 (postgres)",
                                           "198.51.100.7:22 · Blocked · grant ssh-admins", "---",
                                           "1 more"}));
  UR_EXPECT_TRUE(menu.listeners[1].kind == nm::RowKind::OpenApp);
  UR_EXPECT_TRUE(menu.listeners[6].kind == nm::RowKind::Copy &&
                 menu.listeners[6].copyText == "192.0.2.20:5432");
  UR_EXPECT_TRUE(menu.listeners[5].kind == nm::RowKind::Label);

  snapshot.listenerGroups.clear();
  snapshot.listenerOverflowCount = 0;
  UR_EXPECT_TRUE(Labels(nm::MenuOf(snapshot, EnglishWords()).listeners) ==
                 std::vector<std::string>({"None"}));
}
