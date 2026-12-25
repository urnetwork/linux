// A Team's access rules (TM7): the port of a check, and that an answer nobody has is no no.
// Their changes: tests/SidecarTeamRuleEditTest.cpp.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "sidecar/account/TeamCheckRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using urnw::sidecar::account::PortOf;

}  // namespace

UR_TEST(SidecarTeamRules_APortIsOneTo65535) {
  UR_EXPECT_EQ(int64_t{1}, PortOf("1"));
  UR_EXPECT_EQ(int64_t{443}, PortOf("443"));
  UR_EXPECT_EQ(int64_t{443}, PortOf("0443"));
  UR_EXPECT_EQ(int64_t{65535}, PortOf("65535"));
  UR_EXPECT_EQ(int64_t{0}, PortOf(""));
  UR_EXPECT_EQ(int64_t{0}, PortOf("0"));
  UR_EXPECT_EQ(int64_t{0}, PortOf("65536"));
  UR_EXPECT_EQ(int64_t{0}, PortOf("99999999999999999999999999"));
  UR_EXPECT_EQ(int64_t{0}, PortOf("+443"));
  UR_EXPECT_EQ(int64_t{0}, PortOf("44 3"));
}

UR_TEST(SidecarTeamRules_AnAnswerThatCantBeGivenIsNoNo) {
  const std::string words = wiring::ReadCode("sidecar/account/TeamAccessWords.cpp");
  const size_t denied = words.find("T_(\"team_rules_denied\"");
  const size_t unknown = words.find("return T_(\"team_rules_unknown\"");
  UR_EXPECT_TRUE(denied != std::string::npos && unknown != std::string::npos);
  // the last line, which an answer of a later sdk gets too
  UR_EXPECT_TRUE(denied < unknown);
}
