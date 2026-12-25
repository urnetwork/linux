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
  const size_t words = page.find("std::string OutcomeWords(");
  UR_EXPECT_TRUE(words != std::string::npos);
  // what is left at the end is that it still stands
  const size_t end = page.find("\n}\n", words);
  const std::string body = page.substr(words, end - words);
  UR_EXPECT_TRUE(body.rfind("approvals_lasting_still") > body.rfind("approvals_lasting_done"));
  UR_EXPECT_TRUE(body.rfind("approvals_lasting_still") > body.rfind("approvals_lasting_unsure"));
}
