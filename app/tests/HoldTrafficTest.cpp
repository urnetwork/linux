// Connected traffic is held until a provider is available (owner rule,
// 2026-12-16; connect/CODESTYLE.md "Connected apps hold traffic until a provider
// is available"), in the daemon's pure decisions and the app's words for it:
//   - the dead-tunnel failsafe's no-exit verdicts hold the session and reconnect
//     its destination in place, backed off, and never end it (TunnelWatchdog.hpp
//     ActionFor, StepHold); only an sdk that stopped answering ends it;
//   - the app is warned only about that stop, and is told when the traffic is
//     held while the daemon waits for a provider (FailsafeNotice.hpp, Health.hpp);
//   - every start carries the destination the daemon sets before the first
//     captured packet (SessionDestination.hpp, StartTunnelRequest).
// The call sites in the daemon and the app are read in HoldTrafficWiringTest.cpp.
//
// WHAT THESE REPLACE. Until 2026-12-16 the same session ended at its first
// verdict (NoInbound at 20 s, NoExit at 90 s) and, with the kill switch off, went
// back to the ordinary route: TunnelWatchdogTest.cpp and the failsafe tests still
// pin when each verdict is reached, which has not changed; these pin what the
// daemon now does with it.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ControlProtocol.hpp"
#include "FailsafeNotice.hpp"
#include "Health.hpp"
#include "SessionDestination.hpp"
#include "Tunnel.hpp"
#include "TunnelWatchdog.hpp"
#include "daemon/HostSettings.hpp"
#include "daemon/SelfRestart.hpp"

namespace wd = urnw::watchdog;
namespace ctl = urnw::ctl;
namespace dest = urnw::session_destination;
namespace health = urnw::health;
namespace notice = urnw::failsafe_notice;

namespace {

const wd::DeadTunnelSettings kHoldSettings{};

// A connected session as the daemon's reaper sees it, a simulated second at a
// time: the sampler's readings on its own interval, the tun's counters between.
struct HeldTunnel {
  wd::DeadTunnelWatch watch;
  wd::WatchInputs in;
  // What the sampler reads, and what the tun's counters do between ticks.
  int64_t proven = 0;
  bool answering = true;
  uint64_t outPerTick = 50;
  uint64_t inPerTick = 0;
  int64_t ticks = 0;
  // Everything the daemon would act on, over the run.
  int restarts = 0;
  int holds = 0;
  std::vector<int64_t> reconnectMillis;
  bool stopWarnedEver = false;
  bool waitingEver = false;

  explicit HeldTunnel(const wd::DeadTunnelSettings& settings = kHoldSettings) : watch(settings) {
    in.nowMillis = 1000000;
    in.tunnelUp = true;
    in.routesInstalled = true;
    watch.Start(in);
  }

  void Sample() {
    if (!answering) return;
    in.lastSampleMillis = in.nowMillis;
    in.provenCount = proven;
    if (proven > 0) in.lastProvenMillis = in.nowMillis;
  }

  wd::WatchTick Tick() {
    in.nowMillis += kHoldSettings.evaluateIntervalMillis;
    in.outboundPackets += outPerTick;
    in.inboundPackets += inPerTick;
    const wd::WatchTick tick = watch.Tick(in);
    if (++ticks % (kHoldSettings.sdkSampleIntervalMillis / kHoldSettings.evaluateIntervalMillis) ==
        0) {
      Sample();
    }
    switch (wd::ActionFor(tick.verdict.reason)) {
      case wd::DeadTunnelAction::None:
        break;
      case wd::DeadTunnelAction::HoldAndReconnect:
        ++holds;
        break;
      case wd::DeadTunnelAction::Restart:
        ++restarts;
        break;
    }
    if (tick.reconnect) reconnectMillis.push_back(in.nowMillis);
    if (tick.verdict.stopArmed) stopWarnedEver = true;
    if (tick.waitingForProvider) waitingEver = true;
    return tick;
  }

  void Run(int64_t millis) {
    for (int64_t elapsed = 0; elapsed < millis; elapsed += kHoldSettings.evaluateIntervalMillis) {
      Tick();
    }
  }
};

const int64_t kHour = 60 * 60000;

// A start request the validator otherwise accepts.
ctl::StartTunnelRequest PinnedStart() {
  ctl::StartTunnelRequest req;
  req.by_jwt = "jwt";
  req.instance_id = "3f2a8c1e-instance";
  req.app_version = "1.0.0";
  req.rpc_server_pem = "-----BEGIN CERTIFICATE-----\nserver\n-----END CERTIFICATE-----\n";
  req.rpc_client_cert_pem = "-----BEGIN CERTIFICATE-----\nclient\n-----END CERTIFICATE-----\n";
  req.rpc_listen_hostport = "127.0.0.1:12042";
  req.rpc_session_id = "7c9f0b2a-4e51-4d0a-9c33-6a1f5e2b8d40";
  return req;
}

// The binding's shapes, as LocationSelectionTest.cpp mocks them.
struct MockId {
  std::optional<std::string> client_id;
  std::optional<std::string> location_id;
  std::optional<std::string> location_group_id;
  std::optional<bool> best_available;
};
struct MockLocation {
  std::optional<MockId> connect_location_id;
  std::optional<std::string> name;
  std::optional<std::vector<std::string>> exclude_location_ids;
};
using MockLocationList = std::vector<MockLocation>;

MockLocation PlaceLocation(const char* locationId, const char* name) {
  MockLocation location;
  location.connect_location_id = MockId{};
  location.connect_location_id->location_id = locationId;
  location.name = name;
  return location;
}

}  // namespace

