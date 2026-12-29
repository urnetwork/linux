// The older pages on a display, by the app's own objects: rows, headers and rows that open
// something keep one inset from the left and one from the right of their pane
// (DESIGNSTYLE: 16), their titles are in the regular weight, and no words are in the
// system's face. It measures what was laid out, not the stylesheets. Without a display it
// is skipped (exit 77).
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>

#include <adwaita.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include "HomeShell.hpp"
#include "MainWindow.hpp"
#include "SdkHost.hpp"
#include "UrTheme.hpp"

namespace {

constexpr int kInset = 16;  // PaneKit.hpp kPaneInset, as DESIGNSTYLE has it
int failures = 0;

void Expect(bool ok, const std::string& what) {
  std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++failures;
}

void Settle(int milliseconds) {
  const gint64 end = g_get_monotonic_time() + milliseconds * 1000;
  while (g_get_monotonic_time() < end) {
    if (!g_main_context_iteration(nullptr, FALSE)) g_usleep(5000);
  }
}

// What one page shows.
struct Seen {
  int lines = 0;   // rows, headers and row buttons that were measured
  int titles = 0;  // row titles
  std::string off;
  std::string heavy;
  std::string system;
};

std::string Words(Gtk::Widget& widget) {
  if (auto* label = dynamic_cast<Gtk::Label*>(&widget)) return label->get_text().raw();
  for (Gtk::Widget* child = widget.get_first_child(); child; child = child->get_next_sibling()) {
    const std::string words = Words(*child);
    if (!words.empty()) return words;
  }
  return {};
}

// `widget`'s box in `from`'s own coordinates, as it was allocated.
struct Box {
  double x = 0;
  double width = 0;
};
std::optional<Box> Bounds(Gtk::Widget& widget, Gtk::Widget& from) {
  graphene_rect_t at;
  if (!gtk_widget_compute_bounds(GTK_WIDGET(widget.gobj()), GTK_WIDGET(from.gobj()), &at)) return {};
  return Box{at.origin.x, at.size.width};
}

// The inset of `content` from each side of `line`, where they are not the one inset.
void Measure(Gtk::Widget& line, Gtk::Widget& content, const char* kind, Seen& seen) {
  const auto at = Bounds(content, line);
  if (!at) return;
  // bounds are inside the widget's own padding and border, which are the same on both sides
  const auto own = Bounds(line, line);
  if (!own) return;
  const int left = static_cast<int>(std::lround(at->x - own->x));
  const int right = static_cast<int>(
      std::lround(own->x + own->width - at->x - at->width));
  ++seen.lines;
  if (left != kInset || right != kInset) {
    seen.off += "\n      " + std::string(kind) + " \"" + Words(line) + "\": " +
                std::to_string(left) + " and " + std::to_string(right);
  }
}

// The first and last shown child of a header, as one box.
void MeasureHeader(Gtk::Widget& header, Seen& seen) {
  const auto own = Bounds(header, header);
  if (!own) return;
  double left = 1e9;
  double right = -1e9;
  bool stretches = false;  // nothing does in a header of tabs, which ends where they end
  for (Gtk::Widget* child = header.get_first_child(); child; child = child->get_next_sibling()) {
    if (!child->get_mapped() || child->get_width() == 0) continue;
    stretches = stretches || (child->compute_expand(Gtk::Orientation::HORIZONTAL) &&
                              (child->get_halign() == Gtk::Align::FILL ||
                               child->get_halign() == Gtk::Align::END));
    if (const auto at = Bounds(*child, header)) {
      left = std::min<double>(left, at->x);
      right = std::max<double>(right, at->x + at->width);
    }
  }
  if (right < left) return;
  const int before = static_cast<int>(std::lround(left - own->x));
  const int after = static_cast<int>(std::lround(own->x + own->width - right));
  ++seen.lines;
  if (before != kInset || (stretches && after != kInset)) {
    seen.off += "\n      header \"" + Words(header) + "\": " + std::to_string(before) + " and " +
                std::to_string(after);
  }
}

void Walk(Gtk::Widget& widget, Seen& seen) {
  if (!widget.get_mapped()) return;
  // a row host: the inset row and the hairline under it (kit::MakePaneRow)
  Gtk::Widget* first = widget.get_first_child();
  Gtk::Widget* last = widget.get_last_child();
  if (dynamic_cast<Gtk::Box*>(&widget) && first && last && first != last &&
      first->get_next_sibling() == last && last->has_css_class("ur-vrule") &&
      dynamic_cast<Gtk::Box*>(first)) {
    Measure(widget, *first, "row", seen);
  }
  if (widget.has_css_class("ur-pane-header") || widget.has_css_class("ur-group-header")) {
    MeasureHeader(widget, seen);
  }
  if (widget.has_css_class("ur-pane-row") && first) Measure(widget, *first, "button row", seen);
  if (auto* label = dynamic_cast<Gtk::Label*>(&widget); label && !label->get_text().empty()) {
    PangoContext* context = gtk_widget_get_pango_context(GTK_WIDGET(label->gobj()));
    const PangoFontDescription* font = pango_context_get_font_description(context);
    const std::string family = font ? pango_font_description_get_family(font) : "";
    if (family.rfind("PP ", 0) != 0 && family.rfind("ABC ", 0) != 0 &&
        family.find("onospace") == std::string::npos) {
      seen.system += "\n      \"" + label->get_text().raw() + "\" in " + family;
    }
    bool isRowTitle = widget.has_css_class("ur-row-title");
    for (Gtk::Widget* up = widget.get_parent(); up && !isRowTitle; up = up->get_parent()) {
      isRowTitle = up->has_css_class("ur-pane-row") || up->has_css_class("ur-nav-item");
    }
    if (isRowTitle && font) {
      ++seen.titles;
      if (pango_font_description_get_weight(font) > PANGO_WEIGHT_NORMAL) {
        seen.heavy += "\n      \"" + label->get_text().raw() + "\": " +
                      std::to_string(pango_font_description_get_weight(font));
      }
    }
  }
  for (Gtk::Widget* child = first; child; child = child->get_next_sibling()) Walk(*child, seen);
}

template <typename T>
T* Find(Gtk::Widget& from) {
  if (auto* found = dynamic_cast<T*>(&from)) return found;
  for (Gtk::Widget* child = from.get_first_child(); child; child = child->get_next_sibling()) {
    if (T* found = Find<T>(*child)) return found;
  }
  return nullptr;
}

}  // namespace

