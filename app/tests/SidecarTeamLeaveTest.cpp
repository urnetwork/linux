// Leaving the Team (TM1): it is sent once and only as the controller allows it. What follows is
// the sdk's host's (SidecarHostTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

}  // namespace

UR_TEST(SidecarTeamLeave_TheControllerSaysWhetherTheyMayGo) {
  const std::string sheet = wiring::ReadCode("sidecar/account/TeamLeave.cpp");
  UR_EXPECT_TRUE(wiring::Contains(sheet, "asks && snapshot->can_confirm"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "face.act->approves = asks;"));
  const std::string page = wiring::ReadCode("sidecar/account/TeamScreen.cpp");
  UR_EXPECT_TRUE(wiring::CountOf(page, "c.confirm(") == 1);
  UR_EXPECT_TRUE(wiring::CountOf(page, "openTeamLeaveViewController(") == 1);
  // the press opens the sheet and sends nothing
  UR_EXPECT_TRUE(wiring::Contains(page, "AskKeyAtRisk([this, team] { OpenLeaving(team); });"));
}
