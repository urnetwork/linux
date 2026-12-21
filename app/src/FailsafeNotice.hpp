// What the app says about the daemon's dead-tunnel failsafe (TunnelWatchdog.hpp):
// the warning under the connect controls while a countdown runs on the live
// session, and the line after the failsafe ended one, in the two versions that
// differ on what matters: with the kill switch on the machine is still blocked,
// with it off it is back on the internet, unprotected. Windows' connect page
// says the same in the same words (ConnectPage::ApplyConnectStatus).
//
// And the tray's two recovery items, Windows' TrayIcon's: the tray is the one
// surface left while the window is closed to it, so it is where a machine the
// daemon still captures, or that the kill switch blocks, can be given back
// from.
//
// GTK-free, so every case is a table test; the surfaces translate each key and
// its English with T_.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "ControlProtocol.hpp"

namespace urnw::failsafe_notice {

struct Copy {
  const char* key;
  const char* english;
};

// The countdown warning (StatusReply::failsafe_armed). Since 2026-12-16 the daemon
// arms it only for a hung SDK, the one verdict that still ends a session
// (watchdog::ActionFor): the no-exit rules hold the traffic instead
// (ShowsProviderWait). An account out of balance is told it is held, and gets
// this only for that hung SDK too (TunnelWatchdog.hpp OutOfBalanceHold). The
// words say what now happens (owner rule 2026-12-16): the service restarts the
// connection by itself and holds the user's traffic until it is back, kill
// switch on or off. They used to promise the opposite ("URnetwork will turn the
// tunnel off automatically so you keep your internet"); reworded in the store
// for all 30 locales.
inline Copy ArmedCopy() {
  return {"conn_failsafe_armed",
          "If URnetwork doesn't respond shortly, the connection restarts automatically. Until it "
          "reconnects, traffic is held, except apps and sites you chose to bypass."};
}

// The warning shows while the live tunnel's countdown runs, and only then.
inline bool ShowsArmedWarning(bool failsafeArmed, ctl::TunnelState state) {
  return failsafeArmed && state == ctl::TunnelState::Up;
}

// THE HOLD (owner rule 2026-12-16; StatusReply::waiting_for_provider). The live
// tunnel carries nothing and the daemon holds its traffic in the tunnel while it
// reconnects: the connect page shows the held line (health::TrafficHeld,
// HeldLineFor), the existing words for "no working provider right now, your
// traffic is held", for as long as the daemon says so of a tunnel that is up.
inline bool ShowsProviderWait(bool waitingForProvider, ctl::TunnelState state) {
  return waitingForProvider && state == ctl::TunnelState::Up;
}

// THE HOLD ACROSS A RESTART (owner rule 2026-12-16; connect/CODESTYLE.md
// "Restarts the app starts on its own keep traffic held";
// StatusReply::held_for_reconnect). The session went down for a reason the
// service or this app began by itself while the user was connected, and the
// service holds the user's traffic behind its floor until this app starts it
// again: the window reads the session as connecting, keeps its Disconnect, and
// starts it again (HeldReconnectPacer). Not over a start or a teardown in
// flight, which say what happens next themselves, nor over another user's
// session (a redacted status), which is theirs to reconnect.
inline bool ReconnectsHeldSession(const ctl::StatusReply& status) {
  return status.held_for_reconnect && !status.redacted &&
         status.tunnel_state != ctl::TunnelState::Up &&
         status.tunnel_state != ctl::TunnelState::Starting &&
         status.tunnel_state != ctl::TunnelState::Stopping;
}

// When the window starts a held session again: at once, then after 5 s,
// doubling to a minute while the starts keep failing, so a service that cannot
// bring the session up is not asked in a loop. Starts over when the hold ends.
class HeldReconnectPacer {
 public:
  static constexpr int64_t kFirstGapMillis = 5000;
  static constexpr int64_t kMaxGapMillis = 60000;

