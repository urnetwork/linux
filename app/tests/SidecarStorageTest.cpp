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
  for (const bool pro : {false, true}) {
    const auto key = [pro](const char* blocked, bool space = false) {
      return KeyOf(MoveBlockedWords(blocked, pro, space));
    };
    UR_EXPECT_TRUE(key("").empty());
    UR_EXPECT_TRUE(key("device") ==
                   (pro ? "storage_move_blocked_device_pro" : "storage_move_blocked_device"));
    UR_EXPECT_TRUE(key("owner") == "storage_move_blocked_owner");
    UR_EXPECT_TRUE(key("update") == "storage_move_blocked_update");
    UR_EXPECT_TRUE(key("let_in") == "storage_move_blocked_let_in");
    UR_EXPECT_TRUE(key("repo_admin") == "storage_move_blocked_repo_admin");
    UR_EXPECT_TRUE(key("room", true) == "storage_move_blocked_room");
    UR_EXPECT_TRUE(key("room", false) == "storage_move_wait_room");
    UR_EXPECT_TRUE(key("busy") == "storage_move_blocked_busy");
    UR_EXPECT_TRUE(key("connection") == "storage_move_wait_connection");
    UR_EXPECT_TRUE(key("server") == "storage_move_wait_server");
    UR_EXPECT_TRUE(key("refused") == "storage_move_blocked_refused");
    // one that a newer sdk has still stops the move
    UR_EXPECT_TRUE(key("later") == "storage_move_blocked_refused");
  }
}

UR_TEST(AMoveSaysWhatItWaitsForAndNothingOfThisComputerForAnother) {
  using urnw::sidecar::storage::MoveWaitWords;
  const auto key = [](const char* waits, bool here, bool more = false) {
    return KeyOf(MoveWaitWords(waits, here, more));
  };
  for (const bool here : {true, false}) {
    UR_EXPECT_TRUE(key("", here).empty());
    UR_EXPECT_TRUE(key("later", here).empty());
    // each has its own place on the page
    UR_EXPECT_TRUE(key("device", here).empty());
    UR_EXPECT_TRUE(key("removed_device", here).empty());
    UR_EXPECT_TRUE(key("server", here) == "storage_move_wait_server");
    UR_EXPECT_TRUE(key("credit", here) == "storage_move_wait_credit");
    UR_EXPECT_TRUE(key("payment", here) == "storage_move_wait_payment");
    UR_EXPECT_TRUE(key("approval", here) == "storage_move_wait_approval");
  }
  UR_EXPECT_TRUE(key("connection", true) == "storage_move_wait_connection");
  UR_EXPECT_TRUE(key("unmetered", true) == "storage_move_wait_connection");
  UR_EXPECT_TRUE(key("room", true) == "storage_move_wait_room");
  UR_EXPECT_TRUE(key("room", false) == "storage_move_wait_room_there");
  UR_EXPECT_TRUE(key("session", true) == "storage_move_wait_session");
  UR_EXPECT_TRUE(key("session", true, true) == "storage_move_wait_session_more");
  for (const char* own : {"connection", "unmetered", "session"}) {
    UR_EXPECT_TRUE(key(own, false).empty());
  }
}

UR_TEST(ASecondDevicesPartSaysWhatIsDone) {
  using urnw::sidecar::storage::MovePartWords;
  using urnw::sidecar::storage::MovePhaseWords;
  UR_EXPECT_TRUE(KeyOf(MovePhaseWords("wait")) == "storage_move_wait_first");
  UR_EXPECT_TRUE(KeyOf(MovePhaseWords("switch")) == "storage_move_switch");
  UR_EXPECT_TRUE(KeyOf(MovePhaseWords("together")) == "storage_move_together");
  for (const char* files : {"", "files", "later"}) {
    UR_EXPECT_TRUE(KeyOf(MovePhaseWords(files)).empty());
  }
  UR_EXPECT_TRUE(KeyOf(MovePartWords("waiting", "device")) == "storage_move_device_waits");
  UR_EXPECT_TRUE(KeyOf(MovePartWords("waiting", "")) == "storage_move_device_waits_payment");
  UR_EXPECT_TRUE(KeyOf(MovePartWords("moved", "")) == "storage_repo_moved");
  UR_EXPECT_TRUE(KeyOf(MovePartWords("paused", "")) == "burner_paused");
  UR_EXPECT_TRUE(KeyOf(MovePartWords("failed", "")) == "storage_move_stopped");
  for (const char* none : {"moving", "none", "later"}) {
    UR_EXPECT_TRUE(KeyOf(MovePartWords(none, "")).empty());
  }
}

