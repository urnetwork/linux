// A teammate's repository: asking, taking back, answering and ending are each a press of the
// person's own on what was on the screen, and what an approval takes away stands over it.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string Projects() { return wiring::ReadCode("sidecar/account/TeamProjectsScreen.cpp"); }
std::string Part() { return wiring::ReadCode("sidecar/storage/RepositoryAccess.cpp"); }
std::string Approvals() { return wiring::ReadCode("sidecar/settings/ApprovalsScreen.cpp"); }

}  // namespace

UR_TEST(SidecarRepoAccess_AnActNamesTheSheetItWasPressedOn) {
  const std::string page = Projects();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.sendAsk(id)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "if (ask->id != askId_) ask_.Close();"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(Part(), "c.confirmEnd(id)"));
  UR_EXPECT_TRUE(wiring::Contains(Part(), "if (id != endId_) end_.Close();"));
}

// Ending is asked first, and nothing strikes a row before the core says that it ended.
UR_TEST(SidecarRepoAccess_EndingIsAskedFirst) {
  const std::string part = Part();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(part, "c.askEnd(key)"));
  UR_EXPECT_TRUE(wiring::Before(part, "repo_access_end_line", "c.confirmEnd(id)"));
  UR_EXPECT_TRUE(wiring::Contains(part, "ShowEnd(manages ? page : nullptr);"));
}

// Only the device that administers it has the switch and the list.
UR_TEST(SidecarRepoAccess_AnotherDeviceOnlySaysWhichOneAnswers) {
  const std::string part = Part();
  UR_EXPECT_TRUE(wiring::Contains(part, "manages = shows && page->can_manage;"));
  UR_EXPECT_TRUE(wiring::Contains(part, "shown_.Show(manages && page->can_show"));
  UR_EXPECT_TRUE(wiring::Contains(part, "people = manages ? ValuesOf(page->access) : none;"));
}

// What the person has there already goes with an approval: it stands over Approve, counts as
// part of the request, and a line that this version has no words for stays as the core wrote it.
UR_TEST(SidecarRepoAccess_TheApprovalSaysWhatItReplaces) {
  const std::string page = Approvals();
  const std::string decisions = wiring::FunctionBody(page, "void ShowDecisions(");
  UR_EXPECT_TRUE(wiring::Before(decisions, "ReplacesOf(*detail.access)", "ShowReasons("));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "std::string RequestOf("),
                                  "ApprovalDigest(ReplacesOf(access))"));
  UR_EXPECT_TRUE(
      wiring::Contains(page, "!account::RepoAccessText(detail.access->access_id).empty()"));
  // less time than was asked, on the version that was shown
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.setAccessHours(version, each)"));
}

// Reading who has access starts with the page of one repository, not with the list.
UR_TEST(SidecarRepoAccess_IsReadOnceAPageIsOpen) {
  const std::string storage = wiring::ReadCode("sidecar/storage/StorageScreen.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(storage, "openTeamProjectsViewController"));
  UR_EXPECT_TRUE(wiring::Contains(storage, "if (repository && !accessHolder_)"));
}
