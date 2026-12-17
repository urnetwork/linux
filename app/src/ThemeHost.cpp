// SPDX-License-Identifier: MPL-2.0
#include "ThemeHost.hpp"

#include <adwaita.h>
#include <gtk/gtk.h>

#include <string>
#include <utility>
#include <vector>

namespace urnw::theme {
namespace {

// One themed stylesheet: its template and the provider that shows it, which
// lives as long as the app.
struct Sheet {
  const char* stylesheet = nullptr;
  GtkCssProvider* provider = nullptr;
};

std::vector<Sheet>& Sheets() {
  static std::vector<Sheet> sheets;
  return sheets;
}

sigc::signal<void()>& Changed() {
  static sigc::signal<void()> changed;
  return changed;
}

void Load(const Sheet& sheet, Scheme scheme) {
  const std::string css = RenderCss(sheet.stylesheet, scheme);
  gtk_css_provider_load_from_string(sheet.provider, css.c_str());
}

// `widget` and everything under it: a label's span colors written for `to`
// (they were written for `from` when its markup was set), and a redraw queued,
// so every drawing reads the palette again.
void Refresh(GtkWidget* widget, Scheme from, Scheme to) {
  if (GTK_IS_LABEL(widget) && gtk_label_get_use_markup(GTK_LABEL(widget))) {
    if (const char* markup = gtk_label_get_label(GTK_LABEL(widget))) {
      const std::string recolored = RemapMarkupColors(markup, from, to);
      if (recolored != markup) gtk_label_set_label(GTK_LABEL(widget), recolored.c_str());
    }
  }
  gtk_widget_queue_draw(widget);
  for (GtkWidget* child = gtk_widget_get_first_child(widget); child;
       child = gtk_widget_get_next_sibling(child)) {
    Refresh(child, from, to);
  }
}

void ApplyScheme(Scheme scheme) {
  const Scheme from = CurrentScheme();
  if (from == scheme) return;
  SetCurrentScheme(scheme);
  for (const Sheet& sheet : Sheets()) Load(sheet, scheme);
  // every window, the hidden ones (a sheet kept for its next showing) included
  GListModel* toplevels = gtk_window_get_toplevels();
  const guint count = g_list_model_get_n_items(toplevels);
  for (guint i = 0; i < count; ++i) {
    auto* window = static_cast<GtkWidget*>(g_list_model_get_item(toplevels, i));
    if (!window) continue;
    Refresh(window, from, scheme);
    g_object_unref(window);
  }
  Changed().emit();
}

void OnDark(AdwStyleManager* manager, GParamSpec*, gpointer) {
  ApplyScheme(adw_style_manager_get_dark(manager) ? Scheme::Dark : Scheme::Light);
}

AdwColorScheme ColorSchemeFor(Appearance appearance) {
  switch (StyleRequestFor(appearance)) {
    case StyleRequest::ForceDark:
      return ADW_COLOR_SCHEME_FORCE_DARK;
    case StyleRequest::ForceLight:
      return ADW_COLOR_SCHEME_FORCE_LIGHT;
    case StyleRequest::FollowDesktop:
      break;
  }
  // the default style manager's default: light unless the desktop prefers dark
  return ADW_COLOR_SCHEME_DEFAULT;
}

}  // namespace

void Start(Appearance appearance) {
  static bool started = false;
  if (started) return;
  started = true;
  AdwStyleManager* manager = adw_style_manager_get_default();
  g_signal_connect(manager, "notify::dark", G_CALLBACK(OnDark), nullptr);
  adw_style_manager_set_color_scheme(manager, ColorSchemeFor(appearance));
  // a request that leaves `dark` as it was notifies nothing: read it
  ApplyScheme(adw_style_manager_get_dark(manager) ? Scheme::Dark : Scheme::Light);
}

void ApplyAppearance(Appearance appearance) {
  adw_style_manager_set_color_scheme(adw_style_manager_get_default(), ColorSchemeFor(appearance));
}

void AddStylesheet(const char* stylesheet, int priority) {
  Sheet sheet;
  sheet.stylesheet = stylesheet;
  sheet.provider = gtk_css_provider_new();
  Load(sheet, CurrentScheme());
  gtk_style_context_add_provider_for_display(gdk_display_get_default(),
                                             GTK_STYLE_PROVIDER(sheet.provider), priority);
  Sheets().push_back(sheet);
}

sigc::connection OnSchemeChanged(sigc::slot<void()> changed) {
  return Changed().connect(std::move(changed));
}

}  // namespace urnw::theme
