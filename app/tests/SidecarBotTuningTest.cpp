// Tuning (B9): nothing starts before what it takes was on screen, the page works out no
// figure of its own, and all that goes to support stands over the button.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "sidecar/bot/tuning/TuningRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar::bot;

constexpr const char* kModel = "sidecar/bot/tuning/ModelTuningScreen.cpp";
constexpr const char* kWords = "sidecar/bot/tuning/TuningWords.cpp";

std::string LinesOf(size_t count) {
  std::string text;
  for (size_t line = 1; line <= count; ++line)
    text += (line == 1 ? "" : "\n") + std::to_string(line);
  return text;
}

size_t Times(const std::string& text, const std::string& what) {
  size_t times = 0;
  for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) ++times;
  return times;
}

}  // namespace

UR_TEST(SidecarBotTuning_TheFileOpensInPlaceToItsLastCharacter) {
  for (const std::string& whole :
       {std::string(), std::string("one line"), LinesOf(kTuningFileLines),
        LinesOf(kTuningFileLines) + "\n"}) {
    UR_EXPECT_TRUE(TuningFileStart(whole) == whole);
  }
  const std::string longer = LinesOf(kTuningFileLines + 1);
  UR_EXPECT_TRUE(TuningFileStart(longer) == LinesOf(kTuningFileLines));
  UR_EXPECT_TRUE(longer.rfind(TuningFileStart(longer), 0) == 0);
}

UR_TEST(SidecarBotTuning_AnEmptyFieldSendsTheCoresMessage) {
  UR_EXPECT_TRUE(TuningMessage("", "theirs") == "theirs");
  UR_EXPECT_TRUE(TuningMessage(" \n", "theirs") == "theirs");
  UR_EXPECT_TRUE(TuningMessage("mine", "theirs") == "mine");
}

UR_TEST(SidecarBotTuning_ReadsADay) {
  const TuningDate day = TuningDateOf("2026-12-24");
  UR_EXPECT_TRUE(day.isDay());
  UR_EXPECT_EQ(day.year, 2026);
  UR_EXPECT_EQ(day.month, 12);
  UR_EXPECT_EQ(day.day, 24);
  for (const char* wrong : {"", "2026-12", "2026-13-01", "2026-12-32", "2026/12/24", "20a6-12-24"})
    UR_EXPECT_FALSE(TuningDateOf(wrong).isDay());
}

UR_TEST(SidecarBotTuning_OneThingToDoNext) {
  const auto foot = [](const char* state, bool goOn, bool used, bool start) {
    return TuningFootOf(state, goOn, false, used, start);
  };
  UR_EXPECT_TRUE(foot("running", false, false, true).first == TuningAct::Stop);
  UR_EXPECT_TRUE(foot("running", false, false, true).second == TuningAct::None);
  UR_EXPECT_TRUE(foot("paused", true, false, true).first == TuningAct::GoOn);
  UR_EXPECT_TRUE(foot("paused", true, false, true).second == TuningAct::Start);
  UR_EXPECT_TRUE(foot("paused", true, false, false).second == TuningAct::None);
  UR_EXPECT_TRUE(foot("better", false, false, true).first == TuningAct::Use);
  UR_EXPECT_TRUE(foot("better", false, false, true).second == TuningAct::Start);
  UR_EXPECT_TRUE(foot("better", false, true, true).first == TuningAct::Start);
  UR_EXPECT_TRUE(foot("ready", false, false, true).first == TuningAct::Start);
  UR_EXPECT_TRUE(foot("elsewhere", false, false, false).first == TuningAct::None);
}

UR_TEST(SidecarBotTuning_ASearchFrom13On) {
  UR_EXPECT_FALSE(TuningHasSearch(12, ""));
  UR_EXPECT_TRUE(TuningHasSearch(13, ""));
  UR_EXPECT_TRUE(TuningHasSearch(0, "fast"));
}

UR_TEST(SidecarBotTuning_StartsAndSendsOnlyWhatWasRead) {
  const std::string page = wiring::ReadCode(kModel);
  for (const char* act : {"c.begin(", "c.send(digest)"}) {
    UR_EXPECT_TRUE_MSG(act, Times(page, act) == 1);
    const size_t at = page.find(act);
    const size_t read = page.rfind("isRead()", at);
    UR_EXPECT_TRUE_MSG(act, read != std::string::npos && at - read < 200);
  }
  // the limit goes as it was typed
  UR_EXPECT_TRUE(wiring::Contains(page, "[limit = limit_->text()]"));
}

// The sheet of what is sent is modal: it stands aside for support's notice, and is back with
// its own page.
UR_TEST(SidecarBotTuning_TheNoticeIsReadBeforeTheSheet) {
  const std::string page = wiring::ReadCode(kModel);
  UR_EXPECT_TRUE(Times(page, "follow(Section::Support, {})") == 1);
  const std::string reads = wiring::FunctionBody(page, "void ModelTuningScreen::ReadNotice()");
  UR_EXPECT_TRUE(
      wiring::Before(reads, "sendSheet_->Finish();", "context().follow(Section::Support, {});"));
  UR_EXPECT_TRUE(wiring::Contains(
      page, "if (std::exchange(isReading_, false) && sendSheet_) sendSheet_->present();"));
}

// An amount is rounded in Go, once: only what the controller says is written.
UR_TEST(SidecarBotTuning_WorksOutNoAmount) {
  for (const char* file : {kModel, kWords}) {
    const std::string code = wiring::ReadCode(file);
    UR_EXPECT_TRUE_MSG(file, code.find("nano_usd *") == std::string::npos &&
                                 code.find("nano_usd /") == std::string::npos &&
                                 code.find("nano_usd +") == std::string::npos &&
                                 code.find("nano_usd -") == std::string::npos);
  }
}
