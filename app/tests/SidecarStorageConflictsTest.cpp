// Changes that aren't in the storage (ST20): what was made here is nowhere else, so only the
// person's presses choose, what can't be taken back asks first, and a choice holds only for the
// versions that stood there. The page needs GTK and the SDK, so it is read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/storage/StorageConflictsScreen.cpp"); }

}  // namespace

// The sdk says which choices there are, what each is called and what it asks first.
UR_TEST(SidecarStorageConflicts_TheChoicesAreTheSdks) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "for (const Choice& choice : ValuesOf(conflict.choices))"));
  UR_EXPECT_TRUE(wiring::Contains(page, "choice.asks_id.empty() ? std::nullopt"));
  const std::string label = wiring::FunctionBody(page, "std::string LabelText(");
  for (const char* id : {"LabelKeepDeleted", "LabelBringBack", "LabelKeepFile", "LabelForget",
                         "TakeAgain", "TakeMine", "TakeTheirs", "TakeBoth", "TakeDelete"})
    UR_EXPECT_TRUE_MSG(id, wiring::Contains(label, std::string("SidecarStorageConflict") + id));
  // what this version has no word for has no button
  UR_EXPECT_TRUE(wiring::Contains(page, "if (label.empty()) continue;"));
}

UR_TEST(SidecarStorageConflicts_AChoiceIsAPressForTheVersionsThatStoodThere) {
  const std::string page = Page();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.settleConflict("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "Take(card, key,"));
  const std::string take = wiring::FunctionBody(page, "void Take(");
  UR_EXPECT_TRUE(wiring::Contains(take, "c.settleConflict(key, versionKey, take);"));
  UR_EXPECT_TRUE(wiring::Contains(take, "if (alive.expired()) return;"));
  // the question stands over the card of these versions, and goes with it
  UR_EXPECT_TRUE(wiring::Before(take, "if (question) {", "Confirm(card, *question, settle);"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "void ShowCards("),
                                  "row.key + \" \" + row.version_key"));
  // nothing else is begun while one is on its way
  UR_EXPECT_TRUE(wiring::Contains(
      page, "const bool free = conflict.taking_id.empty() && !conflict.saving;"));
  UR_EXPECT_TRUE(wiring::Contains(page, "row.set_sensitive(free || busy);"));
}

// Saving it as a file stands before what deletes the only version.
UR_TEST(SidecarStorageConflicts_SavingStandsBeforeDeleting) {
  UR_EXPECT_TRUE(wiring::Before(
      Page(), "if (choice.take_id == urnet::SidecarStorageConflictTakeDelete) {", "save();"));
}

UR_TEST(SidecarStorageConflicts_TheQuestionSaysWhatIsLost) {
  const std::string question = wiring::FunctionBody(Page(), "Question QuestionOf(");
  UR_EXPECT_TRUE(wiring::Before(question, "choice.keeps_no_old_versions",
                                "\"unsent_keep_line_none\""));
  UR_EXPECT_TRUE(wiring::Before(question, "\"unsent_take_title\"", "\"unsent_take_line\""));
  UR_EXPECT_TRUE(wiring::Before(question, "if (choice.theirs_unseen)", "\"unsent_take_unseen\""));
  UR_EXPECT_TRUE(wiring::Before(question, "\"unsent_delete_title\"", "\"unsent_delete_line\""));
  // sent once more, it may arrive twice: that stands with the button
  UR_EXPECT_TRUE(wiring::Before(Page(), "choice.may_be_twice ?",
                                "\"unsent_again_twice\""));
}

// Names, folders and texts are what people keep: shown as they are, and in no log. No route
// names a file.
UR_TEST(SidecarStorageConflicts_NoNameGoesIntoALogOrARoute) {
  const std::string page = Page();
  for (const char* tells : {"g_message(", "g_warning(", "g_info(", "g_debug(", "set_markup(",
                            "route().argument", "context.route"})
    UR_EXPECT_TRUE(!wiring::Contains(page, tells));
  const std::string storage = wiring::ReadCode("sidecar/storage/StorageScreen.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(storage, "Route{\"ST20\"}"));
  UR_EXPECT_TRUE(wiring::Contains(
      storage, "if (0 < storage.conflict_count) keys.insert(keys.begin(), \"unsent\");"));
}

// Each reason why nothing was done has its own words: a full device's was told as "That didn't
// work", which the person can only try again.
UR_TEST(SidecarStorageConflicts_EachErrorOfTheSdkHasItsWords) {
  const std::string errors = wiring::FunctionBody(Page(), "std::string ErrorText(");
  UR_EXPECT_TRUE(
      wiring::Before(errors, "SidecarStorageConflictErrorNoRoom)", "\"unsaved_queue_full\""));
  const std::string sdk = wiring::ReadSdk("sidecar_storage_conflicts.go");
  if (sdk.empty()) UR_SKIP("no sdk beside this repository (set URNETWORK_SDK_SOURCE)");
  const std::vector<std::string> names =
      wiring::NamesIn(sdk, R"re((SidecarStorageConflictError\w+)\s*=\s*"\w+")re");
  UR_EXPECT_TRUE(!names.empty());
  for (const std::string& name : names)
    UR_EXPECT_TRUE_MSG(name, name == "SidecarStorageConflictErrorFailed" ||
                                 wiring::Contains(errors, "if (id == urnet::" + name + ")"));
}

// Signing out and erasing what a deleted network left take these changes along: their count is
// said, and that there may be more.
UR_TEST(SidecarStorageConflicts_WhatDeletesThemSaysSo) {
  const std::string out = wiring::ReadCode("sidecar/account/SignOutAsk.cpp");
  UR_EXPECT_TRUE(wiring::Contains(out, "UnsavedChanges(now.unsaved_change_count),"));
  UR_EXPECT_TRUE(wiring::Before(out, "now.changes_unread",
                                "\"sign_out_unsaved_changes_unknown\""));
  const std::string gone = wiring::ReadCode("sidecar/account/DeletedNetwork.cpp");
  const std::string changes = wiring::FunctionBody(gone, "void AddUnsavedChanges(");
  UR_EXPECT_TRUE(wiring::Before(changes, "now.unsaved_change_count; count > 0",
                                "\"deleted_network_unsaved_changes\""));
  UR_EXPECT_TRUE(wiring::Before(changes, "if (now.changes_unread)",
                                "\"deleted_network_unsaved_changes_unknown\""));
  // with the counts, and where nothing could be counted
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(wiring::FunctionBody(gone, "void AddUnsaved("),
                                          "AddUnsavedChanges(now, lines);"));
}
