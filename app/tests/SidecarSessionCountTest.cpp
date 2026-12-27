// What is counted on a harness is its sessions, not the agents inside them (owner decisions
// 1516, 1517 and 1525): a session's helpers are named in its own row alone. The pages need GTK
// and the SDK, so they are read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

}  // namespace

UR_TEST(SidecarSessionCount_CountsAreOfSessions) {
  const std::string head = wiring::FunctionBody(wiring::ReadCode("sidecar/bot/RunHead.cpp"),
                                                "void RunHead::ShowAgents(");
  UR_EXPECT_TRUE(wiring::Contains(head, "\"bot_harnesses_sessions\""));
  UR_EXPECT_FALSE(wiring::Contains(head, "\"bot_harnesses_agents\""));
  const std::string harnesses = wiring::ReadCode("sidecar/bot/HarnessesScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(harnesses, "SessionsText(here->agent_count, here->status)"));
  UR_EXPECT_TRUE(wiring::Contains(harnesses, "SessionsText(count, value.status)"));
  // agents only of one session that has helpers
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(harnesses, "AgentsText("));
  UR_EXPECT_TRUE(wiring::Contains(harnesses, "agent.agent_count > 1 ? AgentsText(agent.agent_count)"));
}

// "No sessions" is said only of a harness that answers.
UR_TEST(SidecarSessionCount_NoneIsKnownOnlyOfOneThatAnswers) {
  const std::string words = wiring::FunctionBody(wiring::ReadCode("sidecar/bot/BotWords.cpp"),
                                                 "std::string SessionsText(");
  UR_EXPECT_TRUE(wiring::Contains(words,
                                  "status == urnet::SidecarHarnessReady || status == "
                                  "urnet::SidecarHarnessWorking;"));
  UR_EXPECT_TRUE(
      wiring::Contains(words, "answers ? T_(\"bot_harnesses_no_sessions\", \"No sessions\") : \"\""));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(words, "\"bot_harnesses_no_sessions\""));
}

// A connected harness's row opens its sessions; the sheet goes with the row, and with the
// device.
UR_TEST(SidecarSessionCount_AConnectedHarnessOpensItsSessions) {
  const std::string bridge = wiring::ReadCode("sidecar/account/BridgeScreen.cpp");
  UR_EXPECT_TRUE(wiring::Before(bridge, "harness.open_id == urnet::SidecarBridgeOpenSessions",
                                "openSessions_ = harness.key;"));
  UR_EXPECT_TRUE(wiring::Contains(bridge, "ValuesOf(harness.sessions).size() > 1) of = &harness;"));
  UR_EXPECT_TRUE(wiring::Contains(bridge, "if (!of) openSessions_.clear();"));
  UR_EXPECT_TRUE(wiring::Contains(bridge, "if (another) openSessions_.clear();"));
}

UR_TEST(SidecarSessionCount_TitlesOfThePages) {
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(wiring::ReadCode("sidecar/bot/FeedScreen.cpp"),
                                          "\"bot_feed_title\""));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/compute/AgentSettingsScreen.cpp"),
                                  "\"bot_harness_title\""));
  const std::string rows = wiring::ReadCode("sidecar/settings/SettingsRows.cpp");
  // the group is of AI agents in general, the row under it of the harness
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(rows, "std::string GroupTitle("),
                                  "\"bot_agents_title\""));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(rows, "std::string RowTitle("),
                                  "\"bot_harness_title\""));
}
