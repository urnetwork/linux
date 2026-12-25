// Unsaved work (T85): nothing of it is deleted or pushed but by a yes to all of what was on
// screen, and nothing offers more than the controller says.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "sidecar/bot/kept/KeptRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar::bot;

constexpr const char* kScreen = "sidecar/bot/kept/KeptScreen.cpp";

}  // namespace

UR_TEST(SidecarBotKept_OnlyWhatCanBePushedOffersIt) {
  UR_EXPECT_TRUE(KeptOffersPush("pushes"));
  for (const char* way : {"saves", "stays", "", "something_newer"}) {
    UR_EXPECT_FALSE(KeptOffersPush(way));
  }
}

UR_TEST(SidecarBotKept_OneActAtATime) {
  UR_EXPECT_TRUE(KeptIsFree(false, ""));
  UR_EXPECT_FALSE(KeptIsFree(true, ""));
  UR_EXPECT_FALSE(KeptIsFree(false, "push"));
  UR_EXPECT_FALSE(KeptIsFree(true, "delete"));
}

UR_TEST(SidecarBotKept_SaysThatTheFolderWentOnce) {
  UR_EXPECT_TRUE(KeptAddsGone("pushed", true));
  UR_EXPECT_TRUE(KeptAddsGone("is_there", true));
  UR_EXPECT_FALSE(KeptAddsGone("deleted", true));
  UR_EXPECT_FALSE(KeptAddsGone("pushed", false));
  UR_EXPECT_FALSE(KeptAddsGone("", true));
}

// "Everything is saved" is a word that somebody may wipe the computer on.
UR_TEST(SidecarBotKept_AnOldEmptyAnswerIsNoAnswer) {
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode(kScreen), "words.emptyMustBeNew = true;"));
}

UR_TEST(SidecarBotKept_AYesIsToWhatWasRead) {
  const std::string screen = wiring::ReadCode(kScreen);
  // one place sends and one deletes, each behind the end of its text
  for (const char* act : {"c.sendPush(", "c.deleteFolder("}) {
    const size_t at = screen.find(act);
    UR_EXPECT_TRUE_MSG(act, at != std::string::npos);
    UR_EXPECT_TRUE_MSG(act, screen.find(act, at + 1) == std::string::npos);
    const size_t read = screen.rfind("if (!isRead()) return;", at);
    UR_EXPECT_TRUE_MSG(act, read != std::string::npos && at - read < 200);
  }
  UR_EXPECT_TRUE(wiring::Contains(screen, "SetAccept(*foot_.primary(), request, whole && !busy);"));
  UR_EXPECT_TRUE(wiring::Contains(screen, "SetAccept(*foot_.primary(), request_, free);"));
}
