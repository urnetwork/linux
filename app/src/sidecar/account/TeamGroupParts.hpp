// The words of people whose role follows a group at the sign-in provider (TM8): on the page of
// groups and roles, and where another admin signs that a role follows one.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// Why the role is not given, or not gone, by itself. "" for no cause that is known.
std::string GroupPersonReason(const std::string& id);
// The role and the group, the reason, and until when the role may stay: one line to each.
std::string GroupPersonLines(const urnet::SidecarTeamGroupPerson& person);

// Who loses the role as soon as it follows the group, each by name and whole, and that a
// sign-in without groups counts as one of somebody in none. Said before the yes.
std::vector<std::string> FollowLosses(
    const std::optional<urnet::SidecarTeamGroupPersonList>& losing, bool bySignIn);

// That a role which is given by hand follows a group, "" for one that follows none.
std::string FollowsGroupWords(const std::string& role, const std::string& group);

}  // namespace urnw::sidecar::account
