// The connect page's Optimize row (OptimizePresentation.hpp says what it
// draws): one quiet line under the status headline, a mark and a text, the
// whole of it the button while a tap starts a run. Its box is there in every
// state, empty or not, as high as the line at the user's text size, so the
// page around it never moves; what it shows changes in place, with no
// animation of its own (the ring moves as the sdk's progress does). GTK main
// loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>

#include <gtkmm.h>

#include "OptimizePresentation.hpp"

namespace urnw {

class ProgressRing;

class OptimizeRow : public Gtk::Stack {
 public:
  OptimizeRow();

  // Draws the sdk's snapshot and tells a screen reader what the user should
  // hear of the change (optimize::Announces).
  void Apply(const optimize::Snapshot& snapshot);

  // A tap in the ready state: start a run.
  std::function<void()> on_optimize;

 private:
  class MarkIcon;

  static Glib::ustring Text(optimize::Words words, int64_t removedCount);

  Gtk::Box* empty_ = nullptr;
  Gtk::Button* line_ = nullptr;
  MarkIcon* icon_ = nullptr;
  ProgressRing* ring_ = nullptr;
  Gtk::Label* text_ = nullptr;
  optimize::Snapshot snapshot_;
  bool tapped_ = false;  // a tap here not answered yet, for what is announced
  Glib::ustring name_;
};

}  // namespace urnw
