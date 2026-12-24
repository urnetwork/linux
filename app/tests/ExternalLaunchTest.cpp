// The one launcher (src/ExternalLaunch.hpp): what the GUI starts outside itself
// never starts in its own exempt scope. The route (portal, then systemd-run,
// then refuse, never a direct spawn), the URI and argv rules, the environment
// a launched program gets, a scan of every GUI source for a launch that goes
// around the launcher, and, where a systemd user manager answers, a real
// launch whose child is checked to be outside the launching process's cgroup.
// SPDX-License-Identifier: MPL-2.0
#include "ExternalLaunch.hpp"
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace el = urnw::ext_launch;
namespace wiring = urnw::testing::wiring;

UR_TEST(ExternalLaunch_PortalThenSystemdRunThenRefuse) {
  // never a route that spawns from the GUI itself: there is no such Route
  UR_EXPECT_TRUE(el::RouteForUri(false, true, true) == el::Route::Portal);
  UR_EXPECT_TRUE(el::RouteForUri(false, true, false) == el::Route::Portal);
  UR_EXPECT_TRUE(el::RouteForUri(false, false, true) == el::Route::SystemdRun);
  UR_EXPECT_TRUE(el::RouteForUri(false, false, false) == el::Route::Refuse);
  // file:// skips the portal's OpenURI, which refuses it
  UR_EXPECT_TRUE(el::RouteForUri(true, true, true) == el::Route::SystemdRun);
  UR_EXPECT_TRUE(el::RouteForUri(true, true, false) == el::Route::Refuse);
  UR_EXPECT_TRUE(el::RouteAfterPortalError(true) == el::Route::SystemdRun);
  UR_EXPECT_TRUE(el::RouteAfterPortalError(false) == el::Route::Refuse);
  UR_EXPECT_TRUE(el::RouteForCommand(true) == el::Route::SystemdRun);
  UR_EXPECT_TRUE(el::RouteForCommand(false) == el::Route::Refuse);
}

UR_TEST(ExternalLaunch_OnlyPlainUris) {
  UR_EXPECT_TRUE(el::LaunchableUri("https://ur.io/buy-data"));
  UR_EXPECT_TRUE(el::LaunchableUri("mailto:support@ur.io"));
  UR_EXPECT_TRUE(el::LaunchableUri("monero:4Abc?tx_amount=1.5"));
  UR_EXPECT_TRUE(el::LaunchableUri("file:///home/u/.local/lib/urnetwork"));
  UR_EXPECT_TRUE(el::LaunchableUri("wc:abc@2?relay-protocol=irn"));
  UR_EXPECT_FALSE(el::LaunchableUri(""));
  UR_EXPECT_FALSE(el::LaunchableUri("--help"));
  UR_EXPECT_FALSE(el::LaunchableUri("-x:y"));
  UR_EXPECT_FALSE(el::LaunchableUri("/etc/passwd"));
  UR_EXPECT_FALSE(el::LaunchableUri("https:"));
  UR_EXPECT_FALSE(el::LaunchableUri("ht tp://x"));
  UR_EXPECT_FALSE(el::LaunchableUri("https://x y"));
  UR_EXPECT_FALSE(el::LaunchableUri("https://x\n--y"));
  UR_EXPECT_FALSE(el::LaunchableUri(std::string(9000, 'a') + ":x"));
  UR_EXPECT_TRUE(el::IsFileUri("file:///tmp"));
  UR_EXPECT_TRUE(el::IsFileUri("FILE:///tmp"));
  UR_EXPECT_FALSE(el::IsFileUri("https://file:"));
}

