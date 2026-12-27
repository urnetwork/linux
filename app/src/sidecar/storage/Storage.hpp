// Account > Storage: where the network's data lives, this device's part of it, the
// devices it pairs with, and a move (DESIGN-UI.md Storage).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "sidecar/Areas.hpp"

namespace urnw::sidecar::storage {

// The move's route (ST7) as the purchase of a Team opens it: that needs the storage on our
// servers, and the page leads back there once the settings have arrived.
inline constexpr const char* kMoveForTeam = "team";
// The same as Storage opens it for a person on UR Pro, whose plan includes some of it.
inline constexpr const char* kMoveForPro = "pro";

void AddStorageHome(Areas& areas);    // ST2 to ST5
void AddStorageMove(Areas& areas);    // ST7 to ST16
void AddPairedDevices(Areas& areas);  // ST18
void AddOldVersions(Areas& areas);    // ST19
void AddStorageConflicts(Areas& areas);  // ST20

}  // namespace urnw::sidecar::storage
