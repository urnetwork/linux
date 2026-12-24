// The system stop's call sites (owner decision 2026-12-18, "Yes, admin stop
// lifts it"; daemon/ServiceStop.hpp, pinned in ServiceStopTest.cpp). They need
// GLib, the system bus and the SDK, so this reads their sources with the
// comments blanked (WiringSource.hpp), so prose cannot satisfy a contract.
//
// The root cause before: OnTerminate stopped the tunnel as "daemon_shutdown"
// for every SIGTERM, an administrator's `systemctl stop` included, so the
// kill switch's lockdown floor stayed. Now:
//   - the daemon reads the stop's facts before the teardown (the marker, the
//     unit's job, systemd's state, logind) and asks the sdk's rule;
//   - the answer reaches the landing, which lifts for the system stop, and the
//     stop is kept for the status until the user connects or signs out;
//   - each package script that stops the daemon for an update says so first;
//   - the app shows the system stop notice in the kill switch notice's place,
//     both pills of the connect page's pill stack (owner, 2026-12-21).
//
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

// Each needle occurs after the one before it.
bool InOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

}  // namespace

// The SIGTERM asks the sdk's rule over the stop's facts before anything is torn
// down, and the tunnel's stop carries its answer.
UR_TEST(SystemStopWiring_TheTerminationAsksTheSdksRuleBeforeTheTeardown) {
  const std::string main = wiring::ReadCode("daemon/main.cpp");
  // after the control socket stops serving: the reads wait on the system bus
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(main, "gboolean OnTerminate(gpointer data) {"),
                         {"d->server->Stop();", "const bool systemStop = TerminationIsSystemStop();",
                          "d->tunnel->Stop(systemStop ? \"system_stop\" : \"daemon_shutdown\", "
                          "systemStop);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(main, "bool TerminationIsSystemStop() {"),
                         {"urnw::servicestop::ReadStopFacts(settings);",
                          "urnw::servicestop::InputsFor(facts);",
                          "urnet::serviceStopIsSystemStop(",
                          "inputs.stopRequested, inputs.systemShuttingDown, inputs.restarting, "
                          "inputs.updating);",
                          "urnw::servicestop::Describe(facts)", "return systemStop;"}));
  // the facts: the update marker, read once; then, only for this unit under
  // systemd, systemd's state, logind's and the unit's job
  const std::string facts = wiring::ReadCode("daemon/ServiceStopFacts.cpp");
  UR_EXPECT_TRUE(InOrder(
      wiring::FunctionBody(facts, "StopFacts ReadStopFacts(const ServiceStopSettings& settings) {"),
      {"::stat(kUpdateStopMarkerPath, &marker) == 0", "UpdateMarkerFresh(",
       "::unlink(kUpdateStopMarkerPath);", "restartcount::UnderSystemd(",
       "restartcount::UnitOfCgroup(", "if (!underSystemd || unit.empty()) return facts;",
       "g_bus_get_sync(G_BUS_TYPE_SYSTEM", "settings.query_timeout_millis",
       "\"org.freedesktop.systemd1.Manager\", \"SystemState\"",
       "\"org.freedesktop.login1.Manager\", \"PreparingForShutdown\"",
       "facts.unitJobType = ReadUnitJobType(bus, unit, timeoutMillis);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(facts, "std::string ReadUnitJobType("),
                         {"\"GetUnit\"", "\"org.freedesktop.systemd1.Unit\", \"Job\"",
                          "if (jobId != 0) {", "\"org.freedesktop.systemd1.Job\", \"JobType\""}));
  // every read on the bus is bounded by the settings' timeout
  UR_EXPECT_EQ(wiring::CountOf(facts, "g_dbus_connection_call_sync("),
               wiring::CountOf(facts, "timeoutMillis, nullptr, &error);"));
  // the daemon builds it, and main.cpp keeps to the asynchronous forms
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadRaw("../meson.build"),
                                  "'src/daemon/ServiceStopFacts.cpp',"));
  UR_EXPECT_FALSE(wiring::Contains(main, "g_dbus_connection_call_sync("));
  // no other stop of the tunnel at the SIGTERM
  UR_EXPECT_EQ(1u, wiring::CountOf(main, "d->tunnel->Stop("));
}

