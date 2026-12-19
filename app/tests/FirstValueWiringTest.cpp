// A page opened while nothing is changing shows what is there, and a page that
// has not read a setting yet does not save it. The sdk tells the providers,
// peers and contracts only when they change, so a surface cannot count on a
// second event to bring what its first one missed: the events held back while
// a command runs are replayed to every page that reads them, and what opened
// meanwhile reads again.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <optional>
#include <string>

#include "MainRead.hpp"
#include "WiringSource.hpp"

namespace {

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

std::string Settled() {
  return FunctionBody(ReadCode("MainWindow.cpp"),
                      "void MainWindow::OnCommandsSettled(const ConnectReading& reading)");
}

// Showing the window opens the controllers on the command queue, and the peers
// controller tells its first list then: the window holds the event back, and
// the Network page never heard it.
UR_TEST(FirstValueWiring_TheNetworkPageHearsTheEventsHeldBack) {
  const std::string settled = Settled();
  UR_EXPECT_TRUE(Contains(settled, "networkPage_->OnPeersEvent();"));
  UR_EXPECT_TRUE(Before(settled, "if (drawerEventsOwed_) {", "networkPage_->OnLocationsEvent();"));
}

// A surface opened while a command runs draws the main loop's last readings,
// and no event is owed for those. Each of these draws only a difference, so
// they read again whenever the queue settles.
UR_TEST(FirstValueWiring_WhatOpenedWhileTheQueueWasBusyReadsAgain) {
  const std::string settled = Settled();
  for (const char* read : {"networkPage_->OnPeersEvent();", "providerLocationsSheet_->Refresh();",
                           "settingsPage_->OnProviderIdentitiesEvent();",
                           "settingsPage_->OnHotspotProxyEvent();",
                           "earningsPage_->OnCommandsSettled();"}) {
    UR_EXPECT_TRUE_MSG(read, Before(settled, read, "if (drawerEventsOwed_) {"));
  }
}

// Asking for a location query is a command itself, so the reads after it in the
// Network page and the chooser always answered the last readings, and the
// controller says nothing for a query it already holds: both opened on an
// older list, or on none, until the list next changed.
UR_TEST(FirstValueWiring_TheLocationsAreReadAgainAfterTheirQuery) {
  const std::string filter =
      FunctionBody(ReadCode("SdkHost.cpp"), "void SdkHost::FilterLocations(const std::string& query)");
  UR_EXPECT_TRUE(Before(filter, "RunWantedLocationFilterLocked();",
                        "EmitDrawerEvent(DrawerEvent::Locations);"));
  UR_EXPECT_TRUE(Before(filter, "RunWantedLocationFilterLocked();",
                        "EmitDrawerEvent(DrawerEvent::Peers);"));
}

// The points board was promised a replay it did not get: a leaderboard opened
// during a connect stayed as it was.
UR_TEST(FirstValueWiring_ThePointsBoardOpensOnceTheQueueSettles) {
  const std::string page = ReadCode("EarningsPage.cpp");
  UR_EXPECT_TRUE(Before(FunctionBody(page, "void EarningsPage::EnsurePointsBoard()"),
                        "pointsBoardOwed_ = host_.CommandsBusy();", "host_.IsLoggedIn()"));
  UR_EXPECT_TRUE(Before(FunctionBody(page, "void EarningsPage::OnCommandsSettled()"),
                        "if (pointsBoardOwed_ &&", "EnsurePointsBoard();"));
}

// The provide line's client count is the peers' count, read with the stats.
UR_TEST(FirstValueWiring_ThePeersPublishTheStatsThatCountThem) {
  const std::string drawer =
      FunctionBody(ReadCode("SdkHost.cpp"), "void SdkHost::SubscribeDrawer()");
  const size_t listener = drawer.find("peerVc_->addPeersListener(");
  UR_EXPECT_TRUE(listener != std::string::npos);
  if (listener == std::string::npos) return;
  const std::string body = FunctionBody(drawer.substr(listener), "addPeersListener(");
  UR_EXPECT_TRUE(Before(body, "PublishStats();", "EmitDrawerEvent(DrawerEvent::Peers);"));
}

// A DeviceRemote answers no sharing limits before its first sync, and a choice
// in one picker writes both: the section hides until the sync, whose end tells
// the page, since the status the sync tells comes before it.
UR_TEST(FirstValueWiring_TheSharingLimitsWaitForTheFirstSync) {
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string get =
      FunctionBody(host, "std::optional<urnet::ProvideShareLimits> SdkHost::GetProvideShareLimits()");
  UR_EXPECT_TRUE(Before(get, "if (!deviceSynced_.load()) return std::nullopt;",
                        "device_->getProvideShareLimits()"));
  UR_EXPECT_TRUE(Before(host, "deviceSynced_.store(false);",
                        "device_ = urnet::newDeviceRemoteWithDefaults("));
  UR_EXPECT_TRUE(Before(host, "if (deviceSynced_.exchange(true)) return;",
                        "if (connected) noteSynced();"));
  const std::string note = FunctionBody(host, "const auto noteSynced = [this, rpcGeneration]");
  UR_EXPECT_TRUE(Before(note, "if (deviceSynced_.exchange(true)) return;",
                        "EmitDrawerEvent(DrawerEvent::ProvideShareStatus);"));
}

// What the main loop was never given is not a reading, though it answers as
// one: an unread profile and a profile the user never set are both none.
UR_TEST(FirstValue_AnUnreadValueIsToldFromAReadOne) {
  using Profile = std::optional<int>;
  urnw::main_read::Snapshots snapshots;
  UR_EXPECT_FALSE(snapshots.Get<Profile>("profile", 1).has_value());
  UR_EXPECT_FALSE(snapshots.Has("profile", 1));
  snapshots.Keep<Profile>("profile", 1, Profile{});
  UR_EXPECT_FALSE(snapshots.Get<Profile>("profile", 1).has_value());
  UR_EXPECT_TRUE(snapshots.Has("profile", 1));
  // the next sign-in has read nothing yet, and the last one has no say
  UR_EXPECT_FALSE(snapshots.Has("profile", 2));
  UR_EXPECT_FALSE(snapshots.Has("profile", 1));
}

// The four connect options are saved as one profile, so a change of one before
// the profile was read saved the defaults of the others.
UR_TEST(FirstValueWiring_TheConnectOptionsAreNotSavedBeforeTheyAreRead) {
  const std::string page = ReadCode("ConnectPage.cpp");
  const std::string seed = FunctionBody(page, "void ConnectPage::SeedConnectControls()");
  UR_EXPECT_TRUE(Before(seed, "host_.GetPerformanceProfile()",
                        "controlsSeeded_ = host_.PerformanceProfileRead();"));
  UR_EXPECT_TRUE(Before(seed, "SetConnectOptionsSensitive(controlsSeeded_);",
                        "if (!controlsSeeded_) return;"));
  UR_EXPECT_TRUE(Before(FunctionBody(page, "void ConnectPage::PushPerformanceProfile()"),
                        "if (!controlsSeeded_) return;", "host_.SetConnectOptions("));
  // the page's clock reads again until one lands, also when there is none to find
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void ConnectPage::RefreshFeeds(bool force)"),
                          "if (force || !controlsSeeded_ || sig != profileSig_) {"));
}

}  // namespace
