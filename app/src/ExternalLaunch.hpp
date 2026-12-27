// The one way the GUI starts anything outside itself: a link in the browser, a
// mail client, a wallet, a folder in the file manager, GNOME Settings.
//
// WHY ONE WAY. The GUI's own process leaves outside the tunnel
// (GuiExemption.hpp): every IP socket born in its scope carries the daemon's
// egress mark. A program the GUI spawns directly is born in that scope too,
// and so would the user's browser be, outside the tunnel and around the kill
// switch. CODESTYLE's rule is that the exemption is never the browser's or
// another process's, so nothing here ever spawns the program itself:
//
//   1. the desktop portal (org.freedesktop.portal.OpenURI): xdg-desktop-portal
//      starts the handler, so it is born in the portal's cgroup, not ours.
//      Not for file:// (the portal wants a file descriptor for those, through
//      OpenFile/OpenDirectory), and not for a program that is not a URI's
//      handler;
//   2. `systemd-run --user --scope --quiet --collect -- <program>`: systemd-run
//      asks the user manager for a new scope holding ITSELF, waits until the
//      move is done, and only then execs the program, so the program is born
//      in that scope. A systemd unit cannot be created inside another scope,
//      so the new scope is never below the GUI's and never inherits the mark.
//      If the scope cannot be made, systemd-run exits non-zero and execs
//      nothing;
//   3. neither: refused. Logged, and the caller says the link could not be
//      opened. Never a direct spawn as a last resort.
//
// GLib's own launcher (g_app_info_launch_default_for_uri and everything built
// on it: gtk_show_uri, GtkUriLauncher outside a sandbox, a GtkLabel link's
// default handler) is NOT one of these, and the reason is worth keeping: it
// spawns the program as the GUI's child, and the systemd scope GLib or the
// desktop asks for afterwards is created ASYNCHRONOUSLY, after the child has
// started in the GUI's cgroup with the mark. tests/ExternalLaunchTest.cpp
// fails the build on any of those calls outside ExternalLaunch.cpp.
//
// The rules are pure and dependency-free (tests/ExternalLaunchTest.cpp); the
// bus and the spawn are in ExternalLaunch.cpp.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace urnw::ext_launch {

enum class Route { Portal, SystemdRun, Refuse };

// A URI the launcher will hand on: a scheme (RFC 3986: a letter, then letters,
// digits, '+', '-', '.') and a colon, at most 8 KiB, no whitespace or control
// byte anywhere. So it can never be read as an option by the program it ends
// up in (it cannot start with '-') and never splits into two arguments.
inline bool LaunchableUri(std::string_view uri) {
  if (uri.empty() || uri.size() > 8192) return false;
  const auto letter = [](char c) { return ('a' <= c && c <= 'z') || ('A' <= c && c <= 'Z'); };
  if (!letter(uri.front())) return false;
  size_t i = 1;
  for (; i < uri.size() && uri[i] != ':'; ++i) {
    const char c = uri[i];
    if (!letter(c) && !('0' <= c && c <= '9') && c != '+' && c != '-' && c != '.') return false;
  }
  if (i >= uri.size() || i + 1 >= uri.size()) return false;  // no colon, or nothing after it
  for (const char c : uri) {
    const unsigned char u = static_cast<unsigned char>(c);
    if (u <= 0x20 || u == 0x7f) return false;
  }
  return true;
}

// A file:// URI: the portal's OpenURI refuses those.
inline bool IsFileUri(std::string_view uri) {
  if (uri.size() < 5) return false;
  const auto lower = [](char c) { return ('A' <= c && c <= 'Z') ? static_cast<char>(c + 32) : c; };
  return lower(uri[0]) == 'f' && lower(uri[1]) == 'i' && lower(uri[2]) == 'l' &&
         lower(uri[3]) == 'e' && uri[4] == ':';
}

// A sign-in's page: https on a host, and no name or password before it. The sdk asks the
// same of an address before it hands one on.
inline bool IsSignInPage(std::string_view uri) {
  constexpr std::string_view scheme = "https://";
  if (!LaunchableUri(uri) || uri.size() <= scheme.size()) return false;
  for (size_t i = 0; i < scheme.size(); ++i) {
    const char c = uri[i];
    if ((('A' <= c && c <= 'Z') ? static_cast<char>(c + 32) : c) != scheme[i]) return false;
  }
  std::string_view host = uri.substr(scheme.size());
  host = host.substr(0, host.find_first_of("/?#"));
  // a browser reads '\\' as '/'
  return !host.empty() && host.front() != ':' && host.find_first_of("@\\") == std::string_view::npos;
}

