// A removal that has to wait (TM1): the person's access can end at once and come back, each
// sent once and only as the controller allows it, and an account's deletion names the Teams
// that still need the person's signature.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string People() { return wiring::ReadCode("sidecar/account/TeamPeopleScreen.cpp"); }

}  // namespace

UR_TEST(SidecarTeamSuspend_IsOfferedByTheRemovalAndAskedOnItsOwn) {
  const std::string page = People();
  const std::string removal =
      wiring::FunctionBody(page, "void ShowRemoval(const std::optional<Removal>& removal)");
  // the controller says that it can, and the press only asks
  UR_EXPECT_TRUE(wiring::Contains(
      removal, "step == urnet::SidecarTeamStepFailed && removal->can_suspend;"));
  UR_EXPECT_TRUE(!wiring::Contains(removal, "suspendPerson("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.suspendPerson("));
  const std::string asks =
      wiring::FunctionBody(page, "void ShowSuspension(const Suspension* sent)");
  UR_EXPECT_TRUE(wiring::Contains(asks, "c.suspendPerson(key)"));
  // what it does and what it doesn't is read before the button works
  UR_EXPECT_TRUE(wiring::Contains(asks, "face.act->approves = true;"));
  UR_EXPECT_TRUE(wiring::Contains(asks, "\"team_suspend_effect\""));
  UR_EXPECT_TRUE(wiring::Contains(asks, "\"team_suspend_keeps\""));
}

UR_TEST(SidecarTeamSuspend_SaysWhyNobodyWasRemoved) {
  const std::string waits =
      wiring::FunctionBody(People(), "std::string RemovalWaits(const Removal& removal)");
  UR_EXPECT_TRUE(wiring::Before(waits, "urnet::SidecarTeamErrorAdminsUnsigned",
                                "\"team_remove_waits_unsigned\""));
  UR_EXPECT_TRUE(wiring::Before(waits, "urnet::SidecarTeamErrorTooFewAdmins",
                                "\"team_remove_waits_too_few\""));
  UR_EXPECT_TRUE(wiring::Before(waits, "urnet::SidecarTeamErrorLogUnread",
                                "\"team_remove_waits_log\""));
  // any other keeps the app's own line
  UR_EXPECT_TRUE(
      wiring::Contains(waits, "return RefusalText(removal.error_id, removal.error_message);"));
}

UR_TEST(SidecarTeamSuspend_ComesBackWhereTheControllerSaysSo) {
  const std::string page = People();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.restorePerson("));
  UR_EXPECT_TRUE(wiring::Contains(page, "if (shown.can_restore || sending)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "false, shown.can_restore && !sending};"));
  // never beside "Pending", which an admin approves
  const std::string out =
      wiring::FunctionBody(page, "std::string OutFor(const Person& person)");
  UR_EXPECT_TRUE(wiring::Before(out, "person.suspended", "person.pending"));
}

UR_TEST(SidecarTeamSuspend_TheDeletionNamesTheTeamsAndStaysOn) {
  const std::string page = wiring::ReadCode("AccountPage.cpp");
  const std::string teams = wiring::FunctionBody(
      page, "void ApplyTeams(const urnet::AccountDeletionSnapshot& snapshot)");
  UR_EXPECT_TRUE(wiring::Contains(teams, "snapshot.teams_unread"));
  UR_EXPECT_TRUE(wiring::Contains(teams, "if (deleting_ || erasing_) return;"));
  // nothing of it is in the way of the button
  UR_EXPECT_TRUE(!wiring::Contains(wiring::FunctionBody(page, "void Gate()"), "teams"));
  // another Team's page is behind the question that the switcher asks
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(wiring::Contains(window, "sidecar::Route{sidecar::account::kTeamNetworks, networkId}"));
  const std::string team = wiring::ReadCode("sidecar/account/TeamScreen.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(team, "c.switchNetwork("));
}
