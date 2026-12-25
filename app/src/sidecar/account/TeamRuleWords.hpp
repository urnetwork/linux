// The words of a rule that a person makes or changes (TM7), of what they changed and have not
// saved, and of why a policy doesn't take it. A name that this version of the app has no
// words for stands as the policy writes it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// One entry of a rule: a person, a group, a device, one of the policy's own groups.
std::string PartTitle(const urnet::SidecarTeamRulePart& part);
// What it is, and that a person has left the Team.
std::string PartFacts(const urnet::SidecarTeamRulePart& part);
// All of a list on one line, "" for none.
std::string PartsLine(const std::optional<urnet::SidecarTeamRulePartList>& parts);

// What a rule allows, by the policy's name for it.
std::string WayTitle(const std::string& wayId);
std::string WaysLine(const std::optional<urnet::StringList>& ways);
std::string PortsLine(const std::optional<urnet::StringList>& ports);

// "8 hours", or that there is no end.
std::string LastsText(int64_t millis);

// What the draft does with a rule or a person, "" for one as it is in force.
std::string MarkWords(const std::string& markId);
// How much is not saved, how much of it somebody else changed too, and why it can't be
// reviewed now: one line to each.
std::string DraftWords(int64_t edits, int64_t conflicts, const std::string& reviewReasonId);

// Why the policy doesn't take a rule.
std::string ProblemWords(const urnet::SidecarTeamRuleProblem& problem);

}  // namespace urnw::sidecar::account
