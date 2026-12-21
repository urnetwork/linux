// THE ONE CONNECT READING — the whole of what pane A's status row is allowed
// to say, computed in one pure function from one snapshot.
//
// WHY THIS FILE EXISTS. The hero used to be written from THREE copies of the
// connection state, each with its own writer, its own freshness and its own
// meaning:
//
//   ConnectPage::connected_    <- MainWindow::SetConnected(SdkHost::Connected())
//   ConnectPage::stats_.connected <- LiveStats, and only while the window was
//                                 visible (MainWindow.cpp gated ApplyStats on
//                                 windowVisible_, and did NOT gate the status
//                                 push beside it)
//   ConnectPage::connectStatus_ <- SdkHost's ConnectionStatusHandler push
//
// and the branch that printed "Connected" required TWO of them to agree while
// the branch that printed "Connecting to providers" required the third to hold
// a particular string. Three fixes rearranged those three copies; none of them
// asked what the copies MEAN. They mean this:
//
//   * ConnectViewController::GetConnected() (sdk/connect_view_controller.go:154)
//     returns `self.connected`, and `self.connected` is written in exactly one
//     place — ConnectLocationChanged (:116-125). It is "a destination is
//     SELECTED". It is NOT "providers are attached". LiveStats::connected is a
//     copy of it (SdkHost::ReadStats), and SdkHost::Connected() is that same
//     bit ANDed with "a DeviceRemote is bound over the current control
//     session".
//   * SdkHost's ConnectionStatusHandler — the feed that wrote connectStatus_ —
//     emits exactly TWO strings from its five call sites: "DESTINATION_SET"
//     and "DISCONNECTED". It NEVER emits CONNECTING, CONNECTED or
//     CONNECT_FAILED, so `status == "CONNECTING"` and the whole CONNECT_FAILED
//     branch were unreachable, and DESTINATION_SET — which stands for the
//     ENTIRE life of a carrying session, because the destination stays
//     selected while the tunnel carries — was being read as "in flight".
//
// So none of the three inputs could tell "connecting" from "connected", and
// the one signal that can — ConnectViewController::GetConnectionStatus(),
// which is CONNECTING until the provider window reports MinSatisfied and
// CONNECTED after (connect_view_controller.go:1055-1063) — was fetched into
// LiveStats::connectionStatus and then never read by the status writer.
//
// This header takes the fixed vocabulary instead:
//
//   sessionUp  = a destination is selected AND the daemon's tunnel is still
//                ours. There is something to disconnect from.
//   display    = the connect controller's display state
//                (ConnectSnapshot.DisplayState). The sdk decides Connected
//                (the count-based rule), "Finding providers…", the degrade
//                hold and "Connection degraded" after it, and the failed
//                state, the same for every app (owner, 2026-12-08: "Extras for
//                all apps"); this app keeps no copy of those rules.
//
// and returns text, dot and hero pose TOGETHER, in one value, so no caller can
// take them from different readings. That is the property the four reports
// were about; it is not a fourth condition. The dot of a state the sdk's
// vocabulary shares is the sdk's tone (urnet::connectDotToneFor, WithTone), the
// processing line is the sdk's notice (urnet::connectStatusNoticeFor), and the
// main control is the sdk's rule (urnet::connectMainControlFor), each asked by
// the page with this reading's state and the facts that are this platform's
// own: the daemon's tunnel and a disconnect in flight.
//
// Pure C++17 on purpose — no GTK, no SDK, no glib. It is a decision table, and
// it is exercised without a display by app/tests/HealthTest.cpp.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cctype>
#include <cstdint>
#include <string>

