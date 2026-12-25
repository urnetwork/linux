// The call sites of the owner's rule (2026-12-16; connect/CODESTYLE.md
// "Connected apps hold traffic until a provider is available") in the daemon and
// the app. TunnelHost, the exit sampler and the GTK pages need glib, GTK and the
// SDK, so this reads their sources with the line comments blanked, so prose
// cannot satisfy a contract. The pure decisions run in HoldTrafficTest.cpp.
//
// A connected session with no provider sends nothing on the local route, on
// Linux, when both halves below hold:
//   1. the session's device has a destination before the first captured packet,
//      so the SDK never sends a packet it is handed through its LocalUserNat
//      (the route a device with no destination takes when routeLocal is on);
//   2. nothing the daemon does with a session that carries nothing tears down
//      its capture: only the user's Disconnect, a failed start or the daemon
//      dying ends it, and those keep the kill switch's existing landing.
// With a destination and the capture in place, the multi client holds every
// packet while no provider answers (sdk/device_local.go sendPacket); that half
// is the SDK's, pinned in its own tests.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

// The source with every // comment blanked; string literals are kept.
std::string ReadHoldSource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  std::string text = buffer.str();
  bool inString = false;
  for (size_t at = 0; at < text.size(); ++at) {
    const char c = text[at];
    if (inString) {
      if (c == '\\') {
        ++at;
      } else if (c == '"' || c == '\n') {
        inString = false;
      }
      continue;
    }
    if (c == '"') {
      inString = true;
    } else if (c == '/' && at + 1 < text.size() && text[at + 1] == '/') {
      while (at < text.size() && text[at] != '\n') text[at++] = ' ';
    }
  }
  return text;
}

std::string HoldBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool HoldHas(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

int HoldCount(const std::string& text, const std::string& needle) {
  int count = 0;
  for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1)) {
    ++count;
  }
  return count;
}

// Each needle occurs after the one before it.
bool HoldInOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

// The text from `from` up to the next `to` after it ("" when either is absent).
std::string HoldBetween(const std::string& text, const std::string& from, const std::string& to) {
  const size_t start = text.find(from);
  if (start == std::string::npos) return std::string();
  const size_t end = text.find(to, start + from.size());
  if (end == std::string::npos) return std::string();
  return text.substr(start, end - start);
}

}  // namespace

// ---- 1. the destination before the first captured packet -----------------------

// The bring-up sets routeLocal from the session's kill switch and the request's
// destination on the device, reads it back, and refuses to go on without one,
// all after the rpc is pinned and BEFORE step 5's tun and capture routes and
// step 6's IoLoop, which is what hands the device its first packet.
UR_TEST(HoldTrafficWiring_TheDestinationIsSetBeforeTheFirstCapturedPacket) {
  const std::string host = ReadHoldSource("daemon/TunnelHost.cpp");
  const std::string start = HoldBody(host, "void TunnelHost::RunStart(");
  UR_EXPECT_TRUE(!start.empty());
  UR_EXPECT_TRUE(HoldInOrder(
      start, {"device_->setRpcServer(", "device_->setRouteLocal(!killSwitchRequested_.load());",
              "session_destination::ForStart(config.connect_location_json)",
              "device_->setConnectLocationChecked(destination);", "ctl::kCodeDestinationFailed",
              "throw;", "if (!device_->getConnectLocation().has_value()) {",
              "PublishError(message, ctl::kCodeDestinationFailed);",
              "throw std::runtime_error(message);", "tunnel_ = Tunnel::Open(cfg, &tunError);",
              "ioLoop_ = urnet::newIoLoop(", "device_->setTunnelStarted(true);",
              "status_.tunnel_state = ctl::TunnelState::Up;"}));
  // one destination write, and nothing that clears it, in the bring-up
  UR_EXPECT_EQ(1, HoldCount(start, "setConnectLocationChecked("));
  UR_EXPECT_FALSE(HoldHas(start, "removeDestination"));
  // a failure there lands as every failed start does: the kill switch decides
  UR_EXPECT_TRUE(HoldInOrder(start, {"device_->setConnectLocationChecked(destination);",
                                     "} catch (const std::exception& e) {",
                                     "LandingForFailedStart(killSwitchRequested_.load(), "
                                     "entryHeld) == FilterState::Armed;"}));
}

// The start_tunnel verb carries the destination both ways, and both halves run
// the same validator on it before anything is built or sent.
UR_TEST(HoldTrafficWiring_TheVerbCarriesTheDestination) {
  const std::string protocol = ReadHoldSource("ControlProtocol.hpp");
  UR_EXPECT_TRUE(HoldInOrder(
      HoldBody(protocol, "inline void to_json(nlohmann::json& j, const StartTunnelRequest& v) {"),
      {"j[\"connect_location_json\"] = v.connect_location_json;"}));
  UR_EXPECT_TRUE(HoldInOrder(
      HoldBody(protocol, "inline void from_json(const nlohmann::json& j, StartTunnelRequest& v) {"),
      {"detail::Get(j, \"connect_location_json\", v.connect_location_json);"}));
  UR_EXPECT_TRUE(HoldInOrder(
      HoldBody(protocol, "inline std::optional<StartTunnelRejection> ValidateStartTunnelRequest("),
      {"session_destination::Invalid(req.connect_location_json)", "kCodeDestinationInvalid"}));
  const std::string client = ReadHoldSource("ControlClient.cpp");
  UR_EXPECT_TRUE(HoldInOrder(
      HoldBody(client, "ControlClient::StartTunnelOutcome ControlClient::StartTunnelEx("),
      {"req.connect_location_json = options.connect_location_json;",
       "ctl::ValidateStartTunnelRequest(req)", "ctl::Verb::StartTunnel"}));
  const std::string server = ReadHoldSource("daemon/ControlServer.cpp");
  UR_EXPECT_TRUE(HoldInOrder(HoldBody(server, "nlohmann::json ControlServer::HandleStartTunnel("),
                             {"ctl::ValidateStartTunnelRequest(req)", "tunnel_.Start(req)"}));
}