// ---- what a verdict does ------------------------------------------------------

// The table the rule rests on: the two rules about carrying nothing hold the
// session, and only the sdk's silence ends it. Before 2026-12-16 all three
// ended it.
UR_TEST(HoldTraffic_NoExitVerdictsHoldAndOnlyTheSdksSilenceRestarts) {
  UR_EXPECT_TRUE(wd::ActionFor(wd::DeadTunnelReason::None) == wd::DeadTunnelAction::None);
  UR_EXPECT_TRUE(wd::ActionFor(wd::DeadTunnelReason::NoExit) ==
                 wd::DeadTunnelAction::HoldAndReconnect);
  UR_EXPECT_TRUE(wd::ActionFor(wd::DeadTunnelReason::NoInbound) ==
                 wd::DeadTunnelAction::HoldAndReconnect);
  UR_EXPECT_TRUE(wd::ActionFor(wd::DeadTunnelReason::SdkUnresponsive) ==
                 wd::DeadTunnelAction::Restart);
}

// The reconnects of one wait: 30 s, doubling for each one in a row, held at
// 5 minutes; 0 turns them off, and a cap below the base is the base.
UR_TEST(HoldTraffic_TheReconnectsBackOffToTheirCap) {
  UR_EXPECT_EQ(30000, kHoldSettings.holdReconnectMillis);
  UR_EXPECT_EQ(300000, kHoldSettings.holdReconnectMaxMillis);
  const int64_t expected[] = {30000, 60000, 120000, 240000, 300000, 300000, 300000};
  for (int64_t n = 1; n <= 7; ++n) {
    UR_EXPECT_EQ(expected[n - 1], wd::HoldReconnectGapMillis(n, kHoldSettings));
  }
  UR_EXPECT_EQ(300000, wd::HoldReconnectGapMillis(1000, kHoldSettings));
  wd::DeadTunnelSettings off;
  off.holdReconnectMillis = 0;
  UR_EXPECT_EQ(0, wd::HoldReconnectGapMillis(1, off));
  wd::DeadTunnelSettings lowCap;
  lowCap.holdReconnectMaxMillis = 1000;
  UR_EXPECT_EQ(lowCap.holdReconnectMillis, wd::HoldReconnectGapMillis(5, lowCap));
}

// THE RULE: a connected session with no provider, the sdk answering, the
// machine sending and nothing coming back, for an hour. It is never ended
// (nothing the daemon does with it reaches the ordinary route, which only a
// teardown can), it says it waits for a provider from its first verdict to the
// end, it is never warned of a stop, and it is reconnected in place a bounded
// number of times, each wait no shorter than the last.
UR_TEST(HoldTraffic_AConnectedSessionWithNoProviderIsHeldForAnHour) {
  HeldTunnel tunnel;
  int64_t firstVerdictAt = -1;
  for (int64_t elapsed = kHoldSettings.evaluateIntervalMillis; elapsed <= kHour;
       elapsed += kHoldSettings.evaluateIntervalMillis) {
    const wd::WatchTick tick = tunnel.Tick();
    if (firstVerdictAt < 0 && tick.verdict.reason != wd::DeadTunnelReason::None) {
      firstVerdictAt = elapsed;
      UR_EXPECT_TRUE(tick.waitStarted);
      UR_EXPECT_TRUE(tick.reconnect);  // the first reconnect is at once
    }
    if (firstVerdictAt >= 0) UR_EXPECT_TRUE(tick.waitingForProvider);
  }
  // NoInbound's window, as before: when the verdict comes has not changed.
  UR_EXPECT_EQ(kHoldSettings.deadFastMillis, firstVerdictAt);
  UR_EXPECT_EQ(0, tunnel.restarts);
  UR_EXPECT_TRUE(tunnel.holds > 1);
  UR_EXPECT_FALSE(tunnel.stopWarnedEver);
  // 30 + 60 + 120 + 240 s, then every 5 minutes: about 15 in the hour, and
  // never one sooner than its backoff.
  UR_EXPECT_TRUE(tunnel.reconnectMillis.size() >= 10);
  UR_EXPECT_TRUE(tunnel.reconnectMillis.size() <= 16);
  for (size_t i = 1; i < tunnel.reconnectMillis.size(); ++i) {
    const int64_t gap = tunnel.reconnectMillis[i] - tunnel.reconnectMillis[i - 1];
    UR_EXPECT_TRUE(gap >= wd::HoldReconnectGapMillis(static_cast<int64_t>(i), kHoldSettings));
    if (i >= 2) {
      UR_EXPECT_TRUE(gap >= tunnel.reconnectMillis[i - 1] - tunnel.reconnectMillis[i - 2]);
    }
  }
}

