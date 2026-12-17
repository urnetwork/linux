// The pace at which systemd starts the daemon again (packaging/urnetworkd.service)
// and the daemon's reset of systemd's count after a stable run
// (daemon/RestartCount.hpp). Both are the sdk's tunnel start backoff, the same
// on every app (owner 2026-12-15): 5 s after the first failure, doubling, at
// most 5 minutes, and a run that stays up 5 minutes starts the count over. The
// unit used to restart every 2 s forever, and nothing reset the count.
//
// The unit is read with its comment lines dropped, so prose cannot satisfy it;
// main.cpp needs glib and the SDK, so its wiring is read as source. This
// binary does not link the SDK, so the sdk's schedule is restated here:
// TunnelStartBackoffSettings' defaults (sdk tunnel_start_backoff.go,
// TestTunnelStartBackoffDelayAfterFailuresIsTheSchedule).
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <cmath>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

#include "WiringSource.hpp"
#include "daemon/RestartCount.hpp"
#include "daemon/SelfRestart.hpp"

namespace rc = urnw::restartcount;
namespace sr = urnw::selfrestart;
using namespace urnw::testing::wiring;

namespace {

// The sdk's waits after 1, 2, ... failures in a row, in seconds.
const std::vector<double> kSdkDelaySeconds = {5, 10, 20, 40, 80, 160, 300, 300};
const int64_t kSdkStableUptimeMillis = 5 * 60 * 1000;

// The directives of `section` ("[Service]"), comments and blank lines dropped.
std::vector<std::string> PaceUnitSection(const std::string& section) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/../packaging/urnetworkd.service");
  std::vector<std::string> lines;
  std::string line;
  bool inSection = false;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#' || line[0] == ';') continue;
    if (line[0] == '[') {
      inSection = line == section;
      continue;
    }
    if (inSection) lines.push_back(line);
  }
  return lines;
}

// The value of `key` in `lines`, "" when it is not set.
std::string PaceValue(const std::vector<std::string>& lines, const std::string& key) {
  std::string value;
  for (const std::string& line : lines) {
    if (line.rfind(key + "=", 0) == 0) value = line.substr(key.size() + 1);
  }
  return value;
}

// A systemd time span in seconds: "5", "5s", "5min"; -1 for anything else.
double PaceSeconds(const std::string& span) {
  size_t digits = 0;
  while (digits < span.size() && span[digits] >= '0' && span[digits] <= '9') ++digits;
  if (digits == 0) return -1;
  const double count = std::stod(span.substr(0, digits));
  const std::string unit = span.substr(digits);
  if (unit.empty() || unit == "s") return count;
  if (unit == "min") return count * 60;
  return -1;
}

}  // namespace

// The unit restarts at the sdk's pace: RestartSec is the first wait, and
// systemd's steps from it to RestartMaxDelaySec (r_i = r_0 * (r_n / r_0)^(i / n),
// systemd 254's service_restart_usec_next) stay within the sdk's doubling:
// never longer than its wait, never less than 90% of it, ending at its bound.
// The old unit's RestartSec=2 with no steps fails every line of this.
UR_TEST(RestartPace_TheUnitWaitsTheSdksBackoff) {
  const std::vector<std::string> service = PaceUnitSection("[Service]");
  UR_EXPECT_TRUE(!service.empty());
  UR_EXPECT_TRUE(PaceValue(service, "Restart") == "on-failure");
  const double first = PaceSeconds(PaceValue(service, "RestartSec"));
  const double longest = PaceSeconds(PaceValue(service, "RestartMaxDelaySec"));
  const std::string stepsText = PaceValue(service, "RestartSteps");
  UR_EXPECT_EQ(kSdkDelaySeconds.front(), first);
  UR_EXPECT_EQ(kSdkDelaySeconds.back(), longest);
  UR_EXPECT_TRUE(!stepsText.empty());
  const int steps = stepsText.empty() ? 0 : std::stoi(stepsText);
  UR_EXPECT_EQ(6, steps);
  if (first <= 0 || longest <= first || steps <= 0) return;
  for (size_t failures = 1; failures <= kSdkDelaySeconds.size(); ++failures) {
    // systemd's restart count before this restart is `failures - 1`
    const size_t i = failures - 1;
    const double wait = static_cast<int>(i) >= steps
                            ? longest
                            : first * std::pow(longest / first, static_cast<double>(i) / steps);
    const double sdk = kSdkDelaySeconds[i];
    UR_EXPECT_TRUE_MSG("restart " + std::to_string(failures), wait <= sdk + 1e-9);
    UR_EXPECT_TRUE_MSG("restart " + std::to_string(failures), wait >= 0.9 * sdk);
  }
}

// It never stops coming back: no start limit, and no exit that ends restarts.
UR_TEST(RestartPace_TheUnitAlwaysComesBack) {
  const std::vector<std::string> unit = PaceUnitSection("[Unit]");
  UR_EXPECT_TRUE(PaceValue(unit, "StartLimitIntervalSec") == "0");
  const std::vector<std::string> service = PaceUnitSection("[Service]");
  UR_EXPECT_TRUE(PaceValue(service, "RestartPreventExitStatus").empty());
  UR_EXPECT_TRUE(PaceValue(service, "SuccessExitStatus").empty());
}

