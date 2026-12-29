// EarningsPage needs GTK and the sdk, so this reads its source: in one column, pane A stands
// above the ledger's tabs on pane B's scroller.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {
namespace wiring = urnw::testing::wiring;
}  // namespace

UR_TEST(EarningsOneColumnShowsPointsAndTheWallet) {
  const std::string page = wiring::ReadCode("EarningsPage.cpp");
  UR_EXPECT_TRUE(
      wiring::Contains(wiring::FunctionBody(page, "void EarningsPage::ApplyBreakpoint("),
                       "PlaceEarningsPane(lanes < 2);"));
  const std::string place = wiring::FunctionBody(page, "void EarningsPage::PlaceEarningsPane(");
  // prepended last, so it is first
  UR_EXPECT_TRUE(wiring::Before(place, "paneB_.content->prepend(*paneB_.header);",
                                "paneB_.content->prepend(*paneAContent_);"));
  UR_EXPECT_TRUE(wiring::Contains(place, "paneA_.scroller->set_child(*paneAContent_);"));
  UR_EXPECT_TRUE(wiring::Contains(place, "paneB_.root->prepend(*paneB_.header);"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(page, "void EarningsPage::ScrollPaneATo("),
      "PaneScroller(paneA_.content)"));
}