// The same with the window never forming and nothing sent: NoExit is the rule,
// and the session is held from its window on all the same.
UR_TEST(HoldTraffic_AnIdleSessionWithNoExitIsHeldNotEnded) {
  HeldTunnel tunnel;
  tunnel.outPerTick = 0;
  tunnel.Run(kHoldSettings.deadSlowMillis - kHoldSettings.evaluateIntervalMillis);
  UR_EXPECT_FALSE(tunnel.waitingEver);
  const wd::WatchTick verdict = tunnel.Tick();
  UR_EXPECT_TRUE(verdict.verdict.reason == wd::DeadTunnelReason::NoExit);
  UR_EXPECT_TRUE(verdict.waitingForProvider);
  UR_EXPECT_TRUE(verdict.reconnect);
  tunnel.Run(10 * kHoldSettings.deadSlowMillis);
  UR_EXPECT_EQ(0, tunnel.restarts);
  UR_EXPECT_TRUE(tunnel.watch.waitingForProvider());
}

// A hold starts every window again, so the next verdict is a full window away
// rather than on the next tick.
UR_TEST(HoldTraffic_AHoldStartsTheWindowsAgain) {
  HeldTunnel tunnel;
  tunnel.Run(kHoldSettings.deadFastMillis);
  UR_EXPECT_EQ(1, tunnel.holds);
  const int64_t heldAt = tunnel.in.nowMillis;
  UR_EXPECT_EQ(heldAt, tunnel.watch.sessionStartMillis());
  tunnel.Run(kHoldSettings.deadFastMillis - kHoldSettings.evaluateIntervalMillis);
  UR_EXPECT_EQ(1, tunnel.holds);
  tunnel.Tick();
  UR_EXPECT_EQ(2, tunnel.holds);
}

// Something getting through ends the wait and starts the backoff over: a packet
// back out of the tunnel, or a proven exit. A session that goes dead again after
// it is reconnected at its next verdict, at once.
UR_TEST(HoldTraffic_SomethingGettingThroughEndsTheWait) {
  HeldTunnel tunnel;
  tunnel.Run(3 * kHour / 60);
  UR_EXPECT_TRUE(tunnel.watch.waitingForProvider());
  const size_t reconnectsBefore = tunnel.reconnectMillis.size();
  UR_EXPECT_TRUE(reconnectsBefore >= 2);

  tunnel.inPerTick = 40;
  const wd::WatchTick back = tunnel.Tick();
  UR_EXPECT_TRUE(back.waitEnded);
  UR_EXPECT_FALSE(back.waitingForProvider);
  UR_EXPECT_EQ(0, back.holdReconnects);
  tunnel.Run(60000);
  UR_EXPECT_FALSE(tunnel.watch.waitingForProvider());

  // dead again: held at its window, reconnected at once
  tunnel.inPerTick = 0;
  int64_t reheld = -1;
  for (int64_t elapsed = 1000; elapsed <= 60000 && reheld < 0; elapsed += 1000) {
    const wd::WatchTick tick = tunnel.Tick();
    if (tick.waitStarted) {
      reheld = elapsed;
      UR_EXPECT_TRUE(tick.reconnect);
      UR_EXPECT_EQ(1, tick.holdReconnects);
    }
  }
  UR_EXPECT_TRUE(reheld > 0);

  // a proven exit ends it the same way
  tunnel.proven = 2;
  bool ended = false;
  for (int i = 0; i < 4 && !ended; ++i) ended = tunnel.Tick().waitEnded;
  UR_EXPECT_TRUE(ended);
  UR_EXPECT_FALSE(tunnel.watch.waitingForProvider());
  UR_EXPECT_EQ(0, tunnel.restarts);
}

// With the reconnects off the session is still held, and nothing reconnects.
UR_TEST(HoldTraffic_WithReconnectsOffTheSessionIsStillHeld) {
  wd::DeadTunnelSettings off;
  off.holdReconnectMillis = 0;
  HeldTunnel tunnel(off);
  tunnel.Run(kHour / 4);
  UR_EXPECT_TRUE(tunnel.waitingEver);
  UR_EXPECT_TRUE(tunnel.watch.waitingForProvider());
  UR_EXPECT_TRUE(tunnel.reconnectMillis.empty());
  UR_EXPECT_EQ(0, tunnel.restarts);
}

