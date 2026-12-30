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
#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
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

// What a sign-in opens is the provider's page: https alone, and no name before the host.
UR_TEST(ExternalLaunch_ASignInsPageIsHttpsAlone) {
  for (const char* const page : {"https://accounts.example/authorize?state=s&code_challenge=c",
                                 "HTTPS://accounts.example", "https://accounts.example:8443/a#b",
                                 "https://accounts.example?login_hint=a@example.com"}) {
    UR_EXPECT_TRUE_MSG(page, el::IsSignInPage(page));
  }
  for (const char* const other :
       {"http://accounts.example/authorize", "http://127.0.0.1:8080/", "https://", "https:///path",
        "https://?state=s", "https://:443/", "https:accounts.example", "https://me@accounts.example/",
        "https://accounts.example\\@other.example/", "https://a b.example/", "file:///etc/passwd",
        "javascript:alert(1)", "-https://accounts.example", ""}) {
    UR_EXPECT_TRUE_MSG(other, !el::IsSignInPage(other));
  }
}

// The sign-in's thread is told what became of the page, and a page it no longer waits for
// isn't opened.
UR_TEST(ExternalLaunch_TheMainLoopAnswersOrOpensNothing) {
  using std::chrono::milliseconds;
  for (const bool opened : {true, false}) {
    el::MainLoopAsk ask;
    std::thread loop([&ask, opened] {
      if (ask.Begin()) ask.Answer(opened);
    });
    UR_EXPECT_EQ(opened, ask.Wait(std::chrono::minutes(1)));
    loop.join();
  }
  el::MainLoopAsk late;
  UR_EXPECT_FALSE(late.Wait(milliseconds(1)));
  UR_EXPECT_FALSE(late.Begin());
  // begun in time: its answer counts, however long the launch takes
  el::MainLoopAsk slow;
  UR_EXPECT_TRUE(slow.Begin());
  std::thread loop([&slow] {
    std::this_thread::sleep_for(milliseconds(20));
    slow.Answer(true);
  });
  UR_EXPECT_TRUE(slow.Wait(milliseconds(1)));
  loop.join();
}