UR_TEST(ExternalLaunch_SystemdRunArgv) {
  const std::vector<std::string> argv =
      el::SystemdRunArgv("/usr/bin/systemd-run", {"/usr/bin/xdg-open", "https://ur.io/"});
  const std::vector<std::string> want = {"/usr/bin/systemd-run", "--user", "--scope", "--quiet",
                                         "--collect", "--", "/usr/bin/xdg-open", "https://ur.io/"};
  UR_EXPECT_TRUE(argv == want);
  UR_EXPECT_TRUE((el::OpenerCommand("/usr/bin/xdg-open", "/usr/bin/gio", "https://ur.io/") ==
                  std::vector<std::string>{"/usr/bin/xdg-open", "https://ur.io/"}));
  UR_EXPECT_TRUE((el::OpenerCommand("", "/usr/bin/gio", "https://ur.io/") ==
                  std::vector<std::string>{"/usr/bin/gio", "open", "https://ur.io/"}));
  UR_EXPECT_TRUE(el::OpenerCommand("", "", "https://ur.io/").empty());
}

UR_TEST(ExternalLaunch_TheBundlesLibrariesStayInTheBundle) {
  const std::string appDir = "/tmp/.mount_URnetwAbC";
  const std::string cache = "/home/u/.cache/urnetwork/gdk-pixbuf-loaders.cache";
  const std::vector<std::string> env = {
      "HOME=/home/u",
      "LD_LIBRARY_PATH=" + appDir + "/usr/lib:" + appDir + "/usr/lib/urnetwork:/opt/lib",
      "XDG_DATA_DIRS=" + appDir + "/usr/share:/usr/local/share:/usr/share",
      "GSETTINGS_SCHEMA_DIR=" + appDir + "/usr/share/glib-2.0/schemas",
      "GIO_MODULE_DIR=" + appDir + "/usr/lib/gio/modules",
      "GDK_PIXBUF_MODULE_FILE=" + cache,
      "APPDIR=" + appDir,
      "DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus",
  };
  const std::vector<std::string> want = {
      "HOME=/home/u",
      "LD_LIBRARY_PATH=/opt/lib",
      "XDG_DATA_DIRS=/usr/local/share:/usr/share",
      "DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus",
  };
  UR_EXPECT_TRUE(el::LaunchEnvironment(env, appDir, cache) == want);
  // only the bundle's own entries: a host path that merely starts alike stays
  UR_EXPECT_TRUE((el::LaunchEnvironment({"LD_LIBRARY_PATH=" + appDir + "X/lib"}, appDir, cache) ==
                  std::vector<std::string>{"LD_LIBRARY_PATH=" + appDir + "X/lib"}));
  // outside an AppImage, unchanged
  UR_EXPECT_TRUE(el::LaunchEnvironment(env, "", cache) == env);
}