// A wait outlives a rebase (a suspend here): the traffic is still held.
UR_TEST(HoldTraffic_AWaitOutlivesARebase) {
  HeldTunnel tunnel;
  tunnel.Run(kHoldSettings.deadFastMillis);
  UR_EXPECT_TRUE(tunnel.watch.waitingForProvider());
  tunnel.in.nowMillis += 10 * kHoldSettings.evaluatorFrozenMillis;
  const wd::WatchTick frozen = tunnel.Tick();
  UR_EXPECT_TRUE(frozen.froze);
  UR_EXPECT_TRUE(frozen.waitingForProvider);
}

// An sdk that stops answering still ends the session, after its window, and its
// countdown is the one stop the app is warned of. That is the daemon dying,
// which the kill switch decides (TunnelHost::StopUnsafeSessionLocked).
UR_TEST(HoldTraffic_TheSdksSilenceStillEndsTheSessionAndIsWarnedOf) {
  HeldTunnel tunnel;
  tunnel.inPerTick = 40;  // carrying, so no no-exit verdict
  tunnel.proven = 2;
  tunnel.Run(10000);
  tunnel.answering = false;
  bool warned = false;
  int64_t endedAt = -1;
  for (int64_t elapsed = 1000; elapsed <= 60000 && endedAt < 0; elapsed += 1000) {
    tunnel.inPerTick = 0;  // a wedged sdk carries nothing either
    const wd::WatchTick tick = tunnel.Tick();
    if (tick.verdict.stopArmed) warned = true;
    if (wd::ActionFor(tick.verdict.reason) == wd::DeadTunnelAction::Restart) endedAt = elapsed;
  }
  UR_EXPECT_TRUE(warned);
  UR_EXPECT_TRUE(endedAt > 0);
  UR_EXPECT_EQ(1, tunnel.restarts);
}

// The countdown the app is shown: a no-exit rule's never (its verdict holds),
// the sdk's silence's in its last thirty seconds; the verdict's own `armed`
// still says when any verdict is near.
UR_TEST(HoldTraffic_OnlyTheStopsCountdownIsTheWarning) {
  wd::DeadTunnelSignals quiet;
  quiet.tunnelUp = true;
  quiet.routesInstalled = true;
  quiet.upSinceMillis = 1000;
  quiet.lastSampleMillis = 1000 + 69000;  // the sdk answers
  const wd::DeadTunnelVerdict slow = wd::Evaluate(quiet, 1000 + 70000, kHoldSettings);
  UR_EXPECT_TRUE(slow.armed);
  UR_EXPECT_FALSE(slow.stopArmed);
  UR_EXPECT_EQ(0, slow.millisToStop);

  wd::DeadTunnelSignals silent = quiet;
  silent.lastSampleMillis = 1000 + 5000;
  silent.provenCount = 1;
  silent.lastProvenMillis = 1000 + 5000;
  const wd::DeadTunnelVerdict wedged = wd::Evaluate(silent, 1000 + 25000, kHoldSettings);
  UR_EXPECT_TRUE(wedged.stopArmed);
  UR_EXPECT_EQ(kHoldSettings.sdkUnresponsiveMillis - 20000, wedged.millisToStop);
}

// Out of balance the session gets no no-exit verdict, so neither a wait for a
// provider nor a reconnect: a new destination would be refused the same way,
// and the app's held alert already says what to do.
UR_TEST(HoldTraffic_OutOfBalanceIsNotAWaitForAProvider) {
  HeldTunnel tunnel;
  tunnel.in.balance.sampled = true;
  tunnel.in.balance.insufficientBalance = true;
  tunnel.Run(kHour / 6);
  UR_EXPECT_EQ(0, tunnel.holds);
  UR_EXPECT_FALSE(tunnel.waitingEver);
  UR_EXPECT_TRUE(tunnel.reconnectMillis.empty());
  UR_EXPECT_EQ(0, tunnel.restarts);
}

// ---- what the app is told ------------------------------------------------------

UR_TEST(HoldTraffic_TheAppShowsTheWaitOnlyOverAnUpTunnel) {
  UR_EXPECT_TRUE(notice::ShowsProviderWait(true, ctl::TunnelState::Up));
  for (const ctl::TunnelState state :
       {ctl::TunnelState::Stopped, ctl::TunnelState::Starting, ctl::TunnelState::Stopping,
        ctl::TunnelState::Error}) {
    UR_EXPECT_FALSE(notice::ShowsProviderWait(true, state));
  }
  UR_EXPECT_FALSE(notice::ShowsProviderWait(false, ctl::TunnelState::Up));
}

