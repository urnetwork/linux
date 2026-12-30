// The text of a transcript's row, in blocks: what a piece of a streamed answer lays
// out again, however long the answer is (sidecar/bot/ThreadText.hpp).
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/SentDraft.hpp"
#include "sidecar/bot/ThreadText.hpp"

using namespace urnw::sidecar::bot;

namespace {

std::string Joined(const TextBlocks& blocks) {
  std::string text;
  for (size_t i = 0; i < blocks.count(); ++i) {
    text += blocks.Shown(i);
    if (i + 1 < blocks.count()) text += '\n';
  }
  return text;
}

}  // namespace

UR_TEST(APieceOfAnAnswerChangesItsLastBlockAlone) {
  TextBlocks blocks;
  std::string whole;
  for (int line = 0; line < 4000; ++line) {
    const std::string piece = "line " + std::to_string(line) + " of a long answer\n";
    const size_t before = blocks.count();
    const size_t changed = blocks.Append(piece);
    whole += piece;
    // the last one, or the one it began
    UR_EXPECT_TRUE(before == 0 ? changed == 0 : changed + 1 >= before);
    UR_EXPECT_TRUE(blocks.count() - changed <= 2);
  }
  UR_EXPECT_TRUE(blocks.count() > 20);
  UR_EXPECT_TRUE(blocks.byteCount() == whole.size());
}

UR_TEST(ABlockIsNoLongerThanItsSizeAndEndsAtALine) {
  TextBlocks blocks;
  for (int line = 0; line < 500; ++line)
    blocks.Append("a line of forty bytes, more or less, here\n");
  for (size_t i = 0; i + 1 < blocks.count(); ++i) {
    UR_EXPECT_TRUE(blocks.Shown(i).size() <= 2 * kBlockBytes);
    UR_EXPECT_FALSE(blocks.Shown(i).empty());
    // the line break between two blocks is the space between their labels
    UR_EXPECT_TRUE(blocks.Shown(i).back() != '\n');
  }
}

UR_TEST(APieceMayEndAnywhereInsideALine) {
  std::string text;
  for (int i = 0; i < 100; ++i) {
    text += "first line\nsecond line, with “quotes” and an é\n\n\tindented\n";
  }
  text += "the end without a break";
  TextBlocks whole;
  whole.Append(text);
  TextBlocks bytes;
  for (const char c : text) bytes.Append(std::string(1, c));
  UR_EXPECT_TRUE(whole.count() > 1);
  UR_EXPECT_TRUE(bytes.count() == whole.count());
  UR_EXPECT_TRUE(Joined(bytes) == text);
  UR_EXPECT_TRUE(Joined(whole) == text);
  UR_EXPECT_TRUE(bytes.byteCount() == text.size());
}

UR_TEST(ATextThatGoesOnIsToldFromAnotherOne) {
  TextBlocks blocks;
  blocks.Append("The counter starts at zero");
  UR_EXPECT_TRUE(blocks.Begins("The counter starts at zero after a restart"));
  UR_EXPECT_TRUE(blocks.Begins("The counter starts at zero"));
  UR_EXPECT_FALSE(blocks.Begins("The counter starts"));
  UR_EXPECT_FALSE(blocks.Begins("A counter starts at zero after a restart"));
  blocks.Clear();
  UR_EXPECT_TRUE(blocks.count() == 0);
  UR_EXPECT_TRUE(blocks.Begins("anything"));
}

UR_TEST(AFoldedTextShowsItsEndWhileItIsWritten) {
  const std::string text = "one\ntwo\nthree\nfour\nfive\n";
  UR_EXPECT_TRUE(FoldLines(text, 2, true).value_or("") == std::string("four\nfive"));
  UR_EXPECT_TRUE(FoldLines(text, 2, false).value_or("") == std::string("one\ntwo"));
  // nothing to unfold where all of it fits
  UR_EXPECT_FALSE(FoldLines(text, 5, true).has_value());
  UR_EXPECT_FALSE(FoldLines("", 2, true).has_value());
}

// ---- the field of a message (T1, T5) ---------------------------------------------------------

UR_TEST(NoFieldWhereNobodyCanTakeAMessage) {
  for (const char* state : {"failed", "locked", "unavailable", "not_allowed", "", "a later one"}) {
    UR_EXPECT_TRUE(FieldOf(state, false) == Field::None);
    // what was typed before stays to be read
    UR_EXPECT_TRUE(FieldOf(state, true) == Field::Kept);
  }
  for (const char* state : {"loading", "content", "empty"}) {
    UR_EXPECT_TRUE(FieldOf(state, false) == Field::Open);
    UR_EXPECT_TRUE(FieldOf(state, true) == Field::Open);
  }
}

// ---- a prompt on its way to a joined session (T9) ------------------------------------------

