// Account > Storage: where the network's data lives, this device's part of it, the
// devices it pairs with, and a move (DESIGN-UI.md Storage).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "sidecar/Areas.hpp"

namespace urnw::sidecar::storage {

void AddStorageHome(Areas& areas);    // ST2 to ST5
void AddStorageMove(Areas& areas);    // ST7 to ST16
void AddPairedDevices(Areas& areas);  // ST18

}  // namespace urnw::sidecar::storage
