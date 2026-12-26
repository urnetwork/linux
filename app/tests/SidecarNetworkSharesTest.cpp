// Sharing with another network: every step that starts or ends something is a press of the
// person's own, on the revision that they saw, and a code is copied as the secret it is.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/account/NetworkSharesScreen.cpp"); }

}  // namespace

UR_TEST(SidecarNetworkShares_EachStepNamesWhatWasSeen) {
  const std::string page = Page();
  for (const char* step : {"c.makeInvite(revision)", "c.accept(revision)", "c.confirm(revision)"})
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, step));
  // what an act does is asked first: the button of a share opens the question alone
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.ask(key, act)"));
}

UR_TEST(SidecarNetworkShares_WhatIsAgreedToWasReadToItsEnd) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "\"look \" + std::to_string(look.revision)"));
  UR_EXPECT_TRUE(
      wiring::Contains(page, "asks.act_id == kTurnOn || asks.act_id == kUse ? shown"));
  UR_EXPECT_TRUE(wiring::Contains(page, "run && sheet_->isRead()"));
}

UR_TEST(SidecarNetworkShares_ACodeIsASecret) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "CopyText(invite_.sheet(), code, true)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "code_ = MakeSecretEntry(name);"));
  for (const char* tells : {"g_message(", "g_warning(", "g_info(", "g_debug("})
    UR_EXPECT_TRUE(!wiring::Contains(page, tells));
}
