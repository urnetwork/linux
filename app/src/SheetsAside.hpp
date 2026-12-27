// The sheets over the app's window step aside for a page of the window itself, which they would
// cover and hold, and come back as they were. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include <gtkmm.h>

namespace urnw {

class SheetsAside {
 public:
  // Those that stand over `window` now. One that is closed meanwhile doesn't come back.
  void Take(Gtk::Window& window) {
    std::vector<std::pair<int, GtkWindow*>> over;
    for (Gtk::Window* each : Gtk::Window::list_toplevels()) {
      if (!each || !each->get_visible()) continue;
      int depth = 0;
      const Gtk::Window* under = each;
      while (under && under != &window) {
        under = under->get_transient_for();
        ++depth;
      }
      if (under && depth > 0) over.emplace_back(depth, each->gobj());
    }
    // the last one over the others goes first
    std::sort(over.begin(), over.end(),
              [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& [depth, sheet] : over) {
      sheets_.push_back(Weak(new GWeakRef));
      g_weak_ref_init(sheets_.back().get(), sheet);
      gtk_widget_set_visible(GTK_WIDGET(sheet), FALSE);
    }
  }
  void Return() {
    auto sheets = std::exchange(sheets_, {});
    for (auto sheet = sheets.rbegin(); sheet != sheets.rend(); ++sheet) {
      auto* window = static_cast<GtkWindow*>(g_weak_ref_get(sheet->get()));
      if (!window) continue;
      if (!gtk_widget_in_destruction(GTK_WIDGET(window))) gtk_window_present(window);
      g_object_unref(window);
    }
  }

 private:
  struct Clear {
    void operator()(GWeakRef* ref) const {
      g_weak_ref_clear(ref);
      delete ref;
    }
  };
  using Weak = std::unique_ptr<GWeakRef, Clear>;
  std::vector<Weak> sheets_;
};

}  // namespace urnw
