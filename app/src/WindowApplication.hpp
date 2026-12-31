// The window stays in its application across a hide to the tray.
//
// gtkmm takes a window out of its application when it hides: Gtk::Window's
// constructor connects the hide signal to Application::remove_window, so that
// an application ends with its last window. A window that leaves its
// application tells everything that watches its actions that they are gone,
// its own window.close among them, and GTK's close button turned insensitive:
// shown again from the tray, the window had a title bar whose close button
// took neither the pointer nor a click.
//
// So the window goes back to its application whenever it shows, and GTK tells
// the watchers that the actions are there again.
//
// tests/WindowApplicationTest.cpp runs this on GTK itself.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm/application.h>
#include <gtkmm/window.h>

namespace urnw {

// Adds `window` to `app`, now and at every later show. `app` outlives `window`.
inline void KeepInApplication(Gtk::Application& app, Gtk::Window& window) {
  app.add_window(window);
  // adding a window the application already has does nothing
  window.signal_show().connect([&app, &window] { app.add_window(window); });
}

}  // namespace urnw
