// Whether the desktop lets this app's notifications through, as the app tells
// the hotspot proxy's controller (sdk PROXY-DEVICES.md, "When the system blocks
// notifications"), and where its settings for them open.
//
//   * A notification server answers: GApplication posts through the desktop's
//     own (org.freedesktop.Notifications on the session bus, owned by
//     gnome-shell, plasmashell or a standalone server, or started by the bus on
//     a call), and in a sandbox through the portal (org.freedesktop.portal.Desktop).
//     With neither, a notification goes nowhere.
//   * On GNOME the user can also turn one app's notifications off: the
//     "enable" key of org.gnome.desktop.notifications.application, a
//     relocatable schema at a path gnome-shell names after the app id. Read
//     only on GNOME and only where the schema is installed, since a GSettings
//     of a missing schema aborts the process. Anywhere else, and in a sandbox
//     that reads its own settings, the app cannot know, so it does not block.
//   * The settings open only where they are known: GNOME Settings on its
//     Notifications panel. Elsewhere the app's line shows without a button.
//
// Pure: HotspotProxySheet.cpp asks the bus and GSettings with it, and
// tests/HotspotProxyDevicesTest.cpp checks the decisions.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <string>

namespace urnw::desktop_notifications {

// GNOME's switch for this app's notifications.
enum class State {
  Unknown,  // no per-app switch the app can read
  Allowed,
  Blocked,
};

// the servers a notification goes through
inline constexpr const char* kNotificationServerName = "org.freedesktop.Notifications";
inline constexpr const char* kPortalName = "org.freedesktop.portal.Desktop";

inline constexpr const char* kGnomeAppSchema = "org.gnome.desktop.notifications.application";
inline constexpr const char* kGnomeAppEnableKey = "enable";
// GNOME Settings, on its Notifications panel, which lists the app
inline constexpr const char* kGnomeSettingsProgram = "gnome-control-center";
inline constexpr const char* kGnomeSettingsCommand = "gnome-control-center notifications";

// What the app reports: a server answers, and the desktop's own switch for the
// app, where it can be read, is not off.
inline bool Allowed(bool serverAnswers, State gnomeApp) {
  return serverAnswers && gnomeApp != State::Blocked;
}

// Whether XDG_CURRENT_DESKTOP, a colon-separated list ("ubuntu:GNOME"), names
// GNOME.
inline bool IsGnome(const std::string& currentDesktop) {
  const auto isGnome = [](const std::string& part) {
    if (part.size() != 5) return false;
    for (size_t i = 0; i < part.size(); ++i) {
      const char c = part[i];
      const char upper = ('a' <= c && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
      if (upper != "GNOME"[i]) return false;
    }
    return true;
  };
  std::string name;
  for (const char c : currentDesktop) {
    if (c == ':') {
      if (isGnome(name)) return true;
      name.clear();
    } else {
      name.push_back(c);
    }
  }
  return isGnome(name);
}

// The app's settings path, as gnome-shell names it (NotificationApplicationPolicy):
// the app id lowercased, each character other than a letter, a digit or a dash
// a dash, and no two dashes in a row ("com.bringyour.network" reads
// /org/gnome/desktop/notifications/application/com-bringyour-network/).
inline std::string GnomeAppPath(const std::string& appId) {
  std::string id;
  for (const char c : appId) {
    const char lower = ('A' <= c && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    const bool kept = ('a' <= lower && lower <= 'z') || ('0' <= lower && lower <= '9') || lower == '-';
    const char next = kept ? lower : '-';
    if (next == '-' && !id.empty() && id.back() == '-') continue;
    id.push_back(next);
  }
  return "/org/gnome/desktop/notifications/application/" + id + "/";
}

// The settings open where they are known: GNOME Settings, on GNOME, where it
// is installed.
inline bool CanOpenSettings(bool gnome, bool settingsProgramFound) {
  return gnome && settingsProgramFound;
}

}  // namespace urnw::desktop_notifications
