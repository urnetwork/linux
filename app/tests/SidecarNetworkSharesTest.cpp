// Sharing with another network: every step that starts or ends something is a press of the
// person's own, on the revision that they saw, and a code is copied as the secret it is.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/account/NetworkSharesScreen.cpp"); }

}  // namespace

UR_TEST(SidecarNetworkShares_EachStepNamesWhatWasSeen) {
  const std::string page = Page();
  for (const char* step : {"c.makeInvite(revision)", "c.accept(revision)", "c.confirm(revision)"})
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, step));
  // what an act does is asked first: the button of a share opens the question alone
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.ask(key, act)"));
}

UR_TEST(SidecarNetworkShares_WhatIsAgreedToWasReadToItsEnd) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "\"look \" + std::to_string(look.revision)"));
  UR_EXPECT_TRUE(
      wiring::Contains(page, "asks.act_id == kTurnOn || asks.act_id == kUse ? shown"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/account/StepSheet.hpp"),
                                  "run && sheet_->isRead()"));
}

UR_TEST(SidecarNetworkShares_ACodeIsASecret) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "CopyText(invite_.sheet(), code, true)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "code_ = MakeSecretEntry(name);"));
  for (const char* tells : {"g_message(", "g_warning(", "g_info(", "g_debug("})
    UR_EXPECT_TRUE(!wiring::Contains(page, tells));
}

// A name is only what the other network calls itself: its id stands wherever something is
// agreed to by that name.
UR_TEST(SidecarNetworkShares_TheIdStandsBesideTheName) {
  const std::string page = Page();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "Format(T_(\"netshare_look_from\""));
  UR_EXPECT_TRUE(wiring::Before(page, "Format(T_(\"netshare_look_from\"",
                                "words.append(*MakeNote(IdText(look.network_id)))"));
  UR_EXPECT_TRUE(wiring::Before(page, "Format(T_(\"netshare_turn_on_line\"",
                                "words.append(*MakeNote(IdText(share.network_id)))"));
  UR_EXPECT_TRUE(wiring::Contains(page, "network_->set_text(IdText(share.network_id));"));
  UR_EXPECT_TRUE(wiring::Contains(page, "row.SetNote(network + "));
}

// Opened from a device or a service, that one is picked, once, and nothing is made of it.
UR_TEST(SidecarNetworkShares_OneOfBridgeIsPickedOnce) {
  const std::string page = Page();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.startShareOf(key)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "!std::exchange(started_, true) && now.may_share"));
  const std::string bridge = wiring::ReadCode("sidecar/account/BridgeScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(bridge, "context().open(Route{kNetworkShares, key})"));
}

// Every network can share, wherever its storage is. With the device that holds it offline, a
// step says so, and an ended share says when it leaves the list.
UR_TEST(SidecarNetworkShares_AnyStorageCanShare) {
  const std::string page = Page();
  UR_EXPECT_FALSE(wiring::Contains(page, "OwnStorage"));
  for (const char* id : {"id == urnet::SidecarNetworkShareOutcomeStorageOffline)",
                         "id == urnet::SidecarNetworkShareReasonEndedHere)"})
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, id));
}

// What our servers learn stands in the question itself, before the person says yes.
UR_TEST(SidecarNetworkShares_WhatTheServersLearnStandsInTheQuestion) {
  const std::string draws = wiring::FunctionBody(Page(), "void DrawReview(");
  UR_EXPECT_TRUE(wiring::Contains(draws, "ServersLearnText(asks.servers_learn_id)"));
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(draws, "servers();"));
  UR_EXPECT_TRUE(wiring::Before(draws, "servers();", "T_(\"filelink_ends\""));
}

// What came of a press is said where the person is: on the open share's page, which covers the
// list, and in the sheet that stays open after a failed step.
UR_TEST(SidecarNetworkShares_AFailedStepIsSaidWhereItWasPressed) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "inner().AddCard(innerNotice_);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "inner().AddCard(innerWaiting_);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "SayInSheet(*draftWhy_, draft_, told_);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "SayInSheet(*lookWhy_, look_, told_);"));
  // but never of another share, nor of an act on a share as the reason of a sheet's failure
  UR_EXPECT_TRUE(wiring::Contains(page, "now.notice->share->key == open;"));
  UR_EXPECT_TRUE(wiring::Contains(page, "innerNotice_.Show(ofOpen ? outcome : std::string(), gotIt);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "now.waiting->key == open ? waits"));
  UR_EXPECT_TRUE(
      wiring::Contains(page, "told_ = now.notice && !now.notice->share ? outcome : std::string();"));
}
