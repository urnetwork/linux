// The tray menu's rows (TrayNetworkMenu.hpp): the sdk's order and labels,
// stable ids while a row stays the same, copies only of shown rows, and the
// menu's settings. TrayMenuSniSmoke.py runs the same rows through Tray.cpp's
// dbusmenu over D-Bus.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "TrayNetworkMenu.hpp"

namespace {

using namespace urnw::tray_network_menu;

Snapshot Devices() {
  Snapshot snapshot;
  snapshot.state = State::Ready;
  snapshot.thisDevice = Device{"self", "this_device", "Linux", true, "self-address"};
  snapshot.peers = {
      {"peer-1", "Z", "Windows", true, "peer-1-address"},
      {"peer-2", "A", "", true, "peer-2-address"},
      {"peer-3", "Offline_device", "macOS", false, "peer_3-address"},
  };
  snapshot.overflow = 20;
  return snapshot;
}

}  // namespace

UR_TEST(TrayNetworkMenu_PreservesSdkOrderAndCopiesPresentedAddresses) {
  Rows rows;
  UR_EXPECT_TRUE(rows.Set(Devices()));
  UR_EXPECT_TRUE(rows.thisDevice()->label == "this_device — Linux");
  UR_EXPECT_EQ(3u, rows.peers().size());
  UR_EXPECT_TRUE(rows.peers()[0].label == "Z — Windows");
  UR_EXPECT_TRUE(rows.peers()[1].label == "A");
  const auto& offline = rows.peers()[2];
  const int offlineId = offline.id;
  UR_EXPECT_FALSE(offline.online);
  UR_EXPECT_TRUE(EscapeMnemonics(offline.label) == "Offline__device — macOS");
  UR_EXPECT_EQ(20, rows.overflow());
  UR_EXPECT_FALSE(rows.CopyText(offlineId).has_value());
  rows.NoteDisplayed(rows.thisDevice()->id);
  rows.NoteDisplayed(offlineId);
  UR_EXPECT_TRUE(rows.CopyText(rows.thisDevice()->id) == "self-address");
  UR_EXPECT_TRUE(rows.CopyText(offlineId) == "peer_3-address");
  UR_EXPECT_FALSE(rows.Set(Devices()));
  UR_EXPECT_TRUE(rows.CopyText(offlineId) == "peer_3-address");
}

UR_TEST(TrayNetworkMenu_FlattensDisplayedFieldsAndPreservesExactCopyText) {
  Rows rows;
  auto snapshot = Devices();
  const std::string originalAddress = u8"raw_\r\n\taddress\u2028\u2029";
  snapshot.thisDevice->name = u8"Desk_\tNorth\r\nFloor\u2028Two\u2029HQ";
  snapshot.thisDevice->platform = "Linux\rWorkstation";
  snapshot.thisDevice->copyText = originalAddress;
  snapshot.peers[0].name = u8"訪問_\nRoom";
  snapshot.peers[0].platform = "macOS\xC2\x85" "Next\vLine\fHere";
  UR_EXPECT_TRUE(rows.Set(snapshot));
  const auto& own = *rows.thisDevice();
  UR_EXPECT_TRUE(own.label == "Desk_ North Floor Two HQ — Linux Workstation");
  UR_EXPECT_TRUE(EscapeMnemonics(own.label) == "Desk__ North Floor Two HQ — Linux Workstation");
  UR_EXPECT_TRUE(rows.peers()[0].label == u8"訪問_ Room — macOS Next Line Here");
  const int id = own.id;
  rows.NoteDisplayed(id);
  UR_EXPECT_TRUE(rows.CopyText(id) == originalAddress);

  snapshot.thisDevice->name = "Desk_ North Floor Two HQ";
  snapshot.thisDevice->platform = "Linux Workstation";
  UR_EXPECT_FALSE(rows.Set(snapshot));
  UR_EXPECT_EQ(id, rows.thisDevice()->id);
  UR_EXPECT_TRUE(rows.CopyText(id) == originalAddress);
}

