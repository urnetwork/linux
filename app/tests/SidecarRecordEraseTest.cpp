// Erasing from the record: a yes there can't be undone. It comes from the page's one button,
// for what is drawn, and what came of it is only what the controller says.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

using namespace urnw;

namespace {
namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/settings/RecordEraseScreen.cpp"); }
std::string Words() { return wiring::ReadCode("sidecar/settings/RecordEraseWords.cpp"); }
std::string Of(const std::string& name) { return "SidecarRecordErase" + name; }
}  // namespace

UR_TEST(SidecarRecordErase_ErasesOnlyByItsOneButton) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::CountOf(page, "c.sdk().erase(") == 1);
  UR_EXPECT_TRUE(wiring::CountOf(page, "Erase(revision)") == 1);
  const std::string yes = wiring::FunctionBody(page, "void ShowYes(");
  UR_EXPECT_TRUE(wiring::Contains(yes, "[this, revision] { Erase(revision); }"));
  // only in a review that can be erased: neither while it is counted nor without CanErase
  UR_EXPECT_TRUE(wiring::Contains(yes, "now->can_erase"));
  UR_EXPECT_TRUE(wiring::Contains(yes, "step == urnet::SidecarRecordEraseStepReview"));
  UR_EXPECT_TRUE(wiring::Before(yes, "ShowFoot({});", "ShowFoot({{"));
  // what is drawn, and once for two presses
  UR_EXPECT_TRUE(wiring::Contains(yes, "revision = now->plan->revision"));
  const std::string erase = wiring::FunctionBody(page, "void Erase(int64_t revision)");
  UR_EXPECT_TRUE(
      wiring::Before(erase, "std::exchange(yesTo_, revision) == revision", "c.sdk().erase("));
  // drawn as an erasure, never the page's filled button, and it waits until all was read
  UR_EXPECT_TRUE(wiring::Contains(yes, "yes.danger = true;"));
  UR_EXPECT_TRUE(wiring::Contains(yes, "yes.approves = true;"));
  UR_EXPECT_FALSE(wiring::Contains(page, "ButtonKind::Primary"));
  UR_EXPECT_TRUE(wiring::Contains(page, "focus->has_css_class(\"danger\")"));
  // no other place asks the controller for it
  for (const char* file :
       {"sidecar/settings/PrivacyScreen.cpp", "sidecar/bot/RunScreen.cpp",
        "sidecar/bot/RemoteScreen.cpp", "sidecar/bot/SessionsScreen.cpp",
        "sidecar/bot/ThreadRow.cpp"})
    UR_EXPECT_FALSE(wiring::Contains(wiring::ReadCode(file), "RecordEraseViewController"));
}

UR_TEST(SidecarRecordErase_AllThatStaysIsOnThePageBeforeTheButton) {
  const std::string made = wiring::FunctionBody(Page(), "void MakeReview(");
  UR_EXPECT_TRUE(wiring::Before(made, "column().AddCard(goes_);", "column().AddCard(stays_);"));
  UR_EXPECT_TRUE(wiring::Before(made, "column().AddCard(stays_);", "\"record_erase_undone\""));
  const std::string lines = wiring::FunctionBody(Page(), "void ShowLines(");
  UR_EXPECT_TRUE(wiring::Contains(lines, "row.ShowWhole();"));
  // one without words is left out, and what is shown is what has to be read
  UR_EXPECT_TRUE(wiring::Before(lines, "if (words.empty()) continue;", "asks_ += "));
}

