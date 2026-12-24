// The lines of a change, for a program, a template and a file that somebody else changed
// too (T18, T44, T50, T51). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <vector>

#include <gtkmm.h>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// Another's lines that were put in and taken out, each with its sign beside its colour,
// and how many the same were left out between. A screen reader says `added` and `removed`
// before such a line, "Added" and "Removed" unless they are given.
Gtk::Widget* MakeDiff(const std::vector<urnet::SidecarDiffLine>& lines,
                      const std::string& added = {}, const std::string& removed = {});

}  // namespace urnw::sidecar::bot
