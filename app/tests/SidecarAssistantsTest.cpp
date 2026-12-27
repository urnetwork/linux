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

// A cloud computer is turned on by the same question, with its warning, and by a request that
// the person approves: its row never turns it on.
UR_TEST(SidecarAssistants_ACloudComputerIsAskedAboutLikeThisOne) {
  const std::string page = wiring::ReadCode("sidecar/settings/AssistantsScreen.cpp");
  const std::string clouds = wiring::FunctionBody(page, "void ShowClouds(");
  UR_EXPECT_TRUE(wiring::Contains(clouds, "&Controller::askTurnOnCloud"));
  UR_EXPECT_TRUE(wiring::Contains(clouds, "&Controller::askTurnOffCloud"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "class ServesView"));
  const std::string question = wiring::FunctionBody(page, "void ShowQuestion(");
  UR_EXPECT_TRUE(wiring::Contains(question, "SidecarAssistantsWarningCathedral"));
  UR_EXPECT_TRUE(wiring::Contains(question, "question_.column().append(*warned)"));
  const std::string words = wiring::ReadCode("sidecar/settings/ApprovalWords.cpp");
  for (const char* note :
       {"does_assistant_code", "does_assistants_open", "does_assistants_provider"})
    UR_EXPECT_TRUE(wiring::Contains(words, note));
}

UR_TEST(SidecarAssistants_ItsNameIsNeverCalledChecked) {
  const std::string page = wiring::ReadCode("sidecar/settings/AssistantsScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "\"assistants_own_name\""));
  UR_EXPECT_TRUE(wiring::Contains(
      page, "std::string Name(const std::string& name) { return SanitizeExternalDisplayText"));
}

}  // namespace
