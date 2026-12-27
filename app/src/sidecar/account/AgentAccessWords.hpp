// What the pages about a teammate's session say for the sdk's ids: Shared sessions in the
// Team, a session's own page in Bot, and the request in Pending approvals. Code says agent
// where a person reads session: what is shared is always one session, whole.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

namespace urnet {
struct SidecarTeamAgentNotice;
struct SidecarTeamAgentWay;
}  // namespace urnet

namespace urnw::sidecar::account {

// Somebody's own words on one line of a row.
std::string OneLineOf(const std::string& text);
// "Give it tasks and stop it". "" for a level that this version doesn't know, which nothing
// may guess.
std::string AgentLevelText(const std::string& levelId);
// "Claude Code on Ben's laptop", or the one of them that is known.
std::string AgentWhere(const std::string& harness, const std::string& device);
// A person in a sentence: by address, else by their device, else "your teammate".
std::string AgentPerson(const std::string& person, const std::string& device);
// "Until May 3, 14:00".
std::string AgentUntil(int64_t untilMillis);
// "Up to $10.00". "" for no limit.
std::string AgentUpTo(const std::string& limit);
// What it can't do for a guest: to who asks, and to who answers. Both are part of what is
// agreed to, and are shown whole.
std::string AgentCant(const std::string& person, const std::string& device);
std::string AgentCantYours();
// What limits a teammate's tasks in a session of another maker's harness: to whose session it
// is, who agrees to it, and shorter to who gives the tasks. "" for a bound that this version
// doesn't know, and at the spending limit to the second.
std::string AgentBound(const urnet::SidecarTeamAgentWay& way);
std::string AgentTasksYours(const urnet::SidecarTeamAgentWay& way);
// What they agree to by letting that harness itself work for others. Never left out.
std::string AgentProgramTerms(const std::string& harness);
// That it is done on another device alone: which, where that is known.
std::string AgentOnlyOn(const std::string& device);
// Why it was not done, or that nobody knows yet. "" for "".
std::string AgentAccessError(const std::string& errorId, const std::string& answeredOn);
// What came of one act. "" for one that the page itself shows.
std::string AgentAccessNotice(const urnet::SidecarTeamAgentNotice& notice);

}  // namespace urnw::sidecar::account
