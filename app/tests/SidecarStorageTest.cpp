// How the size of what is stored is written (sidecar/KitRules.hpp), and what a move of it
// says by its ids (sidecar/storage/StorageMoveRules.hpp).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <cstdint>
#include <string>

#include "sidecar/KitRules.hpp"
#include "sidecar/storage/StorageMoveRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using urnw::sidecar::FormatStoredSize;

constexpr int64_t kGigabyte = 1'000'000'000;

// "12.4 GB" with the space that does not break
std::string Written(const std::string& number, const char* unit) {
  return number + "\u00a0" + unit;
}

UR_TEST(StoredSizesAreWrittenInTheUnitsCapsAreSetIn) {
  UR_EXPECT_TRUE(Written("0", "B") == FormatStoredSize(0));
  UR_EXPECT_TRUE(Written("999", "B") == FormatStoredSize(999));
  UR_EXPECT_TRUE(Written("1", "kB") == FormatStoredSize(1000));
  UR_EXPECT_TRUE(Written("1", "GB") == FormatStoredSize(kGigabyte));
  UR_EXPECT_TRUE(Written("50", "GB") == FormatStoredSize(50 * kGigabyte));
  UR_EXPECT_TRUE(Written("1", "TB") == FormatStoredSize(1000 * kGigabyte));
  UR_EXPECT_TRUE(Written("12.4", "GB") == FormatStoredSize(12'400'000'000));
  UR_EXPECT_TRUE(Written("12,4", "GB") == FormatStoredSize(12'400'000'000, ","));
  UR_EXPECT_TRUE(Written("134", "MB") == FormatStoredSize(134'217'728));
}

UR_TEST(StoredSizesRoundUpToTheNextUnitAndNotPastIt) {
  UR_EXPECT_TRUE(Written("1", "GB") == FormatStoredSize(999'999'999));
  UR_EXPECT_TRUE(Written("999", "MB") == FormatStoredSize(999'499'999));
  UR_EXPECT_TRUE(Written("100", "MB") == FormatStoredSize(99'960'000));
  UR_EXPECT_TRUE(Written("99.9", "MB") == FormatStoredSize(99'940'000));
  UR_EXPECT_TRUE(Written("5000", "TB") == FormatStoredSize(5'000'000 * kGigabyte));
}

std::string KeyOf(const urnw::sidecar::Words& words) { return words.key ? words.key : ""; }

UR_TEST(ASecondDevicesPartSaysWhatIsDone) {
  using urnw::sidecar::storage::MovePartWords;
  UR_EXPECT_TRUE(KeyOf(MovePartWords("waiting", "device")) == "storage_move_device_waits");
  UR_EXPECT_TRUE(KeyOf(MovePartWords("waiting", "")) == "storage_move_device_waits_payment");
  UR_EXPECT_TRUE(KeyOf(MovePartWords("moved", "")) == "storage_repo_moved");
  UR_EXPECT_TRUE(KeyOf(MovePartWords("paused", "")) == "burner_paused");
  UR_EXPECT_TRUE(KeyOf(MovePartWords("failed", "")) == "storage_move_stopped");
  for (const char* none : {"moving", "none", "later"}) {
    UR_EXPECT_TRUE(KeyOf(MovePartWords(none, "")).empty());
  }
}

// The sdk lists the lines and the buttons, and the page draws them as they come.
UR_TEST(TheMovesPageDrawsTheSdksLinesAndButtons) {
  const std::string page = wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "ValuesOf(move->lines)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "ValuesOf(move->buttons)"));
  // a yes names the plan that was drawn
  const std::string press = wiring::FunctionBody(page, "void Press(const StorageButton& button) {");
  UR_EXPECT_TRUE(wiring::Contains(press, "version = move->plan_version"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.press(version, key, id)"));
  for (const char* own : {"c.startMove(", "c.goOnWithout(", "c.pause(", "c.resume("})
    UR_EXPECT_TRUE_MSG(own, !wiring::Contains(page, own));
  // what this version doesn't know has no button
  UR_EXPECT_TRUE(wiring::Contains(page, "!IsKnownAction(button.action_id)"));
  // and a yes to all of it waits for the end of what is said
  UR_EXPECT_TRUE(wiring::Before(page, "if (button.primary && asks) {", "action.approves = true;"));
}

// The sdk has sentences of their own for a person on Pro, and a line whose id the table
// doesn't have is left out: the page would have no title and wouldn't say what moves.
UR_TEST(AMoveOnProHasItsOwnSentences) {
  const std::string lines = wiring::ReadCode("sidecar/storage/StorageLines.cpp");
  for (const char* word :
       {"storage_move_offer_title", "storage_move_offer_here", "storage_move_offer_there",
        "storage_move_offer_files", "storage_move_offer_files_time"}) {
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(lines, std::string("{\"") + word + "\""));
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(lines, std::string("{\"") + word + "_pro\""));
  }
}

// Whatever a line needs has its place, and each tone its way.
UR_TEST(EachLineOfAMoveIsDrawnByItsTone) {
  const std::string lines = wiring::ReadCode("sidecar/storage/StorageLines.cpp");
  for (const char* tone : {"Title", "Quiet", "Caution", "Good", "Waiting", "Progress", "Card"})
    UR_EXPECT_TRUE_MSG(tone,
                       wiring::Contains(lines, std::string("SidecarStorageLineTone") + tone));
  // written by a person: text alone, isolated
  UR_EXPECT_TRUE(wiring::Contains(lines, "return DeviceIn(line.name);"));
}

}  // namespace
