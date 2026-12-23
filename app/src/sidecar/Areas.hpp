// Where each area's file adds its screens (Area.hpp). Defined in
// <area>/<Area>Area.cpp, one for each directory.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <vector>

#include <gtkmm.h>

#include "sidecar/Area.hpp"

namespace urnw::sidecar {

void AddBurner(Areas& areas);
void AddBot(Areas& areas);
void AddSupport(Areas& areas);
void AddAccount(Areas& areas);
void AddStorage(Areas& areas);
void AddSettings(Areas& areas);

#ifdef UR_DEVELOPER_SHELL
// the shell's and the kit's own previews (Previews.cpp)
void AddShellPreviews(Areas& areas);
// Warns of each text in sight, in these parts of the shell's window and in every other
// window, that no style gave a font: it shows in the system's.
void ReportFonts(const std::vector<Gtk::Widget*>& parts);
#endif

}  // namespace urnw::sidecar
