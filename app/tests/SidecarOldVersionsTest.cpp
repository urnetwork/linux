// Deleting old versions of files (ST19): only the person's presses choose, delete and stop,
// nothing is chosen as the page comes, and what stays was seen before the button works. The
// page needs GTK and the SDK, so it is read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/storage/OldVersionsScreen.cpp"); }

}  // namespace

UR_TEST(SidecarOldVersions_DeletingIsOnePressOnTheCheckThatWasRead) {
  const std::string page = Page();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.delete_("));
  const std::string act = wiring::FunctionBody(page, "void DrawAct(");
  UR_EXPECT_TRUE(wiring::Contains(act, "c.delete_(key, name, word)"));
  // the controller says whether what was typed is right, and every line had its words
  UR_EXPECT_TRUE(wiring::Contains(act, "can_ && known_, deleting_,"));
  UR_EXPECT_TRUE(wiring::Contains(page, "c.canDelete(key, name, word)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "if (stays.empty()) known_ = false;"));
  // another check is read anew: the sheet waits for its end, and asks again on the press
  UR_EXPECT_TRUE(wiring::Before(act, "c.delete_(", "made_);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "\"check \" + choice->check_key"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/account/StepSheet.hpp"),
                                  "run && sheet_->isRead()"));
  // what is typed goes on as it is
  UR_EXPECT_TRUE(!wiring::Contains(page, "Trimmed("));
}

UR_TEST(SidecarOldVersions_NothingIsChosenForThePerson) {
  const std::string page = Page();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.setWhen("));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "Row* AddWhen("), "c.setWhen(id)"));
  // the fields are filled by nobody
  UR_EXPECT_TRUE(!wiring::Contains(page, ".Fill(") && !wiring::Contains(page, "->Fill("));
  // no route names a file or a place
  UR_EXPECT_TRUE(!wiring::Contains(page, "route().argument"));
  UR_EXPECT_TRUE(!wiring::Contains(page, "context.route"));
}

UR_TEST(SidecarOldVersions_WhatStaysStandsBeforeTheButton) {
  const std::string check = wiring::FunctionBody(Page(), "void MakeCheck(");
  UR_EXPECT_TRUE(wiring::Before(check, "\"old_versions_frees\"", "\"old_versions_stays\""));
  UR_EXPECT_TRUE(wiring::Before(check, "\"old_versions_stays\"", "\"old_versions_kept\""));
  UR_EXPECT_TRUE(wiring::Before(check, "\"old_versions_kept\"", "\"old_versions_when\""));
  UR_EXPECT_TRUE(wiring::Before(check, "\"old_versions_when\"", "\"old_versions_type_name\""));
}

// Changes that only this device has go with the old versions, and nothing brings them back.
// Their count stands with what goes, before all else, and behind no press.
UR_TEST(SidecarOldVersions_UnsentChangesAreSaidWithTheCounts) {
  const std::string check = wiring::FunctionBody(Page(), "void MakeCheck(");
  UR_EXPECT_TRUE(wiring::Contains(
      check, "if (0 < choice.unsent_count) tell(UnsentText(choice.unsent_count));"));
  UR_EXPECT_TRUE(wiring::Before(check, "VersionsText(choice.version_count)", "UnsentText("));
  UR_EXPECT_TRUE(wiring::Before(check, "UnsentText(", "\"old_versions_check_dates\""));
  UR_EXPECT_TRUE(wiring::Before(check, "UnsentText(", "ShowFiles("));
}

UR_TEST(SidecarOldVersions_StoppingIsAskedFirst) {
  const std::string page = Page();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.stopDeletion("));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(page, "void AskStop("),
                                "Confirm(*this, question,", "c.stopDeletion(key)"));
}

// Names and paths are others' words, and tell what somebody keeps.
UR_TEST(SidecarOldVersions_NoNameGoesIntoALog) {
  const std::string page = Page();
  for (const char* tells : {"g_message(", "g_warning(", "g_info(", "g_debug(", "set_markup("})
    UR_EXPECT_TRUE(!wiring::Contains(page, tells));
  const std::string storage = wiring::ReadCode("sidecar/storage/StorageScreen.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(storage, "Route{\"ST19\"}"));
  UR_EXPECT_TRUE(wiring::Contains(storage, "keys = {\"versions\"};"));
}

// What stays and can't be named here is no reason to guess: the button stays off, and the
// sheet says why.
UR_TEST(SidecarOldVersions_AnUnnamedStayKeepsTheButtonOffAndSaysWhy) {
  const std::string page = wiring::ReadCode("sidecar/storage/OldVersionsScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "if (stays.empty()) known_ = false;"));
  UR_EXPECT_TRUE(wiring::Contains(page, "can_ && known_, deleting_,"));
  UR_EXPECT_TRUE(wiring::Before(page, "if (!known_)", "\"old_versions_stays_unknown\""));
}
