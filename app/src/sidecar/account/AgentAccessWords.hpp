// What the pages about a teammate's session say for the sdk's ids: Shared sessions in the
// Team, a session's own page in Bot, and the request in Pending approvals. Code says agent
// where a person reads session: what is shared is always one session, whole.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

namespace urnet {
struct SidecarTeamAgentNotice;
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
// Of a session in another maker's harness, whose tasks are worked on in a copy: to who asks,
// and to who answers.
std::string AgentCopyTheirs(const std::string& person, const std::string& device,
                            const std::string& harness);
std::string AgentCopyAsked(const std::string& harness);
// The program that a session is in, within a sentence.
std::string HarnessIn(const std::string& harness);
// What the copy gets, for its own person before they show the session: the folder's path is
// whole. `folder` "": no file is copied, which is said only before the session is `shown`. While it
// is, the folder is also "" after the session itself is over, and its copy goes on with its files.
std::string AgentCopyYours(const std::string& harness, const std::string& folder, bool shown);
// That it is done on another device alone: which, where that is known.
std::string AgentOnlyOn(const std::string& device);
// Why it was not done, or that nobody knows yet. "" for "".
std::string AgentAccessError(const std::string& errorId, const std::string& answeredOn);
// What came of one act. "" for one that the page itself shows.
std::string AgentAccessNotice(const urnet::SidecarTeamAgentNotice& notice);

}  // namespace urnw::sidecar::account
