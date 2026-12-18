// SPDX-License-Identifier: MPL-2.0
#include "daemon/ServiceStopFacts.hpp"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <string>

#include <gio/gio.h>

#include "daemon/DaemonLog.hpp"
#include "daemon/RestartCount.hpp"
#include "daemon/TextFile.hpp"

namespace urnw::servicestop {

namespace {

// One property of one object on the system bus, or nullptr.
GVariant* ReadBusProperty(GDBusConnection* bus, const char* destination, const char* path,
                          const char* interface, const char* property, int timeoutMillis) {
  GError* error = nullptr;
  GVariant* reply = g_dbus_connection_call_sync(
      bus, destination, path, "org.freedesktop.DBus.Properties", "Get",
      g_variant_new("(ss)", interface, property), G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE,
      timeoutMillis, nullptr, &error);
  if (reply == nullptr) {
    DaemonLogf("[daemon] the stop: could not read %s %s (%s)\n", interface, property,
               error != nullptr ? error->message : "no reply");
    g_clear_error(&error);
    return nullptr;
  }
  GVariant* value = nullptr;
  g_variant_get(reply, "(v)", &value);
  g_variant_unref(reply);
  return value;
}

std::string ReadBusString(GDBusConnection* bus, const char* destination, const char* path,
                          const char* interface, const char* property, int timeoutMillis) {
  std::string text;
  if (GVariant* value =
          ReadBusProperty(bus, destination, path, interface, property, timeoutMillis)) {
    if (g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)) {
      text = g_variant_get_string(value, nullptr);
    }
    g_variant_unref(value);
  }
  return text;
}

// systemd's job for this unit, "" for none.
std::string ReadUnitJobType(GDBusConnection* bus, const std::string& unit, int timeoutMillis) {
  GError* error = nullptr;
  GVariant* unitReply = g_dbus_connection_call_sync(
      bus, "org.freedesktop.systemd1", "/org/freedesktop/systemd1",
      "org.freedesktop.systemd1.Manager", "GetUnit", g_variant_new("(s)", unit.c_str()),
      G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, timeoutMillis, nullptr, &error);
  if (unitReply == nullptr) {
    DaemonLogf("[daemon] the stop: could not find %s (%s)\n", unit.c_str(),
               error != nullptr ? error->message : "no reply");
    g_clear_error(&error);
    return "";
  }
  const gchar* unitPath = nullptr;
  g_variant_get(unitReply, "(&o)", &unitPath);
  std::string jobType;
  if (GVariant* job = ReadBusProperty(bus, "org.freedesktop.systemd1", unitPath,
                                      "org.freedesktop.systemd1.Unit", "Job", timeoutMillis)) {
    if (g_variant_is_of_type(job, G_VARIANT_TYPE("(uo)"))) {
      guint32 jobId = 0;
      const gchar* jobPath = nullptr;
      g_variant_get(job, "(u&o)", &jobId, &jobPath);
      if (jobId != 0) {
        jobType = ReadBusString(bus, "org.freedesktop.systemd1", jobPath,
                                "org.freedesktop.systemd1.Job", "JobType", timeoutMillis);
      }
    }
    g_variant_unref(job);
  }
  g_variant_unref(unitReply);
  return jobType;
}

}  // namespace

StopFacts ReadStopFacts(const ServiceStopSettings& settings) {
  StopFacts facts;
  // An update's marker is read once, whatever it says.
  struct stat marker {};
  if (::stat(kUpdateStopMarkerPath, &marker) == 0) {
    facts.updateMarker = UpdateMarkerFresh(
        settings, static_cast<int64_t>(marker.st_mtime), static_cast<int64_t>(::time(nullptr)));
    ::unlink(kUpdateStopMarkerPath);
  }
  // Only this unit's own job is a stop request: a daemon started by hand has
  // none.
  const bool underSystemd =
      restartcount::UnderSystemd(std::getenv("INVOCATION_ID"), std::getenv("NOTIFY_SOCKET"));
  const std::string unit = restartcount::UnitOfCgroup(textfile::ReadAll("/proc/self/cgroup"));
  if (!underSystemd || unit.empty()) return facts;
  GError* error = nullptr;
  GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, &error);
  if (bus == nullptr) {
    DaemonLogf("[daemon] the stop: no system bus (%s)\n",
               error != nullptr ? error->message : "no reply");
    g_clear_error(&error);
    return facts;
  }
  const int timeoutMillis = settings.query_timeout_millis;
  facts.systemState =
      ReadBusString(bus, "org.freedesktop.systemd1", "/org/freedesktop/systemd1",
                    "org.freedesktop.systemd1.Manager", "SystemState", timeoutMillis);
  // logind is absent in some containers: no answer is not preparing.
  if (GVariant* preparing =
          ReadBusProperty(bus, "org.freedesktop.login1", "/org/freedesktop/login1",
                          "org.freedesktop.login1.Manager", "PreparingForShutdown", timeoutMillis)) {
    if (g_variant_is_of_type(preparing, G_VARIANT_TYPE_BOOLEAN)) {
      facts.preparingForShutdown = g_variant_get_boolean(preparing);
    }
    g_variant_unref(preparing);
  }
  facts.unitJobType = ReadUnitJobType(bus, unit, timeoutMillis);
  g_object_unref(bus);
  return facts;
}

}  // namespace urnw::servicestop
