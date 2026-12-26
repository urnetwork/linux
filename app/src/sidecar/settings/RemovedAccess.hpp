// What a removed device may still sign in to: accounts at services, and calendars. Taking a
// device away ends nothing there, so each is listed until the person replaced it or says that
// they saw to it. Connected services has the list and each one's page, Other devices a row
// that leads there. Nothing here says that old access has ended.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {

using RemovedAccess = urnet::SidecarConnectionReplace;

// How the section stands: Unread is said, and never passed over as nothing.
enum class RemovedAccessBody { None, Listed, Unread };
RemovedAccessBody RemovedAccessBodyOf(const std::optional<urnet::SidecarReadState>& read);

std::string RemovedAccessTitle();
std::string RemovedAccessIntro();
std::string RemovedAccessUnread();

// One entry in a list, without its press.
void DrawRemovedAccess(Row& row, const RemovedAccess& access);

// Its page: whether a device had it, which devices those were, and then what the person can
// do, in this order. Of a kind that this build doesn't know there is only the first two.
std::string RemovedAccessHeld(const RemovedAccess& access);
FactsCard::Facts RemovedAccessFacts(const RemovedAccess& access);
std::vector<std::string> RemovedAccessWays(const RemovedAccess& access);

bool IsRemovedConnection(const RemovedAccess& access);
bool IsRemovedCalendar(const RemovedAccess& access);

// The question before its sign-ins are ended, and the one before it leaves the list.
Question ReplaceQuestion(const RemovedAccess& access);
Question DismissQuestion(const RemovedAccess& access);

}  // namespace urnw::sidecar::settings