  bool Due(int64_t nowMillis) const { return attempts_ == 0 || nowMillis >= nextMillis_; }
  void Attempted(int64_t nowMillis) {
    int64_t gap = kFirstGapMillis;
    for (int i = 0; i < attempts_ && gap < kMaxGapMillis; ++i) gap *= 2;
    if (gap > kMaxGapMillis) gap = kMaxGapMillis;
    ++attempts_;
    nextMillis_ = nowMillis + gap;
  }
  void Reset() {
    attempts_ = 0;
    nextMillis_ = 0;
  }
  int attempts() const { return attempts_; }

 private:
  int attempts_ = 0;
  int64_t nextMillis_ = 0;
};

// The line after a stop, by what the daemon reports the kill switch is now.
// nullopt for a stop the failsafe did not make, and for a kill switch that
// could not be armed: the daemon's own sentence says what was left behind
// then, and neither version here would be true.
inline std::optional<Copy> StoppedCopy(const std::string& stopReason,
                                       ctl::KillSwitchState killSwitch) {
  if (!ctl::IsFailsafeStop(stopReason)) return std::nullopt;
  switch (killSwitch) {
    case ctl::KillSwitchState::Armed:
      return Copy{"conn_failsafe_blocked",
                  "The tunnel could not carry traffic, so URnetwork shut it down. The kill "
                  "switch is on, so traffic is held until you connect again or turn the kill "
                  "switch off. Only apps and sites you chose to bypass can still connect."};
    case ctl::KillSwitchState::Off:
      return Copy{"conn_failsafe_restored",
                  "URnetwork disconnected you to keep you online: the tunnel was up but "
                  "nothing was getting through. Your traffic is going out normally now and is "
                  "NOT protected. Press Connect to try again."};
    case ctl::KillSwitchState::Connected:
    case ctl::KillSwitchState::Failed:
      break;
  }
  return std::nullopt;
}

// The tray's recovery items, each offered only while it is the answer to
// something and the window holds no session, whose own Disconnect is then the
// answer instead.
struct TrayRecovery {
  // "Force the tunnel off (recovery)": stop_tunnel, for a tunnel the daemon
  // still runs or whose capture routes are still in.
  bool forceTunnelOff = false;
  // "Turn off the kill switch (unblock this machine)": the kill switch off,
  // for a floor that blocks this machine with no tunnel up, armed or left
  // behind by an arm that failed.
  bool liftKillSwitch = false;

  bool operator==(const TrayRecovery& other) const {
    return forceTunnelOff == other.forceTunnelOff && liftKillSwitch == other.liftKillSwitch;
  }
  bool operator!=(const TrayRecovery& other) const { return !(*this == other); }

  static Copy ForceTunnelOffCopy() {
    return {"conn_tray_force_tunnel_off", "Force the tunnel off (recovery)"};
  }
  static Copy LiftKillSwitchCopy() {
    return {"conn_tray_lift_kill_switch", "Turn off the kill switch (unblock this machine)"};
  }
};

// The items for the daemon's `status`, read while the window is
// `windowConnected` or not. Another user's session (a redacted status) is
// theirs to end: taking it over is its own action, never a recovery item.
inline TrayRecovery TrayRecoveryFor(bool windowConnected, const ctl::StatusReply& status) {
  TrayRecovery recovery;
  if (windowConnected || status.redacted) return recovery;
  // A held session (ReconnectsHeldSession) is the user's still: the kill switch
  // does not lift its floor, stop_tunnel (the user's stop) does, so the tray
  // offers that and not the kill switch.
  if (status.held_for_reconnect) {
    recovery.forceTunnelOff = true;
    return recovery;
  }
  recovery.forceTunnelOff =
      status.tunnel_state == ctl::TunnelState::Up || status.routes_installed;
  // A connect in flight holds the traffic with its own floor, not the kill
  // switch's (ctl::StatusReply::connecting): the switch, on or off, is the
  // user's setting then, never a block to turn off (owner decision 2026-12-18).
  recovery.liftKillSwitch = status.tunnel_state != ctl::TunnelState::Up && !status.connecting &&
                            (status.kill_switch == ctl::KillSwitchState::Armed ||
                             status.kill_switch == ctl::KillSwitchState::Failed);
  return recovery;
}

}  // namespace urnw::failsafe_notice