// The held line, in the existing words, over every connection state of a
// session the daemon holds; never over a teardown, a block on the balance (its
// own held line), a purchase being confirmed, or no session.
UR_TEST(HoldTraffic_TheHeldLineShowsWhileTheDaemonWaits) {
  health::Signals connecting;
  connecting.destinationSelected = true;
  connecting.tunnelBound = true;
  connecting.display = health::Display::Connecting;
  UR_EXPECT_FALSE(health::TrafficHeld(health::Render(connecting), connecting));
  UR_EXPECT_TRUE(health::TrafficHeld(health::Render(connecting), connecting, true));

  health::Signals connected = connecting;
  connected.display = health::Display::Connected;
  UR_EXPECT_FALSE(health::TrafficHeld(health::Render(connected), connected));
  UR_EXPECT_TRUE(health::TrafficHeld(health::Render(connected), connected, true));

  health::Signals failed = connecting;
  failed.display = health::Display::Failed;
  UR_EXPECT_TRUE(health::TrafficHeld(health::Render(failed), failed, true));
  UR_EXPECT_TRUE(health::TrafficHeld(health::Render(failed), failed));

  health::Signals leaving = connecting;
  leaving.disconnectRequested = true;
  UR_EXPECT_FALSE(health::TrafficHeld(health::Render(leaving), leaving, true));
  health::Signals blocked = connecting;
  blocked.insufficientBalance = true;
  UR_EXPECT_FALSE(health::TrafficHeld(health::Render(blocked), blocked, true));
  health::Signals processing = connecting;
  processing.processing = true;
  UR_EXPECT_FALSE(health::TrafficHeld(health::Render(processing), processing, true));
  health::Signals none;
  UR_EXPECT_FALSE(health::TrafficHeld(health::Render(none), none, true));

  // the words are the existing store strings, no new one
  UR_EXPECT_TRUE(std::string(health::HeldLineFor(true).key) == "conn_traffic_blocked");
  UR_EXPECT_TRUE(std::string(health::HeldLineFor(false).key) ==
                 "conn_traffic_blocked_unprotected");
}

UR_TEST(HoldTraffic_TheWaitIsOnTheWire) {
  ctl::StatusReply status;
  status.tunnel_state = ctl::TunnelState::Up;
  status.waiting_for_provider = true;
  const ctl::StatusReply back = nlohmann::json(status).get<ctl::StatusReply>();
  UR_EXPECT_TRUE(back.waiting_for_provider);
  // absent is not held, which is what a daemon predating the hold sends
  nlohmann::json old = nlohmann::json(status);
  old.erase("waiting_for_provider");
  UR_EXPECT_FALSE(old.get<ctl::StatusReply>().waiting_for_provider);
  // another uid's view carries none of it
  UR_EXPECT_FALSE(ctl::RedactStatusForForeignUid(status).waiting_for_provider);
}

// ---- the destination a start carries ----------------------------------------------

UR_TEST(HoldTraffic_TheDestinationNamesSomewhereToConnect) {
  UR_EXPECT_FALSE(dest::Invalid(dest::kBestAvailableJson).has_value());
  UR_EXPECT_FALSE(dest::Invalid(R"({"connect_location_id":{"location_id":"abc"}})").has_value());
  UR_EXPECT_FALSE(dest::Invalid(R"({"connect_location_id":{"client_id":"c"},"name":"x"})")
                      .has_value());
  UR_EXPECT_FALSE(
      dest::Invalid(R"({"connect_location_id":{"location_group_id":"g"},"exclude_location_ids":[]})")
          .has_value());
  for (const char* invalid :
       {"", "not json", "[]", "null", "{}", R"({"connect_location_id":null})",
        R"({"connect_location_id":"abc"})", R"({"connect_location_id":{}})",
        R"({"connect_location_id":{"best_available":false}})",
        R"({"connect_location_id":{"location_id":""}})",
        R"({"connect_location_id":{"location_id":7}})"}) {
    UR_EXPECT_TRUE_MSG(invalid, dest::Invalid(invalid).has_value());
  }
  const std::string huge = "{\"connect_location_id\":{\"location_id\":\"" +
                           std::string(dest::kMaxJsonBytes, 'a') + "\"}}";
  UR_EXPECT_TRUE(dest::Invalid(huge).has_value());
}

// A start that names none starts on best available: no capture ever begins
// without a destination.
UR_TEST(HoldTraffic_AStartThatNamesNoneStartsOnBestAvailable) {
  UR_EXPECT_TRUE(dest::ForStart("") == dest::kBestAvailableJson);
  const std::string chosen = R"({"connect_location_id":{"location_id":"abc"}})";
  UR_EXPECT_TRUE(dest::ForStart(chosen) == chosen);
}

