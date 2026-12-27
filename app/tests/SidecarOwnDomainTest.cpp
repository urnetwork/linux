// Custom domain on every plan (owner decision 1527): a person's own network has the page that
// a Team has, from a row of its Account page that only the sdk's list shows. The pages need
// GTK and the SDK, so they are read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

}  // namespace

// The row is there with "domains" among the page's rows and gone without it, and starts
// hidden.
UR_TEST(SidecarOwnDomain_TheRowIsTheSdks) {
  const std::string page = wiring::ReadCode("AccountPage.cpp");
  UR_EXPECT_TRUE(wiring::Before(page, "row.root->set_visible(false);", "domainsRow_ = row.root;"));
  UR_EXPECT_TRUE(wiring::Contains(page, "domainsRow_->set_visible(shown);"));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(window, "SetDomainsRow("));
  UR_EXPECT_TRUE(wiring::Before(window, "SetDomainsRow(", "urnet::SidecarAccountRowDomains"));
  const std::string list = wiring::ReadCode("sidecar/AccountList.cpp");
  UR_EXPECT_TRUE(wiring::Contains(list, "ValuesOf(snapshot->page_rows)"));
  // Back leads to the page that it was opened from
  UR_EXPECT_TRUE(wiring::Contains(
      window,
      "{sidecar::Route{\"account\"}, sidecar::Route{sidecar::account::kTeamDomains}}"));
}

// The page asks nothing about a Team: what can be changed is the snapshot's word.
UR_TEST(SidecarOwnDomain_ThePageIsForBoth) {
  const std::string page = wiring::ReadCode("sidecar/account/TeamDomainsScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "mayChange_ = snapshot && snapshot->change_reason_id.empty();"));
  UR_EXPECT_TRUE(wiring::Contains(page, "verifiedOnly_->set_visible(shown && !snapshot->whole);"));
  UR_EXPECT_FALSE(wiring::Contains(page, "is_team"));
  UR_EXPECT_FALSE(wiring::Contains(page, "SidecarTeamReasonNoTeam"));
}

// "Ask every time" is saved by every press, also while it is shown as chosen (1528).
UR_TEST(SidecarOwnDomain_AskIsSavedByEveryPress) {
  const std::string page = wiring::ReadCode("sidecar/settings/AutoApprovalsScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      page, "row.OnPress([this, id = keys[index]] { Act([id](const Controller& c) { c.setMode(id); }); });"));
}
