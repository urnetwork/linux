// The question before a web browser may ask Burner for logins: only its own button allows,
// it is never the filled one, and nothing has the focus that Enter would press.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

UR_TEST(SidecarBrowsers_NothingIsAllowedByEnter) {
  const std::string page = wiring::ReadCode("sidecar/burner/BrowsersScreen.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.allow(id)"));
  UR_EXPECT_FALSE(wiring::Contains(page, "ButtonKind::Primary"));
  UR_EXPECT_FALSE(wiring::Contains(page, "allow_->grab_focus"));
  UR_EXPECT_TRUE(wiring::Contains(page, "code_.grab_focus();"));
  // to close it is a no
  UR_EXPECT_TRUE(wiring::Contains(page, "\"Don’t allow\"), [this] { close(); }"));
}

UR_TEST(SidecarBrowsers_TheQuestionStandsOverAnyPage) {
  const std::string area = wiring::ReadCode("sidecar/burner/BurnerArea.cpp");
  UR_EXPECT_TRUE(wiring::Contains(area, "areas.AddFollower(burner::FollowBrowsers);"));
}

}  // namespace