// The app sends the destination its connect is about to go to, read once
// before the start, and still connects to it after (the view controller's
// connect: its gesture, the saved selection, the provide mode). The rebuild
// after a stale device starts on best available, where its connect goes.
UR_TEST(HoldTrafficWiring_TheAppSendsWhereItsConnectGoes) {
  const std::string host = ReadHoldSource("SdkHost.cpp");
  const std::string queued = HoldBody(host, "bool SdkHost::StartAndConnect(");
  UR_EXPECT_TRUE(HoldInOrder(queued, {"target.selection ? SelectedLocation() : target.location;",
                                      "StartTunnel(reason, location, target.prompt);",
                                      "if (IsBestAvailableSelected(location)) {",
                                      "ConnectBestAvailableNow();", "ConnectNow(location);"}));
  const std::string start = HoldBody(host, "TunnelStartResult SdkHost::StartTunnelLocked(");
  UR_EXPECT_TRUE(HoldInOrder(start, {"options.connect_location_json = "
                                     "StartDestinationJsonLocked(destination);",
                                     "control_.StartTunnelEx(options)"}));
  const std::string json =
      HoldBody(host, "std::string SdkHost::StartDestinationJsonLocked(");
  UR_EXPECT_TRUE(HoldInOrder(json, {"localState_->getExcludedExitLocations()",
                                    "session_destination::ForSelection(target, excluded)",
                                    "nlohmann::json(destination).dump()"}));
  const std::string stale = HoldBody(host, "void SdkHost::ConnectBestAvailableNow() {");
  UR_EXPECT_TRUE(HoldHas(stale, "StartTunnelLocked(\"connect after a stale device\", std::nullopt)"));
}

// ---- 2. no teardown of the capture while connected ------------------------------

// A no-exit verdict holds: the only call it makes is the sampler's reconnect,
// and it returns before the one teardown left in the check, which is the sdk's
// silence (sdkWedged, the daemon's own restart). Nothing in the hold touches
// the machine: no revert, no filter, no stop, no tun.
UR_TEST(HoldTrafficWiring_ANoExitVerdictKeepsTheCapture) {
  const std::string host = ReadHoldSource("daemon/TunnelHost.cpp");
  const std::string check = HoldBody(host, "bool TunnelHost::CheckDeadTunnelLocked() {");
  UR_EXPECT_TRUE(!check.empty());
  UR_EXPECT_TRUE(HoldInOrder(
      check, {"deadTunnelWatch_.Tick(inputs)",
              "const watchdog::DeadTunnelAction action = watchdog::ActionFor(tick.verdict.reason);",
              "if (action == watchdog::DeadTunnelAction::None) return false;",
              "if (action == watchdog::DeadTunnelAction::HoldAndReconnect) {",
              "if (tick.reconnect) {", "exitSampler_.NoteReconnect();", "return false;",
              "StopUnsafeSessionLocked(watchdog::StopReasonOf(tick.verdict.reason)",
              "/*sdkWedged=*/tick.verdict.reason ==",
              "watchdog::DeadTunnelReason::SdkUnresponsive);", "return true;"}));
  // the whole hold branch, to its closing return
  const std::string hold =
      HoldBetween(check, "if (action == watchdog::DeadTunnelAction::HoldAndReconnect) {",
                  "\n    return false;\n  }\n");
  UR_EXPECT_TRUE(!hold.empty());
  UR_EXPECT_TRUE(HoldHas(hold, "exitSampler_.NoteReconnect();"));
  for (const char* teardown :
       {"StopUnsafeSessionLocked", "StopInternalLocked", "RevertSessionMachineLocked",
        "ApplyFilterLocked", "InstallFilterLocked", "tunnel_.reset", "ioLoop_", "device_->",
        "removeDestination", "RestartForWedgedSdkLocked"}) {
    UR_EXPECT_TRUE_MSG(teardown, !HoldHas(hold, teardown));
  }
  // one teardown in the whole check, and no filter change of its own
  UR_EXPECT_EQ(1, HoldCount(check, "StopUnsafeSessionLocked("));
  UR_EXPECT_FALSE(HoldHas(check, "ApplyFilterLocked("));
  UR_EXPECT_FALSE(HoldHas(check, "StopInternalLocked("));
  // the reconnect is the sampler's, never a call on the device from the reaper
  UR_EXPECT_FALSE(HoldHas(check, "device_->reconnect"));
  UR_EXPECT_FALSE(HoldHas(check, "urnet_device_reconnect"));
}

