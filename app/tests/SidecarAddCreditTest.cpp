// "Add credit" at a call of the Bot that nothing was left to pay: it leads to the compute
// balance and answers nothing, so the question stays for the person's Retry. The page needs
// GTK and the SDK, so it is read as text here; SidecarThreadWidgetTest.cpp presses it.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace wiring = urnw::testing::wiring;

UR_TEST(SidecarAddCreditOpensTheBalanceAndAnswersNothing) {
  const std::string cards = wiring::ReadCode("sidecar/bot/RunCards.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      cards, "option.choice == urnet::SidecarRunChoiceAddCredit && actions_.addCredit"));
  // one of the two, and there is no other place that answers with a choice
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(cards, "actions_.addCredit();"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(cards, "actions_.choose("));
  const std::string run = wiring::ReadCode("sidecar/bot/RunScreen.cpp");
  UR_EXPECT_TRUE(
      wiring::Contains(run, "act.addCredit = [this] { context().open({\"T7\"}); };"));
}
