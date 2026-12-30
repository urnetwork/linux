// The launcher's bus and spawn (ExternalLaunch.hpp says why there is only one).
// The ONLY file of the GUI allowed to spawn a process or call GLib's
// launchers: tests/ExternalLaunchTest.cpp fails on any other.
// SPDX-License-Identifier: MPL-2.0
#include "ExternalLaunch.hpp"
#include "LogText.hpp"

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <gio/gio.h>
#include <gio/gunixfdlist.h>
#include <glib.h>
#include <gtk/gtk.h>

namespace urnw::ext_launch {
namespace {

constexpr const char* kPortalName = "org.freedesktop.portal.Desktop";
constexpr const char* kPortalPath = "/org/freedesktop/portal/desktop";
constexpr const char* kPortalOpenUri = "org.freedesktop.portal.OpenURI";
// The portal is D-Bus activated: the first call may wait for it to start.
constexpr int kPortalTimeoutMillis = 30000;
constexpr int kBusQueryTimeoutMillis = 2000;
// How long a sign-in waits for the main loop to come to its page.
constexpr std::chrono::seconds kMainLoopWait{10};

// What is opened, and what a log line may call it.
struct Link {
  std::string uri;
  std::string name;
  // what an opener writes when it fails can hold the address
  bool secret = false;
};

std::function<void(const std::string&)>& FailureHandlerSlot() {
  static std::function<void(const std::string&)> handler;
  return handler;
}

void ReportFailure(const std::string& what) {
  g_warning("external launch: %s", what.c_str());
  if (FailureHandlerSlot()) FailureHandlerSlot()(what);
}

std::string FindProgram(const char* name) {
  gchar* path = g_find_program_in_path(name);
  if (path == nullptr) return std::string();
  std::string out(path);
  g_free(path);
  return out;
}

// What kind of error it is. Its text can quote the link that it is about.
std::string ErrorKind(const GError* error) {
  if (error == nullptr) return "unknown";
  return std::string(g_quark_to_string(error->domain)) + " " + std::to_string(error->code);
}

GDBusConnection* SessionBus() {
  GError* error = nullptr;
  GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &error);
  if (bus == nullptr) {
    g_warning("external launch: no session bus: %s",
              logtext::WithoutAddresses(error ? error->message : "unknown").c_str());
    if (error) g_error_free(error);
  }
  return bus;  // owned by the caller
}

// The portal has an owner on the bus, or the bus can start it.
bool PortalOnBus(GDBusConnection* bus) {
  if (bus == nullptr) return false;
  GVariant* owned = g_dbus_connection_call_sync(
      bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner",
      g_variant_new("(s)", kPortalName), G_VARIANT_TYPE("(b)"), G_DBUS_CALL_FLAGS_NONE,
      kBusQueryTimeoutMillis, nullptr, nullptr);
  if (owned != nullptr) {
    gboolean has = FALSE;
    g_variant_get(owned, "(b)", &has);
    g_variant_unref(owned);
    if (has) return true;
  }
  GVariant* activatable = g_dbus_connection_call_sync(
      bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
      "ListActivatableNames", nullptr, G_VARIANT_TYPE("(as)"), G_DBUS_CALL_FLAGS_NONE,
      kBusQueryTimeoutMillis, nullptr, nullptr);
  if (activatable == nullptr) return false;
  bool found = false;
  GVariantIter* names = nullptr;
  g_variant_get(activatable, "(as)", &names);
  const gchar* name = nullptr;
  while (!found && g_variant_iter_loop(names, "&s", &name)) {
    found = g_strcmp0(name, kPortalName) == 0;
  }
  g_variant_iter_free(names);
  g_variant_unref(activatable);
  return found;
}

std::vector<std::string> CurrentEnvironment() {
  std::vector<std::string> env;
  gchar** list = g_get_environ();
  for (gchar** at = list; at != nullptr && *at != nullptr; ++at) env.emplace_back(*at);
  g_strfreev(list);
  return env;
}

std::string EnvValue(const char* name) {
  const gchar* value = g_getenv(name);
  return value != nullptr ? std::string(value) : std::string();
}

// The AppRun's regenerated loader cache (packaging/appimage/AppRun).
std::string PixbufCachePath() {
  return std::string(g_get_user_cache_dir()) + "/urnetwork/gdk-pixbuf-loaders.cache";
}

// systemd-run --user --scope -- <command>, watched: a non-zero exit (the scope
// could not be made, or the opener found no handler) is reported. `what` names
// the command in the log and in the scope's description: never a whole link
// (LogText.hpp). The child
// gets no file descriptor of ours but stdin/out/err (GLib closes the rest), and with
// `silent` writes nowhere.
bool SpawnInNewScope(const std::vector<std::string>& command, const std::string& what,
                     bool silent = false) {
  const std::string systemdRun = FindProgram("systemd-run");
  if (systemdRun.empty() || command.empty()) return false;
  const std::vector<std::string> argv = SystemdRunArgv(systemdRun, what, command);
  const std::vector<std::string> env =
      LaunchEnvironment(CurrentEnvironment(), EnvValue("APPDIR"), PixbufCachePath());
  std::vector<gchar*> cargv;
  for (const std::string& arg : argv) cargv.push_back(const_cast<gchar*>(arg.c_str()));
  cargv.push_back(nullptr);
  std::vector<gchar*> cenv;
  for (const std::string& entry : env) cenv.push_back(const_cast<gchar*>(entry.c_str()));
  cenv.push_back(nullptr);
  GPid pid = 0;
  GError* error = nullptr;
  const auto flags = static_cast<GSpawnFlags>(
      G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_STDIN_FROM_DEV_NULL |
      (silent ? G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL : 0));
  if (!g_spawn_async(nullptr, cargv.data(), cenv.data(), flags, nullptr, nullptr, &pid, &error)) {
    g_warning("external launch: systemd-run could not start for %s: %s", what.c_str(),
              logtext::WithoutAddresses(error ? error->message : "unknown").c_str());
    if (error) g_error_free(error);
    return false;
  }
  g_child_watch_add(
      pid,
      +[](GPid child, gint status, gpointer data) {
        std::unique_ptr<std::string> label(static_cast<std::string*>(data));
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
          ReportFailure("systemd-run --user --scope did not open " + *label + " (status " +
                        std::to_string(status) + ")");
        }
        g_spawn_close_pid(child);
      },
      new std::string(what));
  return true;
}

