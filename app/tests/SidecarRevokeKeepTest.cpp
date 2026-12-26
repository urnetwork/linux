// What a device wrote last, asked before it is removed: neither answer is the app's own, the
// button waits for the controller, and what wasn't kept is named. The page needs GTK and the
// SDK, so it is read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/settings/OtherDevicesScreen.cpp"); }

}  // namespace

UR_TEST(SidecarRevokeKeep_OnlyAPressAnswers) {
  const std::string page = Page();
  const std::string keep = wiring::FunctionBody(page, "void ShowKeep(");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.setKeep("));
  UR_EXPECT_TRUE(wiring::Before(keep, "row.OnPress(", "c.setKeep(answer)"));
  UR_EXPECT_TRUE(wiring::Contains(keep, "row.SetChoice(answers[i] == revocation.keep_id);"));
  // nothing is asked where the controller asks nothing, as of a device that was stolen
  UR_EXPECT_TRUE(wiring::Contains(keep, "const bool asks = revocation.asks_keep;"));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(keep, "reason_id"));
  // and the button is the controller's to give
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "void ShowPlan("),
                                  "revocation.can_revoke}"));
}

UR_TEST(SidecarRevokeKeep_WhatWasUnreadCantBeKept) {
  const std::string keep = wiring::FunctionBody(Page(), "void ShowKeep(");
  UR_EXPECT_TRUE(wiring::Contains(
      keep, "if (asks && !revocation.keep_unread) answers.push_back(urnet::SidecarRevokeKeepAll);"));
  UR_EXPECT_TRUE(wiring::Contains(keep, "c.previewAgain()"));
}

UR_TEST(SidecarRevokeKeep_NamesWhatIsToBeSetAgain) {
  const std::string kept = wiring::FunctionBody(Page(), "std::string KeptWords(");
  UR_EXPECT_TRUE(wiring::Before(kept, "\"other_device_set_again\"", "ToConfirmLabel(key)"));
}