// THE CHECK THAT NOTHING GOES AROUND THE LAUNCHER. Every source the GUI is
// built from (meson.build's urnetwork-gui list) and every header, with comments
// blanked: no GLib or GTK launcher, no spawn, no exec, no fork, except in
// ExternalLaunch.cpp and the in-place update's re-exec of the GUI itself
// (UpdateChecker::Relaunch: the same pid, so the same scope, and it is the GUI).
UR_TEST(ExternalLaunch_NoLaunchGoesAroundTheLauncher) {
  const std::string meson = wiring::ReadRaw("../meson.build");
  const size_t gui = meson.find("executable('urnetwork-gui',");
  UR_EXPECT_TRUE(gui != std::string::npos);
  if (gui == std::string::npos) return;
  const size_t end = meson.find(']', gui);
  const std::string list = meson.substr(gui, end - gui);
  std::vector<std::string> files;
  const std::regex source("'src/([A-Za-z0-9_/]+\\.cpp)'");
  for (std::sregex_iterator it(list.begin(), list.end(), source), stop; it != stop; ++it) {
    files.push_back((*it)[1].str());
  }
  UR_EXPECT_TRUE(files.size() > 20);
  UR_EXPECT_TRUE(std::find(files.begin(), files.end(), "ExternalLaunch.cpp") != files.end());
  UR_EXPECT_TRUE(std::find(files.begin(), files.end(), "GuiScope.cpp") != files.end());
  // every header the GUI could include, from the same list's directory
  for (const std::string& cpp : std::vector<std::string>(files)) {
    files.push_back(cpp.substr(0, cpp.size() - 4) + ".hpp");
  }
  // the sidecar's screens, which their own directories' meson.build list: all of them,
  // so a new area is read from its first file on
  const std::filesystem::path src(UR_SRC_DIR);
  size_t screens = 0;
  std::error_code error;
  for (std::filesystem::recursive_directory_iterator it(src / "sidecar", error), stop;
       !error && it != stop; it.increment(error)) {
    const std::string kind = it->path().extension().string();
    if (kind != ".cpp" && kind != ".hpp") continue;
    files.push_back(it->path().lexically_relative(src).generic_string());
    ++screens;
  }
  UR_EXPECT_TRUE(!error);
  UR_EXPECT_TRUE(screens > 20);
  const std::regex forbidden(
      "g_app_info_launch|launch_default_for_uri|launch_uris|gtk_show_uri|show_uri\\s*\\(|"
      "UriLauncher|uri_launcher|FileLauncher|file_launcher|g_desktop_app_info_launch|"
      "Gio::AppInfo|DesktopAppInfo|xdg-open|"
      "g_spawn|Glib::spawn|spawn_async|spawn_sync|posix_spawn|GSubprocess|Gio::Subprocess|"
      "g_subprocess|[^A-Za-z0-9_]popen\\s*\\(|[^A-Za-z0-9_.>]system\\s*\\(|"
      "[^A-Za-z0-9_]v?fork\\s*\\(|[^A-Za-z0-9_]exec[lv]p?e?\\s*\\(");
  for (const std::string& file : files) {
    if (file == "ExternalLaunch.cpp") continue;
    const std::string code = wiring::ReadCode(file);
    if (code.empty()) continue;  // a .cpp without a header of its own
    std::string scanned = code;
    if (file == "UpdateChecker.cpp") {
      // the one re-exec, in Relaunch, of the downloaded GUI itself
      const std::string relaunch = wiring::FunctionBody(code, "void UpdateChecker::Relaunch(");
      UR_EXPECT_EQ(size_t{1}, wiring::CountOf(relaunch, "::execve("));
      const size_t at = scanned.find(relaunch);
      if (at != std::string::npos) scanned.erase(at, relaunch.size());
    }
    std::smatch found;
    if (std::regex_search(scanned, found, forbidden)) {
      UR_FAIL(file + " launches around ExternalLaunch: \"" + found.str() + "\"");
    }
  }
}

