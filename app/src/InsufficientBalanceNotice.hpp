// The out-of-balance notice: when the Connect page's held alert shows and when
// the desktop notification is posted and withdrawn.
//
// Out of balance is a billing state, not a dropped tunnel. While a connection
// is requested the tunnel keeps capturing with no provider behind it, so the
// user is told that their traffic is held and that Disconnect releases it.
// Nothing here ever disconnects: the notice only informs, and the user's own
// Disconnect (MainWindow::ToggleConnect) is the one way out. The daemon's
// dead-tunnel failsafe holds for the same state, read from the same status
// (TunnelWatchdog.hpp OutOfBalanceHold), so the sentence stays true.
//
// It is true only over a tunnel that is there. The selected destination and the
// status outlive a tunnel the daemon stopped (the DeviceRemote keeps answering
// with its last values), so the alert and the notification say what the traffic
// is doing from the capture itself (TrafficLineFor): held, blocked by the kill
// switch's floor, or not protected.
//
// A free account out of data is offered Pro first (owner 2026-12-15, the
// monetize spec's D2): the alert's title says today's free data is used, a line
// says what UR Pro adds, and its Upgrade opens the welcome offer or the trial
// (MainWindow::OpenOutOfDataUpsell, DataPlanAlerts.hpp). A paying account
// refused at a data limit gets the same alert and notification in words for the
// limit, with no upgrade on offer (DataLimitGate): a line about data packs, Buy
// data on ur.io and Redeem a data code (D3).
//
// Checkout rides the tunnel on this platform, so while the traffic is held or
// blocked the alert also says to disconnect before paying (SaysDisconnectFirst).
//
// An episode starts when insufficient balance is first seen and ends when it
// clears. The notification is posted at most once per episode, at the first
// observation where the gate holds and a connection is requested (a Pro plan
// or a balance poll at entry defers it), and replaced in place if what it says
// stops being true. It is withdrawn when the episode ends or the connection is
// no longer requested; a disconnect does not re-arm it within the episode. An
// episode's post alerts only as the sdk's quiet time says
// (InsufficientBalanceNoticeQuietTime): one back within 10 minutes of the last
// notification going away shows without alerting.
//
// A new connect is a different matter: with no balance it is blocked and the
// entry point shows the upgrade path instead (the sdk's start gate, below). A
// gesture never touches a session that is already up: a blocked one leaves it
// as it is.
//
// Pure and dependency-free so tests/InsufficientBalanceNoticeTest.cpp runs
// without GTK. Not thread safe: driven from the GTK main loop only.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <utility>

