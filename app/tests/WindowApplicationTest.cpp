// The title bar's close button works at every show of a window that hides to
// the tray (WindowApplication.hpp), on GTK itself: the button is the one GTK
// builds, pressed as a click presses it, and the close request hides the
// window as main.cpp's does.
//
// It needs a display (Xvfb, or a compositor) and says so with the exit status
// of a skipped test where there is none.
// SPDX-License-Identifier: MPL-2.0
#include <cstdio>

#include <gtk/gtk.h>
#include <gtkmm/application.h>
#include <gtkmm/applicationwindow.h>
#include <gtkmm/headerbar.h>

#include "WindowApplication.hpp"

namespace {

constexpr int kSkipped = 77;
constexpr int kShows = 4;

// GTK's own close button: the one of the title bar's buttons with this class.
GtkWidget* FindCloseButton(GtkWidget* widget) {
  if (GTK_IS_BUTTON(widget) && gtk_widget_has_css_class(widget, "close")) return widget;
  for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (GtkWidget* found = FindCloseButton(child)) return found;
  }
  return nullptr;
}

int failures = 0;

void Expect(bool holds, int show, const char* what) {
  if (holds) return;
  ++failures;
  std::fprintf(stderr, "show %d: %s\n", show, what);
}

void Run(Gtk::Application& app) {
  Gtk::ApplicationWindow window;
  auto* header = Gtk::make_managed<Gtk::HeaderBar>();
  header->set_show_title_buttons(true);
  header->set_decoration_layout(":close");
  window.set_titlebar(*header);
  int closes = 0;
  window.signal_close_request().connect(
      [&window, &closes]() -> bool {
        ++closes;
        window.set_visible(false);
        return true;
      },
      false);
  urnw::KeepInApplication(app, window);

  for (int show = 1; show <= kShows; ++show) {
    window.present();
    Expect(window.get_visible(), show, "the window does not show");
    Expect(static_cast<bool>(window.get_application()), show,
           "the window is not in its application");
    GtkWidget* close = FindCloseButton(GTK_WIDGET(header->gobj()));
    if (close == nullptr) {
      Expect(false, show, "the title bar has no close button");
      return;
    }
    Expect(gtk_widget_is_sensitive(close), show, "the close button is insensitive");
    g_signal_emit_by_name(close, "clicked");
    Expect(closes == show, show, "the close button closes nothing");
    // a press that did nothing leaves the window up: hidden here, so that the
    // next show is one
    window.set_visible(false);
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (!gtk_init_check()) {
    std::fprintf(stderr, "skipped: no display\n");
    return kSkipped;
  }
  auto app = Gtk::Application::create("com.bringyour.network.windowapplicationtest",
                                      Gio::Application::Flags::NON_UNIQUE);
  bool ran = false;
  app->signal_activate().connect([&] {
    app->hold();
    Run(*app);
    ran = true;
    app->release();
    app->quit();
  });
  app->run(argc, argv);
  Expect(ran, 0, "the application never activated");
  if (failures == 0) std::printf("the close button works at all %d shows\n", kShows);
  return failures == 0 ? 0 : 1;
}
