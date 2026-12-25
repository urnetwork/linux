// How the size of what is stored is written (sidecar/KitRules.hpp), and what a move of it
// says by its ids (sidecar/storage/StorageMoveRules.hpp).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <cstdint>
#include <string>

#include "sidecar/KitRules.hpp"
#include "sidecar/storage/StorageMoveRules.hpp"

namespace {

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

UR_TEST(AMoveThatCantBeginSaysWhy) {
  using urnw::sidecar::storage::MoveBlockedWords;
  UR_EXPECT_TRUE(KeyOf(MoveBlockedWords("")).empty());
  UR_EXPECT_TRUE(KeyOf(MoveBlockedWords("device")) == "storage_move_blocked_device");
  UR_EXPECT_TRUE(KeyOf(MoveBlockedWords("owner")) == "storage_move_blocked_owner");
  UR_EXPECT_TRUE(KeyOf(MoveBlockedWords("update")) == "storage_move_blocked_update");
  UR_EXPECT_TRUE(KeyOf(MoveBlockedWords("busy")) == "storage_move_blocked_busy");
  UR_EXPECT_TRUE(KeyOf(MoveBlockedWords("connection")) == "storage_move_wait_connection");
  UR_EXPECT_TRUE(KeyOf(MoveBlockedWords("server")) == "storage_move_wait_server");
  UR_EXPECT_TRUE(KeyOf(MoveBlockedWords("refused")) == "storage_move_blocked_refused");
  // one that a newer sdk has still stops the move
  UR_EXPECT_TRUE(KeyOf(MoveBlockedWords("later")) == "storage_move_blocked_refused");
}

UR_TEST(AMoveSaysWhatItWaitsForAndNothingOfThisComputerForAnother) {
  using urnw::sidecar::storage::MoveWaitWords;
  for (const bool here : {true, false}) {
    UR_EXPECT_TRUE(KeyOf(MoveWaitWords("", here)).empty());
    UR_EXPECT_TRUE(KeyOf(MoveWaitWords("later", here)).empty());
    UR_EXPECT_TRUE(KeyOf(MoveWaitWords("server", here)) == "storage_move_wait_server");
    UR_EXPECT_TRUE(KeyOf(MoveWaitWords("credit", here)) == "storage_move_wait_credit");
  }
  UR_EXPECT_TRUE(KeyOf(MoveWaitWords("connection", true)) == "storage_move_wait_connection");
  UR_EXPECT_TRUE(KeyOf(MoveWaitWords("room", true)) == "storage_move_wait_room");
  UR_EXPECT_TRUE(KeyOf(MoveWaitWords("unmetered", true)) == "storage_move_wait_unmetered");
  for (const char* own : {"connection", "room", "unmetered"}) {
    UR_EXPECT_TRUE(KeyOf(MoveWaitWords(own, false)).empty());
  }
}

UR_TEST(AMoveOnAnotherDeviceSaysWhatThatOneNeeds) {
  using urnw::sidecar::storage::HasMover;
  using urnw::sidecar::storage::MoveDeviceWords;
  UR_EXPECT_TRUE(KeyOf(MoveDeviceWords(false, false)) == "storage_move_done_by");
  UR_EXPECT_TRUE(KeyOf(MoveDeviceWords(true, false)) == "storage_move_done_by_phone");
  UR_EXPECT_TRUE(KeyOf(MoveDeviceWords(false, true)) == "storage_moving_waits");
  UR_EXPECT_TRUE(KeyOf(MoveDeviceWords(true, true)) == "storage_move_open_there");
  for (const char* step : {"account", "moving", "paused", "lost"}) UR_EXPECT_TRUE(HasMover(step));
  for (const char* step : {"offer", "unpaid", "failed", "done"}) UR_EXPECT_FALSE(HasMover(step));
}

UR_TEST(AStoppedMoveSaysWhyAndAnUnknownStepIsKnownAsOne) {
  using urnw::sidecar::storage::IsMoveStep;
  using urnw::sidecar::storage::MoveFailedWords;
  UR_EXPECT_TRUE(KeyOf(MoveFailedWords("STORAGE_NO_ROOM")) == "storage_move_no_room");
  UR_EXPECT_TRUE(KeyOf(MoveFailedWords("STORAGE_REFUSED")) == "storage_move_blocked_refused");
  UR_EXPECT_TRUE(KeyOf(MoveFailedWords("")) == "storage_move_stopped");
  UR_EXPECT_TRUE(KeyOf(MoveFailedWords("STORAGE_LATER")) == "storage_move_stopped");
  UR_EXPECT_TRUE(IsMoveStep("offer"));
  UR_EXPECT_TRUE(IsMoveStep("lost"));
  UR_EXPECT_FALSE(IsMoveStep("later"));
}

}  // namespace
