// The words of a Team's access policy, which its roles' pages (TM5, TM6) and its rules'
// page (TM7) share: a role, a group or a tag, and one rule. What a policy's writer named
// stands as they wrote it, never as the app's own words.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "sidecar/ReadState.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

bool IsPolicyGroup(const urnet::SidecarTeamAccessRoleRow& role);
bool IsPolicyTag(const urnet::SidecarTeamAccessRoleRow& role);
std::string RoleTitle(const urnet::SidecarTeamAccessRoleRow& role);
// How many hold it, how many rules it has, and who keeps it.
std::string RoleFacts(const urnet::SidecarTeamAccessRoleRow& role);
// What a built-in role manages, "" for one that this version of the app doesn't know.
std::string ManagesWords(const std::string& id);

std::string RuleTitle(const urnet::SidecarTeamAccessRuleRow& rule);
// What it reaches, by which ports, what is allowed there, and on which conditions: one line
// to each.
std::string RuleLines(const urnet::SidecarTeamAccessRuleRow& rule);

// The names of a list of the policy, each as its writer has it.
std::vector<std::string> PolicyNames(const std::optional<urnet::StringList>& names);

// The words of a page over the policy, which this device couldn't read or show for `errorId`.
ReadWords TeamAccessReadWords(const std::string& errorId);

}  // namespace urnw::sidecar::account
