// The computer doesn't go to sleep under a long read or write, where the desktop lets an app
// ask for that. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <utility>

#include <gtkmm.h>

namespace urnw::sidecar {

class StayAwake {
 public:
  StayAwake() = default;
  ~StayAwake() { End(); }
  StayAwake(const StayAwake&) = delete;
  StayAwake& operator=(const StayAwake&) = delete;

  // `why` is what the desktop may show of it.
  void Set(Gtk::Widget& over, bool keep, const std::string& why) {
    GApplication* app = g_application_get_default();
    if (keep == keeps_ || !GTK_IS_APPLICATION(app)) return;
    if (!keep) {
      End();
      return;
    }
    keeps_ = true;
    auto* window = dynamic_cast<Gtk::Window*>(over.get_root());
    held_ = gtk_application_inhibit(GTK_APPLICATION(app), window ? window->gobj() : nullptr,
                                    GTK_APPLICATION_INHIBIT_SUSPEND, why.c_str());
  }

 private:
  void End() {
    keeps_ = false;
    GApplication* app = g_application_get_default();
    if (held_ != 0 && GTK_IS_APPLICATION(app))
      gtk_application_uninhibit(GTK_APPLICATION(app), std::exchange(held_, 0));
  }

  bool keeps_ = false;
  guint held_ = 0;  // the desktop's name for it, 0 where it refused
};

}  // namespace urnw::sidecar
