// Where each area's file adds its screens (Area.hpp). Defined in
// <area>/<Area>Area.cpp, one for each directory.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "sidecar/Area.hpp"

namespace urnw::sidecar {

void AddBurner(Areas& areas);
void AddBot(Areas& areas);
void AddSupport(Areas& areas);
void AddAccount(Areas& areas);
void AddStorage(Areas& areas);

#ifdef UR_DEVELOPER_SHELL
// the shell's and the kit's own previews (Previews.cpp)
void AddShellPreviews(Areas& areas);
#endif

}  // namespace urnw::sidecar
