// Changes that aren't in the storage (ST20): what was made here is nowhere else, so only the
// person's presses choose, what can't be taken back asks first, and a choice holds only for the
// versions that stood there. The page needs GTK and the SDK, so it is read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/storage/ConflictRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar::storage;

std::string Page() { return wiring::ReadCode("sidecar/storage/StorageConflictsScreen.cpp"); }

}  // namespace

UR_TEST(SidecarStorageConflicts_WhatCantBeTakenBackAsks) {
  for (const bool theirsRemoved : {false, true}) {
    // what was written here goes
    UR_EXPECT_TRUE(ConflictAskOf("theirs", false, theirsRemoved) == ConflictAsk::Take);
    UR_EXPECT_TRUE(ConflictAskOf("delete", false, theirsRemoved) == ConflictAsk::Delete);
    // the file goes
    UR_EXPECT_TRUE(ConflictAskOf("mine", true, theirsRemoved) == ConflictAsk::KeepDeletes);
    // a deletion that isn't taken loses nothing
    UR_EXPECT_TRUE(ConflictAskOf("theirs", true, theirsRemoved) == ConflictAsk::Nothing);
    UR_EXPECT_TRUE(ConflictAskOf("delete", true, theirsRemoved) == ConflictAsk::Nothing);
    for (const char* take : {"both", "again"})
      UR_EXPECT_TRUE(ConflictAskOf(take, false, theirsRemoved) == ConflictAsk::Nothing);
  }
  // over the other version, and back over nothing
  UR_EXPECT_TRUE(ConflictAskOf("mine", false, false) == ConflictAsk::Keep);
  UR_EXPECT_TRUE(ConflictAskOf("mine", false, true) == ConflictAsk::Nothing);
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

// Only what the row allows, each by its own word of the sdk's.
UR_TEST(SidecarStorageConflicts_OffersWhatTheRowAllows) {
  const std::string choices = wiring::FunctionBody(Page(), "std::vector<Choice> ChoicesOf(");
  for (const auto& [can, id] : {std::pair<const char*, const char*>{"can_take_again", "Again"},
                                {"can_take_mine", "Mine"},
                                {"can_take_theirs", "Theirs"},
                                {"can_take_both", "Both"},
                                {"can_delete", "Delete"}}) {
    UR_EXPECT_TRUE(wiring::Before(choices, std::string("if (conflict.") + can + ")",
                                  std::string("SidecarStorageConflictTake") + id));
  }
  UR_EXPECT_EQ(size_t{5}, wiring::CountOf(choices, "choices.push_back("));
  // saving it as a file stands before what deletes the only version
  UR_EXPECT_TRUE(wiring::Before(
      Page(), "if (choice.take == urnet::SidecarStorageConflictTakeDelete) {", "save();"));
}

UR_TEST(SidecarStorageConflicts_TheQuestionSaysWhatIsLost) {
  const std::string question = wiring::FunctionBody(Page(), "std::optional<Question> QuestionOf(");
  UR_EXPECT_TRUE(wiring::Before(question, "conflict.keeps_no_old_versions",
                                "\"unsent_keep_line_none\""));
  UR_EXPECT_TRUE(wiring::Before(question, "\"unsent_take_title\"", "\"unsent_take_line\""));
  UR_EXPECT_TRUE(wiring::Before(question, "if (!conflict.theirs)", "\"unsent_take_unseen\""));
  UR_EXPECT_TRUE(wiring::Before(question, "\"unsent_delete_title\"", "\"unsent_delete_line\""));
  // sent once more, it may arrive twice: that stands with the button
  UR_EXPECT_TRUE(wiring::Before(Page(), "SidecarStorageConflictReasonUncertain;",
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