namespace urnw {
namespace balance_notice {

struct Signals {
  // ContractStatus.InsufficientBalance from the live connect reading.
  bool insufficientBalance = false;
  bool pro = false;
  // A purchase confirmation poll is in flight; the balance is about to change.
  bool polling = false;
  // A destination is selected, i.e. the tunnel is asked to carry traffic.
  bool connectRequested = false;
  // The refusal is a paying account's data limit (DataLimitGate).
  bool dataLimit = false;
  // The tunnel is there and its routes capture this machine's traffic (Captured).
  bool captured = false;
  // The kill switch's floor is installed, with or without a tunnel.
  bool floorInForce = false;
};

// The existing out-of-balance gate (mac ConnectActions).
inline bool Gate(const Signals& s) { return s.insufficientBalance && !s.pro && !s.polling; }

// A connection is requested for an out-of-balance account: the Connect page
// shows the held alert with Upgrade and Disconnect.
inline bool HeldAlert(const Signals& s) { return Gate(s) && s.connectRequested; }

// A connection is requested for a paying account refused at a data limit: the
// same alert, with Disconnect alone.
inline bool DataLimitAlert(const Signals& s) { return s.dataLimit && s.connectRequested; }

// The page's alert shows, for either reason.
inline bool ShowsAlert(const Signals& s) { return HeldAlert(s) || DataLimitAlert(s); }

// Whether the capture is there. The bound device falls with the daemon's
// verdict, at once and whatever the daemon's last status said. A status in hand
// can add that a running tunnel holds no routes; one from before the tunnel came
// up, or none yet, says nothing about it.
struct DaemonCapture {
  bool tunnelUp = false;
  bool routesInstalled = false;
};

inline bool Captured(bool tunnelBound, const std::optional<DaemonCapture>& daemon) {
  if (!tunnelBound) return false;
  return !daemon || !daemon->tunnelUp || daemon->routesInstalled;
}

// What the traffic is doing while refused.
enum class TrafficLine {
  // the routes are installed: traffic goes into the tunnel and waits
  Held,
  // no capture, and the kill switch's floor keeps the machine's traffic in
  Blocked,
  // no capture and no floor: traffic goes out the normal way
  NotProtected,
};

inline TrafficLine TrafficLineFor(const Signals& s) {
  if (s.captured) return TrafficLine::Held;
  return s.floorInForce ? TrafficLine::Blocked : TrafficLine::NotProtected;
}

// A string of the alert or the notification. The key and the English travel
// together, as gettext looks them up.
struct Text {
  const char* key = "";
  const char* english = "";
};

inline Text AlertTitle(const Signals& s) {
  if (s.dataLimit) return {"data_limit_reached", "Data limit reached"};
  return {"out_of_data_free_title", "You've used today's free data"};
}

// What UR Pro adds over the free plan, the line under the title of every Get
// Pro sheet (UpgradeSheet), in the benefits sentence every Get Pro sheet uses,
// Android's and Apple's too (pro_benefits_tooltip; owner 2026-12-21, "Longer,
// with hosted proxies"). The out-of-data alert keeps its own approved line
// (AlertBody, out_of_data_free_body).
inline constexpr Text kProBenefits{
    "pro_benefits_tooltip",
    "UR Pro adds 10 TiB a month, the quality tier of providers, WireGuard, OpenVPN and SOCKS "
    "profiles, and more hosted proxies."};
// Its sentence once the server reports hosted proxies as part of Pro
// (pro_features::HostedProxies): hosted proxies and the browser extension.
inline constexpr Text kProBenefitsWithExtension{
    "pro_benefits_with_extension",
    "UR Pro adds 10 TiB a month, the quality tier of providers, the browser extension, and hosted "
    "proxies: HTTPS, SOCKS, WireGuard and OpenVPN."};
inline constexpr Text ProBenefits(bool hostedProxiesPartOfPro) {
  return hostedProxiesPartOfPro ? kProBenefitsWithExtension : kProBenefits;
}

// The alert's line about what to do next: what UR Pro adds for a free account,
// in the out-of-data upsell's approved line, a data pack for a paying account
// at its limit.
inline Text AlertBody(const Signals& s) {
  if (s.dataLimit) {
    return {"out_of_data_pro_body",
            "You've used your plan's data. A data pack keeps you connected and stays valid for a "
            "year."};
  }
  return {"out_of_data_free_body",
          "UR Pro adds 10 TiB a month, the quality tier of providers, and WireGuard, OpenVPN and "
          "SOCKS profiles."};
}

inline Text TrafficText(const Signals& s) {
  switch (TrafficLineFor(s)) {
    case TrafficLine::Held:
      if (s.dataLimit) {
        return {"data_limit_held_notice",
                "Your traffic is held in the tunnel until more data is available or you "
                "disconnect."};
      }
      return {"insufficient_balance_held_notice",
              "Your traffic is held in the tunnel until you upgrade or disconnect."};
    case TrafficLine::Blocked:
      return {"conn_traffic_blocked",
              "No working provider right now — your traffic is held, not exposed, except apps "
              "and sites you chose to bypass. Disconnect to go back to your normal connection."};
    case TrafficLine::NotProtected:
      break;
  }
  return {"conn_not_protected", "Your internet traffic is not protected."};
}

// Paying while refused. Checkout is a page on the network: the upgrade sheet's web
// view or the browser it falls back to, and the sheet's own requests. All of them
// are this machine's ordinary sockets: only the daemon's carry the egress mark
// (Tunnel.hpp kEgressMark), so the capture takes them and the floor stops them.
// While the traffic is held or blocked a payment cannot get through, and there is
// deliberately no way around that: a checkout bypass could leak. So the alert says
// to disconnect first, and the user's own Disconnect (which lifts the floor too,
// TunnelHost's stop for a user) gives the network back. Nothing here disconnects.
// With no capture and no floor the page goes out the normal way. A paying
// account at a limit is offered Buy data, a page in the browser that is held
// the same way, so Buy data disconnects first and says so itself
// (plan_alerts::BuyDataRouteFor); the line's words are the upgrade's, so it
// stays the free account's.
inline bool SaysDisconnectFirst(const Signals& s) {
  return HeldAlert(s) && TrafficLineFor(s) != TrafficLine::NotProtected;
}

inline Text DisconnectFirstText() {
  return {"insufficient_balance_disconnect_first",
          "To upgrade, press Disconnect first. Payment can't get through until you do."};
}

// The alert's refresh line, its Why? and its Upgrade explain a balance to refill.
// A paying account at a limit has neither to act on.
inline bool AlertOffersUpgrade(const Signals& s) { return !s.dataLimit; }

// A paying account at a limit is offered data instead: Buy data and Redeem a
// data code. Never a free account (Pro first).
inline bool AlertOffersData(const Signals& s) { return s.dataLimit; }

// A refusal the plan does not explain. The server refuses a paying account with
// the same status it gives an empty one when a data limit stands in the way: the
// client's own data cap, or the plan's data. Gate never applies to it, so without
// this the account hears nothing.
//
// Pro and the status together do not always mean that. A refusal made before a
// purchase still stands right after it: the status changes only with the next
// contract result, and a held connection that sends nothing may not get one. So a
// refusal seen while the plan was known not to be Pro says nothing about the Pro
// plan until it clears, and the first balance of a launch is not an upgrade: a
// plan not fetched yet decides nothing.
class DataLimitGate {
 public:
  bool Observe(bool insufficientBalance, bool planKnown, bool pro, bool polling) {
    if (!insufficientBalance) {
      refusedBeforePro_ = false;
      return false;
    }
    if (planKnown && !pro) refusedBeforePro_ = true;
    return planKnown && pro && !refusedBeforePro_ && !polling;
  }

