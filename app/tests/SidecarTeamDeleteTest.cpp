// Deleting the Team (TM1): it is sent once and only as the controller allows it. What follows is
// the sdk's host's (SidecarHostTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

}  // namespace

UR_TEST(SidecarTeamDelete_TheControllerSaysWhetherItMayGo) {
  const std::string sheet = wiring::ReadCode("sidecar/account/TeamDelete.cpp");
  UR_EXPECT_TRUE(wiring::Contains(sheet, "true, deletion->can_confirm};"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "face.act->approves = true;"));
  // the name goes on as it is typed
  UR_EXPECT_TRUE(wiring::Contains(sheet, "LineField::Kind::Exact"));
  UR_EXPECT_TRUE(!wiring::Contains(sheet, "Trim"));
  const std::string page = wiring::ReadCode("sidecar/account/TeamScreen.cpp");
  UR_EXPECT_TRUE(wiring::CountOf(page, "c.confirmDeletion(") == 1);
  UR_EXPECT_TRUE(wiring::Contains(page, "if (deleting_ == id) return;"));
}