// Every launch site the GUI has goes through it.
UR_TEST(ExternalLaunch_TheLaunchSites) {
  const struct {
    const char* file;
    const char* call;
  } sites[] = {
      {"MainWindow.cpp", "ext_launch::OpenUri(plan_alerts::kBuyDataUrl)"},
      {"ApiKeysPage.cpp", "ext_launch::OpenUri(api_keys::kDocsUrl)"},
      {"DnsSheet.cpp", "ext_launch::OpenUri(url)"},
      {"EarningsPage.cpp", "ext_launch::OpenUri(url)"},
      {"SettingsPage.cpp", "ext_launch::OpenUri(url)"},
      {"AccountPage.cpp", "ext_launch::OpenUri(url)"},
      {"CryptoInvoiceView.cpp", "ext_launch::OpenUri(openUri_)"},
      {"WalletConnect.cpp", "ext_launch::OpenUri(url)"},
      {"UpgradeSheet.cpp", "ext_launch::OpenUri(*result->checkout_url)"},
      {"UpgradeSheet.cpp", "ext_launch::OpenUri(uri)"},
      {"HotspotProxySheet.cpp", "ext_launch::RunCommand(command)"},
      {"sidecar/settings/ConnectionsScreen.cpp", "ext_launch::OpenUri(url)"},
  };
  for (const auto& site : sites) {
    UR_EXPECT_TRUE_MSG(std::string(site.file) + ": " + site.call,
                       wiring::Contains(wiring::ReadCode(site.file), site.call));
  }
  // GTK's own link handlers are replaced, not merely bypassed
  const std::string glue = wiring::ReadCode("ExternalLaunch.cpp");
  UR_EXPECT_TRUE(wiring::Contains(glue, "g_signal_override_class_handler(\"activate-link\", GTK_TYPE_LABEL"));
  UR_EXPECT_TRUE(
      wiring::Contains(glue, "g_signal_override_class_handler(\"activate-link\", GTK_TYPE_LINK_BUTTON"));
  // the glue spawns only systemd-run's argv, and refuses when there is none
  const std::string spawn = wiring::FunctionBody(glue, "bool SpawnInNewScope(");
  UR_EXPECT_TRUE(wiring::Before(spawn, "SystemdRunArgv(systemdRun, command)", "g_spawn_async("));
  UR_EXPECT_TRUE(wiring::Contains(spawn, "if (systemdRun.empty() || command.empty()) return false;"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(glue, "g_spawn_async("));
}

namespace {

std::string UnifiedCgroupOf(const std::string& procCgroup) {
  std::istringstream lines(procCgroup);
  std::string line;
  while (std::getline(lines, line)) {
    if (line.rfind("0::", 0) == 0) return line.substr(3);
  }
  return std::string();
}

std::string Run(const std::string& command) {
  std::string out;
  FILE* pipe = ::popen(command.c_str(), "r");
  if (pipe == nullptr) return out;
  char buf[512];
  while (std::fgets(buf, sizeof(buf), pipe) != nullptr) out += buf;
  ::pclose(pipe);
  return out;
}

}  // namespace

// A REAL LAUNCH, where it can be made: the systemd-run route's child reports
// its own cgroup, which must be a new scope, neither this process's cgroup nor
// below it. That is the property the GUI's exemption depends on: a program
// started this way is never born where the GUI's sockets are marked. Runs only
// on Linux with the unified cgroup hierarchy and a systemd user manager that
// answers; skipped (and said so) everywhere else, macOS included.
UR_TEST(ExternalLaunch_ALaunchedChildIsNotInTheLaunchersCgroup) {
  std::ifstream self("/proc/self/cgroup");
  if (!self) {
    std::fprintf(stderr, "  (skipped: no /proc/self/cgroup here)\n");
    return;
  }
  std::stringstream text;
  text << self.rdbuf();
  const std::string mine = UnifiedCgroupOf(text.str());
  if (mine.empty()) {
    std::fprintf(stderr, "  (skipped: no cgroup v2 unified hierarchy)\n");
    return;
  }
  const std::string probe = Run("systemd-run --user --scope --quiet --collect -- true 2>&1 && echo ok");
  if (probe.find("ok") == std::string::npos) {
    std::fprintf(stderr, "  (skipped: no systemd user manager answers systemd-run --user)\n");
    return;
  }
  std::string command;
  for (const std::string& arg : el::SystemdRunArgv("systemd-run", {"cat", "/proc/self/cgroup"})) {
    command += (command.empty() ? "" : " ") + arg;
  }
  const std::string child = UnifiedCgroupOf(Run(command));
  UR_EXPECT_TRUE_MSG("the child reported its cgroup", !child.empty());
  UR_EXPECT_TRUE_MSG("the child is not in the launcher's cgroup: " + child, child != mine);
  UR_EXPECT_TRUE_MSG("the child is not below the launcher's cgroup: " + child,
                     child.rfind(mine + "/", 0) != 0);
  UR_EXPECT_TRUE_MSG("the child is in a scope of its own: " + child,
                     child.size() > 6 && child.compare(child.size() - 6, 6, ".scope") == 0);
}
