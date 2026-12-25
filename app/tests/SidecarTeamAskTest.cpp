// Asking a Team to let this device in (TM2): the invitation goes from the page that joined to
// the page that asks, past a sign-out, and nowhere else.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "sidecar/account/JoinedInvite.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using urnw::sidecar::account::JoinedInvite;

}  // namespace

UR_TEST(SidecarTeamAsk_TheInvitationIsHeldUntilItIsDropped) {
  JoinedInvite invite;
  UR_EXPECT_TRUE(invite.text().empty());
  invite.Keep("first");
  invite.Keep("second");
  UR_EXPECT_TRUE(invite.text() == "second");
  invite.Drop();
  UR_EXPECT_TRUE(invite.text().empty());
  UR_EXPECT_TRUE(&JoinedInvite::Held() == &JoinedInvite::Held());
}

UR_TEST(SidecarTeamAsk_ASignOutDropsIt) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const size_t signedOut = window.find("arrival_.clear();");
  UR_EXPECT_TRUE(signedOut != std::string::npos);
  UR_EXPECT_TRUE(window.find("JoinedInvite::Held().Drop();", signedOut) != std::string::npos);
  // only a sign-in that went through hands it on
  const size_t ok = window.find("if (arrive) arrival_ = arrive();");
  UR_EXPECT_TRUE(ok != std::string::npos);
  UR_EXPECT_TRUE(window.rfind("if (r.ok) {", ok) != std::string::npos);
}

UR_TEST(SidecarTeamAsk_NoRouteHasTheInvitation) {
  const std::string join = wiring::ReadCode("sidecar/account/TeamJoinScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(join, "return std::vector<Route>{Route{kTeam}, Route{kTeamAsk}};"));
  const std::string ask = wiring::ReadCode("sidecar/account/TeamAskScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(ask, "JoinedInvite::Held().Drop();"));
  UR_EXPECT_TRUE(!wiring::Contains(ask, "argument"));
}