// The answer reaches the landing, and the system stop is kept until the user
// connects (RunStart, before anything else of the start) or signs out; a new
// daemon reads it back before the control socket serves.
UR_TEST(SystemStopWiring_TheLandingLiftsAndTheStopIsKeptUntilTheUserConnects) {
  const std::string host = wiring::ReadCode("daemon/TunnelHost.cpp");
  // read with its labels, which ReadCode blanks
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(wiring::ReadRaw("daemon/TunnelHost.cpp"), "void TunnelHost::Stop("),
      "StopInternalLocked(reason, /*disconnect=*/false, systemStop);"));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void TunnelHost::StopInternalLocked("),
                         {"if (!reason.empty()) {", "heldForReconnect_.store(false);",
                          "if (systemStop) {", "SetSystemStoppedLocked(true);",
                          "LandingForStop(killSwitchRequested_.load(), endsSessionOrFloor, systemStop)",
                          "ApplyFilterLocked(FilterState::Off, &ignored);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void TunnelHost::RunStart("),
                         {"std::scoped_lock lock(opMutex_);", "SetSystemStoppedLocked(false);",
                          "if (tunnel_ != nullptr) {"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "bool TunnelHost::Logout("),
                         {"StopInternalLocked(\"user\");", "killSwitchRequested_.store(false);",
                          "SetSystemStoppedLocked(false);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void TunnelHost::SetSystemStoppedLocked("),
                         {"status_.system_stopped = systemStopped;", "SystemStopPath();",
                          "O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC", "::unlink(path.c_str())"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void TunnelHost::RestoreSystemStop() {"),
                         {"::access(SystemStopPath().c_str(), F_OK) != 0", "status_.system_stopped = true;"}));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "std::string TunnelHost::SystemStopPath() const {"),
                                  "storageRoot_ + \"/\" + servicestop::kSystemStopFileName;"));
  // the orphaned hold is no system stop (HoldTrafficWiringTest.cpp reads its
  // landing with its labels); the abandoned connect hold follows a system stop
  // no start has ended (ConnectStartHoldTest.cpp reads its landing)
  UR_EXPECT_EQ(3u, wiring::CountOf(host, "LandingForStop("));
  const std::string main = wiring::ReadCode("daemon/main.cpp");
  UR_EXPECT_TRUE(InOrder(main, {"tunnel.RestoreStopRecord();", "tunnel.RestoreSystemStop();",
                                "if (!server.Start()) {"}));
  // the unconditional --revert (an uninstall's) forgets it, the unit's
  // --revert-unless-armed does not
  UR_EXPECT_TRUE(InOrder(main, {"urnw::NetFilter::SweepStaleState(preserveArmed)",
                                "if (!preserveArmed) {",
                                "::unlink((StateDir() + \"/\" + urnw::servicestop::kSystemStopFileName)"}));
  // the status carries it
  const std::string protocol = wiring::ReadCode("ControlProtocol.hpp");
  UR_EXPECT_TRUE(wiring::Contains(protocol, "j[\"system_stopped\"] = v.system_stopped;"));
  UR_EXPECT_TRUE(wiring::Contains(protocol, "detail::Get(j, \"system_stopped\", v.system_stopped);"));
}

// Every package script that stops the daemon for an update writes the marker
// first, at the path the daemon reads; a removal writes none (its own --revert
// lifts the floor).
UR_TEST(SystemStopWiring_AnUpdatesStopSaysSoFirst) {
  const std::string marker = "/run/urnetwork/stop-for-update";
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("daemon/ServiceStop.hpp"),
                                  "kUpdateStopMarkerPath = \"" + marker + "\";"));
  const std::string prerm = wiring::ReadRaw("../../packaging/deb/scripts/prerm");
  UR_EXPECT_TRUE(InOrder(prerm, {"upgrade|failed-upgrade)", ": > " + marker,
                                 "deb-systemd-invoke stop \"$UNIT\""}));
  UR_EXPECT_FALSE(InOrder(prerm, {"remove)", ": > " + marker}));
  UR_EXPECT_TRUE(InOrder(wiring::ReadRaw("../../packaging/arch/scripts/pre_upgrade"),
                         {": > " + marker, "systemctl stop \"${UNIT}\""}));
  UR_EXPECT_TRUE(InOrder(wiring::ReadRaw("../../packaging/tarball/install.sh"),
                         {"run touch " + marker, "run systemctl stop \"${UNIT}\""}));
  // an rpm upgrade restarts the unit (%systemd_postun_with_restart), a restart job
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadRaw("../../packaging/rpm/scripts/postun"),
                                  "try-restart"));
}

// The app: the last status that answered says whether a system stop holds, the
// connect page's pill stack shows the system stop notice by the sdk's rule in
// the kill switch notice's place and hides the kill switch's words (the sdk's
// stack rule for a host with no controller decides both), and a session the
// daemon ended for it is explained by that notice alone.
UR_TEST(SystemStopWiring_TheAppShowsTheSystemStopNotice) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string health = wiring::FunctionBody(window, "void MainWindow::ApplyDaemonHealth(");
  UR_EXPECT_TRUE(InOrder(health, {"daemonStatus_ = status;",
                                  "connectPage_->SetSystemStopped(status->system_stopped && "
                                  "!status->redacted);"}));
  UR_EXPECT_TRUE(InOrder(health, {"ApplyConnectReading(DaemonTunnelGoneReading());",
                                  "stopExplanationOwed_ = false;",
                                  "if (status->system_stopped) return;",
                                  "connectPage_->SetDaemonNotice(detail);"}));
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::SetSystemStopped("),
                         {"systemStopped_ = systemStopped;", "ApplyPillStack();"}));
  // the platform names the system stop's words: linux's name no platform
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::ApplyPillStack() {"),
                         {"state.Platform = urnet::SplitPlatformLinux;",
                          "state.ConnectionStatus = pillStackStatus_;",
                          "state.KillSwitch = host_.CurrentKillSwitch();",
                          "state.SystemStopped = systemStopped_;",
                          "urnet::connectPillStackFor(state)"}));
  // the stack's words for the sdk's keys: the words and what a screen reader says
  const std::string words = wiring::ReadRaw("ConnectPillStackPresentation.hpp");
  UR_EXPECT_TRUE(InOrder(words, {"{\"kill_switch_notice\", \"Kill switch is on\"},",
                                 "{\"system_stop_notice_outside_app\", \"VPN turned off outside the app\"},",
                                 "{\"system_stop_notice_outside_app_accessibility\",",
                                 "\"VPN turned off outside the app. Connect to turn it back on.\"},"}));
  const std::string keys = wiring::ReadRaw("../po/linux-keys.txt");
  UR_EXPECT_TRUE(wiring::Contains(keys, "\nsystem_stop_notice_outside_app\n"));
  UR_EXPECT_TRUE(wiring::Contains(keys, "\nsystem_stop_notice_outside_app_accessibility\n"));
}
