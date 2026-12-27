// Deleting the Team (TM1): it is sent once and only as the controller allows it, and what
// follows ends the sign-in it was confirmed in, after this computer's part of the Team went.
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
  UR_EXPECT_TRUE(wiring::Contains(page, "if (!begin || deleting_ == id) return;"));
}

UR_TEST(SidecarTeamDelete_EndsItsOwnSignInAfterTheErase) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const size_t start = window.find("MainWindow::DeleteTeam() {");
  UR_EXPECT_TRUE(start != std::string::npos);
  if (start == std::string::npos) return;
  const std::string body = window.substr(start, window.find("\n}\n", start) - start);
  const size_t signIn = body.find("host_.SignInNow(");
  const size_t sent = body.find("on_deletion_sent()");
  const size_t erase = body.find("on_erase_deleted(signIn, networkId");
  const size_t key = body.find("BittensorKeyForgetNetwork(networkId");
  const size_t out = body.find("host_.LogoutIfStill(signIn)");
  UR_EXPECT_TRUE(signIn < sent && sent < erase && erase < key && key < out);
  UR_EXPECT_TRUE(out != std::string::npos);
  // another network, or a sign-in made since, stays as it is
  UR_EXPECT_TRUE(wiring::Contains(body, "deleted != networkId || !host_.SignsOut(signIn)"));
  UR_EXPECT_TRUE(!wiring::Contains(body, "host_.Logout("));
  // the sdk calls from its own thread
  UR_EXPECT_TRUE(wiring::Contains(body, "PostToMain([gone, deleted] { gone(deleted); })"));
}