UR_TEST(SidecarRecordErase_EveryStepErrorAndLineHasItsWords) {
  const std::string page = Page();
  for (const char* step : {"Planning", "Refused", "Review", "Erasing", "Checking", "Done",
                           "GoesOn", "Partial", "Failed", "Unsure", "Find"})
    UR_EXPECT_TRUE(wiring::Contains(page, Of("Step") + step));
  const std::string words = Words();
  const std::string errors = wiring::FunctionBody(words, "std::string RecordEraseErrorWords(");
  for (const char* error : {"Offline", "NotAdmin", "NotConfirmed", "Missing", "Gone", "Forever",
                            "TooLarge", "Index"})
    UR_EXPECT_TRUE(wiring::Contains(errors, Of("Error") + error));
  // a storage that can't be used says what it says everywhere, and any other id no key
  UR_EXPECT_TRUE(wiring::Before(errors, "ReadErrorLine(id, {})", "\"record_erase_error_failed\""));
  const std::string goes = wiring::FunctionBody(words, "std::string RecordEraseGoesWords(");
  for (const char* line : {"Messages", "Files", "Tools", "Models", "Other"})
    UR_EXPECT_TRUE(wiring::Contains(goes, Of("Goes") + line));
  const std::string stays = wiring::FunctionBody(words, "std::string RecordEraseStaysWords(");
  for (const char* line : {"Rest", "Runs", "Helpers", "Shared", "Calls", "Search", "Open",
                           "Unsent", "Team", "Author", "Memory", "Words", "Copies", "Facts"})
    UR_EXPECT_TRUE(wiring::Contains(stays, Of("Stays") + line));
  UR_EXPECT_TRUE(wiring::Contains(goes, "return {};"));
  UR_EXPECT_TRUE(wiring::Contains(stays, "return {};"));
  for (const char* scope : {"All", "Context", "Files"})
    UR_EXPECT_TRUE(wiring::Contains(page, Of("Scope") + scope));
}

// An erasure can't be stopped, and Back leaves the page: it doesn't say it was given up.
UR_TEST(SidecarRecordErase_BackLeavesAnErasureToGoOn) {
  const std::string page = Page();
  const std::string acts = wiring::FunctionBody(page, "bool Acts(const std::string& step)");
  UR_EXPECT_TRUE(wiring::Contains(acts, "SidecarRecordEraseStepErasing"));
  UR_EXPECT_TRUE(wiring::Contains(acts, "SidecarRecordEraseStepChecking"));
  const std::string draw = wiring::FunctionBody(page, "void Draw(const Snapshot* snapshot)");
  UR_EXPECT_TRUE(wiring::Contains(
      draw, "SetStepBack(finds || Acts(step) || asked_.what != What::Nothing"));
  // shown again, the page doesn't open its erasure anew
  const std::string start = wiring::FunctionBody(page, "void start() const");
  UR_EXPECT_TRUE(wiring::Before(start, "std::exchange(*opened_, true)", "openSession("));
}

UR_TEST(SidecarRecordErase_EachWayThereNamesWhatItIsOf) {
  const std::string row = wiring::FunctionBody(wiring::ReadCode("sidecar/bot/ThreadRow.cpp"),
                                               "void ThreadRow::ShowMore(");
  UR_EXPECT_TRUE(wiring::Contains(row, "!row.entry_ids.empty()"));
  UR_EXPECT_TRUE(wiring::Contains(row, "links->erase(run, entries)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/RunScreen.cpp"),
                                  "RecordEraseSessionRoute(run_)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/SessionsScreen.cpp"),
                                  "RecordEraseSessionRoute(key)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/settings/PrivacyScreen.cpp"),
                                  "open(RecordEraseRoute())"));
}

// Another's text stays one line, and turns nothing around it.
UR_TEST(SidecarRecordErase_ALabelIsPlainAndOnOneLine) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "InSentence(account::OneLineOf(text))"));
  UR_EXPECT_FALSE(wiring::Contains(page, "SetTitle(found.label"));
  const std::string line = wiring::FunctionBody(
      wiring::ReadCode("sidecar/account/AgentAccessWords.cpp"), "std::string OneLineOf(");
  for (const char* end : {"\\n", "\\r", "\\u2028", "\\u2029"})
    UR_EXPECT_TRUE(wiring::Contains(line, end));
  // the window is named by the question alone
  UR_EXPECT_TRUE(wiring::Contains(page, "SetTitle(plan ? TitleOf(plan->subject)"));
}