 private:
  bool refusedBeforePro_ = false;
};

// Posts and withdraws the desktop notification through a sink with
// Post(title, body, alerts), Withdraw() and QuietTimeAlerts(). Only an episode's
// first post can alert: a correction replaces it quietly, as on the other
// platforms, since a desktop shows each post of a notification again. The first
// post alerts as QuietTimeAlerts() says, which asks the sdk's quiet time
// (InsufficientBalanceNoticeQuietTime.Post); the sink's Withdraw tells it the
// notification went away. The sink is a template parameter so tests can count
// calls.
class Tracker {
 public:
  template <class Sink>
  void Observe(const Signals& s, Sink& sink) {
    if (!s.insufficientBalance) {
      // the episode ended: withdraw and re-arm
      Withdraw(sink);
      posted_ = false;
      return;
    }
    if (!s.connectRequested) {
      // nothing is held any more; posted_ stays set so the episode does not
      // post again after a disconnect
      Withdraw(sink);
      return;
    }
    if (!Gate(s) && !s.dataLimit) return;
    // the same id replaces in place, so a notice still up never goes on saying
    // what has stopped being true (a tunnel the daemon stopped under it)
    const Said said{s.dataLimit, TrafficLineFor(s)};
    if (!posted_ || (shown_ && !(said == said_))) {
      // a new notification asks the quiet time; a correction never alerts
      const bool alerts = !posted_ && sink.QuietTimeAlerts();
      posted_ = true;
      shown_ = true;
      said_ = said;
      sink.Post(AlertTitle(s), TrafficText(s), alerts);
    }
  }

  bool Shown() const { return shown_; }

 private:
  struct Said {
    bool dataLimit = false;
    TrafficLine line = TrafficLine::NotProtected;
    bool operator==(const Said& o) const { return dataLimit == o.dataLimit && line == o.line; }
  };

  template <class Sink>
  void Withdraw(Sink& sink) {
    if (!shown_) return;
    shown_ = false;
    sink.Withdraw();
  }