// What one thread asks of the main loop and waits for. A wait that ended before the loop
// came to it leaves nothing to do, so no page opens after "it couldn't be opened".
class MainLoopAsk {
 public:
  // The loop came to it. False: nobody waits any more.
  bool Begin() {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (givenUp_) return false;
    begun_ = true;
    return true;
  }
  void Answer(bool yes) {
    const std::lock_guard<std::mutex> lock(mutex_);
    yes_ = yes;
    answered_ = true;
    changed_.notify_all();
  }
  // The answer, false where the loop hasn't come to it within `wait`.
  bool Wait(std::chrono::milliseconds wait) {
    std::unique_lock<std::mutex> lock(mutex_);
    changed_.wait_for(lock, wait, [this] { return answered_; });
    if (!begun_) {
      givenUp_ = true;
      return false;
    }
    changed_.wait(lock, [this] { return answered_; });
    return yes_;
  }

 private:
  std::mutex mutex_;
  std::condition_variable changed_;
  bool begun_ = false;
  bool answered_ = false;
  bool yes_ = false;
  bool givenUp_ = false;
};

// The first route for a URI. The portal first, when there is one on the bus
// and it takes the URI; then systemd-run; then nothing.
constexpr Route RouteForUri(bool fileUri, bool portalOnBus, bool systemdRunFound) {
  if (!fileUri && portalOnBus) return Route::Portal;
  if (systemdRunFound) return Route::SystemdRun;
  return Route::Refuse;
}

// The portal answered with an error (it could not find a handler, or is not
// really there): systemd-run if it is installed, else nothing.
constexpr Route RouteAfterPortalError(bool systemdRunFound) {
  return systemdRunFound ? Route::SystemdRun : Route::Refuse;
}

// A program that is not a URI's handler (GNOME Settings): the portal cannot
// start it.
constexpr Route RouteForCommand(bool systemdRunFound) {
  return systemdRunFound ? Route::SystemdRun : Route::Refuse;
}

// systemd-run's argv for `command` (command[0] a program name or path). `--`
// ends systemd-run's own options, so nothing after it is read as one. `what` is
// the scope's description: without one systemd takes the whole command, and
// writes it, with the link, to the journal when the scope starts.
inline std::vector<std::string> SystemdRunArgv(const std::string& systemdRun,
                                               const std::string& what,
                                               const std::vector<std::string>& command) {
  std::vector<std::string> argv = {systemdRun,  "--user",    "--scope",
                                   "--quiet",   "--collect", "--description=URnetwork: " + what,
                                   "--"};
  argv.insert(argv.end(), command.begin(), command.end());
  return argv;
}

// The program that opens a URI inside the new scope: xdg-open, or GLib's
// `gio open` where xdg-utils is not installed. Empty: neither is.
inline std::vector<std::string> OpenerCommand(const std::string& xdgOpen, const std::string& gio,
                                              const std::string& uri) {
  if (!xdgOpen.empty()) return {xdgOpen, uri};
  if (!gio.empty()) return {gio, "open", uri};
  return {};
}

// The program that starts this app again: the AppImage's file, since the program inside it
// runs only from its mount, else this process's own (what /proc/self/exe names), else what
// an installed package calls it, where an update has replaced the file since. Empty: none.
inline std::string OwnProgram(const std::string& appImage, const std::string& self,
                              const std::string& installed) {
  if (!appImage.empty() && appImage.front() == '/') return appImage;
  constexpr std::string_view kGone = " (deleted)";
  const bool gone = self.size() >= kGone.size() &&
                    self.compare(self.size() - kGone.size(), kGone.size(), kGone) == 0;
  return self.empty() || gone ? installed : self;
}

