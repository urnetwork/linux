// Restoring storage from an export (DESIGN.md 18.8): the 12 words go to the controller and
// nowhere else, nothing is sent before the person said that no device is left, and a page
// that can't be read never says that this device holds storage.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/account/RestoreScreen.cpp"); }

}  // namespace

UR_TEST(SidecarRestore_TheWordsAreOverwrittenAndGoNowhereElse) {
  const std::string page = Page();
  // read in two places, and each copy is wiped
  UR_EXPECT_TRUE(wiring::CountOf(page, "entry_->get_text()") == 2);
  UR_EXPECT_TRUE(wiring::Contains(page, "api_keys::Wipe(*typed)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "api_keys::Wipe(text)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "entry_ = MakeSecretEntry("));
  for (const char* leak : {"g_message", "g_warning", "g_debug", "std::cerr", "CopyText"})
    UR_EXPECT_TRUE(!wiring::Contains(page, leak));
  const size_t gone = page.find("~RestoreScreen() override {");
  UR_EXPECT_TRUE(gone != std::string::npos);
  UR_EXPECT_TRUE(page.find("ClearWords();", gone) < page.find("protected:", gone));
}

UR_TEST(SidecarRestore_NothingIsRestoredBeforeThePersonSaidWhatItCosts) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "(GoesOn() || saysNoneLeft_)"));
  // Enter in the field asks the same as the button
  const size_t send = page.find("void SendWords() {");
  UR_EXPECT_TRUE(send != std::string::npos);
  UR_EXPECT_TRUE(page.find("if (!MaySend()) return;", send) < page.find("c.restore(*typed)", send));
  // another export is asked about anew
  UR_EXPECT_TRUE(wiring::Contains(page, "made != saidOf_"));
}

UR_TEST(SidecarRestore_GivingUpAsksWithTheSize) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::CountOf(page, "c.giveUp()") == 1);
  const size_t asks = page.find("void AskToGiveUp() {");
  UR_EXPECT_TRUE(asks != std::string::npos);
  UR_EXPECT_TRUE(page.find("stopped_byte_count", asks) < page.find("c.giveUp()", asks));
}

UR_TEST(SidecarRestore_ItStandsInTheSetUpsPlaceOnceItBegan) {
  const std::string setUp = wiring::ReadCode("sidecar/account/SetUpScreen.cpp");
  const size_t acts = setUp.find("void DrawActs(");
  UR_EXPECT_TRUE(acts != std::string::npos);
  // ahead of "Set up", which would write into the same store
  const size_t begun = setUp.find("!restoreBegun_.empty()", acts);
  UR_EXPECT_TRUE(begun != std::string::npos && begun < setUp.find("c.setUp()", acts));
}

UR_TEST(SidecarRestore_TheNewCodesPageStaysUntilThePersonClosesIt) {
  const std::string page = Page();
  // it opens over this page and says whether the code counts, so this one waits below it
  const size_t leave = page.find("void LeaveOnceIn() {");
  UR_EXPECT_TRUE(leave != std::string::npos);
  UR_EXPECT_TRUE(page.find("!get_mapped()", leave) < page.find("context().back()", leave));
  UR_EXPECT_TRUE(wiring::Contains(page, "if (in) LeaveOnceIn();"));
  // no words are asked for there
  const size_t goesOn = page.find("bool GoesOn() const {");
  UR_EXPECT_TRUE(goesOn != std::string::npos);
  UR_EXPECT_TRUE(page.find("SidecarStorageRestoreNewCode", goesOn) > page.find("}", goesOn));
}
