// SPDX-License-Identifier: MPL-2.0
#include "AppSplitSheet.hpp"

#include <gio/gio.h>

#include "AppLaunchers.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "SplitModeText.hpp"
#include "Ui.hpp"
#include "UrTheme.hpp"

namespace urnw {
namespace {

constexpr int kSheetWidth = 480;
constexpr int kSheetHeight = 600;
constexpr int kRowTall = 44;  // the settings row species (SettingsPage kRowTall)
constexpr int kInset = 24;    // the sheets' content margin
constexpr int kIconSize = 24;

Gtk::Label* MakeWrappedLabel(const Glib::ustring& text, const char* cssClass) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class(cssClass);
  label->set_xalign(0);
  label->set_wrap(true);
  label->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  label->set_hexpand(true);
  return label;
}

// The line that says which app rules are in force.
std::string StatusText(const std::string& appMode) {
  if (appMode == urnet::SplitAppModeAllowlist) {
    return T_("app_split_active_include", "Include active — only included apps use the VPN");
  }
  if (appMode == urnet::SplitAppModeDenylist) {
    return T_("app_split_active_exclude", "Exclude active — excluded apps bypass the VPN");
  }
  return T_("app_split_active_none", "No app split — all apps use the VPN");
}

}  // namespace

AppSplitSheet::AppSplitSheet(Gtk::Window& parent, SdkHost& host) : host_(host) {
  EnsureBrandCss();   // the pane-row vocabulary the list is built from
  EnsureDrawerCss();  // .ur-caption / .ur-error-text
  set_transient_for(parent);
  set_modal(true);
  set_title(T_("app_split_rules", "App split rules"));
  set_default_size(kSheetWidth, kSheetHeight);
  set_hide_on_close(true);
  add_css_class("ur-sheet");
  AddEscapeToClose(*this);

  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_vexpand(true);
  auto* column = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);

  auto* intro = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  intro->set_margin_start(kInset);
  intro->set_margin_end(kInset);
  intro->set_margin_top(kInset);
  intro->set_margin_bottom(16);
  intro->append(*MakeWrappedLabel(T_("app_split_rules", "App split rules"), "ur-step-heading"));
  status_ = MakeWrappedLabel("", "ur-row-title");
  intro->append(*status_);
  loadNote_ = MakeWrappedLabel(
      T_("split_rules_connect_to_load", "Connect once to load the rules you already have."),
      "ur-caption");
  intro->append(*loadNote_);
  launcherNote_ = MakeWrappedLabel(
      T_("exclude_apps_launcher_note",
         "Each app you turn on gets a second launcher in your app menu, with (outside VPN) "
         "after its name. An app opened from that launcher bypasses the VPN and the kill "
         "switch. An app that is already running stays in the VPN until you quit it, and "
         "Flatpak and Snap apps are not listed."),
      "ur-caption");
  intro->append(*launcherNote_);
  // while an app is included: what that means, and on Linux which launchers
  includeNote_ = MakeWrappedLabel(
      T_("app_split_precedence_note",
         "Included apps take precedence: when any app is included, only included apps use the "
         "VPN and exclusions have no effect.") +
          std::string(" ") +
          T_("app_split_include_launcher_note_linux",
             "An included app uses the VPN when you open it from its (VPN only) launcher."),
      "ur-caption");
  intro->append(*includeNote_);
  // in the launcher note's place while app rules cannot take effect here
  unavailableTitle_ =
      MakeWrappedLabel(T_("app_split_unavailable", "Not available on this PC"), "ur-row-title");
  intro->append(*unavailableTitle_);
  unavailableNote_ = MakeWrappedLabel(
      T_("app_split_unavailable_linux_note",
         "This Linux system doesn't support the nftables rules that excluding apps needs, so "
         "apps opened from their (outside VPN) launchers stay in the VPN. Your launchers are "
         "kept."),
      "ur-caption");
  intro->append(*unavailableNote_);

  search_ = Gtk::make_managed<Gtk::SearchEntry>();
  search_->set_placeholder_text(T_("search_apps_placeholder", "Search apps"));
  // a placeholder is not an accessible name
  kit::SetAccessibleLabel(*search_, T_("search_apps_placeholder", "Search apps"));
  search_->signal_search_changed().connect([this] { Render(); });
  intro->append(*search_);
  column->append(*intro);

  rows_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  column->append(*rows_);

  scroller->set_child(*column);
  set_child(*scroller);
}

void AppSplitSheet::Open() {
  search_->set_text("");
  // this host's apps, for the controller's rows and their icons
  const std::vector<launchers::InstalledApp> apps = launchers::ScanInstalledApps();
  icons_.clear();
  for (const auto& app : apps) icons_[app.id] = app.icon;
  host_.SetInstalledApps(apps);
  snapshot_ = host_.AppSplit();
  ApplyNotices();
  Render();
  present();
}