// The reconnect runs on the sampler's thread, through the C ABI and the
// binding's ConnectLocation, as the network kicks do: the device's own
// destination, rebuilt in place, and nothing else.
UR_TEST(HoldTrafficWiring_TheReconnectIsTheSamplers) {
  const std::string sampler = ReadHoldSource("daemon/ExitSampler.cpp");
  const std::string note = HoldBody(sampler, "void ExitSampler::NoteReconnect() {");
  UR_EXPECT_TRUE(HoldInOrder(note, {"std::scoped_lock lock(channel_->mutex);",
                                    "channel_->reconnect = true;", "channel_->wake.notify_all();"}));
  const std::string run = HoldBody(sampler, "void ExitSampler::Run(");
  UR_EXPECT_TRUE(HoldInOrder(
      run, {"channel->reconnect;", "reconnect = channel->reconnect;", "channel->reconnect = false;",
            "urnet_device_local_network_changed(channel->deviceHandle);", "if (reconnect) {",
            "urnet_device_get_connect_location(channel->deviceHandle)",
            "urnet::detail::parseJson<urnet::ConnectLocation>(",
            "urnet_device_reconnect(channel->deviceHandle, json.c_str());",
            "urnet_device_get_contract_status(channel->deviceHandle)"}));
  // the reconnect never clears the destination or touches the machine
  UR_EXPECT_FALSE(HoldHas(sampler, "remove_destination"));
  UR_EXPECT_FALSE(HoldHas(sampler, "set_connect_location"));
  UR_EXPECT_FALSE(HoldHas(sampler, "DeviceLocal"));
}

// ---- 3. restarts the service or the app begins by itself hold the traffic -----
// (owner decision 2026-12-16, added to connect/CODESTYLE.md: "Restarts the app
// starts on its own keep traffic held"). Until then every protective teardown,
// the io loop's death and the app's own stops landed by the kill switch, which
// with it off sent the user's traffic to the ordinary route while they were
// connected.

// Every teardown the daemon begins by itself lands the hold: the storm guard,
// the egress witness, DNS repair and the sdk's silence (all StopUnsafeSessionLocked),
// and the io loop ending. The hold puts the armed floor in before the routes go,
// and never reads the kill switch for the landing.
UR_TEST(HoldTrafficWiring_SelfInitiatedTeardownsHoldTheTraffic) {
  const std::string host = ReadHoldSource("daemon/TunnelHost.cpp");
  const std::string land = HoldBody(host, "bool TunnelHost::LandHeldLocked(");
  UR_EXPECT_TRUE(HoldInOrder(land, {"heldForReconnect_.store(true);",
                                    "ApplyFilterLocked(FilterState::Armed, filterError);",
                                    "RevertSessionMachineLocked();"}));
  const std::string unsafe = HoldBody(host, "void TunnelHost::StopUnsafeSessionLocked(");
  UR_EXPECT_TRUE(HoldInOrder(unsafe, {"LandHeldLocked(&filterError)",
                                      "StopInternalLocked(std::string());"}));
  UR_EXPECT_FALSE(HoldHas(unsafe, "FilterState::Off"));
  UR_EXPECT_FALSE(HoldHas(unsafe, "wantKillSwitch"));
  // the guards that call it, and nothing that lifts in their stead
  for (const char* guard :
       {"bool TunnelHost::CheckTunnelStormLocked() {", "bool TunnelHost::CheckEgressWitnessLocked() {",
        "void TunnelHost::MaintainDnsLocked() {"}) {
    const std::string body = HoldBody(host, guard);
    UR_EXPECT_TRUE_MSG(guard, HoldHas(body, "StopUnsafeSessionLocked("));
    UR_EXPECT_TRUE_MSG(guard, !HoldHas(body, "StopInternalLocked(\""));
  }
  const std::string reap = HoldBody(host, "void TunnelHost::Reap() {");
  const std::string died = HoldBetween(reap, "if (died) {", "status_.stop_reason = \"io_loop\";");
  UR_EXPECT_TRUE(HoldInOrder(died, {"LandHeldLocked(&error)", "StopInternalLocked(std::string());"}));
  UR_EXPECT_FALSE(HoldHas(died, "FilterState::Off"));
}

// The floor decision reads the hold beside the kill switch, so an Armed landing
// stays Armed and the reconnect's Connecting carries the floor; the up edge
// ends the hold before the Connected apply, so the Connected floor stays the
// kill switch's.
UR_TEST(HoldTrafficWiring_TheFloorCarriesTheHoldThroughTheReconnect) {
  const std::string host = ReadHoldSource("daemon/TunnelHost.cpp");
  UR_EXPECT_TRUE(HoldHas(HoldBody(host, "bool TunnelHost::ApplyFilterLocked("),
                         "killSwitchRequested_.load() || heldForReconnect_.load()"));
  const std::string start = HoldBody(host, "void TunnelHost::RunStart(");
  UR_EXPECT_TRUE(HoldInOrder(
      start, {"if (tunnel_ != nullptr) {", "LandHeldLocked(&holdError)",
              "const bool entryHeld = heldForReconnect_.load();", "StopInternalLocked(std::string());",
              "ApplyFilterLocked(FilterState::Connecting, &filterError)",
              "heldForReconnect_.store(false);",
              "ApplyFilterLocked(FilterState::Connected, &filterError)",
              "status_.tunnel_state = ctl::TunnelState::Up;", "} catch (const std::exception& e) {",
              "LandingForFailedStart(killSwitchRequested_.load(), entryHeld) == "
              "FilterState::Armed;",
              "if (entryHeld) {", "heldForReconnect_.store(true);",
              "ApplyFilterLocked(FilterState::Armed, &filterError)"}));
  // the pure rule it rides on: since 2026-12-18 every Connecting the kernel can
  // floor is floored (capture starts at Connect), and a reconnect from Armed
  // keeps asking for the floor it had where it cannot
  const std::string ruleset = ReadHoldSource("NftRuleset.cpp");
  UR_EXPECT_TRUE(HoldHas(HoldBody(ruleset, "bool FloorForTransition("),
                         "return cgroupMatch || (killSwitchRequested && previous == "
                         "FilterState::Armed);"));
}

