// The Team page's switch for members' own provider keys (TM1): one that couldn't be read is
// neither on nor off, and only turning it off asks first.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string Between(const std::string& code, const char* from, const char* to) {
  const size_t start = code.find(from);
  const size_t end = start == std::string::npos ? start : code.find(to, start);
  return end == std::string::npos ? std::string() : code.substr(start, end - start);
}

}  // namespace

UR_TEST(SidecarTeamOwnKeys_OneThatIsUnreadSaysNothingOfTheRules) {
  const std::string code = wiring::ReadCode("sidecar/account/TeamScreen.cpp");
  const std::string draw = Between(code, "void DrawOwnKeys(", "void AskOwnKeys(");
  UR_EXPECT_TRUE(
      wiring::Contains(draw, "if (keys.some && keys.reason_id != urnet::SidecarTeamNotUnread)"));
  UR_EXPECT_TRUE(wiring::Contains(draw, "DrawAllowed(row, keys.allowed, keys.reason_id,"));
  const std::string end = Between(code, "static void DrawAllowed(", "void DrawOwnKeys(");
  UR_EXPECT_TRUE(wiring::Contains(end, "row.SetValue({});"));
}

UR_TEST(SidecarTeamOwnKeys_TurningThemOffSaysWhatStops) {
  const std::string code = wiring::ReadCode("sidecar/account/TeamScreen.cpp");
  const std::string ask = Between(code, "void AskOwnKeys(", "void ShowMore(");
  UR_EXPECT_TRUE(wiring::Contains(ask, "change->state_id != urnet::SidecarTeamStepConfirm"));
  UR_EXPECT_TRUE(wiring::Contains(ask, "team_own_keys_off_effect"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(code, "c.confirmOwnKeys(id)"));
}