UR_TEST(ASentPromptEmptiesTheFieldThatStillHoldsIt) {
  SentDraft draft;
  draft.Begin(3);
  draft.Send("run the tests");
  UR_EXPECT_FALSE(draft.Empties(3, "run the tests"));  // still on its way
  UR_EXPECT_TRUE(draft.Empties(4, "run the tests"));
  UR_EXPECT_FALSE(draft.Empties(4, "run the tests"));  // the same words, typed again
}

UR_TEST(WhatIsTypedWhileAPromptIsOnItsWayStays) {
  SentDraft draft;
  draft.Begin(0);
  draft.Send("run the tests");
  UR_EXPECT_FALSE(draft.Empties(1, "run the tests, then the linter"));
  UR_EXPECT_FALSE(draft.Empties(2, "run the tests"));  // another device's prompt arrived
  draft.Send("and now the linter");
  UR_EXPECT_FALSE(draft.Empties(3, ""));
}

// The page is opened by one line of text, and a name in it is other people's (T2).
UR_TEST(ASessionElsewhereIsOpenedByItsPartsAlone) {
  const RemoteSession asked{"device:d2", "a4", "", "Dana's\nlaptop / two", "Notes\nof 3.0"};
  const auto route = RemoteRoute(asked);
  const RemoteSession read = RemoteSessionOf(route);
  UR_EXPECT_TRUE(read.harness == "device:d2");
  UR_EXPECT_TRUE(read.agent == "a4");
  UR_EXPECT_TRUE(read.run.empty());
  UR_EXPECT_TRUE(read.name == "Dana's laptop / two");
  UR_EXPECT_TRUE(read.label == "Notes of 3.0");
  UR_EXPECT_TRUE(RemoteSessionOf(urnw::sidecar::Route{"session"}).harness.empty());
}

UR_TEST(AnotherSessionTakesNothingOfTheLastOne) {
  SentDraft draft;
  draft.Begin(0);
  draft.Send("run the tests");
  draft.Begin(7);
  UR_EXPECT_FALSE(draft.Empties(8, "run the tests"));
}

// What an open session didn't take is the person's again. A field that remembers what it gave
// back would take the same words, sent and refused a second time, for ones it has shown.
UR_TEST(WordsThatWereRefusedTwiceComeBackTwice) {
  const std::string page = urnw::testing::wiring::ReadCode("sidecar/bot/AttachedScreen.cpp");
  const size_t sends = page.find("words_.onSend");
  UR_EXPECT_TRUE(sends != std::string::npos);
  UR_EXPECT_TRUE(urnw::testing::wiring::Before(page.substr(sends), "run_->unsent_text.clear();",
                                               "DrawFoot();"));
}

// Cancel lets the draft go, and what another device saved is what the next words change.
UR_TEST(InstructionsShowWhatIsSavedOnceNothingIsDrafted) {
  const std::string page =
      urnw::testing::wiring::ReadCode("sidecar/bot/InstructionsScreen.cpp");
  const size_t draws = page.find("void InstructionsScreen::Draw(");
  UR_EXPECT_TRUE(draws != std::string::npos);
  const std::string body = page.substr(draws);
  UR_EXPECT_TRUE(urnw::testing::wiring::Contains(body, "text_->Replace(now->text);"));
  UR_EXPECT_FALSE(urnw::testing::wiring::Contains(body, "text_->Set(now->text);"));
}

// What a removed device wrote and nobody checked: said on the session's row, over the thread and
// in the switch, which goes on from the last checked part at the person's press alone.
UR_TEST(SidecarThread_WhatNobodyCheckedIsSaid) {
  namespace wiring = urnw::testing::wiring;
  const std::string sessions = wiring::ReadCode("sidecar/bot/SessionsScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(sessions, "value.not_checked ? T_(\"sessions_not_checked\""));
  const std::string sheet = wiring::ReadCode("sidecar/bot/SwitchSheet.cpp");
  UR_EXPECT_TRUE(wiring::Contains(sheet, "urnet::SidecarSessionErrorNotChecked"));
  for (const char* key : {"sessions_not_checked_title", "sessions_not_checked_body",
                          "sessions_not_checked_none", "sessions_not_checked_start"})
    UR_EXPECT_TRUE(wiring::Contains(sheet, std::string("\"") + key + "\""));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(sheet, "actions_.fromLastChecked()"));
  for (const char* page : {"sidecar/bot/SessionsScreen.cpp", "sidecar/bot/RunOpener.cpp"})
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(wiring::ReadCode(page), "c.planFromLastChecked();"));
  const std::string run = wiring::ReadCode("sidecar/bot/RunScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(run, "ValuesOf(thread_->not_checked)"));
  UR_EXPECT_TRUE(wiring::Contains(run, "\"thread_not_checked\""));
  const std::string row = wiring::ReadCode("sidecar/bot/ThreadRow.cpp");
  UR_EXPECT_TRUE(wiring::Contains(row, "urnet::SidecarThreadGoneHidden"));
  UR_EXPECT_TRUE(wiring::Contains(row, "\"thread_not_checked_part\""));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/WindowedList.cpp"), "kReadAs"));
}
