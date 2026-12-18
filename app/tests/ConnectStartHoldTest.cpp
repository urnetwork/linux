// The user's traffic is held from the moment they press Connect (owner rule
// 2026-12-16, connect/CODESTYLE.md "Connected apps hold traffic until a provider
// is available": "Capture starts at Connect, not at the first working
// provider"; Linux fixed 2026-12-18, owner "Fix all closable"). Two gaps closed:
//   1. a connect from Off (the kill switch off, or on after a reboot or turned
//      on while disconnected) was floorless, so its IPv4 left in the clear for
//      the 0.3-1 s its capture routes took (FloorForTransition);
//   2. the app's start gate reads a stale balance for up to 5 s before it
//      starts anything, showing Connecting, and nothing held the traffic
//      meanwhile (hold_connect: TunnelHost::HoldConnect, SdkHost::HoldForStartGate).
// And the CODESTYLE table's "the user's Connect fails before a tunnel comes
// up": blocked with the kill switch on, which a failed connect from Off did not
// do (LandingForFailedStart).
//
// The pure decisions and the ruleset run here; the per-packet verdicts of the
// floored Connecting, both switch states, are LocalRoutesMatrixTest.cpp's
// modes. The daemon and GTK call sites need glib, GTK and the SDK, so they are
// read from their sources with the line comments blanked.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ControlClient.hpp"
#include "ControlProtocol.hpp"
#include "NftRuleset.hpp"
#include "Tunnel.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace ctl = urnw::ctl;
using urnw::FilterConfig;
using urnw::FilterState;

