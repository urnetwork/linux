// SPDX-License-Identifier: MPL-2.0
#include "AppLaunchers.hpp"

#include <gio/gdesktopappinfo.h>
#include <gio/gio.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <glibmm.h>

#include <cerrno>
#include <cstring>
#include <fstream>
#include <optional>
#include <sstream>

#include "I18n.hpp"

namespace urnw::launchers {
namespace {

// $XDG_DATA_HOME/applications: it takes precedence over the system's
// directories, which is why every copy has a desktop id of its own.
std::string ApplicationsDir() {
  return Glib::build_filename(Glib::get_user_data_dir(), "applications");
}

std::optional<std::string> ReadFile(const std::string& path) {
  gchar* contents = nullptr;
  gsize length = 0;
  if (!g_file_get_contents(path.c_str(), &contents, &length, nullptr)) return std::nullopt;
  std::string text(contents, length);
  g_free(contents);
  return text;
}

// Writes one copy for `app`; false when it could not be made or written.
bool WriteCopy(const InstalledApp& app, exclude::CopyMode mode) {
  const auto text = ReadFile(app.sourcePath);
  const auto file = text ? exclude::DesktopEntryFile::Parse(*text) : std::nullopt;
  const std::string name =
      mode == exclude::CopyMode::Include
          ? Format(T_("include_app_launcher_name", "{} (VPN only)"), app.name)
          : Format(T_("exclude_app_launcher_name", "{} (outside VPN)"), app.name);
  const auto copy = file ? exclude::MakeCopy(*file, app.id, name, mode) : std::nullopt;
  const std::string fileName = exclude::CopyFileName(app.id);
  const std::string dir = ApplicationsDir();
  if (!copy || fileName.empty() || g_mkdir_with_parents(dir.c_str(), 0755) != 0) return false;
  const std::string path = Glib::build_filename(dir, fileName);
  GError* error = nullptr;
  if (!g_file_set_contents(path.c_str(), copy->data(), static_cast<gssize>(copy->size()),
                           &error)) {
    g_warning("app rules: writing %s failed: %s", path.c_str(), error->message);
    g_clear_error(&error);
    return false;
  }
  return true;
}

// Removes the copy at `path` only once it proved it is `appId`'s copy.
bool RemoveCopy(const std::string& appId, const std::string& path) {
  const auto text = ReadFile(path);
  if (!text) return !g_file_test(path.c_str(), G_FILE_TEST_EXISTS);  // already gone
  if (exclude::CopySource(*text) != std::optional<std::string>(appId)) return false;
  if (g_unlink(path.c_str()) == 0 || errno == ENOENT) return true;
  g_warning("app rules: removing %s failed: %s", path.c_str(), std::strerror(errno));
  return false;
}

}  // namespace

bool HostCanExcludeApps() {
  std::ifstream f("/proc/self/cgroup");
  std::ostringstream text;
  text << f.rdbuf();
  return exclude::ExclusionAvailable(text.str(),
                                     !Glib::find_program_in_path(exclude::kLauncher).empty());
}

std::vector<InstalledApp> ScanInstalledApps() {
  std::vector<InstalledApp> apps;
  GList* infos = g_app_info_get_all();
  for (GList* item = infos; item != nullptr; item = item->next) {
    GAppInfo* info = G_APP_INFO(item->data);
    if (!G_IS_DESKTOP_APP_INFO(info) || !g_app_info_should_show(info)) continue;
    const char* id = g_app_info_get_id(info);
    const char* path = g_desktop_app_info_get_filename(G_DESKTOP_APP_INFO(info));
    const char* name = g_app_info_get_display_name(info);
    if (id == nullptr || path == nullptr || name == nullptr) continue;
    const auto text = ReadFile(path);
    const auto file = text ? exclude::DesktopEntryFile::Parse(*text) : std::nullopt;
    if (!file || exclude::Classify(*file, id) != exclude::Offer::Offered) continue;
    InstalledApp app;
    app.id = id;
    app.name = name;
    app.sourcePath = path;
    if (GIcon* icon = g_app_info_get_icon(info)) {
      if (gchar* serialized = g_icon_to_string(icon)) {
        app.icon = serialized;
        g_free(serialized);
      }
    }
    apps.push_back(std::move(app));
  }
  g_list_free_full(infos, g_object_unref);
  return apps;
}

CopiesOnDisk ScanCopies() {
  CopiesOnDisk copies;
  const std::string dir = ApplicationsDir();
  GDir* entries = g_dir_open(dir.c_str(), 0, nullptr);
  if (entries == nullptr) return copies;
  while (const gchar* entry = g_dir_read_name(entries)) {
    const std::string fileName = entry;
    if (fileName.rfind(exclude::kCopyIdPrefix, 0) != 0) continue;
    const std::string path = Glib::build_filename(dir, fileName);
    const auto text = ReadFile(path);
    const auto source = text ? exclude::CopySource(*text) : std::nullopt;
    const auto mode = text ? exclude::CopyModeOf(*text) : std::nullopt;
    if (!source || !mode) continue;
    copies.modes[*source] = *mode;
    copies.paths[*source] = path;
  }
  g_dir_close(entries);
  return copies;
}

bool ApplyCopyPlan(const exclude::CopyPlan& plan, const CopiesOnDisk& onDisk,
                   const std::vector<InstalledApp>& apps) {
  bool done = true;
  for (const auto& appId : plan.remove) {
    const auto path = onDisk.paths.find(appId);
    if (path != onDisk.paths.end()) done = RemoveCopy(appId, path->second) && done;
  }
  for (const auto& [appId, mode] : plan.write) {
    const InstalledApp* app = nullptr;
    for (const auto& candidate : apps) {
      if (candidate.id == appId) app = &candidate;
    }
    done = app != nullptr && WriteCopy(*app, mode) && done;
  }
  return done;
}

}  // namespace urnw::launchers
