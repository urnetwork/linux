// What the pages of Go apps (T13, T73 to T77) say for the ids and numbers of their
// controllers' snapshots. A name, an error or an address of a Go app comes from outside.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/Kit.hpp"
#include "sidecar/ReadState.hpp"

namespace urnet {
struct SidecarGoAppArea;
struct SidecarGoAppBuild;
struct SidecarGoAppPermission;
struct SidecarGoAppQuestion;
struct SidecarGoAppRun;
struct SidecarGoAppSnapshot;
struct SidecarReadState;
}  // namespace urnet

namespace urnw::sidecar::bot {

// What a page about Go apps says of its read. What no core has yet isn't available yet, and
// everything else that keeps it from being read is `unavailable`.
ReadWords GoAppReadWords(const std::optional<urnet::SidecarReadState>& read,
                         const std::string& empty, const std::string& failed,
                         const std::string& unavailable);

// What a Go app does now, by a SidecarGoAppState* id.
std::string GoAppStateWords(const std::string& state);
// What it does on one device: that one waits for the device, not for the person.
std::string GoAppRunStateWords(const urnet::SidecarGoAppRun& run);
// The dot beside those words. `away`: it is an old state, of a device that is off.
Dot GoAppDot(const std::string& state, bool away = false);
// Why it is slow on a device that runs it, "" where it isn't.
std::string GoAppSlowWords(const urnet::SidecarGoAppRun& run);

// "This device", or the device's own name.
std::string GoAppDeviceWords(const std::string& name, bool thisDevice);

// What a file is able to use, as a sentence. One that this version doesn't know is named.
std::string GoAppAreaWords(const std::optional<urnet::SidecarGoAppArea>& area);
// An answer, and what was answered: a SidecarGoAppAccess* id.
std::string GoAppAccessWords(const std::string& access);

// What a permission is for, and what it lets the Go app do with it, where and until when.
struct GoAppAllowed {
  std::string thing;
  std::string allows;
};
GoAppAllowed GoAppAllowedWords(const urnet::SidecarGoAppPermission& permission);

// What a Go app asks for, by its name and the thing's.
std::string GoAppAsksWords(const std::string& name, const urnet::SidecarGoAppQuestion& question);
// Who may open an address. A newer audience keeps its id: nothing may hide it.
std::string GoAppAudienceWords(const std::string& audience);
// For how long it may be open: "7 days", "1h 30m".
std::string GoAppLengthWords(int64_t millis);

// "Until 29 Dec 2026, 07:00", "" for no end.
std::string GoAppUntilWords(int64_t atMillis);
// "As of 3 hr. ago", of a device that is off; "" for one that is on.
std::string GoAppSeenWords(int64_t seenAtMillis);
// The way to its places, by whether it runs on this device.
const char* GoAppRunOnWords(bool runsHere);

// Whether somebody's build is out. The compiler that gets ready after an update is none:
// all that a build hides stays then.
bool GoAppIsBuilding(const std::optional<urnet::SidecarGoAppBuild>& build);
// What a build does now, or the compiler that gets ready; "" for none.
std::string GoAppPhaseWords(const urnet::SidecarGoAppBuild& build);

// Why the last thing asked for was not done, with the core's own words where it says no
// more than that it didn't work. "" for nothing, and where a field says it.
std::string GoAppProblemWords(const urnet::SidecarGoAppSnapshot& snapshot);

// Why nothing can be built on this computer, which stands where Build would. "" while it can.
std::string GoAppCannotBuildWords(const std::optional<urnet::SidecarGoAppBuild>& build);

}  // namespace urnw::sidecar::bot
