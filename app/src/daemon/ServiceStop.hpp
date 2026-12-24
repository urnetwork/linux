// What stopped the daemon: an administrator's `systemctl stop urnetworkd`, or
// anything else (owner decision 2026-12-18, "Yes, admin stop lifts it"; the
// sdk's ServiceStopIsSystemStop, vpn_system_stop.go).
//
// The administrator's stop is the system stop on linux, as Android's VPN
// settings are on android: with the kill switch on it lifts the armed floor,
// which the 12-16 lockdown otherwise keeps (LandingForStop, Tunnel.hpp), and
// the kill switch holds nothing until the user connects in the app. Every
// other way the daemon stops keeps the floor:
//   - the machine shutting down or rebooting: systemd in its stopping state
//     (org.freedesktop.systemd1.Manager SystemState "stopping", the state
//     `systemctl is-system-running` prints, set once shutdown.target is
//     queued), or logind preparing for shutdown (PreparingForShutdown);
//   - a restart: the unit's job is a restart (`systemctl restart`, an rpm
//     upgrade's try-restart), whose stop half is the same SIGTERM;
//   - an update: a package script wrote kUpdateStopMarkerPath right before its
//     stop (the deb prerm on an upgrade, the arch pre_upgrade, the tarball
//     installer's upgrade), which then starts the new daemon;
//   - a SIGTERM no stop job asked for (`kill`, ^C in a terminal, a daemon run
//     by hand): no service manager stop, so no system stop;
//   - a crash, which runs no stop at all.
//
// main.cpp reads the facts at the SIGTERM (systemd and logind on the system
// bus, the marker) and asks the sdk's rule with InputsFor's answer. A fact it
// cannot read is the one that keeps the floor: no bus, no unit or no job is no
// stop request.
//
// Pure and header-only, so the unit suite pins the reading.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

namespace urnw::servicestop {

// The marker a package script writes right before it stops the daemon for an
// update, and the daemon removes when it reads it. In /run/urnetwork, which
// the unit keeps across a stop (RuntimeDirectoryPreserve=yes) and a reboot
// clears.
inline constexpr const char* kUpdateStopMarkerPath = "/run/urnetwork/stop-for-update";

// The system stop the daemon keeps across its own restarts and the machine's,
// until the user connects (TunnelHost::RunStart) or signs out: the status
// reports it (system_stopped), so the app says why it is disconnected. A file
// of this name in the daemon's state directory (the unit's StateDirectory).
inline constexpr const char* kSystemStopFileName = "system-stop";

struct ServiceStopSettings {
  // How long each read on the system bus may take at the stop, in
  // milliseconds. The reads are synchronous on the main loop, before the
  // teardown; the unit gives the whole stop 45 s (TimeoutStopSec). 2 s:
  // systemd and logind answer a local property read in milliseconds, and a
  // read that times out keeps the floor.
  int query_timeout_millis = 2000;
  // How old an update marker may be and still say the stop is an update's, in
  // seconds. A marker the stop never consumed (a script that wrote it and
  // then failed before its stop) must not turn a later administrator's stop
  // into an update. 600: a package transaction stops the daemon within
  // seconds of writing it.
  int64_t update_marker_lifetime_seconds = 600;
};

// What systemd, logind and the package scripts say at the SIGTERM.
struct StopFacts {
  // The unit's job (org.freedesktop.systemd1.Job JobType): "stop" for
  // `systemctl stop`, "restart" for the stop half of a restart; "" for no job
  // or a job that could not be read.
  std::string unitJobType;
  // org.freedesktop.systemd1.Manager SystemState: "running", "degraded",
  // "starting", "stopping", ...; "" when it could not be read.
  std::string systemState;
  // org.freedesktop.login1.Manager PreparingForShutdown.
  bool preparingForShutdown = false;
  // An update marker fresh enough (UpdateMarkerFresh).
  bool updateMarker = false;
};

// The sdk rule's inputs (ServiceStopIsSystemStop).
struct StopInputs {
  bool stopRequested = false;
  bool systemShuttingDown = false;
  bool restarting = false;
  bool updating = false;
};

// systemd's restart job types: restart, try-restart and the restart half of
// reload-or-restart (systemd collapses the last two into restart when it
// installs the job, so a read sees restart; the others are named for a read
// of an older systemd).
inline bool IsRestartJob(const std::string& jobType) {
  return jobType == "restart" || jobType == "try-restart" || jobType == "reload-or-restart" ||
         jobType == "reload-or-try-restart";
}

inline StopInputs InputsFor(const StopFacts& facts) {
  StopInputs inputs;
  inputs.stopRequested = facts.unitJobType == "stop";
  inputs.systemShuttingDown = facts.systemState == "stopping" || facts.preparingForShutdown;
  inputs.restarting = IsRestartJob(facts.unitJobType);
  inputs.updating = facts.updateMarker;
  return inputs;
}

// The marker written at `markerSeconds` (its mtime) still says the stop at
// `nowSeconds` is an update's. Both on the wall clock; a marker from the
// future (a clock stepped back) counts as fresh, since a script wrote it for
// this stop or one moments ago.
inline bool UpdateMarkerFresh(const ServiceStopSettings& settings, int64_t markerSeconds,
                              int64_t nowSeconds) {
  return nowSeconds - markerSeconds <= settings.update_marker_lifetime_seconds;
}

// One line for the journal: every fact the decision read.
inline std::string Describe(const StopFacts& facts) {
  return "job=" + (facts.unitJobType.empty() ? std::string("none") : facts.unitJobType) +
         " system_state=" + (facts.systemState.empty() ? std::string("unknown") : facts.systemState) +
         " preparing_for_shutdown=" + (facts.preparingForShutdown ? "1" : "0") +
         " update_marker=" + (facts.updateMarker ? "1" : "0");
}

}  // namespace urnw::servicestop