namespace {

// The FilterConfig TunnelHost::FilterConfigForLocked builds for a Connecting with
// no tun yet (a bring-up before step 5, or the connect hold), on a host with the
// socket-cgroup match and systemd-resolved.
FilterConfig ConnectingConfig(FilterState previous, bool killSwitch) {
  FilterConfig cfg;
  cfg.state = FilterState::Connecting;
  cfg.floor = urnw::FloorForTransition(previous, FilterState::Connecting, killSwitch,
                                       /*cgroupMatch=*/true);
  cfg.floor_survives_crash = killSwitch;
  cfg.tun_name = "urnet0";
  cfg.cgroup.valid = true;
  cfg.cgroup.path = "system.slice/urnetworkd.service";
  cfg.cgroup.level = 2;
  cfg.socket_mark_proven = true;
  cfg.cgroup_socket_match_supported = true;
  cfg.block_offtunnel_dns = false;
  if (cfg.floor) {
    urnw::CgroupRef resolved;
    resolved.valid = true;
    resolved.path = "system.slice/systemd-resolved.service";
    resolved.level = 2;
    cfg.dns_helper_cgroups = {resolved};
    cfg.permit_smtp = !killSwitch;
  }
  return cfg;
}

std::string ChainText(const std::string& ruleset, const std::string& name) {
  const size_t start = ruleset.find("chain " + name + " {");
  if (start == std::string::npos) return std::string();
  const size_t end = ruleset.find("\n\t}", start);
  return ruleset.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool Has(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

bool Before(const std::string& text, const std::string& first, const std::string& second) {
  const size_t a = text.find(first);
  const size_t b = text.find(second);
  return a != std::string::npos && b != std::string::npos && a < b;
}

// The source with every // comment blanked; string literals and /* */ kept.
std::string ReadSource(const std::string& relative) {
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

// The body of the function whose definition starts with `signature`, up to the
// first line that is a lone closing brace.
std::string Body(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

// The text from `from` up to the next `to` after it ("" when either is absent).
std::string Between(const std::string& text, const std::string& from, const std::string& to) {
  const size_t start = text.find(from);
  if (start == std::string::npos) return std::string();
  const size_t end = text.find(to, start + from.size());
  if (end == std::string::npos) return std::string();
  return text.substr(start, end - start);
}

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

// ---- 1. every connect is floored --------------------------------------------

// Connecting carries the floor from every state, kill switch on or off, where the
// kernel can exempt the daemon (the socket-cgroup match). Without the match a
// first connect stays floorless, as before, rather than refused; a reconnect
// from Armed with the switch on keeps asking for the floor it had.
UR_TEST(ConnectStartHold_ConnectingIsFlooredFromEveryStateWithTheSwitchOnOrOff) {
  for (const FilterState previous :
       {FilterState::Off, FilterState::Armed, FilterState::Connecting, FilterState::Connected}) {
    for (const bool killSwitch : {false, true}) {
      UR_EXPECT_TRUE_MSG(urnw::ToString(previous),
                         urnw::FloorForTransition(previous, FilterState::Connecting, killSwitch,
                                                  /*cgroupMatch=*/true));
    }
  }
  UR_EXPECT_FALSE(
      urnw::FloorForTransition(FilterState::Off, FilterState::Connecting, false, false));
  UR_EXPECT_FALSE(urnw::FloorForTransition(FilterState::Off, FilterState::Connecting, true, false));
  UR_EXPECT_TRUE(
      urnw::FloorForTransition(FilterState::Armed, FilterState::Connecting, true, false));
  // the other states are as they were
  for (const bool cgroupMatch : {false, true}) {
    UR_EXPECT_FALSE(urnw::FloorForTransition(FilterState::Connecting, FilterState::Off, true,
                                             cgroupMatch));
    UR_EXPECT_TRUE(urnw::FloorForTransition(FilterState::Off, FilterState::Armed, false,
                                            cgroupMatch));
    UR_EXPECT_FALSE(urnw::FloorForTransition(FilterState::Connecting, FilterState::Connected,
                                             false, cgroupMatch));
    UR_EXPECT_TRUE(urnw::FloorForTransition(FilterState::Connecting, FilterState::Connected, true,
                                            cgroupMatch));
  }
}

// The floored Connecting of a first connect, both switch states: every chain's
// policy is drop and the output chain ends refusing, while the daemon's own
// sockets (its API calls and its provider), the resolver helper's :53, the lan
// and DHCP pass ahead of the floor. Its /run marker is the kill switch's alone,
// so a crash mid-connect with the switch off lifts it.
UR_TEST(ConnectStartHold_AFirstConnectHoldsTheTrafficAndKeepsTheExemptions) {
  for (const bool killSwitch : {false, true}) {
    const FilterConfig cfg = ConnectingConfig(FilterState::Off, killSwitch);
    const char* label = killSwitch ? "kill switch on" : "kill switch off";
    UR_EXPECT_TRUE_MSG(label, cfg.floor);
    UR_EXPECT_TRUE_MSG(label, urnw::RulesetHasBlockFloor(cfg));
    UR_EXPECT_TRUE_MSG(label, urnw::RulesetOpensHelperDns(cfg));
    UR_EXPECT_TRUE_MSG(label, cfg.floor_survives_crash == killSwitch);
    const std::string ruleset = urnw::BuildNftRuleset(cfg);
    const std::string out = ChainText(ruleset, urnw::kNftOutChainName);
    UR_EXPECT_TRUE_MSG(label, Has(out, "policy drop"));
    UR_EXPECT_TRUE_MSG(label, Has(ChainText(ruleset, urnw::kNftInChainName), "policy drop"));
    UR_EXPECT_TRUE_MSG(label, Has(ChainText(ruleset, urnw::kNftFwdChainName), "policy drop"));
    for (const std::string& permit :
         {urnw::CgroupMatch(cfg.cgroup) + " counter accept",
          "meta mark " + urnw::MarkHex(cfg.mark) + " counter accept",
          urnw::CgroupMatch(cfg.dns_helper_cgroups.front()) + " udp dport 53 counter accept",
          std::string("oifname \"urnet0\" counter accept"),
          std::string("udp sport 68 udp dport 67 counter accept"),
          urnw::LanAcceptRule(/*ipv6=*/false)}) {
      UR_EXPECT_TRUE_MSG(std::string(label) + ": " + permit,
                         Before(out, permit, "\t\tcounter reject"));
    }
  }
}

// ---- port 25 -----------------------------------------------------------------

// With the kill switch off a connect in flight lets the user's SMTP out, as the
// safety policy sends it once the tunnel is up; IPv4 only (below the off-tunnel
// v6 block) and before the floor. With the switch on it does not, and neither
// does any state but a floored Connecting, whatever the field says.
UR_TEST(ConnectStartHold_SmtpPassesAConnectOnlyWithTheSwitchOff) {
  const FilterConfig off = ConnectingConfig(FilterState::Off, /*killSwitch=*/false);
  UR_EXPECT_TRUE(off.permit_smtp);
  UR_EXPECT_TRUE(urnw::RulesetPermitsSmtp(off));
  const std::string out = ChainText(urnw::BuildNftRuleset(off), urnw::kNftOutChainName);
  UR_EXPECT_TRUE(Before(out, "meta nfproto ipv6 counter reject", "tcp dport 25 counter accept"));
  UR_EXPECT_TRUE(Before(out, "tcp dport 25 counter accept", "\t\tcounter reject"));

  const FilterConfig on = ConnectingConfig(FilterState::Off, /*killSwitch=*/true);
  UR_EXPECT_FALSE(urnw::RulesetPermitsSmtp(on));
  UR_EXPECT_FALSE(Has(urnw::BuildNftRuleset(on), "dport 25"));

  for (const FilterState state : {FilterState::Armed, FilterState::Connected}) {
    FilterConfig other = off;
    other.state = state;
    UR_EXPECT_TRUE_MSG(urnw::ToString(state), !urnw::RulesetPermitsSmtp(other));
    UR_EXPECT_TRUE_MSG(urnw::ToString(state), !Has(urnw::BuildNftRuleset(other), "dport 25"));
  }
  FilterConfig floorless = off;
  floorless.floor = false;
  UR_EXPECT_FALSE(urnw::RulesetPermitsSmtp(floorless));
  UR_EXPECT_FALSE(Has(urnw::BuildNftRuleset(floorless), "dport 25"));
}

// ---- 3. a failed start lands by the kill switch ------------------------------

// connect/CODESTYLE.md: "The user's Connect fails before a tunnel comes up":
// the ordinary route with the switch off, blocked with it on. A held session's
// reconnect stays held either way. The floor the attempt held its traffic with
// goes with an Off landing (FloorForTransition answers false into Off).
UR_TEST(ConnectStartHold_AFailedStartLandsOffWithTheSwitchOffAndArmedWithItOn) {
  UR_EXPECT_TRUE(urnw::LandingForFailedStart(false, false) == FilterState::Off);
  UR_EXPECT_TRUE(urnw::LandingForFailedStart(true, false) == FilterState::Armed);
  UR_EXPECT_TRUE(urnw::LandingForFailedStart(false, true) == FilterState::Armed);
  UR_EXPECT_TRUE(urnw::LandingForFailedStart(true, true) == FilterState::Armed);
  UR_EXPECT_FALSE(
      urnw::FloorForTransition(FilterState::Connecting, FilterState::Off, false, true));
  UR_EXPECT_TRUE(
      urnw::FloorForTransition(FilterState::Connecting, FilterState::Armed, true, true));
}

UR_TEST(ConnectStartHoldWiring_TheFailedStartLandsByLandingForFailedStart) {
  const std::string host = ReadSource("daemon/TunnelHost.cpp");
  const std::string start = Body(host, "void TunnelHost::RunStart(");
  UR_EXPECT_TRUE(!start.empty());
  const std::string failed = Between(start, "} catch (const std::exception& e) {",
                                     "StopInternalLocked(std::string());\n      {");
  UR_EXPECT_TRUE(InOrder(
      failed, {"RevertSessionMachineLocked();",
               "LandingForFailedStart(killSwitchRequested_.load(), entryHeld) == "
               "FilterState::Armed;",
               "if (restoreArmed) {", "ApplyFilterLocked(FilterState::Armed, &filterError)",
               "if (!filter_.floorInstalled()) {", "ApplyFilterLocked(FilterState::Off, &offError)",
               "} else if (!ApplyFilterLocked(FilterState::Off, &filterError)) {"}));
  // nothing reads the entry floor any more: the switch decides, not where it came from
  UR_EXPECT_FALSE(Has(start, "entryFloor"));
  // a kill switch that was asked for and is not in force is never published as off
  UR_EXPECT_TRUE(Has(start, "if (!armedLanded && (restoreArmed || keptCode == "
                            "ctl::kCodeKillSwitchFailed)) {"));
  // the floor's crash marker stays the kill switch's (a crash mid-connect with
  // the switch off lifts the floor)
  UR_EXPECT_TRUE(Has(Body(host, "FilterConfig TunnelHost::FilterConfigForLocked("),
                     "cfg.floor_survives_crash = killSwitchRequested_.load();"));
}

// ---- 2. the start gate's hold ------------------------------------------------

UR_TEST(ConnectStartHold_TheHoldIsInstalledOnlyOverAMachineWithNoFloor) {
  using Step = urnw::ConnectHoldStep;
  // a clean machine (Off; the kill switch off, or on after a reboot)
  UR_EXPECT_TRUE(urnw::ConnectHoldStepFor(false, false, false, true) == Step::Install);
  // a second press that waited too keeps the one hold
  UR_EXPECT_TRUE(urnw::ConnectHoldStepFor(false, true, true, true) == Step::Refresh);
  // a session up or starting holds the traffic itself
  UR_EXPECT_TRUE(urnw::ConnectHoldStepFor(true, false, false, true) == Step::SessionHolds);
  UR_EXPECT_TRUE(urnw::ConnectHoldStepFor(true, true, true, true) == Step::SessionHolds);
  // the armed floor (lockdown) or a held session holds it already: nothing is
  // recorded, so nothing is released either
  UR_EXPECT_TRUE(urnw::ConnectHoldStepFor(false, false, true, true) == Step::FloorHolds);
  UR_EXPECT_TRUE(urnw::ConnectHoldStepFor(false, false, true, false) == Step::FloorHolds);
  // no socket-cgroup match: no floor can be installed, the connect goes on as before
  UR_EXPECT_TRUE(urnw::ConnectHoldStepFor(false, false, false, false) == Step::Unsupported);
  UR_EXPECT_TRUE(std::string("installed") == urnw::ToString(Step::Install));
}

// The gate's BLOCKED answer puts the machine back exactly as it was before the
// press: a hold is installed only over no floor (above), so the state before is
// the table removed, kill switch on or off. Never the lockdown a Disconnect
// with the switch on lands (LandingForStop): the release is not the user's
// Disconnect. A hold its app abandons (killed or hung while the gate waited)
// lands as an app that went away, after the Connecting window.
UR_TEST(ConnectStartHold_TheBlockedAnswerRestoresThePreConnectState) {
  UR_EXPECT_TRUE(urnw::LandingForConnectHoldRelease() == FilterState::Off);
  UR_EXPECT_FALSE(urnw::FloorForTransition(FilterState::Connecting,
                                           urnw::LandingForConnectHoldRelease(), true, true));
  UR_EXPECT_TRUE(urnw::LandingForStop(true, true, false) == FilterState::Armed);
  // after an administrator's system stop no start has ended, the kill switch
  // holds nothing, so an abandoned hold lifts with the switch on too
  UR_EXPECT_TRUE(urnw::LandingForStop(true, true, true) == FilterState::Off);
  // the bound
  const int64_t window = static_cast<int64_t>(urnw::kConnectingWindowSeconds) * 1000;
  UR_EXPECT_FALSE(urnw::ConnectHoldExpired(0, window * 10));
  UR_EXPECT_FALSE(urnw::ConnectHoldExpired(1000, 1000 + window - 1));
  UR_EXPECT_TRUE(urnw::ConnectHoldExpired(1000, 1000 + window));
  // well past the gate's own 5 s read
  UR_EXPECT_TRUE(window >= 30 * 1000);
}

UR_TEST(ConnectStartHold_TheVerbIsOnTheWire) {
  UR_EXPECT_TRUE(ctl::VerbFromString("hold_connect") == ctl::Verb::HoldConnect);
  UR_EXPECT_TRUE(std::string("hold_connect") == ctl::ToString(ctl::Verb::HoldConnect));
  // what Connect costs, never a dialog of its own (the start behind it may ask)
  UR_EXPECT_FALSE(ctl::VerbWantsInteraction(ctl::Verb::HoldConnect, false));
  UR_EXPECT_TRUE(std::string(ctl::kActionControlTunnel) ==
                 ctl::ActionIdForVerb(ctl::Verb::HoldConnect, false, false));
  UR_EXPECT_TRUE(std::string(ctl::kActionTakeOverTunnel) ==
                 ctl::ActionIdForVerb(ctl::Verb::HoldConnect, false, true));
  UR_EXPECT_TRUE(urnw::VerbNeedsAuthorization(ctl::Verb::HoldConnect));

  ctl::HoldConnectRequest req;
  req.hold = false;
  req.kill_switch = true;
  const auto frame = ctl::DecodeFrame(
      ctl::EncodeFrame(ctl::MakeRequest(ctl::Verb::HoldConnect, 7, nlohmann::json(req))));
  UR_EXPECT_TRUE(frame.has_value());
  UR_EXPECT_TRUE(ctl::RequestVerb(*frame) == ctl::Verb::HoldConnect);
  const auto back = frame->get<ctl::HoldConnectRequest>();
  UR_EXPECT_FALSE(back.hold);
  UR_EXPECT_TRUE(back.kill_switch);
  // an empty request is a hold with the switch off
  const auto empty = nlohmann::json::object().get<ctl::HoldConnectRequest>();
  UR_EXPECT_TRUE(empty.hold);
  UR_EXPECT_FALSE(empty.kill_switch);

  ctl::HoldConnectReply reply;
  reply.held = true;
  reply.detail = "installed";
  const auto replyBack = nlohmann::json(reply).get<ctl::HoldConnectReply>();
  UR_EXPECT_TRUE(replyBack.held);
  UR_EXPECT_TRUE(replyBack.detail == "installed");
  UR_EXPECT_FALSE(nlohmann::json::object().get<ctl::HoldConnectReply>().held);
}

// The daemon: the hold installs the floored Connecting the start installs, the
// start takes it over, every stop ends it, the kill switch keeps it, the reaper
// lands an abandoned one by the switch, and the release lands the state before
// the press, never by the switch.
UR_TEST(ConnectStartHoldWiring_TheDaemonHoldsUntilAStartOrARelease) {
  const std::string host = ReadSource("daemon/TunnelHost.cpp");
  const std::string hold = Body(host, "ctl::HoldConnectReply TunnelHost::HoldConnect(");
  UR_EXPECT_TRUE(InOrder(hold, {"std::unique_lock<std::mutex> lock(opMutex_, std::try_to_lock);",
                                "NetFilter::CheckCgroupSocketMatch(cgroup_, &probeError);",
                                "ConnectHoldStepFor(sessionLiveOrStarting, connectHold_,",
                                "killSwitchRequested_.exchange(killSwitch)",
                                "connectHold_ = true;",
                                "ApplyFilterLocked(FilterState::Connecting, &error)"}));
  const std::string release = Body(host, "ctl::HoldConnectReply TunnelHost::ReleaseConnectHold(");
  UR_EXPECT_TRUE(InOrder(release, {"!connectHold_ || busy_.load() || tunnel_ != nullptr",
                                   "ClearConnectHoldLocked();",
                                   "ApplyFilterLocked(LandingForConnectHoldRelease(), &error)"}));
  UR_EXPECT_FALSE(Has(release, "LandingForStop"));
  UR_EXPECT_FALSE(Has(release, "FilterState::Armed"));
  // the start takes it over before the teardown that makes room, which keeps the filter
  const std::string start = Body(host, "void TunnelHost::RunStart(");
  UR_EXPECT_TRUE(InOrder(start, {"if (connectHold_) {", "ClearConnectHoldLocked();",
                                 "StopInternalLocked(std::string());",
                                 "ApplyFilterLocked(FilterState::Connecting, &filterError)"}));
  // every stop ends it, before it decides its landing
  const std::string stop = Body(host, "void TunnelHost::StopInternalLocked(");
  UR_EXPECT_TRUE(InOrder(stop, {"filter_.state() != FilterState::Off;",
                                "ClearConnectHoldLocked();",
                                "LandingForStop(killSwitchRequested_.load(), "
                                "endsSessionOrFloor, systemStop)"}));
  // the kill switch does not lift it
  UR_EXPECT_TRUE(Has(Body(host, "bool TunnelHost::SetKillSwitch("),
                     "if (!up && connectHold_) return ApplyFilterLocked(FilterState::Connecting, "
                     "error);"));
  // an abandoned one lands as an app that went away
  const std::string reap = Body(host, "void TunnelHost::Reap() {");
  UR_EXPECT_TRUE(InOrder(reap, {"if (busy_.load()) return;",
                                "ConnectHoldExpired(connectHoldSinceMillis_, MonotonicMillis())",
                                "ClearConnectHoldLocked();",
                                "systemStopped = status_.system_stopped;",
                                "LandingForStop(killSwitchRequested_.load(),",
                                "/*endsSessionOrFloor=*/true, systemStopped);",
                                "ApplyFilterLocked(landing, &error)"}));
  // the connect hold's floored Connecting carries the SMTP permit by the switch
  UR_EXPECT_TRUE(InOrder(Body(host, "FilterConfig TunnelHost::FilterConfigForLocked("),
                         {"if (state == FilterState::Connecting && floor) {",
                          "cfg.permit_smtp = !killSwitchRequested_.load();"}));

  const std::string server = ReadSource("daemon/ControlServer.cpp");
  const std::string dispatch =
      Between(server, "case ctl::Verb::HoldConnect: {", "return;\n      }");
  UR_EXPECT_TRUE(InOrder(dispatch, {"CheckTunnelOwner(conn, id, &denied, &crossUid, "
                                    "authorizedCrossUid)",
                                    "request.get<ctl::HoldConnectRequest>()",
                                    "req.hold ? tunnel_.HoldConnect(req.kill_switch) : "
                                    "tunnel_.ReleaseConnectHold();"}));
  // a hold is no session: it claims no owner
  UR_EXPECT_FALSE(Has(dispatch, "tunnelOwner"));
}

// The app: a press the gate makes wait asks for the hold before it waits; the
// start the gate admits takes it over; BLOCKED, an unanswered end and a start
// that never reached the service release it. The user's Disconnect sends its
// own stop, which ends a hold by the kill switch (StopInternalLocked).
UR_TEST(ConnectStartHoldWiring_TheAppHoldsWhileTheGateWaits) {
  const std::string window = ReadSource("MainWindow.cpp");
  const std::string gate = Body(window, "bool MainWindow::ConnectBlockedByBalance(");
  UR_EXPECT_TRUE(InOrder(gate, {"if (admission == urnet::ConnectAdmissionAdmitted) {",
                                "return false;",
                                "if (admission == urnet::ConnectAdmissionWaiting) {",
                                "balanceCheckPending_ = true;", "host_.HoldForStartGate();",
                                "return true;", "ShowStartBlocked(std::move(retry));",
                                "host_.ReleaseStartGateHold();"}));
  const std::string answered = Body(window, "void MainWindow::OnStartGateAnswered(");
  const std::string admitted =
      Between(answered, "if (admission == urnet::ConnectAdmissionAdmitted) {", "return;");
  UR_EXPECT_TRUE(Has(admitted, "if (retry) retry();"));
  UR_EXPECT_FALSE(Has(admitted, "ReleaseStartGateHold"));
  UR_EXPECT_TRUE(InOrder(answered, {"if (admission == urnet::ConnectAdmissionBlocked) {",
                                    "ShowStartBlocked(std::move(retry));",
                                    "host_.ReleaseStartGateHold();", "return;",
                                    "host_.ReleaseStartGateHold();"}));
  const std::string start =
      Body(window, "void MainWindow::StartTunnelUi(const char* reason, const char* gesture,");
  UR_EXPECT_TRUE(InOrder(start, {"if (!host_.StartAndConnect(",
                                 "NoteTap(connect_tap::Pending::None);",
                                 "host_.ReleaseStartGateHold();"}));

  const std::string sdk = ReadSource("SdkHost.cpp");
  const std::string holdCmd = Body(sdk, "void SdkHost::HoldForStartGate() {");
  UR_EXPECT_TRUE(InOrder(holdCmd, {"RunCommand(ConnectCommandQueue::Kind::Connect,",
                                   "KillSwitchRequestedLocked();",
                                   "control_.HoldConnect(/*hold=*/true, killSwitch, &answer, "
                                   "&error)",
                                   "if (answer.held) startGateHeld_ = true;"}));
  const std::string releaseLocked = Body(sdk, "void SdkHost::ReleaseStartGateHoldLocked(");
  UR_EXPECT_TRUE(InOrder(releaseLocked, {"if (!startGateHeld_) return;", "startGateHeld_ = false;",
                                         "control_.HoldConnect(/*hold=*/false,"}));
  UR_EXPECT_TRUE(Has(Body(sdk, "void SdkHost::ReleaseStartGateHold() {"),
                     "RunCommand(ConnectCommandQueue::Kind::Device,"));
  const std::string startAndConnect = Body(sdk, "bool SdkHost::StartAndConnect(");
  UR_EXPECT_TRUE(InOrder(startAndConnect,
                         {"outcome->result = StartTunnel(reason, location);",
                          "outcome->lastError = LastTunnelError();",
                          "if (outcome->result == TunnelStartResult::Started) {",
                          "startGateHeld_ = false;", "} else {",
                          "ReleaseStartGateHoldLocked(\"the start did not come up\");",
                          "if (outcome->result != TunnelStartResult::Started) return;"}));
  const std::string client = ReadSource("ControlClient.cpp");
  UR_EXPECT_TRUE(Has(Body(client, "bool ControlClient::HoldConnect("),
                     "CallLocked(ctl::Verb::HoldConnect, nlohmann::json(req), error,"));
}
