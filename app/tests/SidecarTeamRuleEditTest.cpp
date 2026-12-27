// Changing a Team's access rules (TM7, TM6): what a rule's page offers by its mark, how long a
// permission may last, and that nothing is saved that wasn't read, or that this app can't say.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "sidecar/account/TeamRuleRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using urnw::sidecar::account::RecordWords;
using urnw::sidecar::account::RuleActs;
using urnw::sidecar::account::RuleActsOf;

constexpr int64_t kHour = 60 * 60 * 1000;
constexpr int64_t kNoEnd = 250 * 365 * 24 * kHour;

}  // namespace

UR_TEST(SidecarTeamRuleEdit_WhoMayNotEditIsOfferedNothing) {
  for (const char* mark : {"", "added", "changed", "removed", "moved", "conflict"}) {
    const RuleActs acts = RuleActsOf(false, mark, "changed");
    UR_EXPECT_FALSE(acts.edit || acts.move || acts.remove || acts.undo || acts.keep);
  }
}

UR_TEST(SidecarTeamRuleEdit_AMarkSaysWhatCanBeDone) {
  const RuleActs plain = RuleActsOf(true, "", "");
  UR_EXPECT_TRUE(plain.edit && plain.move && plain.remove);
  UR_EXPECT_FALSE(plain.undo || plain.keep);
  for (const char* mark : {"added", "changed", "moved"}) {
    const RuleActs acts = RuleActsOf(true, mark, "");
    UR_EXPECT_TRUE_MSG(mark, acts.edit && acts.undo && acts.remove && !acts.keep);
  }
  // it is on its way out, so there is nothing to do but to take that back
  const RuleActs removed = RuleActsOf(true, "removed", "");
  UR_EXPECT_TRUE(removed.undo);
  UR_EXPECT_FALSE(removed.edit || removed.move || removed.remove || removed.keep);
  const RuleActs changed = RuleActsOf(true, "conflict", "changed");
  UR_EXPECT_TRUE(changed.undo && changed.keep);
  UR_EXPECT_FALSE(changed.edit || changed.move || changed.remove);
  // a rule that the person wanted gone is nothing to keep
  const RuleActs gone = RuleActsOf(true, "conflict", "removed");
  UR_EXPECT_TRUE(gone.undo && !gone.keep && !gone.edit);
}

// A save without an answer may have gone through, so nobody is told that it didn't.
UR_TEST(SidecarTeamRuleEdit_ASaveWithoutAnAnswerIsNoRefusal) {
  const std::string refused = wiring::FunctionBody(
      wiring::ReadCode("sidecar/account/TeamRulesChange.cpp"), "std::string RefusedWords(");
  const std::string said = "SidecarTeamErrorUnknown) return RefusalText(errorId, {});";
  UR_EXPECT_TRUE(wiring::Before(refused, said, "\"storage_act_refused\""));
  const std::string words = wiring::FunctionBody(
      wiring::ReadCode("sidecar/account/TeamWords.cpp"), "std::string RefusalText(");
  UR_EXPECT_TRUE(wiring::Before(words, "\"product_updates_email_outcome_unknown\"",
                                "\"storage_act_refused\""));
}

// The switch for a computer's own unlock is asked for in words of its own, and a rule that says
// otherwise is named beside it.
UR_TEST(SidecarTeamRuleEdit_TheUnlockSwitchSaysWhatItDoes) {
  const std::string turns = wiring::FunctionBody(
      wiring::ReadCode("sidecar/account/TeamRulesChange.cpp"), "std::string SwitchWords(");
  UR_EXPECT_TRUE(wiring::Before(turns, "SidecarTeamRulesUnlockOn", "\"team_rules_unlock_ask_on\""));
  UR_EXPECT_TRUE(
      wiring::Before(turns, "SidecarTeamRulesUnlockOff", "\"team_rules_unlock_ask_off\""));
  const std::string shown = wiring::FunctionBody(
      wiring::ReadCode("sidecar/account/TeamRulesScreen.cpp"), "void ShowUnlock(");
  UR_EXPECT_TRUE(wiring::Contains(shown, "SidecarTeamUnlockSome"));
  UR_EXPECT_TRUE(wiring::Contains(shown, "if (on && 0 < unlock.rule_count)"));
}

