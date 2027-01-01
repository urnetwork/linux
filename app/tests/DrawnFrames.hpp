// For the tests on a display. Let the app draw within the caller's time budget.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

namespace urnw::testing {

// A caller waiting on several events takes one deadline for the whole wait.
inline gint64 FrameDeadline() { return g_get_monotonic_time() + 10 * G_USEC_PER_SEC; }

// Dispatch without blocking on an idle display or sleeping past the remaining budget.
inline void DispatchFrameEvent(gint64 end) {
  if (!g_main_context_iteration(nullptr, FALSE)) {
    const gint64 left = end - g_get_monotonic_time();
    if (left > 0) g_usleep(left < 500 ? left : 500);
  }
}

// How many frames were drawn, or -1 if there is no longer a mapped window.
inline int DrawFrames(int frames, gint64 end = FrameDeadline()) {
  Gtk::Window* open = nullptr;
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (window->get_mapped()) open = window;
  }
  if (!open) return -1;
  // Dispatch can close the window. Hold the widget until the callback is removed.
  auto* widget = GTK_WIDGET(g_object_ref(open->gobj()));
  int drawn = 0;
  const guint ticks = gtk_widget_add_tick_callback(
      widget,
      [](GtkWidget*, GdkFrameClock*, gpointer data) -> gboolean {
        ++*static_cast<int*>(data);
        return G_SOURCE_CONTINUE;
      },
      &drawn, nullptr);
  while (drawn < frames && gtk_widget_get_mapped(widget) && g_get_monotonic_time() < end) {
    DispatchFrameEvent(end);
  }
  gtk_widget_remove_tick_callback(widget, ticks);
  const bool mapped = gtk_widget_get_mapped(widget);
  g_object_unref(widget);
  return mapped ? drawn : -1;
}

}  // namespace urnw::testing
