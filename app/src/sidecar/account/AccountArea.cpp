// Account's own screens: A5, A6, T7, the team (TM) and Bridge (BR).
// Its sources are listed in this directory's meson.build, its tests there too, and
// its strings in the block of po/POTFILES.in with its name.
// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/Account.hpp"

namespace urnw::sidecar {

void AddAccount(Areas& areas) { account::AddConnectedApps(areas); }

}  // namespace urnw::sidecar