  bool posted_ = false;
  bool shown_ = false;
  Said said_;
};

// ---- the start-connect gate ----------------------------------------------------
// Connect with no balance is blocked; a connection that runs out of balance
// stays up (urnetwork/android#483). The gate is the sdk's: the network space's
// ConnectStartGate (connect_start_gate.go), which every connect entry point
// asks through MainWindow::ConnectBlockedByBalance before it starts anything:
// the tray menu, the Connect page, a location pick, connect on launch and the
// post-sign-in connect. It latches out of balance past the user's Disconnect,
// blocks a location change while held (owner, 2026-12-08), and reads a stale
// balance first. What is left here is the balance the recovery below reads.

// The subscription balance as last fetched. Times are on one monotonic clock,
// injected by the caller.
struct AccountBalance {
  bool known = false;
  bool pro = false;
  int64_t availableBytes = 0;
  // bytes held in open contracts, returned when they close
  int64_t openTransferBytes = 0;
  int64_t fetchedAtMillis = 0;
};

// ---- reserved or used up, and recovering by itself ----------------------------
// Out of balance reads the same whether the balance is used up or only held as
// Pending by open (or abandoned) connections, which return what they do not
// use as they close. The alert says which (OutOfBalanceKindFor), and a connect
// the user asked for that the balance blocked recovers by itself
// (BalanceRecovery): a start the gate refused waits with the press (the retry
// the gate was handed), and a requested connection held out of balance waits
// too. Every reading and balance change is fed in, and once the available
// balance is back at kRecoveryThresholdBytes the connect is retried: the
// refused press runs again past the gate, or the held connection is rebuilt,
// which asks for new contracts and drops the latched status a held connection
// that sends nothing never clears. The same rules as android
// BalanceRecovery.kt.
//
// The retry is bounded:
//   - Once per recovery. A block arms it, and so does a reading below the
//     threshold; a retry disarms it. Only a reading fetched at or after the
//     arming counts, so a balance read before the block never retries.
//   - At most kRecoveryMaxRetries in a row. A new ask from the user refills
//     them, and so does a connection that stays out of the block for
//     kRecoveryBudgetResetMillis after a retry.
// It never connects a user who did not ask: only a refused press or a
// connection already requested is retried, and the user's Disconnect, another
// connect, a sign-out or Cancel ends the wait (Clear).

// The available balance at which data counts as back for a blocked connect,
// and the reserved balance whose return could bring it back. The server grants
// a contract down to 1 MiB, but a connection opens several at once and ramps
// each to 128 MiB, so a few MiB back would only block again.
inline constexpr int64_t kRecoveryThresholdBytes = 64LL * 1024 * 1024;
// Retries in a row before the user has to act again.
inline constexpr int kRecoveryMaxRetries = 3;
// How long a retried connection stays out of the block to refill the retries.
inline constexpr int64_t kRecoveryBudgetResetMillis = 10LL * 60 * 1000;

enum class OutOfBalanceKind {
  // no balance known, Pro, or the balance reads available again: say neither
  Unknown,
  // enough is reserved (Pending) that its return could bring data back
  Reserved,
  // nothing meaningful is reserved: out until the free refresh or an upgrade
  Exhausted,
};

// Reserved or used up, by the same threshold the recovery waits for: reserved
// when at least that much is held by open connections. No time is promised for
// its return; connections close when they are used up or end.
inline OutOfBalanceKind OutOfBalanceKindFor(const AccountBalance& b) {
  if (!b.known || b.pro) return OutOfBalanceKind::Unknown;
  if (kRecoveryThresholdBytes <= b.availableBytes) return OutOfBalanceKind::Unknown;
  if (kRecoveryThresholdBytes <= b.openTransferBytes) return OutOfBalanceKind::Reserved;
  return OutOfBalanceKind::Exhausted;
}

// What the Connect page says about the recovery.
struct RecoveryState {
  // a refused start is waiting for the balance (Cancel clears it)
  bool startWaiting = false;
  // a retry is still allowed: "You'll be reconnected when data is available again."
  bool retriesLeft = true;
};

enum class RecoveryStepKind {
  None,
  // run the refused press again (RecoveryStep::target), past the gate
  Start,
  // rebuild the held connection (connect again to its location)
  Rebuild,
};

template <class Target>
struct RecoveryStep {
  RecoveryStepKind kind = RecoveryStepKind::None;
  Target target{};
};

// Not thread safe: driven from the GTK main loop only. Times are on the
// monotonic clock AccountBalance::fetchedAtMillis is stamped with.
template <class Target>
class BalanceRecovery {
 public:
  RecoveryState State() const {
    RecoveryState state;
    state.startWaiting = refusedStart_.has_value();
    state.retriesLeft = retries_ < kRecoveryMaxRetries;
    return state;
  }

