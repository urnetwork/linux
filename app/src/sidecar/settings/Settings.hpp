// The rows the sidecar adds to Settings, and their pages (DESIGN-UI.md UI-87).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "sidecar/Areas.hpp"
#include "sidecar/Navigation.hpp"

namespace urnw::sidecar::settings {

void AddApprovals(Areas& areas);
void AddAssistants(Areas& areas);
void AddAutoApprovals(Areas& areas);
void AddLastingApprovals(Areas& areas);
void AddDisclosures(Areas& areas);
void AddOtherDevices(Areas& areas);
void AddToConfirm(Areas& areas);
void AddRemovedDeletions(Areas& areas);
void AddHiddenTexts(Areas& areas);
void AddConnections(Areas& areas);
// The connected services with what an agent asks for: a service with those features chosen, or
// the connection of that name. Nothing is connected without the person's own press there.
Route ConnectAskedRoute(const std::string& serviceId, const std::string& featureIds,
                        const std::string& connection);
void AddCalendars(Areas& areas);
void AddMemory(Areas& areas);
void AddPrivacy(Areas& areas);
void AddPrivateInput(Areas& areas);
void AddRecordErase(Areas& areas);
void AddSkillLibrary(Areas& areas);

// What else a calendar's app password opens, and where the person ends it, by a
// SidecarCalendarReach* value. "" for one this build has no words for.
std::string CalendarReachWords(const std::string& id);

// Why a change of what is remembered was not made (SidecarMemory*), "" for no reason.
std::string MemoryProblemWords(const std::string& reason);

// Why something about skills wasn't done (SidecarSkillLibraryError* and the ids beside
// them), "" for no reason. `text` is the core's own words of it.
std::string SkillLibraryErrorWords(const std::string& id, const std::string& text);

}  // namespace urnw::sidecar::settings
