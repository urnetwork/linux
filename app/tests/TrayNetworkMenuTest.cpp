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
  UR_EXPECT_TRUE(rows.Set(snapshot));
  UR_EXPECT_TRUE(rows.state() == State::SignInRequired);
  UR_EXPECT_FALSE(rows.thisDevice().has_value());
  UR_EXPECT_TRUE(rows.peers().empty());
  UR_EXPECT_FALSE(rows.CopyText(old).has_value());
  snapshot.state = State::Failed;
  UR_EXPECT_TRUE(rows.Set(snapshot));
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