// The hold outlives the daemon's own restart over a wedged sdk, and not a
// crash: only the kill switch's floor writes the marker a crash keeps, the
// restart marks the held floor itself and says so in its record, and the next
// daemon publishes the hold only when the sweep kept that floor.
UR_TEST(HoldTrafficWiring_TheHoldSurvivesTheDaemonsRestartNotACrash) {
  const std::string host = ReadHoldSource("daemon/TunnelHost.cpp");
  UR_EXPECT_TRUE(HoldHas(HoldBody(host, "FilterConfig TunnelHost::FilterConfigForLocked("),
                         "cfg.floor_survives_crash = killSwitchRequested_.load();"));
  const std::string tunnel = ReadHoldSource("Tunnel.cpp");
  UR_EXPECT_TRUE(HoldHas(tunnel, "SetArmedMarker(cfg.floor && cfg.floor_survives_crash);"));
  UR_EXPECT_FALSE(HoldHas(tunnel, "SetArmedMarker(cfg.floor);"));
  const std::string restart = HoldBody(host, "void TunnelHost::RestartForWedgedSdkLocked(");
  UR_EXPECT_TRUE(HoldInOrder(restart, {"record.held = heldForReconnect_.load() && "
                                       "filter_.floorInstalled();",
                                       "if (record.held) NetFilter::MarkFloorForRestart();",
                                       "WriteStopRecord(record, &writeError)", "::_exit("}));
  const std::string restore = HoldBody(host, "void TunnelHost::RestoreStopRecord() {");
  UR_EXPECT_TRUE(HoldInOrder(restore, {"if (record->held) {", "held = filter_.floorInstalled();",
                                       "heldForReconnect_.store(held);"}));
  // the crash path keeps reading only the marker, as before
  const std::string main = ReadHoldSource("daemon/main.cpp");
  UR_EXPECT_TRUE(HoldInOrder(main, {"urnw::NetFilter::SweepStaleState(/*preserveArmed=*/true)",
                                    "if (sweptArmedFloor) tunnel.AdoptArmedFloor();",
                                    "tunnel.RestoreStopRecord();"}));
}

// Only the user's stops end a hold and follow the kill switch: a stop with a
// reason (Disconnect, Quit, a sign-out, the daemon's shutdown) clears it and
// lifts; the kill switch's toggle does not lift a held floor; the app's own
// restart is a held stop, and another user's stop is a plain one.
UR_TEST(HoldTrafficWiring_OnlyTheUsersStopsEndTheHold) {
  const std::string host = ReadHoldSource("daemon/TunnelHost.cpp");
  UR_EXPECT_TRUE(HoldInOrder(HoldBody(host, "void TunnelHost::StopInternalLocked("),
                             {"if (!reason.empty()) {", "heldForReconnect_.store(false);",
                              "ApplyFilterLocked(FilterState::Off, &ignored);"}));
  UR_EXPECT_TRUE(HoldInOrder(HoldBody(host, "bool TunnelHost::SetKillSwitch("),
                             {"if (!up && heldForReconnect_.load()) return "
                              "ApplyFilterLocked(FilterState::Armed, error);",
                              "if (!enabled) {"}));
  const std::string hold = HoldBody(host, "void TunnelHost::Hold(const std::string& reason) {");
  UR_EXPECT_TRUE(HoldInOrder(hold, {"JoinWorker();", "if (tunnel_ == nullptr) return;",
                                    "LandHeldLocked(&filterError)",
                                    "StopInternalLocked(std::string());",
                                    "status_.stop_reason = reason;"}));
  UR_EXPECT_FALSE(HoldHas(hold, "FilterState::Off"));
  const std::string server = ReadHoldSource("daemon/ControlServer.cpp");
  UR_EXPECT_TRUE(HoldInOrder(server, {"!crossUid && request.is_object() && "
                                      "request.get<ctl::StopTunnelRequest>().hold;",
                                      "tunnel_.Hold(ctl::kStopReasonAppRestart);",
                                      "tunnel_.Disconnect();", "tunnel_.Stop(\"user\");"}));
  // a failed first start from a clean machine still lands by the kill switch
  UR_EXPECT_TRUE(HoldHas(HoldBody(host, "void TunnelHost::RunStart("),
                         "ApplyFilterLocked(FilterState::Off, &filterError)"));
}