// The environment a launched program gets: the GUI's, less what the AppImage's
// AppRun put in front of the host's for the bundled GTK stack (any entry under
// APPDIR in LD_LIBRARY_PATH and XDG_DATA_DIRS, and GSETTINGS_SCHEMA_DIR,
// GIO_MODULE_DIR and GDK_PIXBUF_MODULE_FILE when they point into the bundle or
// its loader cache), so systemd-run, xdg-open and the browser load the host's
// libraries, not the bundle's. Outside an AppImage (appDir empty) it is the
// environment unchanged. Entries are "NAME=value".
inline std::vector<std::string> LaunchEnvironment(const std::vector<std::string>& env,
                                                  const std::string& appDir,
                                                  const std::string& pixbufCache) {
  if (appDir.empty()) return env;
  const auto under = [&appDir](std::string_view path) {
    return path.size() >= appDir.size() && path.compare(0, appDir.size(), appDir) == 0 &&
           (path.size() == appDir.size() || path[appDir.size()] == '/');
  };
  const auto filterList = [&under](std::string_view list) {
    std::string out;
    size_t at = 0;
    while (at <= list.size()) {
      size_t end = list.find(':', at);
      if (end == std::string_view::npos) end = list.size();
      const std::string_view item = list.substr(at, end - at);
      if (!item.empty() && !under(item)) {
        if (!out.empty()) out += ':';
        out += std::string(item);
      }
      at = end + 1;
    }
    return out;
  };
  std::vector<std::string> out;
  for (const std::string& entry : env) {
    const size_t eq = entry.find('=');
    if (eq == std::string::npos) continue;
    const std::string_view name(entry.data(), eq);
    const std::string_view value(entry.data() + eq + 1, entry.size() - eq - 1);
    if (name == "LD_LIBRARY_PATH" || name == "XDG_DATA_DIRS") {
      const std::string kept = filterList(value);
      if (!kept.empty()) out.push_back(std::string(name) + "=" + kept);
      continue;
    }
    if ((name == "GSETTINGS_SCHEMA_DIR" || name == "GIO_MODULE_DIR") && under(value)) continue;
    if (name == "GDK_PIXBUF_MODULE_FILE" && (under(value) || value == pixbufCache)) continue;
    if (name == "APPDIR" || name == "APPIMAGE" || name == "ARGV0" || name == "OWD") continue;
    out.push_back(entry);
  }
  return out;
}

// ---- the glue (ExternalLaunch.cpp) -------------------------------------------

// Opens `uri` outside the GUI's scope. false: refused at once (not a
// launchable URI, or no portal and no systemd-run), already logged. true: on
// its way; a later failure (the portal found no handler and systemd-run is
// not there, or systemd-run could not make the scope) is logged and reported
// through the failure handler.
bool OpenUri(const std::string& uri);

// Starts this app for a person who pressed so in their web browser, in a scope and a session
// of its own: a browser ends what its native host started with it. Its output goes nowhere,
// since the host's is the browser's stream. false: no program, or no systemd-run.
bool StartAppFromBrowser();

// Opens the page of a sign-in that ur runs, which waits for the browser's answer: https alone
// (IsSignInPage). On any thread; the launch itself is the main loop's. false: nothing was
// opened. The address is the person's sign-in, so no log and no scope's description has any
// part of it, nor an error's text, which may. A published name's address goes this way too: for
// whoever has the link, the address is the secret.
bool OpenSignInPage(const std::string& url);

// Opens the file at `path` with the person's app for it, through the portal's
// OpenFile alone: what a Flatpak can do with a package. false: refused at once,
// already logged; a later failure as OpenUri's.
bool OpenFile(const std::string& path);

// Shows the file or folder at `path` in the file manager, in the folder it is in, through the
// portal's OpenDirectory alone. As OpenFile otherwise.
bool OpenFolderOf(const std::string& path);

// Starts `argv` (argv[0] found on PATH) outside the GUI's scope, through
// systemd-run only. false: refused, already logged.
bool RunCommand(const std::vector<std::string>& argv);

// Where a failure that comes after OpenUri/OpenFile/RunCommand returned true is told
// (the window's toast). Main thread.
void SetFailureHandler(std::function<void(const std::string& what)> handler);

// Routes every GtkLabel link (markup <a href>) and GtkLinkButton through
// OpenUri, by replacing the classes' default "activate-link" handlers, whose
// GTK default would launch with GLib in the GUI's scope. Call once, after
// gtk_init. A label that connects its own handler still returns TRUE from it
// after calling OpenUri itself.
void InstallLinkHandlers();

}  // namespace urnw::ext_launch
