// The files behind Linux's app rules (sdk SPLIT-TUNNEL.md; ExcludeLauncher.hpp
// decides what they say): the installed apps a rule can name, found through
// GIO, and the launcher copies in the user's applications directory that start
// an app outside the tunnel ("<App> (outside VPN)") or, in include mode, in it
// ("<App> (VPN only)"). The sdk's adapter plan says which copies there should
// be (SdkHost::ReconcileLaunchers); this writes and removes them.
//
// Only files a copy of ours wrote are ever removed: a copy is recognized by
// its X-URnetwork-Exclude-Source key naming its app (exclude::CopySource),
// never by its name alone.
//
// GUI only. ScanInstalledApps reads GIO's app registry and runs on the main
// loop; the rest reads and writes files and runs on any thread.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <map>
#include <string>
#include <vector>

#include "ExcludeLauncher.hpp"

namespace urnw::launchers {

// An app the menu shows that a rule can name (exclude::Classify Offered).
struct InstalledApp {
  std::string id;          // its desktop file id, the rule's app id
  std::string name;        // the name the menu shows
  std::string icon;        // a serialized GIcon, or ""
  std::string sourcePath;  // its desktop file
};

// Whether this host can start apps in the slices: the cgroup v2 unified
// hierarchy alone (the daemon's own check on /proc/self/cgroup) and
// urnetwork-exclude on $PATH (the daemon packages install it; a Flatpak
// sandbox does not see it). Settings hides the app rules row otherwise.
bool HostCanExcludeApps();

// The offered apps, in no particular order. Main loop.
std::vector<InstalledApp> ScanInstalledApps();

// The copies in the user's applications directory: each app id's mode and file.
struct CopiesOnDisk {
  std::map<std::string, exclude::CopyMode> modes;
  std::map<std::string, std::string> paths;
};
CopiesOnDisk ScanCopies();

// Writes and removes what `plan` says, named in the user's language from
// `apps` (an app not among them is not written). False when a file could not
// be written or removed; the rest is still done.
bool ApplyCopyPlan(const exclude::CopyPlan& plan, const CopiesOnDisk& onDisk,
                   const std::vector<InstalledApp>& apps);

}  // namespace urnw::launchers
