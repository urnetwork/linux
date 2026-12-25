// The words of a Team's access policy, which its roles' pages (TM5, TM6) and its rules'
// page (TM7) share: a role, a group or a tag, and one rule. What a policy's writer named
// stands as they wrote it, never as the app's own words.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <glibmm/ustring.h>

#include "sidecar/ReadState.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

bool IsPolicyGroup(const urnet::SidecarTeamAccessRoleRow& role);
bool IsPolicyTag(const urnet::SidecarTeamAccessRoleRow& role);
bool IsOwnRole(const urnet::SidecarTeamAccessRoleRow& role);
// Whether this version of the app has words for its kind. One without is not shown.
bool IsKnownRole(const urnet::SidecarTeamAccessRoleRow& role);
std::string RoleTitle(const urnet::SidecarTeamAccessRoleRow& role);
// How many hold it, how many rules it has, and who keeps it.
std::string RoleFacts(const urnet::SidecarTeamAccessRoleRow& role);
// What a built-in role manages, "" for one that this version of the app doesn't know.
std::string ManagesWords(const std::string& id);

// "Rule 3", and the name that its writer gave it.
std::string RuleTitle(const urnet::SidecarTeamAccessRuleRow& rule);
// Where it leads, what is allowed there and by which ports, on which conditions, and its
// writer's note: one line to each.
std::string RuleLines(const urnet::SidecarTeamAccessRuleRow& rule);

using AccessFacts = std::vector<std::pair<Glib::ustring, Glib::ustring>>;
// In a list of rules: who reaches what, and by which ports.
std::string RuleLine(const urnet::SidecarTeamAccessRuleRow& rule);
// Everything that the rule says, and what there is to know of when it counts.
AccessFacts RuleFacts(const urnet::SidecarTeamAccessRuleRow& rule);
std::vector<std::string> RuleNotes(const urnet::SidecarTeamAccessRuleRow& rule);
bool IsRequestRule(const urnet::SidecarTeamAccessRuleRow& rule);

// A role, a group, a tag or a device to choose, and what tells two of one name apart.
std::string ChoiceTitle(const urnet::SidecarTeamAccessChoice& choice);
std::string ChoiceFacts(const urnet::SidecarTeamAccessChoice& choice);
bool IsDeviceChoice(const urnet::SidecarTeamAccessChoice& choice);

// What a check answers. One that can't be given is never said to be a no.
std::string AnswerWords(const std::string& answerId);
// Why, "" where the answer stands alone.
std::string AnswerReason(const urnet::SidecarTeamAccessCheck& check);
// What keeps one of the two devices out, "" for another reason.
std::string DeviceOutWords(const std::string& reasonId);

// A change that waits for another admin.
std::string ChangeTitle(const urnet::SidecarTeamAccessChange& change);
std::string ChangeLine(const urnet::SidecarTeamAccessChange& change);
std::string ChangeSignatures(const urnet::SidecarTeamAccessChange& change);
// Where no signature is an Owner's yet and the change needs one, whatever their number.
std::string OwnerSigns();
AccessFacts ChangeFacts(const urnet::SidecarTeamAccessChange& change);
std::vector<std::string> ChangeNotes(const urnet::SidecarTeamAccessChange& change);
// Whether this version of the app shows all of it. Nobody signs another here.
bool ShowsWhole(const urnet::SidecarTeamAccessChange& change);
// Why the person can't sign it here, "" where they can.
std::string ChangeReason(const urnet::SidecarTeamAccessChange& change);
// Whom or what it is about, or who signed: a person by their address, a device by its name.
std::string SubjectTitle(const urnet::SidecarTeamAccessSubject& subject);
std::string SignerTitle(const urnet::SidecarTeamAccessSubject& signer);
std::string SignerFacts(const urnet::SidecarTeamAccessSubject& signer);

// The names of a list of the policy, each as its writer has it.
std::vector<std::string> PolicyNames(const std::optional<urnet::StringList>& names);

// The words of a page over the policy, which this device couldn't read or show for `errorId`.
ReadWords TeamAccessReadWords(const std::string& errorId);

}  // namespace urnw::sidecar::account
