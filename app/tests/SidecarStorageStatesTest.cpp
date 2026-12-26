// What Storage says of itself (sidecar/storage/StorageScreen.cpp): why it isn't open, why a
// device keeps its own, and which repository opens while its storage is away. The page needs
// GTK and the SDK, so it is read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace wiring = urnw::testing::wiring;

namespace {
std::string Page() { return wiring::ReadCode("sidecar/storage/StorageScreen.cpp"); }
}  // namespace

UR_TEST(SidecarStorageStates_EachReasonThatItIsNotOpenHasItsWords) {
  const std::string page = Page();
  const std::string words = wiring::FunctionBody(page, "std::string NotOpenText(");
  for (const auto& [id, key] : {std::pair<const char*, const char*>{"Unsupported", "unsupported"},
                                {"Held", "held"},
                                {"DiskFull", "disk_full"},
                                {"Unreachable", "unreachable"}}) {
    UR_EXPECT_TRUE(wiring::Before(words, std::string("SidecarStorageNotOpen") + id,
                                  std::string("\"storage_not_open_") + key + "\""));
  }
  // one that this app doesn't know is the last of them
  UR_EXPECT_TRUE(wiring::Before(words, "\"storage_not_open_unreachable\"",
                                "\"storage_not_open_failed\""));
  UR_EXPECT_TRUE(wiring::Contains(page, "notOpen_.Show(snapshot ? NotOpenText("));
}

UR_TEST(SidecarStorageStates_AStoreOfItsOwnIsSaidAndAnUnknownReasonIsNot) {
  const std::string words = wiring::FunctionBody(Page(), "std::string ApartText(");
  UR_EXPECT_TRUE(wiring::Before(words, "SidecarStorageApartKeeps", "\"storage_apart_keeps_own\""));
  UR_EXPECT_TRUE(wiring::Before(words, "SidecarStorageApartOutside", "\"storage_apart_outside\""));
  UR_EXPECT_TRUE(wiring::Before(words, "\"storage_apart_outside\"", "return {};"));
}

UR_TEST(SidecarStorageStates_KeptOfflineShowsTheSnapshot) {
  const std::string kept = wiring::FunctionBody(Page(), "void DrawKept(");
  UR_EXPECT_TRUE(wiring::Contains(kept, "repository && repository->can_keep_offline"));
  UR_EXPECT_TRUE(wiring::Before(kept, "row.SetSwitch(repository->keeps_offline,",
                                "c.setRepositoryKeptOffline(key, keep)"));
  // after a press it is drawn from what was last read, and waits for the answer
  UR_EXPECT_TRUE(wiring::Before(kept, "c.setRepositoryKeptOffline(key, keep)",
                                "DrawKept(OpenRepository())"));
  UR_EXPECT_TRUE(wiring::Contains(kept, "row.SetBusy(shown_->act_id == urnet::SidecarStorageActOffline)"));
}

UR_TEST(SidecarStorageStates_ARestoreSaysWhatComesBack) {
  const std::string page = wiring::ReadCode("sidecar/account/RestoreScreen.cpp");
  UR_EXPECT_TRUE(wiring::Before(page, "\"storage_restore_made\"", "\"storage_restore_erased\""));
  // with no date nothing is claimed of one
  UR_EXPECT_TRUE(wiring::Before(page, "has && picked.time_millis > 0", "\"storage_import_erased\""));
}

// Once a plan with storage has ended the app itself moves the files, with no command to run.
UR_TEST(SidecarStorageStates_HostedFilesMoveFromTheApp) {
  const std::string page = wiring::ReadCode("sidecar/bot/compute/ComputeScreen.cpp");
  UR_EXPECT_FALSE(wiring::Contains(page, "ur storage"));
  UR_EXPECT_TRUE(wiring::Before(page, "\"compute_storage_move_home\"", "Route{\"ST7\"}"));
}
