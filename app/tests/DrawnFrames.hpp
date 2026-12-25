// For the tests on a display: lets the app draw. A wait of a fixed length can end on a busy
// machine before the frame that was waited for.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

namespace urnw::testing {

// Lets a window that is open draw `frames` frames, however long one takes, for 10 s at most.
inline void DrawFrames(int frames) {
  Gtk::Window* open = nullptr;
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (window->get_mapped()) open = window;
  }
  if (!open) return;
  int drawn = 0;
  const guint ticks = open->add_tick_callback([&drawn](const Glib::RefPtr<Gdk::FrameClock>&) {
    ++drawn;
    return true;
  });
  const auto context = Glib::MainContext::get_default();
  const gint64 end = g_get_monotonic_time() + 10 * G_USEC_PER_SEC;
  while (drawn < frames && g_get_monotonic_time() < end) {
    if (!context->iteration(false)) g_usleep(500);
  }
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (window == open) open->remove_tick_callback(ticks);
  }
}

}  // namespace urnw::testing
