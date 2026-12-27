// One job of a run is stopped where the controller says so, and a message that the agent
// hasn't read comes back into the field, never over what the person typed since.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

}  // namespace

UR_TEST(SidecarRunActs_StopAJobByItsOwnId) {
  for (const char* file : {"RunScreen", "RemoteScreen"})
    UR_EXPECT_EQ(size_t{1},
                 wiring::CountOf(wiring::ReadCode("sidecar/bot/" + std::string(file) + ".cpp"),
                                 "c.stopJob(id)"));
  // a session on another device only where that device can
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/RemoteScreen.cpp"),
                                  "if (can_.stop_job)"));
  const std::string row = wiring::ReadCode("sidecar/bot/ThreadRow.cpp");
  UR_EXPECT_TRUE(wiring::Contains(row, "links_.job(tool_.job_id)"));
}

UR_TEST(SidecarRunActs_TakeBackOnlyWhatCanBe) {
  const std::string acts = wiring::ReadCode("sidecar/bot/RunActs.cpp");
  UR_EXPECT_TRUE(wiring::Before(acts, "acts->taking_back_ids", "message.can_take_back"));
  for (const char* id : {"Taken", "Older", "NotSent", "Unsure"})
    UR_EXPECT_TRUE(wiring::Contains(acts, "urnet::SidecarRunAct" + std::string(id)));
}
