// How wide things are, for a widget that lays out its own.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

namespace urnw::sidecar {

// How much larger than usual the person reads text: 1 for the usual size.
inline double TextScale() {
  const auto settings = Gtk::Settings::get_default();
  const int dpi = settings ? settings->property_gtk_xft_dpi().get_value() : -1;
  return dpi > 0 ? dpi / (96.0 * 1024.0) : 1.0;
}

// The least or the natural size of a widget.
inline int MeasureOf(const Gtk::Widget& widget, Gtk::Orientation orientation, int forSize,
                     bool natural) {
  int minimum = 0;
  int wanted = 0;
  int minimumBaseline = -1;
  int naturalBaseline = -1;
  widget.measure(orientation, forSize, minimum, wanted, minimumBaseline, naturalBaseline);
  return natural ? wanted : minimum;
}

inline int LeastWidth(const Gtk::Widget& widget) {
  return MeasureOf(widget, Gtk::Orientation::HORIZONTAL, -1, false);
}

}  // namespace urnw::sidecar