UR_TEST(TrayNetworkMenu_PeerUpdatesDoNotChangeTheRootLayout) {
  Rows rows;
  auto snapshot = Devices();
  const auto first = rows.Set(snapshot);
  UR_EXPECT_TRUE(first.root && first.devices);

  const int ownId = rows.thisDevice()->id;
  rows.NoteDisplayed(ownId);
  snapshot.peers[0].name = "Another name";
  ++snapshot.overflow;
  const auto changedPeers = rows.Set(snapshot);
  UR_EXPECT_FALSE(changedPeers.root);
  UR_EXPECT_TRUE(changedPeers.devices);
  UR_EXPECT_TRUE(rows.CopyText(ownId) == "self-address");

  snapshot.thisDevice.reset();
  const auto noThisDevice = rows.Set(snapshot);
  UR_EXPECT_TRUE(noThisDevice.root);
  UR_EXPECT_FALSE(noThisDevice.devices);
  UR_EXPECT_TRUE(rows.state() == State::Ready);
  UR_EXPECT_FALSE(rows.thisDevice().has_value());
  UR_EXPECT_FALSE(rows.CopyText(ownId).has_value());
}

UR_TEST(TrayNetworkMenu_StableRowsKeepFocusAndChangedAddressesNeedNewIds) {
  Rows rows;
  auto snapshot = Devices();
  rows.Set(snapshot);
  const int surviving = rows.peers()[0].id;
  const int changed = rows.peers()[1].id;
  rows.NoteDisplayed(surviving);
  rows.NoteDisplayed(changed);
  std::swap(snapshot.peers[0], snapshot.peers[1]);
  snapshot.peers[0].copyText = "updated-address";
  UR_EXPECT_TRUE(rows.Set(snapshot));
  UR_EXPECT_EQ(surviving, rows.peers()[1].id);
  UR_EXPECT_TRUE(rows.CopyText(surviving) == "peer-1-address");
  UR_EXPECT_FALSE(rows.CopyText(changed).has_value());
  const int updated = rows.peers()[0].id;
  UR_EXPECT_FALSE(rows.CopyText(updated).has_value());
  rows.NoteDisplayed(updated);
  UR_EXPECT_TRUE(rows.CopyText(updated) == "updated-address");

  snapshot.peers[0].name = "Renamed";
  UR_EXPECT_TRUE(rows.Set(snapshot));
  UR_EXPECT_FALSE(rows.CopyText(updated).has_value());
}

UR_TEST(TrayNetworkMenu_ErrorsAndClosingRetireExposedRows) {
  auto snapshot = Devices();
  Rows rows;
  rows.Set(snapshot);
  const int old = rows.thisDevice()->id;
  rows.NoteDisplayed(old);
  snapshot.state = State::SignInRequired;
  const auto rejected = rows.Set(snapshot);
  UR_EXPECT_TRUE(rejected.root && rejected.devices);
  UR_EXPECT_TRUE(rows.state() == State::SignInRequired);
  UR_EXPECT_FALSE(rows.thisDevice().has_value());
  UR_EXPECT_TRUE(rows.peers().empty());
  UR_EXPECT_FALSE(rows.CopyText(old).has_value());
  snapshot.state = State::Failed;
  const auto failed = rows.Set(snapshot);
  UR_EXPECT_TRUE(failed.root && failed.devices);
  UR_EXPECT_TRUE(rows.state() == State::Failed);

  rows.Set(Devices());
  const int next = rows.thisDevice()->id;
  UR_EXPECT_TRUE(next != old);
  rows.NoteDisplayed(next);
  rows.Clear();
  rows.Set(Devices());
  UR_EXPECT_FALSE(rows.CopyText(next).has_value());
  UR_EXPECT_TRUE(rows.thisDevice()->id != next);
}

// An opening lasts as long as the sdk's own (OpenMaxDuration, 10 minutes), a
// closed menu takes a click for a moment only, and the controller is tried
// again soon while a command holds the Api; each instance is its own.
UR_TEST(TrayNetworkMenu_DefaultSettingsMatchTheSdkOpening) {
  const Settings settings = DefaultSettings();
  UR_EXPECT_EQ(10 * 60 * 1000, settings.openMs);
  UR_EXPECT_TRUE(0 < settings.closedClickMs && settings.closedClickMs < 1000);
  UR_EXPECT_TRUE(0 < settings.controllerRetryMs && settings.controllerRetryMs < 1000);
  Settings changed = DefaultSettings();
  changed.openMs = 1;
  UR_EXPECT_EQ(1, changed.openMs);
  UR_EXPECT_EQ(10 * 60 * 1000, DefaultSettings().openMs);
}