// The opt-in orphan timeout ($URNETWORK_ORPHAN_TIMEOUT_SECONDS) stands for the
// app having gone away, so it follows the kill switch: it is a stop with a
// reason, which lands by LandingForStop (armed with the switch on, the table
// removed with it off), with no hold. It used to lift whatever the switch said.
UR_TEST(HoldTrafficWiring_TheOrphanTimeoutFollowsTheKillSwitch) {
  const std::string host = ReadHoldSource("daemon/TunnelHost.cpp");
  const std::string reap = HoldBody(host, "void TunnelHost::Reap() {");
  const size_t at = reap.find("no control client has owned this tunnel");
  UR_EXPECT_TRUE(at != std::string::npos);
  const std::string orphan = at == std::string::npos ? std::string() : reap.substr(at);
  UR_EXPECT_TRUE(HoldInOrder(orphan, {"ownerLostMonotonicSeconds_ = 0;",
                                      "StopInternalLocked(\"orphaned\");"}));
  UR_EXPECT_FALSE(HoldHas(orphan, "LandHeldLocked("));
  // still opt-in: off unless the environment sets it
  const std::string main = ReadHoldSource("daemon/main.cpp");
  UR_EXPECT_TRUE(HoldHas(main, "std::getenv(\"URNETWORK_ORPHAN_TIMEOUT_SECONDS\")"));
  UR_EXPECT_TRUE(HoldHas(ReadHoldSource("daemon/TunnelHost.hpp"),
                         "std::atomic<int> orphanTimeoutSeconds_{0};"));
}

// The app losing its link to the service never stops the session: a bind that
// never agreed is re-established (a fresh start the daemon holds through), and
// a bind failure leaves the session carrying. The app's own restarts are held
// stops, and Retry is a held restart, not a Disconnect.
UR_TEST(HoldTrafficWiring_TheAppKeepsTheSessionWhenItsLinkIsLost) {
  const std::string host = ReadHoldSource("SdkHost.cpp");
  const std::string deadline = HoldBody(host, "void SdkHost::OnRpcBindDeadline() {");
  UR_EXPECT_TRUE(!deadline.empty());
  UR_EXPECT_FALSE(HoldHas(deadline, "control_.StopTunnel("));
  UR_EXPECT_TRUE(HoldInOrder(deadline, {"TeardownDeviceLocked();", "ForgetRpcSession();",
                                        "rpcRebinds_.load() >= kMaxRpcRebinds",
                                        "StartTunnel(\"re-establish the service link\", location, "
                                        "ctl::Prompt::Never)",
                                        "ConnectNow(location);"}));
  const std::string bind = HoldBody(host, "TunnelStartResult SdkHost::BindRemoteDeviceLocked(");
  const std::string failed =
      HoldBetween(bind, "} catch (const std::exception& e) {", "return TunnelStartResult::Failed;");
  UR_EXPECT_TRUE(!failed.empty());
  UR_EXPECT_FALSE(HoldHas(failed, "StopTunnel("));
  // held stops for the app's own restarts
  UR_EXPECT_EQ(3, HoldCount(host, "control_.StopTunnel(nullptr, /*disconnect=*/false, /*hold=*/true);"));
  UR_EXPECT_TRUE(HoldHas(HoldBody(host, "void SdkHost::RestartHeld() {"),
                         "control_.StopTunnel(nullptr, /*disconnect=*/false, /*hold=*/true);"));
  const std::string client = ReadHoldSource("ControlClient.cpp");
  UR_EXPECT_TRUE(HoldHas(client, "StopTunnelLocked(&stopError, /*disconnect=*/false, /*hold=*/true)"));
  const std::string window = ReadHoldSource("MainWindow.cpp");
  const std::string retry = HoldBody(window, "void MainWindow::RetryConnect() {");
  UR_EXPECT_TRUE(HoldInOrder(retry, {"host_.RestartHeld();", "StartTunnelUi(\"retry\""}));
  UR_EXPECT_FALSE(HoldHas(retry, "host_.Disconnect()"));
  // the user's Disconnect and Quit stay plain stops, which follow the kill switch
  UR_EXPECT_TRUE(HoldHas(HoldBody(host, "void SdkHost::DisconnectNow() {"),
                         "control_.StopTunnel(nullptr, /*disconnect=*/true);"));
  UR_EXPECT_TRUE(HoldHas(HoldBody(host, "void SdkHost::Shutdown() {"), "control_.StopTunnel();"));
}

// The app reconnects a session the service holds, paced, keeps its Disconnect
// (the tap reads connecting while the hold lasts), and the user's Disconnect
// ends it.
UR_TEST(HoldTrafficWiring_TheAppReconnectsAHeldSession) {
  const std::string window = ReadHoldSource("MainWindow.cpp");
  const std::string poll = HoldBody(window, "void MainWindow::ApplyDaemonHealth(");
  UR_EXPECT_TRUE(HoldInOrder(
      poll, {"if (status && ApplyHeldSession(*status)) return;",
             "heldByService_ && status && !status->held_for_reconnect",
             "heldReconnect_.Reset();", "if (!connected_) {"}));
  const std::string held =
      HoldBody(window, "bool MainWindow::ApplyHeldSession(const ctl::StatusReply& status) {");
  UR_EXPECT_TRUE(HoldInOrder(
      held, {"!status.held_for_reconnect || status.redacted || !host_.IsLoggedIn()",
             "return false;", "heldByService_ = true;", "\"conn_traffic_blocked\",",
             "failsafe_notice::ReconnectsHeldSession(status) && !host_.CommandsBusy() &&",
             "heldReconnect_.Due(nowMillis)", "heldReconnect_.Attempted(nowMillis);",
             "StartTunnelUi(\"reconnect a held connection\"",
             "NoteTap(connect_tap::Pending::Connect);", "return true;"}));
  UR_EXPECT_TRUE(HoldHas(HoldBody(window, "void MainWindow::OnTapSettled("),
                         "if (!balanceCheckPending_ && !heldByService_) "
                         "NoteTap(connect_tap::Pending::None);"));
  UR_EXPECT_TRUE(HoldInOrder(HoldBody(window, "void MainWindow::ToggleConnect(bool disconnect) {"),
                             {"if (disconnect) {", "heldByService_ = false;",
                              "heldReconnect_.Reset();",
                              "NoteTap(connect_tap::Pending::Disconnect);",
                              "host_.Disconnect();"}));
}

