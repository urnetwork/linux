// The three pages that bring files into the storage in use and keep copies of it: the
// person's answer names the number they saw, the page that opens by itself does so once, the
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

UR_TEST(SidecarStorageJoin_ItOpensByItselfOnce) {
  const std::string first = wiring::FunctionBody(Join(), "void Ask()");
  UR_EXPECT_TRUE(wiring::Contains(first, "if (!asks_ || asked_ || !get_mapped()) return;"));
  UR_EXPECT_TRUE(wiring::Before(first, "prefs::kStorageJoinShownKey, \"\") == network) return;",
                                "prefs::Set(prefs::kStorageJoinShownKey, network);"));
  UR_EXPECT_TRUE(wiring::Before(first, "prefs::Set(prefs::kStorageJoinShownKey, network);",
                                "context_.over("));
  // put off, it is not answered
  const std::string foot = wiring::FunctionBody(Join(), "void DrawFoot(");
  UR_EXPECT_TRUE(wiring::Contains(
      foot, "T_(\"not_now\", \"Not now\"), [this] { context().back(); }"));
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

// Taking the holder's place loses what only the holder had, so it is asked first, with the
// time until which the copy has everything.
UR_TEST(SidecarStorageCopies_TakingOverIsAskedWithItsTime) {
  const std::string page = Copies();
  const std::string asks = wiring::FunctionBody(page, "void AskTakeOver(");
  UR_EXPECT_TRUE(wiring::Contains(asks, "MomentText(copy.current_at_millis)"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.takeOver(key)"));
  UR_EXPECT_TRUE(wiring::Contains(asks, "c.takeOver(key)"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.remove(key)"));
}

// Never "safe", "backed up" or "complete".
UR_TEST(SidecarStorageCopies_ACopyIsNeverCalledMoreThanItIs) {
  std::string page = Copies();
  for (char& c : page) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
  for (const char* word : {"safe", "backed up", "backup", "complete"})
    UR_EXPECT_FALSE(wiring::Contains(page, word));
}
