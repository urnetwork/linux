// What a run without a plan did so far (src/RunCounts.hpp), and that each place that would say
// how far a plan is says it (DESIGN-UI.md "What a run did").
// SPDX-License-Identifier: MPL-2.0
#include "RunCounts.hpp"
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;
using urnw::RunCounts;

// "12 files read, 3 written", as English says it.
std::string Line(const RunCounts& counts, bool page = false) {
  std::string line;
  for (const auto& part : urnw::RunCountParts(counts, page)) {
    std::string words = part.count == 1 ? part.one : part.other;
    words.replace(words.find("{}"), 2, std::to_string(part.count));
    line += (line.empty() ? "" : ", ") + words;
  }
  return line;
}

}  // namespace

UR_TEST(RunCounts_InTheirOrder) {
  const RunCounts all{true, 12, 3, 1, 41, 1, 2, 4};
  UR_EXPECT_EQ(std::string("12 files read, 3 written, 1 open now, 41 tool calls, "
                           "1 approval waiting"),
               Line(all));
  UR_EXPECT_EQ(std::string("12 files read, 3 written, 1 open now, 41 tool calls, "
                           "1 approval waiting, 2 approvals given, 4 approvals refused"),
               Line(all, true));
}

UR_TEST(RunCounts_LeaveOutWhatIsNothing) {
  UR_EXPECT_EQ(std::string(), Line({}));
  UR_EXPECT_EQ(std::string(), Line({true, 0, 0, 0, 0, 0, 0, 0}, true));
  // given and refused are said on the run's own page alone
  UR_EXPECT_EQ(std::string(), Line({true, 0, 0, 0, 0, 0, 2, 1}));
  UR_EXPECT_EQ(std::string("1 tool call"), Line({true, 0, 0, 0, 1, 0, 0, 0}));
  // files that nobody could count
  UR_EXPECT_EQ(std::string("41 tool calls"), Line({false, 12, 3, 1, 41, 0, 0, 0}));
}

UR_TEST(RunCounts_TheFirstCountOfFilesSaysSo) {
  UR_EXPECT_EQ(std::string("3 files written, 1 open now"), Line({true, 0, 3, 1, 0, 0, 0, 0}));
  UR_EXPECT_EQ(std::string("1 file read, 2 open now"), Line({true, 1, 0, 2, 0, 0, 0, 0}));
  UR_EXPECT_EQ(std::string("1 file open now, 2 tool calls"), Line({true, 0, 0, 1, 2, 0, 0, 0}));
}

UR_TEST(RunCounts_StandWhereThePlanWould) {
  const std::string line = wiring::ReadCode("sidecar/bot/WorkLine.cpp");
  UR_EXPECT_TRUE(wiring::Contains(line, "{outcome, WorkCountsWords(status.counts, page),"));
  UR_EXPECT_TRUE(wiring::Contains(line, "const bool shows = status && ShowsWork(*status);"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/AgentScreen.cpp"),
                                  "WorkCountsWords(facts.counts)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/programs/PlanScreen.cpp"),
                                  "WorkProgressWords(status, true)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/programs/ProgramPage.cpp"),
                                  "WorkProgressWords(status, true)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("SdkHost.cpp"),
                                  "row.counts = RunCountsOf(*program.Counts);"));
}