void AppSplitSheet::Refresh() {
  if (!get_visible()) return;  // Open draws it
  urnet::AppSplitSnapshot snapshot = host_.AppSplit();
  if (snapshot.Loaded == snapshot_.Loaded && snapshot.Version == snapshot_.Version) return;
  snapshot_ = std::move(snapshot);
  ApplyNotices();
  Render();
}

void AppSplitSheet::ApplyNotices() {
  const bool loaded = snapshot_.Loaded;
  const bool unavailable =
      loaded && snapshot_.Availability == urnet::SplitAvailabilityUnavailable;
  status_->set_text(StatusText(snapshot_.AppMode));
  status_->set_visible(loaded);
  loadNote_->set_visible(!loaded);
  launcherNote_->set_visible(loaded && !unavailable);
  includeNote_->set_visible(loaded && snapshot_.IncludeNotice);
  unavailableTitle_->set_visible(unavailable);
  unavailableNote_->set_visible(unavailable);
  search_->set_visible(loaded);
}

// The controller's rows, in its order (the apps with a rule first, then the
// installed apps, each by name). The search matches the name the row shows or
// the desktop id.
void AppSplitSheet::Render() {
  RemoveAllChildren(*rows_);
  if (!snapshot_.Loaded) return;
  const Glib::ustring query = search_->get_text().casefold();
  int shown = 0;
  for (const auto& row : snapshot_.Rows.value_or(urnet::SplitAppRowList{})) {
    if (!query.empty() && Glib::ustring(row.Name).casefold().find(query) == Glib::ustring::npos &&
        Glib::ustring(row.AppId).casefold().find(query) == Glib::ustring::npos) {
      continue;
    }
    if (shown == 0) rows_->append(*kit::MakePaneGroupHeader(T_("apps", "Apps")).root);
    RenderRow(row);
    ++shown;
  }
  if (shown == 0) rows_->append(*kit::MakePaneEmptyLine(T_("no_apps_found", "No apps found")));
}

void AppSplitSheet::RenderRow(const urnet::SplitAppRow& row) {
  const std::string name = row.Name.empty() ? row.AppId : row.Name;
  auto pane = kit::MakePaneTwoLineRow(name, {}, kRowTall);
  if (auto* inner = dynamic_cast<Gtk::Box*>(pane.root->get_first_child())) {
    auto* icon = Gtk::make_managed<Gtk::Image>();
    icon->set_pixel_size(kIconSize);
    icon->set_valign(Gtk::Align::CENTER);
    const auto found = icons_.find(row.AppId);
    GIcon* gicon = found == icons_.end() || found->second.empty()
                       ? nullptr
                       : g_icon_new_for_string(found->second.c_str(), nullptr);
    if (gicon != nullptr) {
      gtk_image_set_from_gicon(icon->gobj(), gicon);
      g_object_unref(gicon);
    } else {
      icon->set_from_icon_name("application-x-executable");
    }
    kit::MarkDecorative(*icon);
    inner->prepend(*icon);
  }
  // a rule that cannot take effect now (a bypass while include mode is on,
  // or app rules unavailable here) is drawn muted
  if (!row.Active && !row.Mode.empty()) pane.root->add_css_class("dim-label");

  // Default, then the row's own choices
  std::vector<std::string> modes = {urnet::SplitModeDefault};
  for (const auto& mode : row.Modes.value_or(urnet::StringList{})) {
    if (mode != urnet::SplitModeDefault) modes.push_back(mode);
  }
  std::vector<Glib::ustring> labels;
  guint selected = 0;
  for (size_t i = 0; i < modes.size(); ++i) {
    labels.emplace_back(split_text::AppModeChoice(modes[i]));
    if (modes[i] == row.Mode) selected = static_cast<guint>(i);
  }
  auto* choice = Gtk::make_managed<Gtk::DropDown>(labels);
  choice->set_valign(Gtk::Align::CENTER);
  choice->set_selected(selected);
  // a row with nothing to choose (no rule, app rules unavailable here)
  choice->set_sensitive(1 < modes.size());
  kit::SetAccessibleLabel(*choice, name);
  const std::string appId = row.AppId;
  choice->property_selected().signal_changed().connect([this, choice, modes, appId] {
    const guint index = choice->get_selected();
    if (index >= modes.size()) return;
    host_.SetSplitAppMode(appId, modes[index]);
  });
  pane.trailing->append(*choice);
  rows_->append(*pane.root);
}

}  // namespace urnw
