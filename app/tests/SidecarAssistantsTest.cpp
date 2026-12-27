// The page of the assistants from outside: only the question's own button lets them in or
// takes them away, and what the sdk doesn't offer has no button.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

UR_TEST(SidecarAssistants_OnlyTheQuestionsButtonConfirms) {
  const std::string page = wiring::ReadCode("sidecar/settings/AssistantsScreen.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.confirm(revision)"));
  const std::string question = wiring::FunctionBody(page, "void ShowQuestion(");
  UR_EXPECT_TRUE(wiring::Before(question, "face.act = Action{yes", "c.confirm(revision)"));
  // what lets others in is read to its end first
  UR_EXPECT_TRUE(wiring::Contains(question, "face.act->approves ="));
}

UR_TEST(SidecarAssistants_ItsNameIsNeverCalledChecked) {
  const std::string page = wiring::ReadCode("sidecar/settings/AssistantsScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "\"assistants_own_name\""));
  UR_EXPECT_TRUE(wiring::Contains(
      page, "std::string Name(const std::string& name) { return SanitizeExternalDisplayText"));
}

}  // namespace