// The app's destination is where its connect goes: best available for no
// selection or a best available one, the selection otherwise, stamped with the
// excluded exit locations' ids as the connect view controller stamps its own.
UR_TEST(HoldTraffic_TheAppSendsWhereItsConnectGoes) {
  const MockLocationList excluded = {PlaceLocation("country-x", "X"),
                                     PlaceLocation("", "no id"), MockLocation{}};
  const MockLocation none = dest::ForSelection(std::optional<MockLocation>(), std::optional<MockLocationList>());
  UR_EXPECT_TRUE(none.connect_location_id && none.connect_location_id->best_available &&
                 *none.connect_location_id->best_available);
  UR_EXPECT_TRUE(none.exclude_location_ids && none.exclude_location_ids->empty());

  MockLocation best;
  best.connect_location_id = MockId{};
  best.connect_location_id->best_available = true;
  const MockLocation bestOut =
      dest::ForSelection(std::optional<MockLocation>(best), std::optional<MockLocationList>(excluded));
  UR_EXPECT_TRUE(bestOut.connect_location_id->best_available.value_or(false));
  UR_EXPECT_TRUE(bestOut.exclude_location_ids &&
                 *bestOut.exclude_location_ids == std::vector<std::string>{"country-x"});

  const MockLocation chosen = PlaceLocation("city-y", "Y");
  const MockLocation chosenOut =
      dest::ForSelection(std::optional<MockLocation>(chosen), std::optional<MockLocationList>(excluded));
  UR_EXPECT_TRUE(chosenOut.connect_location_id->location_id == std::optional<std::string>("city-y"));
  UR_EXPECT_FALSE(chosenOut.connect_location_id->best_available.has_value());
  UR_EXPECT_TRUE(chosenOut.name == std::optional<std::string>("Y"));
  UR_EXPECT_TRUE(*chosenOut.exclude_location_ids == std::vector<std::string>{"country-x"});
}

// On the wire, validated by the same rule on both halves: an absent destination
// is best available, a valid one passes, anything else is refused with its own
// code before anything is built.
UR_TEST(HoldTraffic_TheStartCarriesItsDestination) {
  ctl::StartTunnelRequest sent = PinnedStart();
  UR_EXPECT_FALSE(ctl::ValidateStartTunnelRequest(sent).has_value());
  UR_EXPECT_FALSE(nlohmann::json(sent).contains("connect_location_json"));

  sent.connect_location_json = R"({"connect_location_id":{"location_id":"abc"}})";
  const auto received = ctl::DecodeFrame(ctl::EncodeFrame(
                            ctl::MakeRequest(ctl::Verb::StartTunnel, 1, nlohmann::json(sent))))
                            ->get<ctl::StartTunnelRequest>();
  UR_EXPECT_TRUE(received.connect_location_json == sent.connect_location_json);
  UR_EXPECT_FALSE(ctl::ValidateStartTunnelRequest(received).has_value());

  ctl::StartTunnelRequest bad = sent;
  bad.connect_location_json = R"({"connect_location_id":{}})";
  const auto refused = ctl::ValidateStartTunnelRequest(bad);
  UR_EXPECT_TRUE(refused.has_value());
  UR_EXPECT_TRUE(refused && refused->code != nullptr &&
                 std::string(refused->code) == ctl::kCodeDestinationInvalid);
}

// ---- restarts the service or the app begins by itself hold the traffic ---------
// (owner decision 2026-12-16; connect/CODESTYLE.md "Restarts the app starts on
// its own keep traffic held").

// The window starts a held session again only while the service says it holds
// it and the tunnel is down and not already starting; never another user's.
UR_TEST(HoldTraffic_TheAppReconnectsOnlyADownHeldSession) {
  ctl::StatusReply held;
  held.held_for_reconnect = true;
  held.tunnel_state = ctl::TunnelState::Error;
  UR_EXPECT_TRUE(notice::ReconnectsHeldSession(held));
  held.tunnel_state = ctl::TunnelState::Stopped;
  UR_EXPECT_TRUE(notice::ReconnectsHeldSession(held));
  for (const ctl::TunnelState busy :
       {ctl::TunnelState::Up, ctl::TunnelState::Starting, ctl::TunnelState::Stopping}) {
    ctl::StatusReply s = held;
    s.tunnel_state = busy;
    UR_EXPECT_FALSE(notice::ReconnectsHeldSession(s));
  }
  ctl::StatusReply notHeld = held;
  notHeld.held_for_reconnect = false;
  UR_EXPECT_FALSE(notice::ReconnectsHeldSession(notHeld));
  ctl::StatusReply foreign = held;
  foreign.redacted = true;
  UR_EXPECT_FALSE(notice::ReconnectsHeldSession(foreign));
}

