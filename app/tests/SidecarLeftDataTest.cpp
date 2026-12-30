// What earlier sign-ins left on this computer (owner decision 1471): the sdk's controller says
// when the sign-in page offers to erase it, and nothing but the person's yes erases.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

}  // namespace

UR_TEST(SidecarLeftData_OnlyThePressErases) {
  const std::string page = wiring::ReadCode("sidecar/account/LeftData.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.erase()"));
  UR_EXPECT_TRUE(wiring::Contains(page, "std::move(presses.erase),\n                      true, now->can_erase};"));
  UR_EXPECT_TRUE(wiring::Contains(page, "face.act->approves = true;"));
  // each network that goes is named, and with more than one each can stay
  UR_EXPECT_TRUE(wiring::Contains(page, "c.choose(id, chosen);"));
}

// ur in the terminal has the app's data only where the app is no device of its own: a Flatpak is
// one (owner decision 1231), and its erase signs no ur out.
UR_TEST(SidecarLeftData_AFlatpaksEraseSaysNothingOfUr) {
  const std::string shows = wiring::FunctionBody(
      wiring::ReadCode("sidecar/account/LeftData.cpp"),
      "void LeftDataQuestion::Show(const Snapshot* now, Presses presses) {");
  UR_EXPECT_TRUE(wiring::Before(
      shows, "const bool withUr = !g_file_test(\"/.flatpak-info\", G_FILE_TEST_EXISTS);",
      "enrolled = enrolled || (withUr && network.chosen && network.enrolled);"));
  UR_EXPECT_TRUE(wiring::Contains(shows, "urToo_->Show(enrolled ?"));
}

UR_TEST(SidecarLeftData_LooksWhileTheSignInPageShows) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(window, "void MainWindow::ShowLeftData() {"),
      "windowVisible_ && !signedIn_ && stack_.get_visible_child_name() == \"login\""));
}