bool OpenWithSystemdRun(const Link& link) {
  const std::vector<std::string> opener =
      OpenerCommand(FindProgram("xdg-open"), FindProgram("gio"), link.uri);
  if (opener.empty()) {
    g_warning("external launch: neither xdg-open nor gio is installed to open %s",
              link.name.c_str());
    return false;
  }
  return SpawnInNewScope(opener, link.name, link.secret);
}

void OpenWithPortal(GDBusConnection* bus, const Link& link) {
  GVariantBuilder options;
  g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
  g_dbus_connection_call(
      bus, kPortalName, kPortalPath, kPortalOpenUri, "OpenURI",
      g_variant_new("(ssa{sv})", "", link.uri.c_str(), &options), G_VARIANT_TYPE("(o)"),
      G_DBUS_CALL_FLAGS_NONE, kPortalTimeoutMillis, nullptr,
      +[](GObject* source, GAsyncResult* result, gpointer data) {
        std::unique_ptr<Link> asked(static_cast<Link*>(data));
        GError* error = nullptr;
        GVariant* reply =
            g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
        if (reply != nullptr) {
          g_variant_unref(reply);
          return;
        }
        g_warning("external launch: the portal did not open %s: %s", asked->name.c_str(),
                  ErrorKind(error).c_str());
        if (error) g_error_free(error);
        const Route next = RouteAfterPortalError(!FindProgram("systemd-run").empty());
        if (next == Route::SystemdRun && OpenWithSystemdRun(*asked)) return;
        ReportFailure("no portal or systemd-run could open " + asked->name);
      },
      new Link(link));
}

gboolean LabelActivateLink(GtkLabel*, const gchar* uri) {
  if (uri != nullptr) OpenUri(uri);
  return TRUE;
}

gboolean LinkButtonActivateLink(GtkLinkButton* button) {
  const gchar* uri = gtk_link_button_get_uri(button);
  if (uri != nullptr && OpenUri(uri)) gtk_link_button_set_visited(button, TRUE);
  return TRUE;
}

bool Open(const Link& link) {
  const bool file = IsFileUri(link.uri);
  GDBusConnection* bus = file ? nullptr : SessionBus();
  const Route route = RouteForUri(file, PortalOnBus(bus), !FindProgram("systemd-run").empty());
  bool started = false;
  switch (route) {
    case Route::Portal:
      OpenWithPortal(bus, link);
      started = true;
      break;
    case Route::SystemdRun:
      started = OpenWithSystemdRun(link);
      break;
    case Route::Refuse:
      // Fail closed: a program started from here would be born in the GUI's
      // scope, outside the tunnel (ExternalLaunch.hpp).
      g_warning("external launch: refused %s: no desktop portal and no systemd-run to start it "
                "outside the app",
                link.name.c_str());
      break;
  }
  if (bus != nullptr) g_object_unref(bus);
  return started;
}

}  // namespace

