// The rows the sidecar adds to Settings, and their pages (DESIGN-UI.md UI-87).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "sidecar/Areas.hpp"

namespace urnw::sidecar::settings {

void AddApprovals(Areas& areas);
void AddAutoApprovals(Areas& areas);
void AddDisclosures(Areas& areas);
void AddOtherDevices(Areas& areas);
void AddConnections(Areas& areas);
void AddMemory(Areas& areas);
void AddPrivacy(Areas& areas);

}  // namespace urnw::sidecar::settings
