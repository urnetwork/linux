// Groups and roles: nobody gets or loses a role by a word of the provider alone. The rules are
// the sdk's; here is what the page may do with them.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

const char* const kPage = "sidecar/account/TeamGroupRolesScreen.cpp";
const char* const kSignIn = "sidecar/account/TeamSignInScreen.cpp";
const char* const kProvider = "sidecar/account/TeamProvider.cpp";

}  // namespace

UR_TEST(SidecarTeamGroupRoles_OnlyTheSheetsButtonConfirms) {
  const std::string page = wiring::ReadCode(kPage);
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "confirmChange("));
  const std::string sheet = wiring::FunctionBody(page, "void ShowChange(");
  UR_EXPECT_TRUE(wiring::Contains(sheet, "c.confirmChange(id)"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "change->can_send"));
}

UR_TEST(SidecarTeamGroupRoles_TheSheetNamesEverybodyWhole) {
  const std::string sheet = wiring::FunctionBody(wiring::ReadCode(kPage), "void ShowChange(");
  UR_EXPECT_TRUE(wiring::Contains(sheet, "for (const Person& person : ValuesOf(change->people))"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "PersonName(person.email)"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "row->ShowWhole();"));
}

UR_TEST(SidecarTeamGroupRoles_OneWhoCantGetARoleHasNoSwitch) {
  const std::string waiting =
      wiring::FunctionBody(wiring::ReadCode(kPage), "void DrawWaiting(");
  UR_EXPECT_TRUE(wiring::Before(waiting, "if (!person.reason_id.empty())", "row.SetSwitch("));
  // the person's lines, which end with why there is no switch
  UR_EXPECT_TRUE(wiring::Contains(waiting, "row.SetNote(GroupPersonLines(person));"));
  const std::string lines = wiring::FunctionBody(
      wiring::ReadCode("sidecar/account/TeamGroupParts.cpp"), "std::string GroupPersonLines(");
  UR_EXPECT_TRUE(wiring::Contains(lines, "GroupPersonReason(person.reason_id)"));
}

UR_TEST(SidecarTeamGroupRoles_NamesOfOthersAreShownAsSuch) {
  const std::string page = wiring::ReadCode(kPage);
  UR_EXPECT_FALSE(wiring::Contains(page, "SetTitle(group.name)"));
  UR_EXPECT_FALSE(wiring::Contains(page, "SetTitle(person.email)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "InSentence(Outside(change.group))"));
}

UR_TEST(SidecarTeamSignInKey_ANewKeyIsNeverUsedWithoutTheQuestion) {
  const std::string page = wiring::ReadCode(kSignIn);
  UR_EXPECT_TRUE(wiring::Contains(page, "c.openNewKey()"));
  UR_EXPECT_TRUE(wiring::Contains(page, "c.openUseKey(id)"));
  const std::string words = wiring::ReadCode(kProvider);
  UR_EXPECT_TRUE(wiring::Contains(words, "if (change.key_fresh)"));
}

UR_TEST(SidecarTeamSignInKey_TheBlockShowsWhatTheSdkAllows) {
  const std::string block = wiring::FunctionBody(wiring::ReadCode(kProvider), "void KeyBlock::Show(");
  UR_EXPECT_TRUE(wiring::Contains(block, "if (can && key.can_use)"));
  UR_EXPECT_TRUE(wiring::Contains(block, "if (can && keys->can_new)"));
}
