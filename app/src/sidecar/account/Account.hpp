// Account's own pages (DESIGN-UI.md): the Team with its places (TM1 to TM11), Bridge (BR1
// to BR5), and the sites the person signed in to (A5).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <string_view>

#include "sidecar/Areas.hpp"

namespace urnw::sidecar::account {

// The Team's pages as routes. Those that the design gives no id have a name.
inline constexpr const char* kTeam = "TM1";
// with a network's id as its argument, that one is asked about at once
inline constexpr const char* kTeamNetworks = "team_networks";
inline constexpr const char* kTeamPeople = "team_people";
inline constexpr const char* kTeamAdd = "TM2";
// who was invited and hasn't joined yet
inline constexpr const char* kTeamInvites = "team_invites";
inline constexpr const char* kTeamJoin = "team_join";
// this device, which waits outside the Team's network
inline constexpr const char* kTeamAsk = "team_ask";
inline constexpr const char* kTeamWaiting = "TM3";
inline constexpr const char* kTeamAuthKeys = "TM4";
inline constexpr const char* kTeamRoles = "TM5";
// a role of the Team's own, with its key as the argument, or none for a new one: what it is,
// and what its people may manage
inline constexpr const char* kTeamRoleEdit = "team_role_edit";
inline constexpr const char* kTeamRoleRights = "team_role_rights";
// a group's people, with the group's key as its argument
inline constexpr const char* kTeamGroup = "team_group";
// with a role's key as its argument, for the rules of that role alone
inline constexpr const char* kTeamRules = "TM7";
inline constexpr const char* kTeamOauthClients = "team_oauth_clients";
inline constexpr const char* kTeamSignIn = "TM8";
inline constexpr const char* kTeamGroupRoles = "team_group_roles";
inline constexpr const char* kTeamDomains = "TM9";
inline constexpr const char* kTeamAudit = "team_audit";
inline constexpr const char* kTeamWebhooks = "team_webhooks";
// the plan and its seats (A4), also of a network that is no Team yet
inline constexpr const char* kTeamPlan = "A4";
// the repositories that the Team shows, and asking for one
inline constexpr const char* kTeamProjects = "team_repositories";
// the sessions that the Team shares, asking for one and using it
inline constexpr const char* kTeamAgents = "team_sessions";
// the person's own new device, by its approval's id and its own: "approval/sidecar"
inline constexpr const char* kDeviceApproval = "device_approval";
// this device's first set-up, and a recovery code made later
inline constexpr const char* kSetUp = "set_up";
// The same page for a recovery code that is made later.
inline constexpr const char* kRecoveryCode = "recovery_code";
// this device's storage from an export and the 12 words, in the set-up's place
inline constexpr const char* kRestore = "storage_restore";
// this device, until it was let in
inline constexpr const char* kWaiting = "waiting";
// this device, once it lost its keys for this network
inline constexpr const char* kLostKeys = "lost_keys";
// the way back to a device that this one was before, by its id
inline constexpr const char* kTakeBack = "take_back";
inline constexpr const char* kBridge = "BR1";
// a public name's sign-in, by its port and name: "443 app.example"
inline constexpr const char* kBridgeSignIn = "BR5";
// devices and services shared with other networks, and from them
inline constexpr const char* kNetworkShares = "network_shares";
// the public names that a device gave its ports, by a port to publish and the device: "3000 id",
// "0 id" for the names alone
inline constexpr const char* kPublicNames = "BR6";
// the network's name, a case about one by its id, a claim by right, and a report, with where
// the name was seen and the name after it: "leaderboard northwind"
inline constexpr const char* kName = "N1";
inline constexpr const char* kNameCase = "N5";
inline constexpr const char* kNameRights = "name_rights";
inline constexpr const char* kNameReport = "N6";
// the saved logins with an address at the host that is its argument
inline constexpr const char* kNameAddresses = "name_addresses";

// The sites that the person signed in to.
inline constexpr const char* kConnectedApps = "A5";
// The applications that may use the account without asking each time.
inline constexpr const char* kApplications = "applications";

// Whom a public name lets in, "" for one that is not known.
std::string BridgeAudience(const std::string& id);

void AddApplications(Areas& areas);
void AddConnectedApps(Areas& areas);
void AddSetUp(Areas& areas);
void AddRestore(Areas& areas);
void AddWaiting(Areas& areas);
void AddLostKeys(Areas& areas);
void AddTakeBack(Areas& areas);
// its previews: the page stands outside the shell (DeletedNetwork.hpp)
void AddDeletedNetwork(Areas& areas);
// its previews: the button is the sign-in page's (LeftData.hpp)
void AddLeftData(Areas& areas);
void AddTeam(Areas& areas);
void AddTeamPeople(Areas& areas);
void AddTeamWaiting(Areas& areas);
void AddTeamInvites(Areas& areas);
void AddTeamAccess(Areas& areas);
void AddTeamSignIn(Areas& areas);
void AddTeamGroupRoles(Areas& areas);
void AddTeamDomains(Areas& areas);
void AddTeamAudit(Areas& areas);
void AddTeamJoin(Areas& areas);
void AddTeamAsk(Areas& areas);
void AddTeamRoles(Areas& areas);
void AddTeamOwnRole(Areas& areas);
void AddTeamRules(Areas& areas);
void AddTeamGroup(Areas& areas);
void AddTeamPlan(Areas& areas);
void AddTeamProjects(Areas& areas);
void AddTeamAgents(Areas& areas);
void AddBridge(Areas& areas);
void AddBridgeSignIn(Areas& areas);
void AddNetworkShares(Areas& areas);
void AddPublicNames(Areas& areas);
void AddName(Areas& areas);
void AddNameAddresses(Areas& areas);
void AddNameCase(Areas& areas);
void AddNameForms(Areas& areas);
// All of a network's name, also for a window of its own in an app without a sidecar.
void AddNames(Areas& areas);

}  // namespace urnw::sidecar::account
