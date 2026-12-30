// What Storage says of itself (sidecar/storage/StorageScreen.cpp): why it isn't open, why a
// device keeps its own, and which repository opens while its storage is away. The page needs
// GTK and the SDK, so it is read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <cctype>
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

// A store of this device's own has a row that brings its files in, first of all, and no
// sentence that it can't.
UR_TEST(SidecarStorageStates_AStoreOfItsOwnHasItsRow) {
  const std::string page = Page();
  const std::string words = wiring::ReadCode("sidecar/storage/StorageBrought.hpp");
  for (const char* cant : {"storage_apart_keeps_own", "storage_apart_outside"}) {
    UR_EXPECT_FALSE(wiring::Contains(page, cant));
    UR_EXPECT_FALSE(wiring::Contains(words, cant));
  }
  UR_EXPECT_TRUE(wiring::Contains(
      page, "if (!storage.join_state_id.empty()) keys.insert(keys.begin(), \"join\");"));
  UR_EXPECT_TRUE(wiring::Contains(page, "context().open(Route{kStorageJoin});"));
  UR_EXPECT_TRUE(wiring::Contains(page, "if (storage.can_keep_copies) keys.push_back(\"copies\");"));
  UR_EXPECT_TRUE(wiring::Before(page, "if (storage.can_export) keys.push_back(\"export\");",
                                "if (storage.can_bring_back) keys.push_back(\"back\");"));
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

// Whether a text sends the person to `ur storage`, and doesn't only end a word there ("your
// storage").
bool NamesTheCommand(const std::string& text) {
  static const std::string kCommand = "ur storage";
  for (size_t at = text.find(kCommand); at != std::string::npos; at = text.find(kCommand, at + 1)) {
    if (at == 0 || !std::isalpha(static_cast<unsigned char>(text[at - 1]))) return true;
  }
  return false;
}

UR_TEST(SidecarStorageStates_TheCommandIsToldFromYourStorage) {
  UR_EXPECT_TRUE(NamesTheCommand("Run ur storage move in a terminal"));
  UR_EXPECT_TRUE(NamesTheCommand("your storage: `ur storage move`"));
  UR_EXPECT_TRUE(NamesTheCommand("ur storage"));
  UR_EXPECT_FALSE(NamesTheCommand("Your storage is full, and your storage waits"));
}

// Once a plan with storage has ended both pages say it with the sdk's own lines, and its
// buttons open the pages that bring the files home.
UR_TEST(SidecarStorageStates_APlansEndIsSaidOnBothPages) {
  for (const char* file :
       {"sidecar/bot/compute/ComputeScreen.cpp", "sidecar/storage/StorageScreen.cpp"}) {
    const std::string page = wiring::ReadCode(file);
    UR_EXPECT_FALSE(NamesTheCommand(page));
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "planEnd_.Show("));
  }
  const std::string card = wiring::FunctionBody(
      wiring::ReadCode("sidecar/storage/StorageLines.cpp"), "void PlanEndCard::Show(");
  UR_EXPECT_TRUE(wiring::Contains(card, "ValuesOf(end->lines)"));
  UR_EXPECT_TRUE(wiring::Contains(card, "ValuesOf(end->buttons)"));
  // where the storage can't be asked, the balance itself says that the files will go
  const std::string balance = wiring::ReadCode("sidecar/bot/compute/ComputeScreen.cpp");
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(balance, "void ComputeScreen::DrawFilesGo("),
                                "filesGoDays_ > 0 && !planEnd_.get_visible()",
                                "\"compute_storage_delete_days\""));
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(balance, "DrawFilesGo();"));
}