// Without an opener the sdk says of every service, cloud and plan that it can't be connected here.
UR_TEST(ExternalLaunch_EverySidecarOpensItsSignInPages) {
  const std::string sdk = wiring::ReadCode("SdkHost.cpp");
  const std::string starts = wiring::FunctionBody(sdk, "void SdkHost::StartDesktopLocked() {");
  UR_EXPECT_TRUE(wiring::Contains(starts, "ext_launch::OpenSignInPage(url)"));
  // the sdk's host gives it to each Sidecar, and has it before any sign-in is read
  UR_EXPECT_TRUE(wiring::Before(starts, "host->setPageOpener(", "host->setNetworkSpace("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(sdk, "newSidecarDesktopHost("));
}

UR_TEST(ExternalLaunch_SystemdRunArgv) {
  // the description is the link's name (LogText.hpp): systemd writes it to the
  // journal, and takes the whole command where there is none
  const std::vector<std::string> argv =
      el::SystemdRunArgv("/usr/bin/systemd-run", "https://ur.io/connect",
                         {"/usr/bin/xdg-open", "https://ur.io/connect?address=5abc"});
  const std::vector<std::string> want = {"/usr/bin/systemd-run",
                                         "--user",
                                         "--scope",
                                         "--quiet",
                                         "--collect",
                                         "--description=URnetwork: https://ur.io/connect",
                                         "--",
                                         "/usr/bin/xdg-open",
                                         "https://ur.io/connect?address=5abc"};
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

namespace {

// The first call in `code` that starts a program without the launcher, with the
// character before it where the call's name must begin there; "" when there is
// none. Plain searches for each name, then its boundaries: this reads every
// source of the GUI in an unoptimized build, where one std::regex of these
// alternatives took a minute of CPU, most of Preflight.py's 90 s for the whole
// binary.
std::string LaunchAroundTheLauncher(const std::string& code) {
  // what may not come before a name (a longer name, a member of an object)
  enum class Before { Anything, NoWord, NoWordOrMember };
  struct Launch {
    const char* name;
    Before before;
    bool call;  // the name, then "(", with any space between
  };
  static const Launch launches[] = {
      {"g_app_info_launch", Before::Anything, false},
      {"launch_default_for_uri", Before::Anything, false},
      {"launch_uris", Before::Anything, false},
      {"gtk_show_uri", Before::Anything, false},
      {"show_uri", Before::Anything, true},
      {"UriLauncher", Before::Anything, false},
      {"uri_launcher", Before::Anything, false},
      {"FileLauncher", Before::Anything, false},
      {"file_launcher", Before::Anything, false},
      {"g_desktop_app_info_launch", Before::Anything, false},
      {"g_spawn", Before::Anything, false},
      {"Glib::spawn", Before::Anything, false},
      {"spawn_async", Before::Anything, false},
      {"spawn_sync", Before::Anything, false},
      {"posix_spawn", Before::Anything, false},
      {"GSubprocess", Before::Anything, false},
      {"Gio::Subprocess", Before::Anything, false},
      {"g_subprocess", Before::Anything, false},
      {"popen", Before::NoWord, true},
      {"system", Before::NoWordOrMember, true},
      {"fork", Before::NoWord, true},
      {"vfork", Before::NoWord, true},
      {"execl", Before::NoWord, true},
      {"execle", Before::NoWord, true},
      {"execlp", Before::NoWord, true},
      {"execlpe", Before::NoWord, true},
      {"execv", Before::NoWord, true},
      {"execve", Before::NoWord, true},
      {"execvp", Before::NoWord, true},
      {"execvpe", Before::NoWord, true},
  };
  const auto isWord = [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
  };
  size_t first = std::string::npos;
  std::string found;
  for (const Launch& launch : launches) {
    const std::string name = launch.name;
    for (size_t at = code.find(name); at != std::string::npos && at <= first;
         at = code.find(name, at + 1)) {
      size_t start = at;
      if (launch.before != Before::Anything) {
        if (at == 0) continue;
        const char c = code[at - 1];
        if (isWord(c)) continue;
        if (launch.before == Before::NoWordOrMember && (c == '.' || c == '>')) continue;
        start = at - 1;
      }
      size_t end = at + name.size();
      if (launch.call) {
        while (end < code.size() && std::isspace(static_cast<unsigned char>(code[end]))) ++end;
        if (end == code.size() || code[end] != '(') continue;
        ++end;
      }
      if (start < first) {
        first = start;
        found = code.substr(start, end - start);
      }
      break;
    }
  }
  return found;
}

}  // namespace

// Started from a browser: the AppImage's file, not the program in its mount, and an
// installed app that an update replaced since goes by its name.
UR_TEST(ExternalLaunch_TheAppStartsItsOwnProgram) {
  using urnw::ext_launch::OwnProgram;
  UR_EXPECT_TRUE(OwnProgram("/home/p/ur.AppImage", "/tmp/.mount/usr/bin/urnetwork-gui", "") ==
                 "/home/p/ur.AppImage");
  UR_EXPECT_TRUE(OwnProgram("ur.AppImage", "/usr/bin/urnetwork-gui", "/usr/bin/urnetwork") ==
                 "/usr/bin/urnetwork-gui");
  UR_EXPECT_TRUE(OwnProgram("", "/usr/bin/urnetwork-gui (deleted)", "/usr/bin/urnetwork") ==
                 "/usr/bin/urnetwork");
  UR_EXPECT_TRUE(OwnProgram("", "", "").empty());
}

// Each form the scan refuses, and the nearest ones it lets by.
UR_TEST(ExternalLaunch_TheScanKnowsEveryLaunch) {
  const char* const refused[] = {
      "g_app_info_launch_uris(info, uris, ctx, &error);",
      "g_app_info_launch_default_for_uri(uri, nullptr, nullptr);",
      "Gio::AppInfo::launch_default_for_uri(uri);",
      "info->launch_uris(uris);",
      "gtk_show_uri_on_window(window, uri, 0, nullptr);",
      "window.show_uri(uri);",
      "window.show_uri \n (uri);",
      "auto launcher = Gtk::UriLauncher::create(uri);",
      "gtk_uri_launcher_new(uri);",
      "auto launcher = Gtk::FileLauncher::create(file);",
      "gtk_file_launcher_new(file);",
      "g_desktop_app_info_launch_action(info, action, nullptr);",
      "g_spawn_command_line_async(line, nullptr);",
      "Glib::spawn_command_line_sync(line);",
      "spawn_async(argv);",
      "spawn_sync(argv);",
      "posix_spawnp(&pid, path, nullptr, nullptr, argv, env);",
      "GSubprocess* child = nullptr;",
      "Gio::Subprocess::create(argv, flags);",
      "g_subprocess_new(flags, &error, path, nullptr);",
      " popen(line, mode);",
      "::popen (line, mode);",
      "pipe=popen(line, mode);",
      "object.popen(line);",
      " system(line);",
      "std::system(line);",
      "(system\t(line));",
      " fork();",
      "::fork();",
      "{vfork();",
      "object->fork();",
      " execl(path, arg, nullptr);",
      " execle(path, arg, nullptr, env);",
      " execlp(path, arg, nullptr);",
      " execlpe(path, arg, nullptr, env);",
      "::execv(path, argv);",
      "::execve(path, argv, env);",
      "::execvp(path, argv);",
      "::execvpe(path, argv, env);",
      "::execvp\n(path, argv);",
      // a name let by does not hide the one after it
      "object.system(line); std::system(line);",
      "myfork(); popen_count(); ::fork();",
  };
  for (const char* const code : refused) {
    UR_EXPECT_TRUE_MSG(std::string("refused: ") + code, !LaunchAroundTheLauncher(code).empty());
  }
  const char* const letBy[] = {
      "",
      "ext_launch::OpenUri(url);",
      "ext_launch::RunCommand(command);",
      "bool show_uri = true;",
      "show_uri_row(uri);",
      "launch_uri(uri);",
      "UriLaunch(uri);",
      "Glib::signal_timeout();",
      "spawnAsync(argv);",
      "g_app_info_get_name(info);",
      "Subprocess(argv);",
      "popen_count();",
      "mypopen(line);",
      "_popen(line);",
      "int popen = 0;",
      "object.system(line);",
      "object->system(line);",
      "ecosystem(line);",
      "system_clock::now();",
      "int system = 0;",
      "pitchfork();",
      "forked();",
      "2vfork();",
      "int fork = 0;",
      "execute(path);",
      "exec(path);",
      "execvx(path);",
      "myexecv(path);",
      "execv_count();",
      "int execve = 0;",
      // no character before it: a source never starts with a call
      "popen(line);",
      "system(line);",
      "fork();",
      "execv(path, argv);",
  };
  for (const char* const code : letBy) {
    UR_EXPECT_TRUE_MSG(std::string("let by: ") + code, LaunchAroundTheLauncher(code).empty());
  }
  // the failure names the first launch in the source
  UR_EXPECT_TRUE(LaunchAroundTheLauncher("a ::execvp (b); g_spawn_async(c);") == ":execvp (");
  UR_EXPECT_TRUE(LaunchAroundTheLauncher("g_spawn_async(c); ::execvp(b);") == "g_spawn");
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
    const std::string found = LaunchAroundTheLauncher(scanned);
    if (!found.empty()) {
      UR_FAIL(file + " launches around ExternalLaunch: \"" + found + "\"");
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
  UR_EXPECT_TRUE(wiring::Before(spawn, "SystemdRunArgv(systemdRun, what, command)", "g_spawn_async("));
  UR_EXPECT_TRUE(wiring::Contains(spawn, "if (systemdRun.empty() || command.empty()) return false;"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(glue, "g_spawn_async("));
}

// Without systemd-run, as in a Flatpak and on a computer without systemd, a file's address opens
// nothing (RouteForUri), and the portal takes the file itself.
UR_TEST(ExternalLaunch_AFileOpensWithoutSystemdRunToo) {
  for (const char* file : {"sidecar/bot/files/DocumentView.cpp", "sidecar/burner/MailFileSheet.cpp"}) {
    const std::string page = wiring::ReadCode(file);
    UR_EXPECT_TRUE_MSG(file, wiring::Before(page, "g_filename_to_uri(",
                                            "(ext_launch::OpenUri(uri) || ext_launch::OpenFile("));
    UR_EXPECT_EQ(wiring::CountOf(page, "g_filename_to_uri("), wiring::CountOf(page, "ext_launch::OpenFile("));
  }
  // a downloaded update's folder, never the file, which would run
  UR_EXPECT_TRUE(wiring::Before(
      wiring::FunctionBody(wiring::ReadCode("SettingsPage.cpp"), "void SettingsPage::OnUpdateButton("),
      "!ext_launch::OpenUri(uri) &&", "!ext_launch::OpenFolderOf(snap.installedPath)"));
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
  // quoted for the shell: the description has a space
  for (const std::string& arg : el::SystemdRunArgv("systemd-run", "cat", {"cat", "/proc/self/cgroup"})) {
    command += (command.empty() ? "'" : " '") + arg + "'";
  }
  const std::string child = UnifiedCgroupOf(Run(command));
  UR_EXPECT_TRUE_MSG("the child reported its cgroup", !child.empty());
  UR_EXPECT_TRUE_MSG("the child is not in the launcher's cgroup: " + child, child != mine);
  UR_EXPECT_TRUE_MSG("the child is not below the launcher's cgroup: " + child,
                     child.rfind(mine + "/", 0) != 0);
  UR_EXPECT_TRUE_MSG("the child is in a scope of its own: " + child,
                     child.size() > 6 && child.compare(child.size() - 6, 6, ".scope") == 0);
}