// ---- 4. lockdown (owner decisions 2026-12-16, third round) -----------------------
// With the kill switch on, the user's Disconnect or Quit and a clean stop or
// restart of the daemon keep the armed floor. It goes only by the switch turned
// off, a Connect, a sign-out, an uninstall or an explicit revert, and every one
// of those is pinned here, so nobody is left offline with no way back.

// The stops with a reason land by LandingForStop: Armed with the switch on and a
// session or floor to end, Off otherwise. A clean shutdown is such a stop, and
// the armed floor it leaves survives the process and the unit's stop hook.
UR_TEST(HoldTrafficWiring_LockdownKeepsTheFloorAcrossStopsAndRestarts) {
  const std::string host = ReadHoldSource("daemon/TunnelHost.cpp");
  const std::string stop = HoldBody(host, "void TunnelHost::StopInternalLocked(");
  UR_EXPECT_TRUE(HoldInOrder(
      stop, {"const bool endsSessionOrFloor = device_.has_value() || tunnel_ != nullptr ||",
             "RevertSessionMachineLocked();", "if (!reason.empty()) {",
             "heldForReconnect_.store(false);",
             "if (LandingForStop(killSwitchRequested_.load(), endsSessionOrFloor, systemStop) ==",
             "FilterState::Armed) {",
             "ApplyFilterLocked(FilterState::Armed, &ignored)",
             "ApplyFilterLocked(FilterState::Off, &ignored);", "device_->setTunnelStarted(false);"}));
  // the clean shutdown is a stop with a reason
  const std::string main = ReadHoldSource("daemon/main.cpp");
  UR_EXPECT_TRUE(HoldHas(HoldBody(main, "gboolean OnTerminate(gpointer data) {"),
                         "d->tunnel->Stop(systemStop ? \"system_stop\" : \"daemon_shutdown\", "
                         "systemStop);"));
  UR_EXPECT_TRUE(HoldHas(HoldBody(host, "TunnelHost::~TunnelHost() {"), "Stop(\"daemon_shutdown\");"));
  // the kill switch's armed floor outlives the process, a hold's does not
  const std::string tunnel = ReadHoldSource("Tunnel.cpp");
  const std::string dtor = HoldBody(tunnel, "NetFilter::~NetFilter() {");
  UR_EXPECT_TRUE(HoldInOrder(dtor, {"if (state_ == FilterState::Off) return;",
                                    "state_ == FilterState::Armed && floor_ && "
                                    "applied_.floor_survives_crash",
                                    "return;", "Remove(&error)"}));
  // and the unit's stop hook and the next daemon keep it
  std::ifstream unit(std::string(UR_SRC_DIR) + "/../packaging/urnetworkd.service");
  std::stringstream unitText;
  unitText << unit.rdbuf();
  UR_EXPECT_TRUE(HoldHas(unitText.str(),
                         "ExecStopPost=-/usr/lib/urnetwork/urnetworkd --revert-unless-armed"));
  UR_EXPECT_TRUE(HoldInOrder(main, {"const bool preserveArmed = (arg == \"--revert-unless-armed\");",
                                    "urnw::NetFilter::SweepStaleState(/*preserveArmed=*/true)",
                                    "if (sweptArmedFloor) tunnel.AdoptArmedFloor();"}));
  UR_EXPECT_TRUE(HoldHas(HoldBody(host, "void TunnelHost::AdoptArmedFloor() {"),
                         "killSwitchRequested_.store(true);"));
}