  // The gate refused a start the user asked for: wait for the balance to run
  // it again. A new ask refills the retries.
  void StartRefused(Target target, int64_t nowMillis) {
    refusedStart_ = std::move(target);
    retries_ = 0;
    Arm(nowMillis);
  }

  // The user took the connect into their own hands (connected, disconnected,
  // signed out, or cancelled the wait): nothing is waiting any more.
  void Clear() {
    refusedStart_.reset();
    armedAtMillis_.reset();
    retries_ = 0;
  }

  // One observation: whether the out-of-balance gate holds, whether a
  // connection is requested, and the last balance reading. Returns the retry
  // to make now, at most one per recovery.
  RecoveryStep<Target> Observe(bool gate, bool connectRequested, const AccountBalance& balance,
                               int64_t nowMillis) {
    const bool heldNow = gate && connectRequested;
    if (heldNow && !held_) Arm(nowMillis);  // a connection the user asked for is newly held
    held_ = heldNow;
    if (connectRequested && !heldNow && 0 < retries_ &&
        kRecoveryBudgetResetMillis <= nowMillis - lastRetryAtMillis_) {
      retries_ = 0;
    }
    if (!refusedStart_ && !heldNow) {
      armedAtMillis_.reset();
      return {};
    }
    if (!balance.known) return {};
    if (balance.availableBytes < kRecoveryThresholdBytes) {
      Arm(balance.fetchedAtMillis);
      return {};
    }
    if (!armedAtMillis_ || balance.fetchedAtMillis < *armedAtMillis_ ||
        kRecoveryMaxRetries <= retries_) {
      return {};
    }
    armedAtMillis_.reset();
    ++retries_;
    lastRetryAtMillis_ = nowMillis;
    RecoveryStep<Target> step;
    if (refusedStart_) {
      step.kind = RecoveryStepKind::Start;
      step.target = std::move(*refusedStart_);
      refusedStart_.reset();
    } else {
      step.kind = RecoveryStepKind::Rebuild;
    }
    return step;
  }

 private:
  void Arm(int64_t atMillis) {
    if (!armedAtMillis_) armedAtMillis_ = atMillis;
  }

  std::optional<Target> refusedStart_;
  bool held_ = false;
  std::optional<int64_t> armedAtMillis_;
  int retries_ = 0;
  int64_t lastRetryAtMillis_ = 0;
};

// What the Connect page adds for the balance: whether the data is reserved or
// used up, shown in the held alert, and the recovery's promise, shown on its
// own row under it. A refused start waits outside the held alert too (nothing
// is held while it waits), so its row shows alone, with Cancel, the only way
// to stop it.
struct RecoveryLines {
  OutOfBalanceKind kind = OutOfBalanceKind::Unknown;
  // "You'll be reconnected when data is available again."
  bool willReconnect = false;
  // Cancel beside it: a refused start has no Disconnect to stop it
  bool cancel = false;
};

inline RecoveryLines RecoveryLinesFor(const Signals& s, OutOfBalanceKind kind,
                                      const RecoveryState& recovery) {
  RecoveryLines lines;
  lines.kind = HeldAlert(s) ? kind : OutOfBalanceKind::Unknown;
  lines.willReconnect = recovery.retriesLeft && (recovery.startWaiting || HeldAlert(s));
  lines.cancel = lines.willReconnect && recovery.startWaiting;
  return lines;
}

}  // namespace balance_notice
}  // namespace urnw
