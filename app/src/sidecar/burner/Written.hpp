// What a sender wrote, in labels to read, to select from and to follow a link in. It starts on
// the side that its own words read from, whatever the app's own is.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include "sidecar/burner/BurnerParts.hpp"

namespace urnw::sidecar::burner {

inline Gtk::Label* MakeWritten(const char* style) {
  auto* label = Gtk::make_managed<Gtk::Label>();
  label->add_css_class(style);
  label->set_xalign(0);
  WrapWhole(*label);
  label->set_selectable(true);
  // text to read: Tab goes past it to what can be pressed
  label->set_focusable(false);
  return label;
}

inline void StandAt(Gtk::Label& label, bool right) {
  const bool rightToLeft = label.get_direction() == Gtk::TextDirection::RTL;
  label.set_xalign(right == rightToLeft ? 0 : 1);
  label.set_justify(right == rightToLeft ? Gtk::Justification::LEFT : Gtk::Justification::RIGHT);
}

// The answer is whether its words read from the right.
inline bool AlignAsWritten(Gtk::Label& label) {
  const bool right =
      pango_layout_get_direction(label.get_layout()->gobj(), 0) == PANGO_DIRECTION_RTL;
  const bool rightToLeft = label.get_direction() == Gtk::TextDirection::RTL;
  label.set_xalign(right == rightToLeft ? 0 : 1);
  return right;
}

// Digits alone read from the left, by the label's own side, since what is selected from it
// has no marks in it, and stand at the side of the words about them.
inline void ShowDigits(Gtk::Label& label, bool digits) {
  label.set_direction(digits ? Gtk::TextDirection::LTR : Gtk::TextDirection::NONE);
}

inline bool AppFromRight() {
  return Gtk::Widget::get_default_direction() == Gtk::TextDirection::RTL;
}

}  // namespace urnw::sidecar::burner
