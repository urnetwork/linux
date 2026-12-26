// Leaving the Team (TM1): it is sent once and only as the controller allows it. What follows
// ends the sign-in it was confirmed in, and nothing else: this computer keeps all it has.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string BodyOf(const std::string& code, const std::string& start) {
  const size_t at = code.find(start);
  UR_EXPECT_TRUE(at != std::string::npos);
  return at == std::string::npos ? std::string() : code.substr(at, code.find("\n}\n", at) - at);
}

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

UR_TEST(SidecarTeamLeave_EndsItsOwnSignInAndErasesNothing) {
  const std::string body = BodyOf(wiring::ReadCode("MainWindow.cpp"),
                                  "MainWindow::LeaveTeam(const std::string& team) {");
  // another network, or a sign-in made since, stays as it is
  UR_EXPECT_TRUE(wiring::Contains(body, "leftId != networkId"));
  UR_EXPECT_TRUE(wiring::Contains(body, "host_.LogoutIfStill(signIn);"));
  UR_EXPECT_TRUE(!wiring::Contains(body, "host_.Logout("));
  for (const char* erases : {"erase", "Erase", "Forget", "on_deletion", "KeepDeletedNetwork"})
    UR_EXPECT_TRUE(!wiring::Contains(body, erases));
  // the sdk calls from its own thread
  UR_EXPECT_TRUE(wiring::Contains(body, "PostToMain([left, leftId] { left(leftId); })"));
}

UR_TEST(SidecarTeamLeave_SaysWhyTheSignInPageShows) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  // the server may have ended the sign-in before the answer came
  UR_EXPECT_TRUE(wiring::Contains(window, "} else if (!signedIn_) {\n      SetLoginNotice(told);"));
  // over what the server's own sign-out says, and never after another sign-in
  const std::string state = BodyOf(window, "void MainWindow::ApplyAuthState(bool loggedIn) {");
  const size_t dropped = state.find("leftTeam_.clear();");
  const size_t server = state.find("signInNotice_.Take()");
  const size_t left = state.find("std::exchange(leftTeam_, {})");
  UR_EXPECT_TRUE(dropped < server && server < left && left != std::string::npos);
}
