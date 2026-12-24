// The line where words that a person decides on are cut (plan/UI-KIT.md, "What a person
// decides on, longer than its place"): "More below" with an arrow down, over the last of
// them, on their own ground. A press leads to their end. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>

#include <gtkmm.h>

namespace urnw::sidecar {

Gtk::Button* MakeMoreBelow(std::function<void()> run);

// Where a line of text in `words` that `y` cuts begins, or `y` where none is cut there:
// what covers the words from there on leaves whole lines over it. Both in `over`'s own
// coordinates, once `words` is laid out.
double WholeLinesTo(Gtk::Widget& words, Gtk::Widget& over, double y);

}  // namespace urnw::sidecar