extern "C" int __wrap_main(int, char**) {
  gtk_disable_setlocale();
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  // the signed-in shell with no session, as the pictures of it are taken
  g_setenv("URNETWORK_PREVIEW_UI", "connect", TRUE);
  if (!gtk_init_check()) {
    std::printf("no display: skipped\n");
    return 77;
  }
  adw_init();
  Gtk::init_gtkmm_internals();
  gchar* storage = g_dir_make_tmp("ur-inset-XXXXXX", nullptr);
  urnw::SdkHost host;
  if (!storage || !host.Initialize(storage, storage)) {
    std::printf("FAIL  the sdk opens a storage of the test's own\n");
    return 1;
  }
  urnw::LoadBrandFonts();
  urnw::EnsureBrandCss();
  urnw::RegisterBrandIcons();
  {
    urnw::MainWindow window(host);
    window.set_default_size(1120, 820);
    window.present();
    Settle(1500);
    auto* shell = Find<urnw::HomeShell>(window);
    Expect(shell != nullptr, "the window has its shell");
    for (const char* page : {"settings", "account", "connect", "earnings", "referrals"}) {
      if (!shell) break;
      shell->Navigate(page);
      Settle(1500);
      Seen seen;
      Walk(window, seen);
      const std::string name = page;
      Expect(seen.lines > 0 && seen.titles > 0,
             name + ": " + std::to_string(seen.lines) + " lines and " +
                 std::to_string(seen.titles) + " titles were measured");
      Expect(seen.off.empty(), name + ": one inset, left and right" + seen.off);
      Expect(seen.heavy.empty(), name + ": row titles are regular" + seen.heavy);
      Expect(seen.system.empty(), name + ": no words in the system's face" + seen.system);
    }
  }
  std::printf("\n%d failed\n", failures);
  std::fflush(stdout);
  // the sdk's threads are not waited for
  std::_Exit(failures == 0 ? 0 : 1);
}
