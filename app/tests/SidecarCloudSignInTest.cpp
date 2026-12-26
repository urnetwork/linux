// A cloud's sign-in that ended in the middle, or that was to another account
// (sidecar/bot/compute/): each says so in its own words, and each has the same way out. The
// pages need GTK and the SDK, so they are read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace wiring = urnw::testing::wiring;

UR_TEST(SidecarCloudSignIn_EachRefusalHasItsWords) {
  const std::string words =
      wiring::FunctionBody(wiring::ReadCode("sidecar/bot/compute/CloudWords.cpp"),
                           "std::string CloudErrorWords(");
  UR_EXPECT_TRUE(
      wiring::Before(words, "SidecarCloudErrorSignInEnded", "\"cloud_error_sign_in_ended\""));
  UR_EXPECT_TRUE(
      wiring::Before(words, "SidecarCloudErrorOtherAccount", "\"cloud_error_other_account\""));
}

UR_TEST(SidecarCloudSignIn_AnUnfinishedMachineOffersIt) {
  const std::string draw =
      wiring::FunctionBody(wiring::ReadCode("sidecar/bot/compute/CloudMachinesScreen.cpp"),
                           "void CloudMachinesScreen::DrawUnfinished(");
  UR_EXPECT_TRUE(wiring::Before(draw, "refused == urnet::SidecarCloudErrorSignInEnded",
                                "const bool signsIn ="));
  UR_EXPECT_TRUE(wiring::Before(draw, "refused == urnet::SidecarCloudErrorOtherAccount",
                                "const bool signsIn ="));
  UR_EXPECT_TRUE(wiring::Contains(draw, "(snapshot->needs_sign_in || shutOut || ended)"));
  // and its words stay: they say that nothing was lost
  UR_EXPECT_TRUE(wiring::Contains(draw, "open && !shutOut ? NoticeWords("));
}

UR_TEST(SidecarCloudSignIn_AFailedMakingSignsInFirst) {
  const std::string page = wiring::ReadCode("sidecar/bot/compute/CloudSetupScreen.cpp");
  const std::string foot = wiring::FunctionBody(page, "void CloudSetupScreen::DrawFoot(");
  // by the snapshot's word and never by the code, and the same call
  UR_EXPECT_TRUE(wiring::Before(foot, "if (snapshot->can_try_again)", "snapshot->signs_in_first ?"));
  UR_EXPECT_TRUE(wiring::Before(foot, "snapshot->signs_in_first ?", "c.tryAgain()"));
  UR_EXPECT_FALSE(wiring::Contains(page, "SidecarCloudErrorSignInEnded"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.tryAgain()"));
  // while the browser's page is open its cancel is the one act
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.cancelSignIn()"));
  UR_EXPECT_TRUE(wiring::Before(foot, "step == urnet::SidecarCloudSetupMaking) &&",
                                "c.cancelSignIn()"));
  UR_EXPECT_TRUE(wiring::Before(foot, "c.cancelSignIn()", "c.deleteMade()"));
}
