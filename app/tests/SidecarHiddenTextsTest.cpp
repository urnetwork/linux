// "Erased conversations to check" (sidecar/settings/HiddenTextsScreen.cpp) needs GTK and the
// sdk, so this reads its source: its states, its two answers, and where it is opened from.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {
namespace wiring = urnw::testing::wiring;
}  // namespace

UR_TEST(HiddenTextsAnswerWhatWasShown) {
  const std::string page = wiring::ReadCode("sidecar/settings/HiddenTextsScreen.cpp");
  // the review as it stood when the person pressed, and erasing asks first
  UR_EXPECT_TRUE(wiring::Contains(page, "AskErase(held->key, held->review);"));
  UR_EXPECT_EQ(1u, wiring::CountOf(page, "c.keepErased(key, review);"));
  UR_EXPECT_EQ(1u, wiring::CountOf(page, "c.showAgain(key, review);"));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(page, "void AskErase("), "Confirm(",
                                "c.keepErased(key, review);"));
  // two buttons of one weight
  UR_EXPECT_EQ(2u, wiring::CountOf(page, "ButtonKind::Secondary"));
  UR_EXPECT_EQ(0u, wiring::CountOf(page, "ButtonKind::Primary"));
  UR_EXPECT_TRUE(wiring::Contains(page, "card.show->set_visible(snapshot.can_show);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "c.dismissNotice();"));
  UR_EXPECT_TRUE(wiring::Contains(page, "c.refresh();"));
  for (const char* id : {"SidecarHiddenTextsNoticeErased", "SidecarHiddenTextsNoticeShown",
                         "SidecarHiddenTextsNoticeShownLater", "SidecarHiddenTextsNoticeChanged",
                         "SidecarHiddenTextsNoticeRefused", "SidecarHiddenTextsNoticeCheck"})
    UR_EXPECT_TRUE(wiring::Contains(page, id));
}

UR_TEST(HiddenTextsAreOpenedFromDevicesSessionsAndTheThread) {
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/settings/OtherDevicesScreen.cpp"),
                                  "openHiddenTextsViewController(api, \"\")"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/SessionsScreen.cpp"),
                                  "openHiddenTextsViewController(api, \"\")"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/ThreadRow.cpp"),
                                  "\"thread_gone_hidden_review\""));
  for (const char* screen : {"sidecar/bot/RunScreen.cpp", "sidecar/bot/RemoteScreen.cpp"})
    UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode(screen), "->review = [this]"));
}
