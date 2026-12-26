// Ending an agent, and one that was stopped (sidecar/bot/AgentScreen.cpp, FeedParts.cpp).
// Whether it can be ended here is the core's word, and the question comes first. The pages
// need GTK and the SDK, so they are read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace wiring = urnw::testing::wiring;

UR_TEST(SidecarBotAgentEnd_IsAskedFirstAndOnlyWhereItCanBe) {
  const std::string page = wiring::ReadCode("sidecar/bot/AgentScreen.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.end()"));
  const std::string ask = wiring::FunctionBody(page, "void AgentScreen::AskEnd(");
  UR_EXPECT_TRUE(wiring::Before(ask, "!shown_->can_end || shown_->ending) return;", "Confirm(*this,"));
  UR_EXPECT_TRUE(wiring::Before(ask, "question.danger = true;", "Confirm(*this,"));
  UR_EXPECT_TRUE(wiring::Before(ask, "Confirm(*this,", "c.end()"));
  const std::string draw = wiring::FunctionBody(page, "void AgentScreen::DrawEnd(");
  UR_EXPECT_TRUE(wiring::Contains(draw, "!done && (shown_->can_end || shown_->ending)"));
  // its press comes back only where it may be pressed: the spinner is set last
  UR_EXPECT_TRUE(wiring::Before(draw, "row.OnPress(", "row.SetBusy(shown_->ending)"));
}

UR_TEST(SidecarBotAgentEnd_EachOutcomeHasItsWords) {
  const std::string page = wiring::ReadCode("sidecar/bot/AgentScreen.cpp");
  const std::string words = wiring::FunctionBody(page, "std::string AgentScreen::NotEnded(");
  UR_EXPECT_TRUE(wiring::Before(words, "SidecarAgentEndNotHere", "\"bot_agent_end_not_here\""));
  UR_EXPECT_TRUE(wiring::Before(words, "SidecarAgentEndFailed", "\"bot_agent_end_failed\""));
  UR_EXPECT_TRUE(wiring::Before(words, "SidecarAgentEndUnsure", "\"bot_agent_end_unsure\""));
  const std::string draw = wiring::FunctionBody(page, "void AgentScreen::DrawEnd(");
  UR_EXPECT_TRUE(wiring::Before(draw, "\"bot_agent_end_done\"", "shown_->end_retired"));
  UR_EXPECT_TRUE(wiring::Before(draw, "shown_->end_retired", "\"bot_agent_end_later\""));
}

UR_TEST(SidecarBotAgent_AStoppedOneSaysSo) {
  const std::string parts = wiring::ReadCode("sidecar/bot/FeedParts.cpp");
  const std::string words = wiring::FunctionBody(parts, "std::string AgentStateWords(");
  UR_EXPECT_TRUE(wiring::Before(words, "if (retired)", "if (stopped)"));
  UR_EXPECT_TRUE(wiring::Before(words, "if (stopped)", "if (state =="));
  // every place that shows how an agent stands now passes it on, a card's redraw among them
  for (const char* file : {"sidecar/bot/AgentScreen.cpp", "sidecar/bot/FeedScreen.cpp"}) {
    UR_EXPECT_EQ(size_t{2}, wiring::CountOf(wiring::ReadCode(file), ".retired, "));
    UR_EXPECT_EQ(size_t{2}, wiring::CountOf(wiring::ReadCode(file), ".stopped)"));
  }
}
