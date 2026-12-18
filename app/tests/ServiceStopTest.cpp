// The system stop (owner decision 2026-12-18, "Yes, admin stop lifts it";
// daemon/ServiceStop.hpp, the sdk's ServiceStopIsSystemStop): an administrator's
// `systemctl stop urnetworkd` lifts the kill switch's floor, and every other
// stop keeps the 12-16 lockdown floor.
//
// The root cause before: the daemon's SIGTERM was one stop, "daemon_shutdown",
// whatever sent it, and with the kill switch on LandingForStop kept the armed
// floor for all of them, so an administrator who stopped the service to get the
// machine back on the network found it blocked until `urnetworkd --revert`.
// These pin how the daemon reads systemd's and logind's facts into the sdk
// rule's inputs, and the landing each stop gets; the call sites are read in
// SystemStopWiringTest.cpp.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <cstdint>
#include <string>

#include "Tunnel.hpp"
#include "daemon/ServiceStop.hpp"

namespace stop = urnw::servicestop;

namespace {

// What systemd says while it runs `systemctl stop urnetworkd` on a running
// machine.
stop::StopFacts AdministratorsStop() {
  stop::StopFacts facts;
  facts.unitJobType = "stop";
  facts.systemState = "running";
  return facts;
}

}  // namespace

// The administrator's stop reads as a stop request and nothing else, the inputs
// the sdk rule answers a system stop for (sdk vpn_system_stop_test.go
// TestServiceStopIsSystemStopOnlyForTheAdministratorsStop), and its landing
// lifts the floor with the kill switch on, a session up and a floor in force.
UR_TEST(ServiceStop_TheAdministratorsStopLiftsTheFloor) {
  const stop::StopInputs inputs = stop::InputsFor(AdministratorsStop());
  UR_EXPECT_TRUE(inputs.stopRequested);
  UR_EXPECT_FALSE(inputs.systemShuttingDown);
  UR_EXPECT_FALSE(inputs.restarting);
  UR_EXPECT_FALSE(inputs.updating);
  // a degraded machine (a failed unit elsewhere) is still running
  stop::StopFacts degraded = AdministratorsStop();
  degraded.systemState = "degraded";
  UR_EXPECT_FALSE(stop::InputsFor(degraded).systemShuttingDown);
  UR_EXPECT_TRUE(urnw::LandingForStop(/*killSwitchRequested=*/true, /*endsSessionOrFloor=*/true,
                                      /*systemStop=*/true) == urnw::FilterState::Off);
  UR_EXPECT_TRUE(urnw::LandingForStop(false, true, true) == urnw::FilterState::Off);
  UR_EXPECT_TRUE(urnw::LandingForStop(true, false, true) == urnw::FilterState::Off);
}

// The same SIGTERM at a shutdown or reboot: systemd is stopping (shutdown.target
// queued), or logind is preparing for shutdown, so it is no system stop and the
// lockdown floor holds.
UR_TEST(ServiceStop_AShutdownOrRebootKeepsTheFloor) {
  stop::StopFacts shutdown = AdministratorsStop();
  shutdown.systemState = "stopping";
  UR_EXPECT_TRUE(stop::InputsFor(shutdown).systemShuttingDown);
  stop::StopFacts preparing = AdministratorsStop();
  preparing.preparingForShutdown = true;
  UR_EXPECT_TRUE(stop::InputsFor(preparing).systemShuttingDown);
  UR_EXPECT_TRUE(urnw::LandingForStop(true, true, /*systemStop=*/false) ==
                 urnw::FilterState::Armed);
}

// A restart's stop half (`systemctl restart`, an rpm upgrade's try-restart):
// the job is a restart, which is no stop request and keeps the floor.
UR_TEST(ServiceStop_ARestartKeepsTheFloor) {
  for (const char* job : {"restart", "try-restart", "reload-or-restart", "reload-or-try-restart"}) {
    stop::StopFacts restart = AdministratorsStop();
    restart.unitJobType = job;
    const stop::StopInputs inputs = stop::InputsFor(restart);
    UR_EXPECT_FALSE(inputs.stopRequested);
    UR_EXPECT_TRUE(inputs.restarting);
  }
}

// An update's stop: the package script's marker, fresh, says so, and keeps the
// floor; a marker older than the settings' lifetime says nothing, so a script
// that failed before its stop cannot turn a later administrator's stop into an
// update.
UR_TEST(ServiceStop_AnUpdateKeepsTheFloor) {
  stop::StopFacts update = AdministratorsStop();
  update.updateMarker = true;
  UR_EXPECT_TRUE(stop::InputsFor(update).updating);
  const stop::ServiceStopSettings settings;
  UR_EXPECT_EQ(600, settings.update_marker_lifetime_seconds);
  const int64_t written = 1800000000;
  UR_EXPECT_TRUE(stop::UpdateMarkerFresh(settings, written, written));
  UR_EXPECT_TRUE(stop::UpdateMarkerFresh(settings, written, written + 600));
  UR_EXPECT_FALSE(stop::UpdateMarkerFresh(settings, written, written + 601));
  // a clock stepped back since the script wrote it
  UR_EXPECT_TRUE(stop::UpdateMarkerFresh(settings, written, written - 30));
}

// A SIGTERM no stop job asked for (`kill`, a daemon run by hand, a fact that
// could not be read) is no stop request, and keeps the floor.
UR_TEST(ServiceStop_ASignalWithNoStopJobKeepsTheFloor) {
  const stop::StopInputs none = stop::InputsFor(stop::StopFacts{});
  UR_EXPECT_FALSE(none.stopRequested);
  UR_EXPECT_FALSE(none.systemShuttingDown);
  UR_EXPECT_FALSE(none.restarting);
  UR_EXPECT_FALSE(none.updating);
  stop::StopFacts start = AdministratorsStop();
  start.unitJobType = "start";
  UR_EXPECT_FALSE(stop::InputsFor(start).stopRequested);
}

// The journal line names every fact the decision read.
UR_TEST(ServiceStop_TheJournalLineNamesEveryFact) {
  UR_EXPECT_TRUE(stop::Describe(AdministratorsStop()) ==
                 "job=stop system_state=running preparing_for_shutdown=0 update_marker=0");
  UR_EXPECT_TRUE(stop::Describe(stop::StopFacts{}) ==
                 "job=none system_state=unknown preparing_for_shutdown=0 update_marker=0");
}