// A run that stays up the stable uptime resets the count, under systemd and
// for the unit this process runs in only.
UR_TEST(RestartPace_AStableRunResetsTheCount) {
  const rc::RestartCountSettings settings;
  UR_EXPECT_EQ(kSdkStableUptimeMillis, settings.stable_uptime_millis);
  UR_EXPECT_EQ(kSdkStableUptimeMillis,
               rc::ResetDelayMillis(settings, /*underSystemd=*/true, "urnetworkd.service"));
  // a daemon started by hand, or in no service unit, resets nothing
  UR_EXPECT_EQ(-1, rc::ResetDelayMillis(settings, /*underSystemd=*/false, "urnetworkd.service"));
  UR_EXPECT_EQ(-1, rc::ResetDelayMillis(settings, /*underSystemd=*/true, ""));
  // a non-positive stable uptime resets at ready
  rc::RestartCountSettings immediate;
  immediate.stable_uptime_millis = 0;
  UR_EXPECT_EQ(0, rc::ResetDelayMillis(immediate, true, "urnetworkd.service"));
  immediate.stable_uptime_millis = -1;
  UR_EXPECT_EQ(0, rc::ResetDelayMillis(immediate, true, "urnetworkd.service"));
}

UR_TEST(RestartPace_SystemdIsReadFromTheEnvironment) {
  UR_EXPECT_TRUE(rc::UnderSystemd("0123456789abcdef0123456789abcdef", nullptr));
  UR_EXPECT_TRUE(rc::UnderSystemd(nullptr, "/run/systemd/notify"));
  UR_EXPECT_FALSE(rc::UnderSystemd(nullptr, nullptr));
  UR_EXPECT_FALSE(rc::UnderSystemd("", ""));
}

// The unit comes from the process's own cgroup, never a fixed name: a daemon
// in a login session's scope has none.
UR_TEST(RestartPace_TheUnitIsReadFromTheCgroup) {
  UR_EXPECT_TRUE(rc::UnitOfCgroup("0::/system.slice/urnetworkd.service\n") ==
                 "urnetworkd.service");
  UR_EXPECT_TRUE(rc::UnitOfCgroup("0::/system.slice/urnetworkd.service/daemon\n") ==
                 "urnetworkd.service");
  UR_EXPECT_TRUE(rc::UnitOfCgroup("0::/system.slice/run-u7.service\n") == "run-u7.service");
  UR_EXPECT_TRUE(rc::UnitOfCgroup("0::/user.slice/user-1000.slice/session-2.scope\n").empty());
  // the hybrid layout: the unified line wins, the name=systemd line otherwise
  UR_EXPECT_TRUE(rc::UnitOfCgroup("12:cpu,cpuacct:/\n1:name=systemd:/system.slice/"
                                  "urnetworkd.service\n0::/system.slice/urnetworkd.service\n") ==
                 "urnetworkd.service");
  UR_EXPECT_TRUE(rc::UnitOfCgroup("1:name=systemd:/system.slice/urnetworkd.service\n") ==
                 "urnetworkd.service");
  UR_EXPECT_TRUE(rc::UnitOfCgroup("").empty());
  UR_EXPECT_TRUE(rc::UnitOfCgroup("0::/\n").empty());
  UR_EXPECT_TRUE(rc::UnitOfCgroup("0::/system.slice/.service\n").empty());
}

// A self-restart's stop record is still read by the daemon systemd starts
// after the longest wait. With the old 2 minute window, a record left in a
// crash loop was dropped before the next daemon came up.
UR_TEST(RestartPace_TheStopRecordOutlivesTheLongestRestart) {
  const std::vector<std::string> service = PaceUnitSection("[Service]");
  const double longest = PaceSeconds(PaceValue(service, "RestartMaxDelaySec"));
  UR_EXPECT_EQ(longest * 1000, static_cast<double>(sr::kRestartMaxDelayMillis));
  UR_EXPECT_TRUE(sr::kStopRecordMaxAgeMillis > sr::kRestartMaxDelayMillis);
  const std::string text = sr::EncodeStopRecord(
      sr::StopRecord{"failsafe_sdk_unresponsive", "stopped", "tunnel_dead", 100000});
  UR_EXPECT_TRUE(sr::DecodeStopRecord(text, 100000 + sr::kRestartMaxDelayMillis + 30000)
                     .has_value());
}

// The daemon arms the reset at ready, before its main loop runs, with the
// sdk's stable uptime, and makes the call asynchronously on the system bus.
UR_TEST(RestartPace_TheDaemonResetsItsCountAfterAStableRun) {
  const std::string main = ReadCode("daemon/main.cpp");
  // each of these is a call in main() alone
  UR_EXPECT_EQ(1u, CountOf(main, "ScheduleRestartCountReset();"));
  UR_EXPECT_TRUE(Before(main, "NotifySystemdReady();", "ScheduleRestartCountReset();"));
  UR_EXPECT_TRUE(Before(main, "ScheduleRestartCountReset();", "g_main_loop_run(loop);"));
  const std::string schedule = FunctionBody(main, "void ScheduleRestartCountReset()");
  UR_EXPECT_TRUE(Contains(schedule, "urnet::defaultTunnelStartBackoffSettings()"));
  UR_EXPECT_TRUE(Contains(schedule, "stable_uptime_millis"));
  UR_EXPECT_TRUE(Contains(schedule, "UnderSystemd(std::getenv(\"INVOCATION_ID\")"));
  UR_EXPECT_TRUE(Contains(schedule, "UnitOfCgroup("));
  UR_EXPECT_TRUE(Contains(schedule, "ResetDelayMillis("));
  UR_EXPECT_TRUE(Contains(schedule, "g_timeout_add_full("));
  const std::string bus = FunctionBody(main, "void OnRestartCountBus(");
  UR_EXPECT_TRUE(Contains(bus, "\"ResetFailedUnit\""));
  UR_EXPECT_TRUE(Contains(bus, "g_dbus_connection_call("));
  // never the blocking forms: the main loop serves the control socket
  UR_EXPECT_FALSE(Contains(main, "g_dbus_connection_call_sync("));
  UR_EXPECT_FALSE(Contains(main, "g_bus_get_sync("));
}
