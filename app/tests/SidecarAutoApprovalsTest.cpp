// Automatic approvals: whether this device can check is said before the choice, what was
// decided is listed as the sdk names it, and a mark only ever makes the check stricter. The
// page needs GTK and the sdk, so it is read as text here.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/settings/AutoApprovalsScreen.cpp"); }

}  // namespace

UR_TEST(SidecarAutoApprovals_TheCheckStandsAboveTheChoice) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Before(page, "head().AddCard(check_);", "head().AddCard(modes_);"));
  // its buttons are the sdk's word, never worked out from the state
  UR_EXPECT_TRUE(wiring::Contains(page, "if (check.can_get) {"));
  UR_EXPECT_TRUE(wiring::Contains(page, "} else if (check.can_cancel) {"));
  for (const char* call : {"c.getCheck()", "c.cancelGetCheck()", "c.markShouldHaveAsked(key)"})
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, call));
}

// Every state and reason has its words.
UR_TEST(SidecarAutoApprovals_EveryReasonHasWords) {
  const std::string page = Page();
  for (const char* reason : {"Memory", "Device", "NoApprovals", "Off", "Offline", "Space",
                             "Changed", "Absent", "Engine"})
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, std::string("id == urnet::"
                                                              "SidecarSafetyCheckReason") +
                                                      reason + ")"));
}

// A count that isn't known is left out, not shown as none.
UR_TEST(SidecarAutoApprovals_AnUnknownCountIsLeftOut) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "snapshot->today_count < 0"));
  UR_EXPECT_TRUE(wiring::Contains(page, "snapshot->today_asked_count < 0"));
}

// The button to mark is there only where the sdk offers it, and its meaning beside it.
UR_TEST(SidecarAutoApprovals_AMarkIsOfferedByTheSdk) {
  const std::string row = wiring::FunctionBody(Page(), "void ShowRow(");
  UR_EXPECT_TRUE(wiring::Contains(row, "row && row->can_mark && !marked"));
  UR_EXPECT_TRUE(wiring::Contains(row, "markMeans_->set_visible(marks);"));
}
