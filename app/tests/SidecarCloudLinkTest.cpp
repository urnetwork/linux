// The way back from a cloud's console: the link goes to the sidecar once, before any other
// reader of links, and into no log.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

UR_TEST(SidecarCloudLink_GoesToTheSidecarAlone) {
  const std::string link =
      wiring::FunctionBody(wiring::ReadCode("SdkHost.cpp"), "void SdkHost::HandleDeepLink(");
  UR_EXPECT_TRUE(wiring::Before(link, "url.rfind(\"ur://cloud\", 0)", "onOnboardingLink_"));
  UR_EXPECT_TRUE(wiring::Before(link, "onCloudLink_(url);", "wallet_.HandleDeepLink(url)"));
  UR_EXPECT_FALSE(wiring::Contains(link, "g_message"));
  UR_EXPECT_EQ(size_t{1},
               wiring::CountOf(wiring::ReadCode("MainWindow.cpp"), "cloudConsoleLink(url)"));
}

UR_TEST(SidecarCloudLink_ATestVersionSaysSoWithNoButton) {
  const std::string page = wiring::ReadCode("sidecar/bot/compute/CloudSetupScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "testVersion_.Show(test ? CloudTestVersion()"));
  UR_EXPECT_FALSE(wiring::Contains(page, "cloud_setup_empty"));
}

UR_TEST(SidecarCloudLink_WhatIsLeftOfAMachineCostsNothing) {
  const std::string page = wiring::ReadCode("sidecar/bot/compute/CloudMachinesScreen.cpp");
  // one button, and no question before it
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.finishDelete(key)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "told.monthly_micros = 0;"));
}

}  // namespace