// At once, then 5 s doubling to a minute, and over again when the hold ends.
UR_TEST(HoldTraffic_TheAppsReconnectsArePaced) {
  notice::HeldReconnectPacer pacer;
  UR_EXPECT_TRUE(pacer.Due(0));
  int64_t now = 1000;
  const int64_t gaps[] = {5000, 10000, 20000, 40000, 60000, 60000};
  for (const int64_t gap : gaps) {
    UR_EXPECT_TRUE(pacer.Due(now));
    pacer.Attempted(now);
    UR_EXPECT_FALSE(pacer.Due(now + gap - 1));
    now += gap;
  }
  UR_EXPECT_EQ(6, pacer.attempts());
  pacer.Reset();
  UR_EXPECT_TRUE(pacer.Due(now));
  UR_EXPECT_EQ(0, pacer.attempts());
}

// A held session's way out in the tray is the user's stop, never the kill
// switch, which does not lift a held floor.
UR_TEST(HoldTraffic_TheTrayOffersTheStopForAHeldSession) {
  ctl::StatusReply held;
  held.held_for_reconnect = true;
  held.tunnel_state = ctl::TunnelState::Error;
  held.kill_switch = ctl::KillSwitchState::Armed;
  const notice::TrayRecovery recovery = notice::TrayRecoveryFor(false, held);
  UR_EXPECT_TRUE(recovery.forceTunnelOff);
  UR_EXPECT_FALSE(recovery.liftKillSwitch);
  // the window's own Disconnect while it holds the session
  UR_EXPECT_TRUE(notice::TrayRecoveryFor(true, held) == notice::TrayRecovery{});
  // a kill switch floor with no hold keeps its old item
  ctl::StatusReply armed = held;
  armed.held_for_reconnect = false;
  UR_EXPECT_TRUE(notice::TrayRecoveryFor(false, armed).liftKillSwitch);
}

// The app's own restart and the hold are on the wire, both absent = no.
UR_TEST(HoldTraffic_TheHeldStopAndTheHoldAreOnTheWire) {
  ctl::StopTunnelRequest stop;
  UR_EXPECT_FALSE(nlohmann::json(stop).contains("hold"));
  stop.hold = true;
  UR_EXPECT_TRUE(nlohmann::json(stop).get<ctl::StopTunnelRequest>().hold);
  UR_EXPECT_FALSE(nlohmann::json::object().get<ctl::StopTunnelRequest>().hold);
  UR_EXPECT_TRUE(std::string(ctl::kStopReasonAppRestart) == "app_restart");
  UR_EXPECT_FALSE(ctl::IsFailsafeStop(ctl::kStopReasonAppRestart));

  ctl::StatusReply status;
  status.held_for_reconnect = true;
  UR_EXPECT_TRUE(nlohmann::json(status).get<ctl::StatusReply>().held_for_reconnect);
  nlohmann::json old = nlohmann::json(status);
  old.erase("held_for_reconnect");
  UR_EXPECT_FALSE(old.get<ctl::StatusReply>().held_for_reconnect);
  UR_EXPECT_FALSE(ctl::RedactStatusForForeignUid(status).held_for_reconnect);
}

// The daemon's own restart carries the hold to the next daemon; a record from a
// daemon that predates it reads as no hold.
UR_TEST(HoldTraffic_TheStopRecordCarriesTheHold) {
  namespace sr = urnw::selfrestart;
  sr::StopRecord record;
  record.stopReason = ctl::kStopReasonFailsafeSdkUnresponsive;
  record.error = "stopped";
  record.code = ctl::kCodeTunnelDead;
  record.writtenMillis = 1000;
  record.held = true;
  const auto back = sr::DecodeStopRecord(sr::EncodeStopRecord(record), 2000);
  UR_EXPECT_TRUE(back.has_value() && back->held);
  nlohmann::json old = nlohmann::json::parse(sr::EncodeStopRecord(record));
  old.erase("held");
  const auto oldBack = sr::DecodeStopRecord(old.dump(), 2000);
  UR_EXPECT_TRUE(oldBack.has_value() && !oldBack->held);
}

// The countdown warning says what happens now: the connection restarts and the
// traffic is held (the 2026-12-21 wording, 5786593d). It no longer promises the
// internet back.
UR_TEST(HoldTraffic_TheWarningSaysTheTrafficIsHeld) {
  const notice::Copy armed = notice::ArmedCopy();
  UR_EXPECT_TRUE(std::string(armed.key) == "conn_failsafe_armed");
  const std::string english = armed.english;
  UR_EXPECT_TRUE(english.find("traffic is held") != std::string::npos);
  UR_EXPECT_TRUE(english.find("restarts") != std::string::npos);
  UR_EXPECT_TRUE(english.find("keep your internet") == std::string::npos);
  UR_EXPECT_TRUE(english.find("turn the tunnel off") == std::string::npos);
}

// ---- lockdown (owner decisions 2026-12-16, third round) -------------------------

