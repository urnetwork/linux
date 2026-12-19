// Settings' two feed slots are fed. SettingsPage::OnProviderIdentitiesEvent and
// OnRouteLocalEvent had no caller: an open Provider Identities sheet never
// followed the providers, and the identicons of its first opening never
// arrived (the controller renders them after the first ask and says so with
// DrawerEvent::ProviderIdentities), nor did the kill switch row follow a
// change made from the tray.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

namespace {

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(SettingsFeedWiring_TheWindowForwardsTheIdentitiesAndTheKillSwitch) {
  const std::string window = ReadCode("MainWindow.cpp");
  const std::string events =
      FunctionBody(window, "host_.SetDrawerEventHandler([this](DrawerEvent event)");
  UR_EXPECT_TRUE(Before(events, "if (event == DrawerEvent::ProviderIdentities) {",
                        "settingsPage_->OnProviderIdentitiesEvent();"));
  UR_EXPECT_TRUE(Before(events, "event == DrawerEvent::RouteLocal) {",
                        "settingsPage_->OnRouteLocalEvent();"));
  // ...and the events held back while commands were outstanding; the sheet, also
  // one opened meanwhile, with no event owed
  const std::string settled =
      FunctionBody(window, "void MainWindow::OnCommandsSettled(const ConnectReading& reading)");
  UR_EXPECT_TRUE(Contains(settled, "settingsPage_->OnProviderIdentitiesEvent();"));
  UR_EXPECT_TRUE(Before(settled, "if (drawerEventsOwed_) {",
                        "settingsPage_->OnRouteLocalEvent();"));
}

// Each slot redraws only what is open, and the kill switch row under its guard.
UR_TEST(SettingsFeedWiring_TheSlotsRedrawWhatShows) {
  const std::string page = ReadCode("SettingsPage.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void SettingsPage::OnProviderIdentitiesEvent()"),
                          "identitiesSheet_->get_visible()) identitiesSheet_->Refresh();"));
  const std::string routeLocal = FunctionBody(page, "void SettingsPage::OnRouteLocalEvent()");
  UR_EXPECT_TRUE(Before(routeLocal, "applyingKillSwitch_ = true;", "killSwitch_->set_active("));
  UR_EXPECT_TRUE(Contains(routeLocal, "ApplyKillSwitchState();"));
}

}  // namespace
