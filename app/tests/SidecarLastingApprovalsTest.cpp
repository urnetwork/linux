// Lasting approvals: the page takes nothing back by itself, and never says that something
// ended which may still stand.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

using namespace urnw;

namespace {
namespace wiring = urnw::testing::wiring;

constexpr const char* kPage = "sidecar/settings/LastingApprovalsScreen.cpp";
}  // namespace

UR_TEST(SidecarLastingApprovals_OnlyTheQuestionTakesBack) {
  const std::string page = wiring::ReadCode(kPage);
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.askTakeBack(key)"));
  // by what was asked about, so that a change of it asks anew
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.confirm(revision)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "face.phase = now.review->revision;"));
}

UR_TEST(SidecarLastingApprovals_AnUnknownOutcomeIsNotDone) {
  const std::string page = wiring::ReadCode(kPage);
  const size_t words = page.find("std::string LastingOutcome(");
  UR_EXPECT_TRUE(words != std::string::npos);
  // what is left at the end is that it still stands
  const size_t end = page.find("\n}\n", words);
  const std::string body = page.substr(words, end - words);
  UR_EXPECT_TRUE(body.rfind("approvals_lasting_still") > body.rfind("approvals_lasting_done"));
  UR_EXPECT_TRUE(body.rfind("approvals_lasting_still") > body.rfind("approvals_lasting_unsure"));
}

// Of a public port, a way out, a group's address and a higher limit.
UR_TEST(SidecarLastingApprovals_EachNewerKindSaysWhatIsLost) {
  const std::string page = wiring::ReadCode(kPage);
  const std::string titles = wiring::FunctionBody(page, "std::string KindTitle(");
  const std::string asks = wiring::FunctionBody(page, "std::vector<std::string> QuestionWords(");
  const char* const kinds[][2] = {{"SidecarStandingKindExpose", "\"approvals_lasting_ask_expose\""},
                                  {"SidecarStandingKindEgress", "\"approvals_lasting_ask_egress\""},
                                  {"SidecarStandingKindGroupAddress",
                                   "\"approvals_lasting_ask_address\""},
                                  {"SidecarStandingKindSpendingLimit",
                                   "\"approvals_lasting_ask_limit\""},
                                  {"SidecarStandingKindMailServer",
                                   "\"approvals_lasting_ask_mail_server\""}};
  for (const auto& kind : kinds) {
    UR_EXPECT_TRUE(wiring::Contains(titles, kind[0]));
    UR_EXPECT_TRUE(wiring::Before(asks, kind[0], kind[1]));
    // before the words of a kind that isn't known
    UR_EXPECT_TRUE(wiring::Before(asks, kind[1], "\"approvals_lasting_ask_access\""));
  }
}

// It stands until one more yes, which waits under Approvals.
UR_TEST(SidecarLastingApprovals_OneThatStillAsksIsNotSaidToHaveEnded) {
  const std::string words =
      wiring::FunctionBody(wiring::ReadCode(kPage), "std::string LastingOutcome(");
  UR_EXPECT_TRUE(
      wiring::Before(words, "SidecarStandingOutcomeAsks", "\"approvals_lasting_asks\""));
}