// Every way out of lockdown.
UR_TEST(HoldTrafficWiring_EveryWayOutOfLockdownWorks) {
  const std::string host = ReadHoldSource("daemon/TunnelHost.cpp");
  // 1. the switch turned off, with no tunnel and no hold: the table goes
  const std::string kill = HoldBody(host, "bool TunnelHost::SetKillSwitch(");
  UR_EXPECT_TRUE(HoldInOrder(kill, {"killSwitchRequested_.store(enabled);", "if (!enabled) {",
                                    "if (up) return ApplyFilterLocked(FilterState::Connected, error);",
                                    "ApplyFilterLocked(FilterState::Off, &ignored);"}));
  // 2. a Connect: the start from Armed carries the floor into Connecting and
  //    hands the machine to the tunnel at Connected
  const std::string start = HoldBody(host, "void TunnelHost::RunStart(");
  UR_EXPECT_TRUE(HoldInOrder(start, {"ApplyFilterLocked(FilterState::Connecting, &filterError)",
                                     "ApplyFilterLocked(FilterState::Connected, &filterError)"}));
  // 3. a sign-out: the account's switch is forgotten, and its floor with it
  UR_EXPECT_TRUE(HoldInOrder(HoldBody(host, "bool TunnelHost::Logout("),
                             {"StopInternalLocked(\"user\");", "killSwitchRequested_.store(false);",
                              "if (filter_.state() != FilterState::Off) {",
                              "ApplyFilterLocked(FilterState::Off, &ignored);"}));
  // 4. an uninstall, on every package's removal (never its upgrade), while the
  //    binary that lifts it still exists
  const auto script = [](const char* relative) {
    std::ifstream in(std::string(UR_SRC_DIR) + "/../../packaging/" + relative);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
  };
  const std::string prerm = script("deb/scripts/prerm");
  UR_EXPECT_TRUE(HoldInOrder(prerm, {"stop \"$UNIT\"", "case \"$1\" in", "remove)",
                                     "/usr/lib/urnetwork/urnetworkd --revert"}));
  // an upgrade's only branch says the stop is an update's (owner decision
  // 2026-12-18; SystemStopWiringTest.cpp), before the stop, and reverts nothing
  UR_EXPECT_EQ(1, HoldCount(prerm, "upgrade)"));
  UR_EXPECT_TRUE(HoldInOrder(prerm, {"upgrade|failed-upgrade)", ";;", "stop \"$UNIT\"",
                                     "remove)", "--revert"}));
  UR_EXPECT_FALSE(HoldHas(HoldBetween(prerm, "upgrade|failed-upgrade)", ";;"), "--revert"));
  UR_EXPECT_TRUE(HoldInOrder(script("rpm/scripts/preun"),
                             {"if [ \"${1:-0}\" -eq 0 ]; then", "disable --now",
                              "/usr/lib/urnetwork/urnetworkd --revert"}));
  UR_EXPECT_TRUE(HoldInOrder(script("arch/scripts/pre_remove"),
                             {"disable --now \"${UNIT}\"", "/usr/lib/urnetwork/urnetworkd --revert"}));
  UR_EXPECT_TRUE(HoldHas(script("tarball/uninstall.sh"), "\"${LIB_DIR}/urnetworkd\" --revert"));
  // 5. an explicit revert: the unconditional sweep
  const std::string main = ReadHoldSource("daemon/main.cpp");
  UR_EXPECT_TRUE(HoldInOrder(main, {"if (arg == \"--revert\" || arg == \"--revert-unless-armed\") {",
                                    "const bool preserveArmed = (arg == \"--revert-unless-armed\");",
                                    "urnw::NetFilter::SweepStaleState(preserveArmed)"}));
  // 6. the app's ways: the tray's "turn the kill switch off" with no tunnel,
  //    and the window's Connect
  const std::string window = ReadHoldSource("MainWindow.cpp");
  UR_EXPECT_TRUE(HoldInOrder(HoldBody(window, "void MainWindow::LiftKillSwitch() {"),
                             {"if (connected_ || !trayRecovery_.liftKillSwitch) return;",
                              "host_.SetKillSwitch(false);"}));
}

// ---- 5. owner decisions 2026-12-16, fourth round ----------------------------------

// The orphaned hold: the reaper releases a hold no app has tried for
// held_orphan_seconds, by the kill switch, as a quit; the window starts at the
// landing and again at every try, and at the restart's republished hold.
UR_TEST(HoldTrafficWiring_TheReaperReleasesAnOrphanedHoldByTheKillSwitch) {
  const std::string host = ReadHoldSource("daemon/TunnelHost.cpp");
  const std::string reap = HoldBody(host, "void TunnelHost::Reap() {");
  UR_EXPECT_TRUE(HoldInOrder(
      reap, {"if (busy_.load()) return;", "if (CheckDeadTunnelLocked()) return;",
             "heldForReconnect_.load() && tunnel_ == nullptr &&",
             "HoldOrphaned(settings_, heldSinceMillis_, MonotonicMillis())",
             "heldForReconnect_.store(false);", "heldSinceMillis_ = 0;",
             "LandingForStop(killSwitchRequested_.load(),",
             "/*endsSessionOrFloor=*/true, /*systemStop=*/false);",
             "ApplyFilterLocked(landing, &error)"}));
  UR_EXPECT_TRUE(HoldInOrder(HoldBody(host, "bool TunnelHost::LandHeldLocked("),
                             {"heldForReconnect_.store(true);",
                              "heldSinceMillis_ = MonotonicMillis();"}));
  UR_EXPECT_TRUE(HoldInOrder(HoldBody(host, "void TunnelHost::RunStart("),
                             {"if (entryHeld) {", "heldForReconnect_.store(true);",
                              "heldSinceMillis_ = MonotonicMillis();"}));
  UR_EXPECT_TRUE(HoldHas(HoldBody(host, "void TunnelHost::RestoreStopRecord() {"),
                         "heldSinceMillis_ = held ? MonotonicMillis() : 0;"));
  const std::string settings = ReadHoldSource("daemon/HostSettings.hpp");
  UR_EXPECT_TRUE(HoldHas(settings, "unsigned held_orphan_seconds = 120;"));
}