// A device that the storage still comes from isn't removed the ordinary way: the page offers
// the two ways that work.
UR_TEST(SidecarOtherDevices_ARemovalWhileTheStorageMovesOffersTwoWays) {
  const std::string page = wiring::ReadCode("sidecar/settings/OtherDevicesScreen.cpp");
  const std::string ways = wiring::FunctionBody(page, "void ShowWays(");
  UR_EXPECT_TRUE(wiring::Contains(ways, "Route{\"ST7\"}"));
  UR_EXPECT_TRUE(wiring::Before(ways, "c.back();", "c.answer(urnet::SidecarRevokeCompromise);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "ShowWays(refused && IsStillMoving(revocation));"));
}

UR_TEST(SidecarTeamRuleEdit_NobodySavesWhatWasntRead) {
  const std::string sheet = wiring::ReadCode("sidecar/account/TeamRulesChange.cpp");
  UR_EXPECT_TRUE(wiring::Contains(sheet, "face.act->approves = asks;"));
  UR_EXPECT_TRUE(
      wiring::Contains(sheet, "asks && !saving && change->can_confirm && SaysAll(*change)"));
  // the pages have no way to save beside it
  for (const char* page : {"sidecar/account/TeamRulesScreen.cpp",
                           "sidecar/account/TeamGroupScreen.cpp",
                           "sidecar/account/TeamRuleEditor.cpp"}) {
    UR_EXPECT_TRUE_MSG(page, wiring::ReadCode(page).find("confirmChange") == std::string::npos);
  }
}

// What a save puts in force or leaves out of others' settings has a name for each kind, and one
// that this version doesn't know is said too.
UR_TEST(SidecarTeamRuleEdit_EachSettingOfOthersHasItsName) {
  const std::vector<std::pair<std::string, std::string>> names = {
      {"service_settings", "team_rules_left_services"},
      {"versioning_rules", "team_rules_left_versions"},
      {"policy.hujson", "team_scope_policy"},
      {"bridge/block", "team_rules_left_bridge"},
      {"", "team_rules_left_other"},
      {"bridge/other", "team_rules_left_other"}};
  for (const auto& [id, key] : names)
    UR_EXPECT_TRUE_MSG(id.c_str(), RecordWords(id).key == key);
}

// Both lists are part of the question itself, what comes in force first.
UR_TEST(SidecarTeamRuleEdit_ASaveSaysWhatItDoesToTheChangesOfOthers) {
  const std::string sheet = wiring::ReadCode("sidecar/account/TeamRulesChange.cpp");
  const std::string asked = wiring::FunctionBody(sheet, "void RulesChangeSheet::FillAsked(");
  UR_EXPECT_TRUE(wiring::Contains(asked, "change.pending);"));
  UR_EXPECT_TRUE(wiring::Contains(asked, "change.left_out);"));
  UR_EXPECT_TRUE(wiring::Before(asked, "change.pending);", "change.left_out);"));
  // whose change it is stands by each
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(sheet, "void AddRecords("),
                                  "SubjectTitle(*record.signer)"));
}

// Whose repositories move, and which cloud computers an SSH rule lets nobody into, are read
// before the save: each number that isn't 0, and what to do about the rule.
UR_TEST(SidecarTeamRuleEdit_ASaveSaysWhichRepositoriesItMoves) {
  const std::string sheet = wiring::ReadCode("sidecar/account/TeamRulesChange.cpp");
  const std::string asked = wiring::FunctionBody(sheet, "void RulesChangeSheet::FillAsked(");
  UR_EXPECT_TRUE(wiring::Contains(asked, "AddRepos(words, change.repos);"));
  UR_EXPECT_TRUE(wiring::Contains(asked, "ValuesOf(change.closed_enclaves)"));
  UR_EXPECT_TRUE(wiring::Contains(asked, "\"team_rules_closed_enclaves_why\""));
  const std::string repos = wiring::FunctionBody(sheet, "void AddRepos(");
  for (const char* count : {"added_count", "removed_count", "unseated_count"})
    UR_EXPECT_TRUE_MSG(count, wiring::Contains(repos, std::string("add(repo.") + count));
}
