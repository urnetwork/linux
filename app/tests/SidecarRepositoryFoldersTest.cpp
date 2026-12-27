// The page of a repository's rules for folders draws what the sdk says and decides nothing.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "sidecar/storage/RepositoryFolders.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/storage/RepositoryFoldersScreen.cpp"); }

UR_TEST(SidecarRepositoryFolders_ThatAllStaysReadableIsAlwaysSaid) {
  const std::string page = Page();
  const std::string draw = wiring::FunctionBody(page, "void Draw(const Snapshot* snapshot)");
  // on the page before anything that depends on its state, and in the sheet
  UR_EXPECT_TRUE(
      wiring::Before(draw, "ShowText(*notes_, Notes(now.note_ids));", "const bool rules"));
  UR_EXPECT_TRUE(wiring::Contains(page, "ShowText(*sheetNotes_, Notes(now->note_ids));"));
}

UR_TEST(SidecarRepositoryFolders_OnlyItsOwnButtonsAct) {
  const std::string page = Page();
  for (const char* once : {"c.confirmQuestion(id)", "c.saveRule(id)", "c.askOthersWrite(on)",
                           "c.askLift()", "c.putBack()", "c.updateRoles()"})
    UR_EXPECT_TRUE_MSG(once, wiring::CountOf(page, once) == 1);
  const std::string question = wiring::FunctionBody(page, "void ShowQuestion(");
  UR_EXPECT_TRUE(wiring::Before(question, "face.act = Action{yes", "c.confirmQuestion(id)"));
  UR_EXPECT_TRUE(wiring::Before(question, "c.confirmQuestion(id)", "face.left"));
}

UR_TEST(SidecarRepositoryFolders_TheRouteKeepsWhole) {
  using urnw::sidecar::storage::FoldersRoute;
  const auto route = FoldersRoute("k1", "a name\nof two lines");
  UR_EXPECT_TRUE(route.argument == "k1\na name\nof two lines");
}

}  // namespace