// Providing keeps working under lockdown: the daemon starts the provider-only
// device under the armed floor (refusing only while a held session waits for its
// reconnect), marks its sockets before it is built, and changes nothing of the
// floor; the app no longer holds its start back under the floor.
UR_TEST(HoldTrafficWiring_ProvidingKeepsWorkingUnderLockdown) {
  const std::string host = ReadHoldSource("daemon/TunnelHost.cpp");
  const std::string provider =
      HoldBody(host, "TunnelHost::ProviderStartResult TunnelHost::StartProvider(");
  UR_EXPECT_TRUE(!provider.empty());
  UR_EXPECT_FALSE(HoldHas(provider, "filter_.state() == FilterState::Armed"));
  UR_EXPECT_TRUE(HoldInOrder(provider, {"if (heldForReconnect_.load()) {",
                                        "ctl::kCodeKillSwitchArmed",
                                        "egressMarker_.Attach(cgroup_, kEgressMark, &markerError)",
                                        "providerDevice_ = NewDeviceLocked("}));
  UR_EXPECT_FALSE(HoldHas(provider, "ApplyFilterLocked("));
  UR_EXPECT_FALSE(HoldHas(provider, "InstallFilterLocked("));
  const std::string lifecycle = ReadHoldSource("ProvideLifecycle.hpp");
  UR_EXPECT_FALSE(HoldHas(lifecycle, "if (facts.killSwitchArmed) return DisconnectedStep::None;"));
  UR_EXPECT_FALSE(HoldHas(lifecycle, "!facts.firewallInForce"));
}

// ---- what the app is told -------------------------------------------------------

// The daemon publishes the countdown to the one stop left and the wait, on
// every tick, and a new bring-up and every teardown clear the wait.
UR_TEST(HoldTrafficWiring_TheDaemonPublishesTheWait) {
  const std::string host = ReadHoldSource("daemon/TunnelHost.cpp");
  const std::string check = HoldBody(host, "bool TunnelHost::CheckDeadTunnelLocked() {");
  UR_EXPECT_TRUE(HoldInOrder(check, {"deadTunnelWatch_.Tick(inputs)",
                                     "std::scoped_lock lock(statusMutex_);",
                                     "status_.failsafe_armed = tick.verdict.stopArmed;",
                                     "status_.waiting_for_provider = tick.waitingForProvider;",
                                     "watchdog::ActionFor(tick.verdict.reason)"}));
  UR_EXPECT_FALSE(HoldHas(check, "status_.failsafe_armed = tick.verdict.armed;"));
  UR_EXPECT_TRUE(HoldHas(HoldBody(host, "ctl::StatusReply TunnelHost::Start("),
                         "status_.waiting_for_provider = false;"));
  UR_EXPECT_TRUE(HoldHas(HoldBody(host, "void TunnelHost::StopInternalLocked("),
                         "status_.waiting_for_provider = false;"));
}

// The health poll relays it on every status, clears it with no session, and
// the connect page shows the held line for it.
UR_TEST(HoldTrafficWiring_TheAppShowsTheWait) {
  const std::string window = ReadHoldSource("MainWindow.cpp");
  const std::string poll = HoldBody(window, "void MainWindow::ApplyDaemonHealth(");
  UR_EXPECT_TRUE(HoldInOrder(poll, {"if (!connected_) {", "connectPage_->SetProviderWait(false);",
                                    "return;", "if (!status) return;",
                                    "failsafe_notice::ShowsProviderWait("
                                    "status->waiting_for_provider, status->tunnel_state)"}));
  const std::string page = ReadHoldSource("ConnectPage.cpp");
  const std::string status = HoldBody(page, "void ConnectPage::ApplyConnectStatus() {");
  UR_EXPECT_TRUE(HoldInOrder(status, {"if (health::TrafficHeld(view, signals, providerWait_)) {",
                                      "health::HeldLineFor(", "T_(line.key, line.english)"}));
  const std::string set = HoldBody(page, "void ConnectPage::SetProviderWait(bool waiting) {");
  UR_EXPECT_TRUE(HoldInOrder(set, {"providerWait_ = waiting;", "ApplyConnectStatus();"}));
}

// A held session stays its owner's (security inbox 122 sweep). stop_tunnel with
// hold clears the owning connection (the app is restarting) and keeps the
// owner's uid; only a stop that ends the session clears it. And the predicate
// that gates another uid counts the hold (ctl::HoldsSessionForOwner, run in
// ControlProtocolTest.cpp), so another user at the seat needs the take-over
// action to start, stop, log out or lift the floor of a held session.
UR_TEST(HoldTrafficWiring_AHeldSessionKeepsItsOwner) {
  const std::string server = ReadHoldSource("daemon/ControlServer.cpp");
  const size_t start = server.find("case ctl::Verb::StopTunnel: {");
  const size_t end = server.find("case ctl::Verb::Logout: {", start);
  UR_EXPECT_TRUE(start != std::string::npos && end != std::string::npos);
  const std::string stop = server.substr(start, end - start);
  UR_EXPECT_TRUE(HoldInOrder(stop, {"tunnel_.Hold(ctl::kStopReasonAppRestart);",
                                    "if (!hold) {", "tunnelOwnerUid_ = -1;",
                                    "tunnel_.SetOwnerUid(-1);"}));
  // the only clearing of the uid in the stop is behind the hold check
  UR_EXPECT_TRUE(HoldCount(stop, "tunnelOwnerUid_ = -1;") == 1);
  UR_EXPECT_TRUE(HoldInOrder(stop, {"if (!hold) {", "tunnelOwnerUid_ = -1;"}));
  const std::string owned = HoldBody(server, "bool ControlServer::TunnelOwnedByOtherUid(");
  UR_EXPECT_TRUE(HoldHas(owned, "return ctl::HoldsSessionForOwner(status);"));
  const std::string protocol = ReadHoldSource("ControlProtocol.hpp");
  UR_EXPECT_TRUE(HoldHas(HoldBody(protocol, "inline bool HoldsSessionForOwner("),
                         "status.held_for_reconnect"));
}