namespace urnw {
namespace health {

// The connect controller's own status. Unknown is NOT Disconnected: a
// controller that has just been opened reports Disconnected until its first
// window-monitor event (connect_view_controller.go:89), and reading that as
// "not connected" over a carrying tunnel is the same lie pointing the other
// way. SdkHost latches the last KNOWN status for the life of a session so this
// value cannot regress mid-session; Unknown is what is left before any status
// has ever landed.
enum class SdkStatus { Unknown, Disconnected, Connecting, DestinationSet, Connected, Failed };

// The connect controller's display state (ConnectSnapshot.DisplayState), the
// sdk's own decision. Unknown is no controller having said anything for this
// session (the window hidden since before its first status, or an sdk that
// predates the snapshot); SdkHost latches the last KNOWN value for the life of
// a session as it latches the status.
enum class Display { Unknown, Disconnected, Connecting, FindingProviders, Connected, Degraded, Failed };

// What the row says. One value per row of the table below; nothing else is
// representable.
enum class State {
  Disconnected,   // nothing to disconnect from
  Connecting,     // a session is up, no provider is active yet
  Evaluating,     // a session is up, providers are active, the window is short of its minimum
  Connected,      // a session is up and the sdk says connected (or holds it)
  Degraded,       // was Connected, and the sdk's degrade hold has run out
  Failed,         // the provider window settled on failure
  Disconnecting,  // a teardown THE USER ASKED FOR is in flight
  Processing,     // a purchase is being confirmed (overrides the balance and connection readings)
  Blocked,        // out of balance (overrides the connection reading)
};

// The hero pose. Mirrors ConnectCanvas::State one-for-one; a separate enum so
// this header stays free of GTK and the canvas cannot be written from here.
enum class Hero { Disconnected, Connecting, Connected, Error, Processing };

// The status dot. A token, not a hex: the page owns the palette (§8.1).
enum class Dot { Idle, Connecting, Green, Coral, Amber };

inline SdkStatus ParseSdkStatus(const std::string& raw) {
  if (raw.empty()) return SdkStatus::Unknown;
  std::string s;
  s.reserve(raw.size());
  for (const char c : raw) s += static_cast<char>(::toupper(static_cast<unsigned char>(c)));
  if (s == "CONNECTED") return SdkStatus::Connected;
  if (s == "CONNECTING") return SdkStatus::Connecting;
  if (s == "DESTINATION_SET") return SdkStatus::DestinationSet;
  if (s == "CONNECT_FAILED") return SdkStatus::Failed;
  if (s == "DISCONNECTED") return SdkStatus::Disconnected;
  return SdkStatus::Unknown;  // an unrecognised token is not evidence of anything
}

// The sdk's ConnectDisplay* values. A value this build does not know is not
// evidence of anything either.
inline Display ParseDisplay(const std::string& raw) {
  if (raw == "CONNECTED") return Display::Connected;
  if (raw == "FINDING_PROVIDERS") return Display::FindingProviders;
  if (raw == "CONNECTING") return Display::Connecting;
  if (raw == "DEGRADED") return Display::Degraded;
  if (raw == "FAILED") return Display::Failed;
  if (raw == "DISCONNECTED") return Display::Disconnected;
  return Display::Unknown;
}

// The snapshot. Every field is sampled at ONE instant from live getters (see
// SdkHost::ReadConnectReading) — never from a cached copy of another field —
// so two fields of one Signals value can never describe two different moments.
struct Signals {
  SdkStatus sdk = SdkStatus::Unknown;
  // A destination is selected (ConnectViewController::GetConnected()).
  bool destinationSelected = false;
  // A DeviceRemote is still bound over the CURRENT control session: the
  // daemon's tunnel is the one we started, and it is still there.
  bool tunnelBound = false;
  // What the sdk says of the connection (ConnectSnapshot.DisplayState).
  Display display = Display::Unknown;
  // Billing, not connection. It replaces the headline but never the action:
  // an out-of-balance session still has to be disconnectable.
  bool insufficientBalance = false;
  // The refusal is a paying account's data limit, not a lack of balance
  // (balance_notice::DataLimitGate): the same state, in words for the limit.
  bool dataLimit = false;
  // The sdk's status notice says processing (urnet::connectStatusNoticeFor
  // over SubscriptionBalance::IsPolling): a purchase is being confirmed, the
  // balance is mid-flight, and every app's row says so rather than a block
  // the purchase is about to clear.
  bool processing = false;
  // The user pressed Disconnect and the teardown is still in flight. Bounded
  // by the caller (ConnectPage::DisconnectIntentLive: it clears the moment the
  // session actually reads down, and in any case after 8s).
  bool disconnectRequested = false;
};

// THE ONE PREDICATE. "There is something to disconnect from." It is the
// session the sdk's main-control rule is asked about, and it selects the
// settled-idle row, so those cannot be answers to two different questions.
inline bool SessionUp(const Signals& s) { return s.destinationSelected && s.tunnelBound; }

// The session is driving its selection: it is up and its provider window has
// not settled on failure, so a row click on that selection is no new connect.
// A failed window is driven nowhere, and a click on its row connects again, as
// Windows' RowClickIsCurrent counts only CONNECTED, CONNECTING and
// DESTINATION_SET.
inline bool DrivesSelection(const Signals& s) {
  return SessionUp(s) && s.sdk != SdkStatus::Failed;
}

inline State Aggregate(const Signals& s) {
  // The user's intent outranks the controller's token, and it has to: the SDK
  // goes on reporting a selected destination right through a teardown, so a
  // token-only page answers a Disconnect press with "Connecting to providers".
  if (s.disconnectRequested) return State::Disconnecting;
  // A purchase being confirmed outranks the block it is about to clear, as
  // android, apple and windows have it: the balance is mid-flight, and telling
  // the user to add balance they have just paid for would be wrong.
  if (s.processing) return State::Processing;
  // Balance outranks the connection reading (an error the user must act on
  // beats a description of the transport), but never the teardown above.
  if (s.insufficientBalance) return State::Blocked;
  // NOTHING TO DISCONNECT FROM ⇒ Disconnected, whatever the controller says.
  // This is the half that makes a stale token harmless: DESTINATION_SET with
  // no bound tunnel is not "connecting", it is a leftover.
  if (!SessionUp(s)) return State::Disconnected;
  // A session IS up. What it shows is the sdk's: connected (or held there),
  // finding providers, degraded, failed.
  switch (s.display) {
    case Display::Connected:
      return State::Connected;
    case Display::FindingProviders:
      return State::Evaluating;
    case Display::Degraded:
      return State::Degraded;
    case Display::Failed:
      return State::Failed;
    case Display::Connecting:
    case Display::Disconnected:
    case Display::Unknown:
      break;
  }
  // Connecting, Disconnected and Unknown all mean the same thing over a live
  // session: it is coming up and no provider is active yet.
  return State::Connecting;
}

// ONE value. Text, dot and hero leave this function together or not at all —
// there is no path on which they can be taken from different readings.
struct Reading {
  State state = State::Disconnected;
  const char* textKey = "disconnected";
  const char* textEnglish = "Disconnected";
  Dot dot = Dot::Idle;
  Hero hero = Hero::Disconnected;
  bool showNotProtected = false;
};

// The dot of a state this table shares with the sdk's display vocabulary is
// the sdk's tone (WithTone, below); Render sets only this platform's own
// states' dots, a teardown in flight and a block on the balance.
inline Reading Render(const Signals& s) {
  Reading r;
  r.state = Aggregate(s);
  switch (r.state) {
    case State::Connected:
      r.textKey = "connected";
      r.textEnglish = "Connected";
      r.hero = Hero::Connected;
      break;
    case State::Degraded:
      // Windows' wording: the SDK reconnects on its own, so the line says so
      // rather than asking for a press the recovery does not need
      r.textKey = "conn_degraded";
      r.textEnglish = "Connection degraded — reconnecting";
      r.hero = Hero::Connecting;
      break;
    case State::Evaluating:
      r.textKey = "conn_finding_providers";
      r.textEnglish = "Finding providers…";
      r.hero = Hero::Connecting;
      break;
    case State::Connecting:
      r.textKey = "connecting_status_indicator";
      r.textEnglish = "Connecting to providers";
      r.hero = Hero::Connecting;
      break;
    case State::Failed:
      r.textKey = "conn_failed";
      r.textEnglish = "Couldn't connect";
      r.hero = Hero::Error;
      break;
    case State::Disconnecting:
      r.textKey = "site_app_disconnecting";
      r.textEnglish = "Disconnecting…";
      r.dot = Dot::Amber;
      r.hero = Hero::Processing;
      break;
    case State::Processing:
      // the words every app shows for the poll (the sdk's notice)
      r.textKey = "processing_subscription_balance";
      r.textEnglish = "Processing subscription balance...";
      r.hero = Hero::Processing;
      break;
    case State::Blocked:
      if (s.dataLimit) {
        r.textKey = "data_limit_reached";
        r.textEnglish = "Data limit reached";
      } else {
        // the out-of-data title, never "Insufficient balance" (parity P17)
        r.textKey = "out_of_data_free_title";
        r.textEnglish = "You've used today's free data";
      }
      r.dot = Dot::Coral;
      r.hero = Hero::Error;
      break;
    case State::Disconnected:
      r.textKey = "disconnected";
      r.textEnglish = "Disconnected";
      r.hero = Hero::Disconnected;
      r.showNotProtected = true;
      break;
  }
  return r;
}

// The plan's say over a refusal, which the reading cannot know. A paying account
// is not told to add balance: its refusal is a data limit, or one from before the
// purchase that has not cleared yet and says nothing (DataLimitGate), and then the
// connection reading stands. A purchase being confirmed says processing over
// either (Aggregate).
inline Signals WithPlan(Signals s, bool pro, bool dataLimit, bool processing) {
  s.dataLimit = dataLimit;
  if (pro && !dataLimit) s.insufficientBalance = false;
  s.processing = processing;
  return s;
}

// The sdk's display vocabulary for a state this table shares with it, for the
// sdk's dot tone (urnet::connectDotToneFor; owner, 2026-12-08); nullptr for
// this platform's own states, a teardown in flight and a block on the
// balance, whose dots are Render's. Processing names no display state: the
// sdk's notice decides its tone.
inline const char* SdkDisplayState(State state) {
  switch (state) {
    case State::Connected:
      return "CONNECTED";
    case State::Evaluating:
      return "FINDING_PROVIDERS";
    case State::Degraded:
      return "DEGRADED";
    case State::Failed:
      return "FAILED";
    case State::Connecting:
      return "CONNECTING";
    case State::Disconnected:
      return "DISCONNECTED";
    case State::Processing:
      return "";
    case State::Disconnecting:
    case State::Blocked:
      return nullptr;
  }
  return nullptr;
}

// This page's dot for each of the sdk's tones (ConnectDotTone*): green for
// connected, the connecting yellow, the failure coral (degraded and failed
// alike), and idle.
inline Dot DotForTone(const std::string& tone) {
  if (tone == "CONNECTED") return Dot::Green;
  if (tone == "CONNECTING") return Dot::Connecting;
  if (tone == "FAILURE") return Dot::Coral;
  return Dot::Idle;
}

// The reading with the sdk's tone as its dot, for a state whose dot is the
// sdk's (SdkDisplayState); this platform's own states keep Render's.
inline Reading WithTone(Reading r, const std::string& tone) {
  if (SdkDisplayState(r.state) != nullptr) r.dot = DotForTone(tone);
  return r;
}

// "There is a session to disconnect from, or a teardown the user asked for is
// still running": the main control's sessionUp and disconnectRequested for the
// sdk's rule (urnet::connectMainControlFor), and the tray's connect item.
inline bool PressStops(const Signals& s) { return SessionUp(s) || s.disconnectRequested; }

// The line under the status that says why a connect is not there yet, from
// the SDK's diagnosis of the forming window (WindowStatus.StallReason:
// evaluating, platform-unreachable, providers-unresponsive, rate-limited,
// auth-failing). Only while the attempt is building, held, degraded or
// failed; "evaluating", an unknown reason and the empty one of an SDK that
// predates the field say nothing the headline does not. Nor does
// "device-clock-wrong": the device clock message under the status says it,
// with how far off and how to fix it (DeviceClock.hpp). A failure with no
// reason says what Retry does. A null key is no line.
struct ReasonLine {
  const char* key = nullptr;
  const char* english = nullptr;
};

inline ReasonLine ReasonLineFor(State state, const std::string& stallReason) {
  const bool stalled = state == State::Connecting || state == State::Evaluating ||
                       state == State::Degraded || state == State::Failed;
  if (stalled) {
    if (stallReason == "platform-unreachable") {
      return {"conn_reason_platform", "Contacting the platform…"};
    }
    if (stallReason == "providers-unresponsive") {
      return {"conn_reason_providers", "Providers not responding — retrying…"};
    }
    if (stallReason == "rate-limited") {
      return {"conn_reason_rate_limited", "Rate limited — waiting…"};
    }
    if (stallReason == "auth-failing") {
      return {"conn_reason_auth", "Signing in to the platform is failing…"};
    }
  }
  if (state == State::Failed) {
    return {"conn_failed_detail",
            "No providers could be reached. Retry rebuilds the connection from scratch."};
  }
  return {};
}

// A provider is proven to carry the session: the tray's connected icon, as
// Windows' tray has it, where it used to mean only that a session was up.
inline bool Proven(const Reading& r) { return r.state == State::Connected; }

// The connection status the page shows, in the sdk's words (urnet::Disconnected
// and the rest), for the sdk's rules that take one: the kill switch notice
// (urnet::killSwitchNoticeVisible, owner 2026-12-07). Linux keeps no connect
// controller while disconnected, so the page's reading stands in for it.
//
// DISCONNECTED exactly when there is nothing to disconnect from and no
// teardown the user asked for is in flight, whatever the headline says over it:
// an out of balance account with no session is disconnected too. A session, or
// a teardown that has not read down yet, is the controller's status, and
// CONNECTING while the controller has said nothing of it or still says
// DISCONNECTED (Aggregate reads those the same way over a session): it is a
// connection until it reads down.
inline const char* SdkStatusToken(const Signals& s) {
  if (!SessionUp(s) && !s.disconnectRequested) return "DISCONNECTED";
  switch (s.sdk) {
    case SdkStatus::Connected:
      return "CONNECTED";
    case SdkStatus::DestinationSet:
      return "DESTINATION_SET";
    case SdkStatus::Failed:
      return "CONNECT_FAILED";
    case SdkStatus::Connecting:
    case SdkStatus::Disconnected:
    case SdkStatus::Unknown:
      break;
  }
  return "CONNECTING";
}

// The tray's reading of the window's one. The controller is open only while
// the window presents, so a session started while it was hidden has no status
// at all, and reads Connecting for as long as it stays hidden. With no
// evidence the session's own claim stands, Connected in icon and words, as
// Windows' tray has it. A status that was observed is never upgraded, and a
// teardown, a block or no session reads as the window's.
inline Reading TrayReading(const Reading& r, const Signals& s, bool statusObserved) {
  if (statusObserved || r.state != State::Connecting) return r;
  Signals claimed = s;
  claimed.display = Display::Connected;
  return Render(claimed);
}

// Nothing proven carries the session's traffic: it is routed into the tunnel
// and held there. True for Evaluating, Degraded and Failed over a session, and
// for any connection state over a session the daemon says it holds while it
// waits for a provider (`providerWait`, failsafe_notice::ShowsProviderWait;
// owner rule 2026-12-16): it measured nothing getting through, whatever the
// headline says. Never over a teardown in flight, a block on the balance (which
// has its own held line) or a purchase being confirmed.
inline bool TrafficHeld(const Reading& r, const Signals& s, bool providerWait = false) {
  if (!SessionUp(s)) return false;
  if (r.state == State::Evaluating || r.state == State::Degraded || r.state == State::Failed) {
    return true;
  }
  return providerWait && (r.state == State::Connecting || r.state == State::Connected);
}

// The line under the status row while traffic is held, as Windows words it.
// "Blocked, not exposed" is true only while the kill switch's floor is in
// force beside the tunnel (ctl::KillSwitchState::Connected); otherwise, or
// with no answer from the daemon, traffic that does not follow the capture
// routes can still leave, and the line says so.
struct HeldLine {
  const char* key;
  const char* english;
};

inline HeldLine HeldLineFor(bool floorInForce) {
  if (floorInForce) {
    return {"conn_traffic_blocked",
            "No working provider right now — your traffic is held, not exposed, except apps and "
            "sites you chose to bypass. Disconnect to go back to your normal connection."};
  }
  return {"conn_traffic_blocked_unprotected",
          "No working provider right now — traffic sent into the tunnel is going nowhere, and "
          "leak protection is off, so some traffic may bypass it. Disconnect to go back to "
          "your normal connection."};
}

}  // namespace health
}  // namespace urnw
