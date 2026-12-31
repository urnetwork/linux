// The three pages that bring files into the storage in use and keep copies of it: the
// person's answer names the number they saw, the page opens by itself where the sdk says, the
// 12 words are wiped, and a copy is never called more than it is. They need GTK and the SDK,
// so they are read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

std::string Join() { return wiring::ReadCode("sidecar/storage/StorageJoinScreen.cpp"); }
std::string Back() { return wiring::ReadCode("sidecar/storage/StorageBringBackScreen.cpp"); }
std::string Copies() { return wiring::ReadCode("sidecar/storage/StorageCopiesScreen.cpp"); }

}  // namespace

UR_TEST(SidecarStorageJoin_TheAnswerNamesTheNumberThatWasShown) {
  const std::string page = Join();
  UR_EXPECT_TRUE(wiring::Contains(page, "version = now.number_version"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.answer(version, yes);"));
  // nothing answers but a press of the person's
  UR_EXPECT_TRUE(wiring::Contains(page, "now.can_answer && state == urnet::SidecarStorageJoinCompare"));
  UR_EXPECT_TRUE(wiring::Contains(page, "now.can_answer && state == urnet::SidecarStorageJoinAsk"));
}

// A copy whose changes are nowhere else is deleted by the question's yes alone.
UR_TEST(SidecarStorageCopies_ACopyWithChangesOfItsOwnIsDeletedAfterAQuestion) {
  const std::string page = Copies();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.delete_(key)"));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(page, "void AskDelete("),
                                "\"storage_copy_delete_body\"", "c.delete_(key)"));
}

// It comes by itself where the sdk says so, and the sdk alone remembers that it did.
UR_TEST(SidecarStorageJoin_TheShellOpensItWhereTheSdkSaysSo) {
  const std::string frame = wiring::ReadCode("sidecar/ShellFrame.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      frame, "if (state.opensStorageJoin && content_.get_mapped()) OpenStorageJoin();"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(frame, "void ShellFrame::OpenStorageJoin()"),
                                  "if (!window || over_) return;"));
  UR_EXPECT_FALSE(wiring::Contains(Join(), "prefs::"));
}

UR_TEST(SidecarStorageJoin_EachReaderIsAnsweredByItsKey) {
  const std::string readers = wiring::FunctionBody(Join(), "void DrawReaders(");
  for (const char* call : {"c.allowReaders(key);", "c.leaveOut(key);"})
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(readers, call));
}

UR_TEST(SidecarStorageBringBack_TheWordsAreWiped) {
  const std::string page = Back();
  const std::string send = wiring::FunctionBody(page, "void SendWords()");
  UR_EXPECT_TRUE(wiring::Before(send, "c.open(*typed)", "api_keys::Wipe(*typed);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "~BringBackScreen() override { ClearWords(); }"));
  UR_EXPECT_TRUE(wiring::Contains(
      page, "if (!At(urnet::SidecarStorageBringBackWords)) ClearWords();"));
  for (const char* tells : {"g_message(", "g_warning(", "g_info(", "g_debug("})
    UR_EXPECT_FALSE(wiring::Contains(page, tells));
}

// A part that was deleted for good is ticked by the person alone, and one that can't come has
// no tick.
UR_TEST(SidecarStorageBringBack_TicksAreTheSdks) {
  const std::string parts = wiring::FunctionBody(Back(), "void DrawParts()");
  UR_EXPECT_TRUE(wiring::Contains(parts, "if (chooses && part.can_choose) {"));
  UR_EXPECT_TRUE(wiring::Contains(parts, "row.SetSwitch(part.chosen,"));
  UR_EXPECT_TRUE(wiring::Contains(parts, "row.SetSwitch(now_.all_chosen,"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(Back(), "now_.can_bring"));
}

// That somebody new could read it, and that git's history can't come back yet, is said in the
// list, before anything is chosen, and a clash of git's has a reason of its own.
UR_TEST(SidecarStorageBringBack_WhatCantComeBackSaysWhy) {
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(Back(), "void DrawParts()"),
                                "part.stayed_id == urnet::SidecarStorageStaysNewReaders ||",
                                "note += \"\\n\" + StaysText(part.stayed_id);"));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(Back(), "void DrawParts()"),
                                "part.stayed_id == urnet::SidecarStorageStaysGit ||",
                                "note += \"\\n\" + StaysText(part.stayed_id);"));
  const std::string words = wiring::ReadCode("sidecar/storage/StorageBrought.hpp");
  UR_EXPECT_TRUE(wiring::Before(words, "id == urnet::SidecarStorageStaysNewReaders)",
                                "\"storage_stays_new_readers\""));
  UR_EXPECT_TRUE(wiring::Before(words, "id == urnet::SidecarStorageStaysGit)", "\"storage_stays_git\""));
  UR_EXPECT_TRUE(
      wiring::Before(words, "id == urnet::SidecarStorageStaysGitFile)", "\"storage_stays_git_file\""));
  UR_EXPECT_TRUE(wiring::Before(wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp"),
                                "reason == \"git\"", "\"storage_clash_git\""));
}

// Taking the holder's place loses what the copy doesn't have, so the sdk's question lists it
// over the button, and the yes names the question that was read.
UR_TEST(SidecarStorageCopies_TakingOverIsAskedWithWhatIsLost) {
  const std::string page = Copies();
  const std::string asks = wiring::FunctionBody(page, "void DrawQuestion(");
  UR_EXPECT_TRUE(wiring::Contains(asks, "face.id = asked.question_version;"));
  UR_EXPECT_TRUE(wiring::Contains(asks, "face.act->approves = true;"));
  UR_EXPECT_TRUE(wiring::Before(asks, "version = asked.question_version", "c.confirmTakeOver(version)"));
  UR_EXPECT_TRUE(wiring::Before(asks, "if (!asked.missing_known) {", "ValuesOf(asked.missing_names)"));
  for (const char* call : {"c.askTakeOver(key)", "c.confirmTakeOver(", "c.cancelTakeOver()",
                           "c.remove(key)"})
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, call));
}

// "Everything is in your network's storage" stands under one state alone.
UR_TEST(SidecarStorageJoin_NothingIsCalledWholeThatIsNot) {
  const std::string words = wiring::ReadCode("sidecar/storage/StorageBrought.hpp");
  UR_EXPECT_TRUE(wiring::Before(words, "id == urnet::SidecarStorageJoinDone)", "\"storage_join_done\""));
  UR_EXPECT_TRUE(
      wiring::Before(words, "id == urnet::SidecarStorageJoinDoneSome)", "\"storage_join_done_some\""));
}

// Never "safe", "backed up" or "complete".
UR_TEST(SidecarStorageCopies_ACopyIsNeverCalledMoreThanItIs) {
  std::string page = Copies();
  for (char& c : page) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
  for (const char* word : {"safe", "backed up", "backup", "complete"})
    UR_EXPECT_FALSE(wiring::Contains(page, word));
}
