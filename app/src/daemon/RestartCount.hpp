// When the daemon resets systemd's count of its own restarts.
//
// The unit starts a daemon that stopped again at the sdk's tunnel start
// backoff pace (packaging/urnetworkd.service: RestartSec=5, RestartSteps=6,
// RestartMaxDelaySec=5min), and systemd picks each wait from its count of the
// unit's automatic restarts. That count goes back to 0 only on a manual start
// or stop, or a reset-failed: a run that stayed up for days does not reset it,
// so a few crashes spread over weeks would leave every later restart at the
// longest wait. The sdk's rule is that a run that stays up for its stable
// uptime starts the count over, so a daemon that has run that long asks
// systemd to reset its unit's count (org.freedesktop.systemd1.Manager
// ResetFailedUnit, which sets the count to 0 in any state, the running one
// included), once per run.
//
// Only under systemd (INVOCATION_ID or NOTIFY_SOCKET in the environment), and
// only for the unit this process runs in, read from /proc/self/cgroup: a
// daemon started by hand never resets the packaged unit's count.
//
// Pure: main.cpp reads the environment and the cgroup, waits, and makes the
// call on the system bus without blocking the main loop.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <sstream>
#include <string>

namespace urnw::restartcount {

struct RestartCountSettings {
  // How long a run must stay up before the daemon resets the count, in
  // milliseconds. main.cpp takes the sdk's TunnelStartBackoffSettings
  // stable_uptime_millis, the one source of this value; this default is the
  // sdk's, for a read of the sdk's settings that fails. 5 minutes: a daemon
  // that stops within minutes of each start is still backed off. Non-positive
  // resets at once, at ready.
  int64_t stable_uptime_millis = 5 * 60 * 1000;
  // How long the ResetFailedUnit call may take, in milliseconds. The call is
  // asynchronous, so this bounds only how long its reply is waited for, never
  // the main loop. 10 s: systemd answers a local call in milliseconds, and a
  // reset that misses is retried by nothing (the next run asks again).
  int reset_call_timeout_millis = 10 * 1000;
};

// Whether systemd started this process: it sets INVOCATION_ID for every unit
// it starts, and NOTIFY_SOCKET for a Type=notify one. Either is enough.
inline bool UnderSystemd(const char* invocationId, const char* notifySocket) {
  return (invocationId != nullptr && invocationId[0] != '\0') ||
         (notifySocket != nullptr && notifySocket[0] != '\0');
}

// The service unit this process runs in, from /proc/self/cgroup: the last
// path component that ends in ".service", of the unified hierarchy's line
// (0::) or else the v1 name=systemd line. "" when there is none, as for a
// process in a login session's scope.
inline std::string UnitOfCgroup(const std::string& procSelfCgroup) {
  const auto lastServiceOf = [](const std::string& path) {
    std::string unit;
    std::stringstream components(path);
    std::string component;
    while (std::getline(components, component, '/')) {
      const std::string suffix = ".service";
      if (component.size() > suffix.size() &&
          component.compare(component.size() - suffix.size(), suffix.size(), suffix) == 0) {
        unit = component;
      }
    }
    return unit;
  };
  std::string unified;
  std::string named;
  std::stringstream lines(procSelfCgroup);
  std::string line;
  while (std::getline(lines, line)) {
    if (line.rfind("0::", 0) == 0) {
      unified = lastServiceOf(line.substr(3));
    } else if (const size_t at = line.find(":name=systemd:"); at != std::string::npos) {
      named = lastServiceOf(line.substr(at + 14));
    }
  }
  return unified.empty() ? named : unified;
}

// The wait from ready to the reset, in milliseconds; -1 for no reset.
inline int64_t ResetDelayMillis(const RestartCountSettings& settings, bool underSystemd,
                                const std::string& unit) {
  if (!underSystemd || unit.empty()) return -1;
  return settings.stable_uptime_millis < 0 ? 0 : settings.stable_uptime_millis;
}

}  // namespace urnw::restartcount