// The sdk writes no line for these: two storages that are brought together, the network's
// settings that wait for somebody, the plan's end, and the lists of a move that lost its
// storage. The page says them beside the sdk's lines.
UR_TEST(SidecarStorageStates_TheMoveSaysWhatTheSdksLinesLeaveToThePage) {
  const std::string page = wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp");
  const std::string plan = wiring::FunctionBody(page, "bool HasPlan() const");
  for (const char* when : {"SidecarStorageMoveStepSettings", "SidecarStorageMoveDirectionNone",
                           "SidecarStorageMoveStepNew", "SidecarStorageMoveStepReview"})
    UR_EXPECT_TRUE_MSG(when, wiring::Contains(plan, when));
  const std::string facts = wiring::FunctionBody(page, "FactsCard::Facts PlanFacts(");
  for (const char* fact : {"\"bot_sessions_switch_from\"", "\"bot_sessions_switch_to\"",
                           "\"storage_move_size\"", "\"storage_move_room\"", "TimeLeft(move)"})
    UR_EXPECT_TRUE_MSG(fact, wiring::Contains(facts, fact));
  // a room that nobody knows is not none
  UR_EXPECT_TRUE(wiring::Before(facts, "if (0 <= move.room_byte_count)", "\"storage_move_room\""));
  const std::string shown = wiring::FunctionBody(page, "void ShowClash()");
  UR_EXPECT_TRUE(wiring::Contains(shown, "if (HasPlan()) facts = PlanFacts(*move());"));
  UR_EXPECT_TRUE(wiring::Contains(
      shown, "settings_->set_visible(At(urnet::SidecarStorageMoveStepSettings));"));
  UR_EXPECT_TRUE(wiring::Contains(shown, "ends_->set_visible(ends != 0);"));
  UR_EXPECT_TRUE(wiring::Before(shown, "grace_ends_at_millis", "\"storage_ends_on\""));
  for (const char* words : {"\"storage_move_settings\"", "\"storage_move_where\"",
                            "\"storage_move_turn_on_first\""})
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, words));
  UR_EXPECT_TRUE(wiring::Contains(page, "turnOnFirst_->set_visible(!keys.empty());"));
  UR_EXPECT_TRUE(wiring::Contains(page, "leftTitle_->set_visible(!keys.empty());"));
  UR_EXPECT_TRUE(wiring::Contains(page, "\"storage_move_left_title\""));
}

// "Moved 5 GB to this device": the device the app runs on is no name in a sentence.
UR_TEST(SidecarStorageStates_AMoveThatEndedHereSaysThisDevice) {
  const std::string line = wiring::FunctionBody(
      wiring::ReadCode("sidecar/storage/StorageLines.cpp"), "std::string LineText(");
  UR_EXPECT_TRUE(wiring::Before(line, "place.here && line.word_id == \"storage_move_done\"",
                                "\"storage_move_done_here\""));
  const std::string page = wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "SaidPlace{PlaceName(move->to), IsHere(move->to)}"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "bool IsHere("), "place->this_device"));
}

// A computer that is out of the network and still keeps its storage (PORTING-F-home 3e):
// one row beside the words, and the Storage page on the daemon's controller, reading and
// exporting and nothing else.
UR_TEST(SidecarStorageStates_AStorageKeptOutOfTheNetworkIsReached) {
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/Host.cpp"),
                                  "reading.state.signedOutStorage = daemon.signed_out_storage;"));
  const std::string words = wiring::FunctionBody(wiring::ReadCode("sidecar/Screen.cpp"),
                                                 "void Screen::ShowHostState() {");
  UR_EXPECT_TRUE(wiring::Before(words, "if (state.signedOutStorage) {",
                                "context_.open({storage::kSignedOutStorage});"));
  const std::string page = wiring::ReadCode("sidecar/storage/StorageScreen.cpp");
  UR_EXPECT_TRUE(wiring::Before(page, "daemon.openSignedOutStorageViewController(now)",
                                "return sidecar.openStorageViewController(api);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "snapshot->read->state == urnet::SidecarReadNotAllowed"));
  UR_EXPECT_TRUE(wiring::Contains(page, "areas.AddScreen(kSignedOutStorage,"));
}

// Signing out of a computer that was removed and still keeps its storage (PORTING-F-home
// 3e): the app says it has the words, never calls that storage this device's alone, names
// the others and offers Export before the yes.
UR_TEST(SidecarStorageStates_ARemovedComputersSignOutSaysWhatGoes) {
  const std::string ask = wiring::ReadCode("sidecar/account/SignOutAsk.cpp");
  UR_EXPECT_TRUE(wiring::Before(ask, "c.setShowsRemoved(true);", "c.ask();"));
  UR_EXPECT_TRUE(wiring::Before(ask, "if (!now.removed) {", "\"sign_out_storage_own\""));
  for (const char* words : {"\"sign_out_storage_removed_servers\"", "\"sign_out_storage_removed\"",
                            "\"sign_out_storage_removed_others\"", "\"storage_export\""}) {
    UR_EXPECT_TRUE_MSG(words, wiring::Before(ask, "if (!now.removed) {", words));
  }
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("MainWindow.cpp"),
                                  "out ? sidecar::storage::kSignedOutStorage : \"ST3\""));
}

// What no check shows of a mentor's machines stands under the mentor, whole
// (PORTING-F-access, MentorNote).
UR_TEST(SidecarStorageStates_TheMentorsNoteStandsUnderTheMentor) {
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/compute/AmplifiersScreen.cpp"),
                                  "Shown(snapshot.mentor_note)"));
}