UR_TEST(AMoveOnAnotherDeviceSaysWhatThatOneNeeds) {
  using urnw::sidecar::storage::HasMover;
  using urnw::sidecar::storage::MoveDeviceWords;
  const auto key = [](const char* step, bool mine, bool phone, bool away) {
    return KeyOf(MoveDeviceWords(step, mine, phone, away));
  };
  UR_EXPECT_TRUE(key("moving", false, false, false) == "storage_move_done_by");
  UR_EXPECT_TRUE(key("moving", false, true, false) == "storage_move_done_by_phone");
  UR_EXPECT_TRUE(key("moving", false, false, true) == "storage_moving_waits");
  UR_EXPECT_TRUE(key("moving", false, true, true) == "storage_move_open_there");
  UR_EXPECT_TRUE(key("paused", false, false, false) == "storage_move_open_there");
  // a pause that this device can end isn't ended there
  UR_EXPECT_TRUE(key("paused", true, false, false) == "storage_move_done_by");
  UR_EXPECT_TRUE(key("failed", false, true, false) == "storage_move_stopped_there");
  for (const char* step : {"account", "moving", "paused", "lost"}) UR_EXPECT_TRUE(HasMover(step));
  for (const char* step : {"offer", "ask", "unpaid", "failed", "done"})
    UR_EXPECT_FALSE(HasMover(step));
}

UR_TEST(OnlyAYesThatWouldBeRefusedWithoutThePasswordWaitsForIt) {
  using urnw::sidecar::storage::NeedsPassword;
  for (const bool letsIn : {false, true}) {
    UR_EXPECT_TRUE(NeedsPassword("ask", letsIn));
    UR_EXPECT_TRUE(NeedsPassword("lost", letsIn));
    UR_EXPECT_TRUE(NeedsPassword("offer", letsIn) == letsIn);
    for (const char* step : {"new", "review", "unpaid", "moving"})
      UR_EXPECT_FALSE(NeedsPassword(step, letsIn));
  }
}

UR_TEST(TheCreditThatIsMissingIsNeverSaidTooSmall) {
  using urnw::sidecar::storage::UpToCent;
  UR_EXPECT_TRUE(UpToCent(0) == 0);
  UR_EXPECT_TRUE(UpToCent(-5) == 0);
  UR_EXPECT_TRUE(UpToCent(1) == 10'000'000);
  UR_EXPECT_TRUE(UpToCent(10'000'000) == 10'000'000);
  UR_EXPECT_TRUE(UpToCent(1'234'567'890) == 1'240'000'000);
}

UR_TEST(AStoppedMoveSaysWhyAndAnUnknownStepIsKnownAsOne) {
  using urnw::sidecar::storage::IsMoveStep;
  using urnw::sidecar::storage::MoveFailedWords;
  UR_EXPECT_TRUE(KeyOf(MoveFailedWords("STORAGE_NO_ROOM")) == "storage_move_no_room");
  UR_EXPECT_TRUE(KeyOf(MoveFailedWords("STORAGE_REFUSED")) == "storage_move_blocked_refused");
  UR_EXPECT_TRUE(KeyOf(MoveFailedWords("")) == "storage_move_stopped");
  UR_EXPECT_TRUE(KeyOf(MoveFailedWords("STORAGE_LATER")) == "storage_move_stopped");
  UR_EXPECT_TRUE(IsMoveStep("offer"));
  UR_EXPECT_TRUE(IsMoveStep("ask"));
  UR_EXPECT_TRUE(IsMoveStep("lost"));
  UR_EXPECT_FALSE(IsMoveStep("later"));
}

}  // namespace
