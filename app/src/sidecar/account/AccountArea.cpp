// Account's own screens: A3 to A6, T7, the team (TM) and Bridge (BR).
// Its sources are listed in this directory's meson.build, its tests there too, and
// its strings in the block of po/POTFILES.in with its name.
// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/Account.hpp"

namespace urnw::sidecar {

namespace account {

void AddNames(Areas& areas) {
  AddName(areas);
  AddNameAddresses(areas);
  AddNameCase(areas);
  AddNameForms(areas);
}

}  // namespace account

void AddAccount(Areas& areas) {
  account::AddApplications(areas);
  account::AddConnectedApps(areas);
  account::AddSetUp(areas);
  account::AddRestore(areas);
  account::AddWaiting(areas);
  account::AddLostKeys(areas);
  account::AddTakeBack(areas);
  account::AddDeletedNetwork(areas);
  account::AddLeftData(areas);
  account::AddTeam(areas);
  account::AddTeamPeople(areas);
  account::AddTeamWaiting(areas);
  account::AddTeamInvites(areas);
  account::AddTeamAccess(areas);
  account::AddTeamSignIn(areas);
  account::AddTeamGroupRoles(areas);
  account::AddTeamDomains(areas);
  account::AddTeamAudit(areas);
  account::AddTeamJoin(areas);
  account::AddTeamAsk(areas);
  account::AddTeamRoles(areas);
  account::AddTeamOwnRole(areas);
  account::AddTeamRules(areas);
  account::AddTeamGroup(areas);
  account::AddTeamPlan(areas);
  account::AddTeamProjects(areas);
  account::AddTeamAgents(areas);
  account::AddBridge(areas);
  account::AddBridgeSignIn(areas);
  account::AddNetworkShares(areas);
  account::AddPublicNames(areas);
  account::AddNames(areas);
}

}  // namespace urnw::sidecar
