// What an invitation to a Team is for stands on its page before the person joins: the Team,
// their role, who asked and until when, and that the name is another's since lately.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/account/TeamJoinScreen.cpp"); }

}  // namespace

UR_TEST(SidecarTeamInvitation_SaysWhatItIsForBeforeJoining) {
  const std::string drawn = wiring::FunctionBody(
      Page(),
      "void DrawInvitation(const std::optional<urnet::SidecarTeamInvitation>& invitation)");
  UR_EXPECT_TRUE(wiring::Before(drawn, "keys = {\"to\"};", "keys.push_back(\"changed\");"));
  UR_EXPECT_TRUE(wiring::Before(drawn, "keys.push_back(\"changed\");",
                                "keys.push_back(\"role\");"));
  UR_EXPECT_TRUE(wiring::Contains(drawn, "TeamRole(invitation->role_id)"));
  UR_EXPECT_TRUE(wiring::Contains(drawn, "invitation->inviter_email"));
  UR_EXPECT_TRUE(wiring::Contains(drawn, "invitation->expires_millis"));
}

UR_TEST(SidecarTeamInvitation_ThatEndsSaysWhy) {
  const std::string refused = wiring::FunctionBody(
      wiring::ReadCode("sidecar/account/TeamWords.cpp"),
      "std::string InvitationRefusal(const std::string& errorId)");
  for (const char* id : {"Invalid", "Expired", "OtherEmail", "InviterSignIn", "AlreadyMember",
                         "KeysUsed"})
    UR_EXPECT_TRUE(
        wiring::Contains(refused, "urnet::SidecarTeamErrorInvite" + std::string(id)));
  // the link itself is shown nowhere and logged nowhere
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(Page(), "g_warning("));
}
