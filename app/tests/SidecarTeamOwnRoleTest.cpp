// A Team's own roles (TM5, TM6): what the rights' page says once for all, whom it shows, and
// that nothing of the rights is sent before they were reviewed.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/account/TeamNameFill.hpp"
#include "sidecar/account/TeamOwnRoleRules.hpp"

#include <algorithm>

using namespace urnw;
using namespace urnw::sidecar::account;

namespace {
namespace wiring = urnw::testing::wiring;

constexpr const char* kPage = "sidecar/account/TeamOwnRoleScreen.cpp";
constexpr const char* kParts = "sidecar/account/TeamOwnRoleParts.cpp";
constexpr const char* kRoles = "sidecar/account/TeamRolesScreen.cpp";
}  // namespace

UR_TEST(SidecarTeamOwnRole_OneReasonForAllIsSaidOnce) {
  UR_EXPECT_TRUE(CommonReason({{false, false, "off"}, {false, false, "off"}}) == "off");
  UR_EXPECT_TRUE(CommonReason({{true, true, "needs_read"}, {false, false, ""}}) == "");
  UR_EXPECT_TRUE(CommonReason({{false, false, ""}, {false, false, ""}}) == "");
  // one alone says it itself
  UR_EXPECT_TRUE(CommonReason({{false, false, "off"}}) == "");
  UR_EXPECT_TRUE(CommonReason({}) == "");
}

UR_TEST(SidecarTeamOwnRole_TheQuestionIsMadeAnewOnceItsDevicesAreKnown) {
  // both sheets are open while the controller still checks, with nothing to agree to
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(wiring::ReadCode(kParts), "face.phase = asks ? \"confirm\" : "));
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(wiring::ReadCode(kParts), "face.act->approves = asks;"));
}

UR_TEST(SidecarTeamOwnRole_ACutListOfDevicesNamesNoNumber) {
  const std::string parts = wiring::ReadCode(kParts);
  const size_t cut = parts.find("if (question.more_devices)");
  UR_EXPECT_TRUE(cut != std::string::npos && cut < parts.find("else if (0 < more)", cut));
}

UR_TEST(SidecarTeamOwnRole_ARoleOfNobodyCanGetRights) {
  const std::string parts = wiring::ReadCode(kParts);
  // no person moves then, so what the role itself gets is said, and is enough to sign
  UR_EXPECT_TRUE(wiring::Contains(
      parts, "if (all.empty() && RightsMovedLines(before, after).empty()) return false;"));
  UR_EXPECT_TRUE(wiring::Contains(parts, "if (!RightsLine(before) || !RightsLine(after)) return false;"));
}

UR_TEST(SidecarTeamOwnRole_WhoWasMovedStaysInSight) {
  const std::vector<std::string> emails = {"ana@x.example", "kim@x.example", "lee@x.example",
                                           "sam@x.example"};
  const std::vector<OwnRoleChoice> choices = {
      {true, true, ""}, {false, false, ""}, {false, true, ""}, {false, false, ""}};
  const ShownPeople all = PeopleShown(emails, choices, "", 10);
  UR_EXPECT_EQ(size_t{4}, all.rows.size());
  UR_EXPECT_EQ(size_t{4}, all.matching);
  // past the most, and past what is searched
  const ShownPeople first = PeopleShown(emails, choices, "", 1);
  UR_EXPECT_TRUE(first.rows == (std::vector<size_t>{0, 2}));
  UR_EXPECT_EQ(size_t{4}, first.matching);
  const ShownPeople searched = PeopleShown(emails, choices, "sam", 10);
  UR_EXPECT_TRUE(searched.rows == (std::vector<size_t>{2, 3}));
}

UR_TEST(SidecarTeamOwnRole_RightsAreReviewedBeforeTheyAreSigned) {
  const std::string page = wiring::ReadCode(kPage);
  // the foot opens the question, and the question alone signs
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "openRightsChange()"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "confirmRightsChange(id)"));
  // what this version can't say is never signed, here or as the second admin
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode(kParts), "SaysRights(change->rights_before, change->rights_after, change->people)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/account/TeamRulesScreen.cpp"),
                                  "found && found->reason_id.empty() && became_.empty()"));
}