bool OpenUri(const std::string& uri) {
  if (!LaunchableUri(uri)) {
    g_warning("external launch: refused a link that is not a plain URI");
    return false;
  }
  return Open({uri, logtext::LinkName(uri)});
}

bool StartAppFromBrowser() {
  std::string self;
  if (gchar* link = g_file_read_link("/proc/self/exe", nullptr)) {
    self = link;
    g_free(link);
  }
  const std::string program = OwnProgram(EnvValue("APPIMAGE"), self, FindProgram("urnetwork"));
  if (program.empty()) return false;
  // systemd-run becomes the program, so without setsid it would stay in the group of
  // processes that the browser ends
  const std::string setsid = FindProgram("setsid");
  if (setsid.empty()) return SpawnInNewScope({program}, "the app", true);
  return SpawnInNewScope({setsid, program}, "the app", true);
}

bool OpenSignInPage(const std::string& url) {
  if (!IsSignInPage(url)) {
    g_warning("external launch: refused a sign-in's page that is no https address");
    return false;
  }
  const Link link{url, "a sign-in's page", true};
  if (g_main_context_is_owner(g_main_context_default())) return Open(link);
  using Asked = std::pair<Link, std::shared_ptr<MainLoopAsk>>;
  const auto ask = std::make_shared<MainLoopAsk>();
  g_idle_add_full(
      G_PRIORITY_DEFAULT,
      +[](gpointer data) -> gboolean {
        const auto& [page, asked] = *static_cast<Asked*>(data);
        if (asked->Begin()) asked->Answer(Open(page));
        return G_SOURCE_REMOVE;
      },
      new Asked(link, ask), +[](gpointer data) { delete static_cast<Asked*>(data); });
  return ask->Wait(kMainLoopWait);
}

// Hands `path` to one of the portal's methods that take a file.
static bool OpenThroughPortal(const char* method, const std::string& path) {
  const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (file < 0) {
    g_warning("external launch: a file to open is not there");
    return false;
  }
  GUnixFDList* files = g_unix_fd_list_new_from_array(&file, 1);  // owns it now
  GDBusConnection* bus = SessionBus();
  const bool portal = PortalOnBus(bus);
  if (portal) {
    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
    g_dbus_connection_call_with_unix_fd_list(
        bus, kPortalName, kPortalPath, kPortalOpenUri, method,
        g_variant_new("(sha{sv})", "", 0, &options), G_VARIANT_TYPE("(o)"),
        G_DBUS_CALL_FLAGS_NONE, kPortalTimeoutMillis, files, nullptr,
        +[](GObject* source, GAsyncResult* result, gpointer) {
          GError* error = nullptr;
          GVariant* reply = g_dbus_connection_call_with_unix_fd_list_finish(
              G_DBUS_CONNECTION(source), nullptr, result, &error);
          if (reply != nullptr) {
            g_variant_unref(reply);
            return;
          }
          ReportFailure(std::string("the portal did not open the file: ") +
                        (error ? error->message : "unknown"));
          if (error) g_error_free(error);
        },
        nullptr);
  } else {
    g_warning("external launch: refused a file: no desktop portal to open it");
  }
  g_object_unref(files);
  if (bus != nullptr) g_object_unref(bus);
  return portal;
}

bool OpenFile(const std::string& path) { return OpenThroughPortal("OpenFile", path); }

bool OpenFolderOf(const std::string& path) { return OpenThroughPortal("OpenDirectory", path); }

bool RunCommand(const std::vector<std::string>& argv) {
  if (argv.empty()) return false;
  if (RouteForCommand(!FindProgram("systemd-run").empty()) == Route::Refuse) {
    g_warning("external launch: refused %s: no systemd-run to start it outside the app",
              argv.front().c_str());
    return false;
  }
  return SpawnInNewScope(argv, argv.front());
}

void SetFailureHandler(std::function<void(const std::string& what)> handler) {
  FailureHandlerSlot() = std::move(handler);
}

void InstallLinkHandlers() {
  static bool installed = false;
  if (installed) return;
  installed = true;
  // the classes' signals exist once the classes are initialized; kept
  // referenced for the process's life, as GTK keeps them anyway
  g_type_class_ref(GTK_TYPE_LABEL);
  g_type_class_ref(GTK_TYPE_LINK_BUTTON);
  g_signal_override_class_handler("activate-link", GTK_TYPE_LABEL, G_CALLBACK(LabelActivateLink));
  g_signal_override_class_handler("activate-link", GTK_TYPE_LINK_BUTTON,
                                  G_CALLBACK(LinkButtonActivateLink));
}

}  // namespace urnw::ext_launch