// With the kill switch on, a stop that ends a session or finds a floor keeps the
// armed floor (the user's Disconnect or Quit, the daemon's clean stop or
// restart); one that ends nothing arms nothing; with the switch off every stop
// lifts. Until 2026-12-16 every such stop lifted.
UR_TEST(HoldTraffic_LockdownKeepsTheFloorOnlyWithTheKillSwitchOn) {
  UR_EXPECT_TRUE(urnw::LandingForStop(true, true, false) == urnw::FilterState::Armed);
  UR_EXPECT_TRUE(urnw::LandingForStop(true, false, false) == urnw::FilterState::Off);
  UR_EXPECT_TRUE(urnw::LandingForStop(false, true, false) == urnw::FilterState::Off);
  UR_EXPECT_TRUE(urnw::LandingForStop(false, false, false) == urnw::FilterState::Off);
}

// Every way out of lockdown, as the app sees it: with no tunnel and the armed
// floor in force, the tray offers to turn the kill switch off (the window's
// Connect is the other way), and a held session offers the user's stop.
UR_TEST(HoldTraffic_LockdownAlwaysOffersAWayOut) {
  ctl::StatusReply locked;
  locked.tunnel_state = ctl::TunnelState::Stopped;
  locked.kill_switch = ctl::KillSwitchState::Armed;
  const notice::TrayRecovery recovery = notice::TrayRecoveryFor(false, locked);
  UR_EXPECT_TRUE(recovery.liftKillSwitch);
  // a kill switch that could not be installed is offered the same way out
  ctl::StatusReply failed = locked;
  failed.kill_switch = ctl::KillSwitchState::Failed;
  UR_EXPECT_TRUE(notice::TrayRecoveryFor(false, failed).liftKillSwitch);
}

// ---- owner decisions 2026-12-16, fourth round -------------------------------------

// The orphaned hold: a hold no app has started again for two minutes, counted
// from its landing and from each try, is treated as the app having quit. The
// kill switch then decides, as for a quit: off lifts, on keeps the floor.
UR_TEST(HoldTraffic_AHoldNoAppRetriesForTwoMinutesIsTheAppHavingQuit) {
  const urnw::HostSettings settings;
  UR_EXPECT_EQ(120u, settings.held_orphan_seconds);
  const int64_t since = 5000000;
  UR_EXPECT_FALSE(urnw::HoldOrphaned(settings, since, since));
  UR_EXPECT_FALSE(urnw::HoldOrphaned(settings, since, since + 119999));
  UR_EXPECT_TRUE(urnw::HoldOrphaned(settings, since, since + 120000));
  // no hold, and a window of 0, never release anything
  UR_EXPECT_FALSE(urnw::HoldOrphaned(settings, 0, since + 10 * 120000));
  urnw::HostSettings never;
  never.held_orphan_seconds = 0;
  UR_EXPECT_FALSE(urnw::HoldOrphaned(never, since, since + 10 * 120000));
  // the app's slowest retry is well inside the window, so an app that is
  // there keeps its hold
  UR_EXPECT_TRUE(notice::HeldReconnectPacer::kMaxGapMillis * 2 <=
                 static_cast<int64_t>(settings.held_orphan_seconds) * 1000);
  // the landing once it is released: the kill switch's
  UR_EXPECT_TRUE(urnw::LandingForStop(true, true, false) == urnw::FilterState::Armed);
  UR_EXPECT_TRUE(urnw::LandingForStop(false, true, false) == urnw::FilterState::Off);
}

// Providing keeps working under lockdown: the app starts the provider-only
// device under the armed floor as it would with none, and a Disconnect that
// keeps the floor keeps the session's device providing.
UR_TEST(HoldTraffic_ProvidingKeepsWorkingUnderLockdown) {
  namespace provide = urnw::provide;
  provide::DaemonProviderFacts locked;
  locked.answered = true;
  locked.killSwitchArmed = true;
  UR_EXPECT_TRUE(provide::DisconnectedProviderStep("always", locked) ==
                 provide::DisconnectedStep::Start);
  locked.providerRunning = true;
  locked.ownerConnected = true;
  locked.providerControlMode = "always";
  UR_EXPECT_TRUE(provide::DisconnectedProviderStep("always", locked) ==
                 provide::DisconnectedStep::None);
  UR_EXPECT_TRUE(provide::DisconnectedProviderStep("never", locked) ==
                 provide::DisconnectedStep::Stop);

  provide::SessionStopFacts stop;
  stop.sessionDevice = true;
  stop.disconnect = true;
  stop.mode = provide::ControlMode::Always;
  stop.firewallInForce = true;  // the kill switch's floor, kept by the Disconnect
  UR_EXPECT_TRUE(provide::KeepsSessionDevice(stop));
  stop.mode = provide::ControlMode::Never;
  UR_EXPECT_FALSE(provide::KeepsSessionDevice(stop));
}