// Whoever leaves the group that a role follows loses the role: it is said where the role is
// changed, and before the change is signed.
UR_TEST(SidecarTeamOwnRole_TheGroupThatItFollowsIsNamed) {
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode(kPage),
                                  "FollowsGroupWords(role.name, role.follows_group)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/account/TeamRulesChange.cpp"),
                                  "FollowsGroupWords(item.group, item.follows_group)"));
}

// Which pages wait for the account's sign-in is the sdk's rule, by the page's name
// (sidecar_account_sign_in_pages.go): a page that has another name here would open without it.
UR_TEST(SidecarTeamOwnRole_ItsPagesWaitForTheAccountsSignIn) {
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/Screen.cpp"),
                                  "urnet::sidecarPageAsksAccountSignIn(route().screen)"));
  const std::string pages = wiring::ReadCode("sidecar/account/Account.hpp");
  for (const char* id : {"kTeamRoles = \"TM5\"", "kTeamRoleEdit = \"team_role_edit\"",
                         "kTeamRoleRights = \"team_role_rights\"", "kTeamGroup = \"team_group\"",
                         "kTeamRules = \"TM7\""})
    UR_EXPECT_TRUE(wiring::Contains(pages, id));
  const std::string rule = wiring::ReadSdk("sidecar_account_sign_in_pages.go");
  if (rule.empty()) UR_SKIP("no sdk beside this repository (set URNETWORK_SDK_SOURCE)");
  const std::vector<std::string> asked =
      wiring::NamesIn(rule, "SidecarPage[A-Za-z]+\\s*= \"([^\"]+)\"");
  for (const char* own : {"TM5", "team_role_edit", "team_role_rights", "team_group", "TM7"})
    UR_EXPECT_TRUE(std::find(asked.begin(), asked.end(), own) != asked.end());
  for (const std::string& page : asked)
    UR_EXPECT_TRUE_MSG(page, wiring::Contains(pages, "= \"" + page + "\";"));
}

UR_TEST(SidecarTeamOwnRole_TheDraftIsReviewedOnEveryPageThatChangesIt) {
  for (const char* page : {kPage, kRoles, "sidecar/account/TeamGroupScreen.cpp",
                           "sidecar/account/TeamRulesScreen.cpp"})
    UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode(page), "ShowFoot(DraftFoot("));
}

UR_TEST(SidecarTeamOwnRole_AnAnswerThatIsBehindTakesNoLetter) {
  TeamNameFill fill;
  UR_EXPECT_TRUE(fill.Takes("Ops", 0, true));  // opened
  UR_EXPECT_TRUE(!fill.Takes("Ops", 0, true));
  UR_EXPECT_TRUE(!fill.Takes("Opsa", 1, true));  // "Opsab" stands there by now
  UR_EXPECT_TRUE(!fill.Takes("Opsab", 1, true));
  UR_EXPECT_TRUE(!fill.Takes("Ops", 0, true));  // typed back
}

UR_TEST(SidecarTeamOwnRole_DiscardPutsTheSavedNameBack) {
  TeamNameFill fill;
  UR_EXPECT_TRUE(fill.Takes("Ops", 0, true));
  UR_EXPECT_TRUE(!fill.Takes("Opsa", 1, true));
  fill.Discarded();
  UR_EXPECT_TRUE(!fill.Takes("Opsa", 1, true));  // not done yet
  UR_EXPECT_TRUE(fill.Takes("Ops", 0, true));
  UR_EXPECT_TRUE(!fill.Takes("Ops", 0, true));
}

UR_TEST(SidecarTeamOwnRole_TheNameIsFilledWhereNobodyTypes) {
  TeamNameFill fill;
  UR_EXPECT_TRUE(fill.Takes("Opsa", 1, true));  // opened with a draft
  UR_EXPECT_TRUE(fill.Takes("Opsa", 1, false));
  UR_EXPECT_TRUE(fill.Takes("Ops", 1, true));  // after Undo
  UR_EXPECT_TRUE(!fill.Takes("Opsb", 1, true));
  UR_EXPECT_TRUE(fill.Takes("On call", 0, true));  // somebody else saved it
}
