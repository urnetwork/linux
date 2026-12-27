// What the page of lost keys shows (sidecar/account/LostKeysRules.hpp), and that it names the
// recovery code for a new device only where the page that takes it is in the app.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/account/LostKeysRules.hpp"

using namespace urnw::sidecar::account;
namespace wiring = urnw::testing::wiring;

UR_TEST(SidecarLostKeysLeavesOnceItIsOver) {
  UR_EXPECT_TRUE(IsLostKeysOver("opened", "content"));
  UR_EXPECT_TRUE(IsLostKeysOver("started", "content"));
  UR_EXPECT_TRUE(IsLostKeysOver("choose", "empty"));
  for (const char* step : {"choose", "opening", "starting"})
    UR_EXPECT_TRUE(!IsLostKeysOver(step, "content"));
  UR_EXPECT_TRUE(!IsLostKeysOver("choose", "unavailable"));
}

UR_TEST(SidecarTakeBackLeavesOnceItIsOver) {
  UR_EXPECT_TRUE(IsTakeBackOver("returned", "content", ""));
  // nothing was ever kept here
  UR_EXPECT_TRUE(IsTakeBackOver("choose", "empty", ""));
  // it went during the last try, which said why
  UR_EXPECT_TRUE(!IsTakeBackOver("choose", "empty", "TAKE_BACK_REVOKED"));
  UR_EXPECT_TRUE(!IsTakeBackOver("returning", "content", ""));
  UR_EXPECT_TRUE(!IsTakeBackOver("choose", "unavailable", ""));
}

UR_TEST(SidecarLostKeysSaysWhatStartingNewCosts) {
  UR_EXPECT_TRUE(StartCostOf(false, false) == StartCost::Final);
  UR_EXPECT_TRUE(StartCostOf(false, true) == StartCost::Final);
  UR_EXPECT_TRUE(StartCostOf(true, true) == StartCost::BackWithPass);
  UR_EXPECT_TRUE(StartCostOf(true, false) == StartCost::BackWithCode);
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/account/LostKeysScreen.cpp"),
                                  "const bool offers = shown && now.offers_start_new;"));
}

// The two fields share their tries, so it is said once that they are used up.
UR_TEST(SidecarLostKeysSaysOnceThatTheTriesAreUsedUp) {
  UR_EXPECT_TRUE(TriesUsedUpAt(false, true) == TriesAt::Nowhere);
  UR_EXPECT_TRUE(TriesUsedUpAt(true, true) == TriesAt::Code);
  UR_EXPECT_TRUE(TriesUsedUpAt(true, false) == TriesAt::Pass);
}

UR_TEST(SidecarLostKeysHasThePageThatTakesTheCode) {
  const std::string waiting = wiring::ReadCode("sidecar/account/WaitingScreen.cpp");
  const std::string area = wiring::ReadCode("sidecar/account/AccountArea.cpp");
  const bool there = waiting.find("areas.AddScreen(kWaiting") != std::string::npos &&
                     waiting.find("c.enterCode(") != std::string::npos &&
                     area.find("AddWaiting(areas)") != std::string::npos;
  UR_EXPECT_TRUE(there == kHasCodePage);
  UR_EXPECT_TRUE(area.find("AddLostKeys(areas)") != std::string::npos);
}

// What is typed goes to the sdk as bytes that are wiped, and never to the clipboard.
UR_TEST(SidecarLostKeysWipesWhatWasTyped) {
  for (const char* page : {"LostKeysScreen.cpp", "TakeBackScreen.cpp"}) {
    const std::string source = wiring::ReadCode("sidecar/account/" + std::string(page));
    UR_EXPECT_TRUE(source.find("api_keys::Wipe(*typed)") != std::string::npos);
    UR_EXPECT_TRUE(source.find("CopyText") == std::string::npos);
  }
}
