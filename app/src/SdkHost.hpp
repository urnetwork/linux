// SdkHost — the UNPRIVILEGED core of the Linux GUI (the daemon-split model,
// linux/MIGRATION.md; the shape Apple and Windows ship). It owns the SDK's
// api/auth surface (NetworkSpace, Api, LocalState) in-process, but the VPN
// itself lives in urnetworkd: StartTunnel talks to the daemon over the unix
// control socket (ControlClient — connect → hello with version enforcement →
// start_tunnel) and then binds a urnet::DeviceRemote to the daemon's
// DeviceLocal over the SDK's loopback mTLS device RPC. Everything downstream
// (view controllers, listeners, the drawer accessors) runs against the shared
// Device interface exactly as before. This process never needs root and
// degrades cleanly with no daemon present (TunnelStartResult below).
//
// Callbacks fire on SDK background threads, or inline on the thread that made
// the write a device listener reports: a DeviceRemote tells its listeners a
// connect or setting write from the setter itself (sdk
// device_remote_connect_state.go, device_remote_setting_state.go), which here
// is usually the GTK thread holding mutex_. So a listener callback never takes
// mutex_, and the UI marshals the callbacks onto the GTK main loop
// (PostToMain).
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <urnetwork_sdk.hpp>

#include "AccountSignIn.hpp"
#include "ClientEvents.hpp"
#include "ClientLimitNotice.hpp"
#include "ConnectCommandQueue.hpp"
#include "MainRead.hpp"
#include "NetworkMenuPresentation.hpp"
#include "OrderedWorker.hpp"
#include "ControlClient.hpp"
#include "DaemonRuns.hpp"
#include "ExtenderReset.hpp"
#include "LogUpload.hpp"
#include "Health.hpp"
#include "HotspotProxyPresentation.hpp"
#include "ProFeaturesNotice.hpp"
#include "ProvideLifecycle.hpp"
#include "ReadingOrder.hpp"
#include "RowConnectCoalescer.hpp"
#include "RpcSession.hpp"
#include "SessionLimitNotice.hpp"
#include "SignUpRetryPolicy.hpp"
#include "SignOut.hpp"
#include "SlowInternet.hpp"
#include "TrayNetworkMenu.hpp"
#include "VerifySendNotice.hpp"
#include "AddSignInFlow.hpp"
#include "AppLaunchers.hpp"
#include "AppSplit.hpp"
#include "ApiFailureText.hpp"
#include "BittensorWalletFlow.hpp"
#include "SsoBridge.hpp"
#include "TeamSignIn.hpp"
#include "ThemePalette.hpp"
#include "ToldValue.hpp"
#include "WalletBridgeRoute.hpp"
#include "WalletConnect.hpp"

namespace urnw {

class CryptoInvoiceHost;

// A generated field of the sdk's that is omitted when empty reads as
// std::optional, one that is not as its value: either reads as the value,
// "" or 0 when absent.
inline std::string SdkText(const std::string& value) { return value; }
inline std::string SdkText(const std::optional<std::string>& value) {
  return value.value_or(std::string());
}
inline int64_t SdkMillis(int64_t value) { return value; }
inline int64_t SdkMillis(const std::optional<int64_t>& value) { return value.value_or(0); }

// The sdk's kind of a failed call's error and its wait (ApiFailureText.hpp),
// read from the very text the sdk's callback was handed. Call it in the
// callback, on the sdk's thread, before anything posts the error: the C ABI
// resolves a text only among the errors it handed out most recently. No
// error is no kind; never pass a text the app made.
inline ApiFailure ApiFailureOf(const std::optional<std::string>& err) {
  ApiFailure failure;
  if (!err) return failure;
  failure.kind = urnet::apiErrorKindFor(err);
  failure.retryAfterMillis = urnet::apiErrorRetryAfterMillisFor(err);
  return failure;
}

// What a sheet that adds an email or phone to this account says when its code
// did not verify (ApiFailureText.hpp VerifyFailureLine): a refused code, or why
// the code was not checked, never the server's words or the call's. {"", ""}
// when it verified. Call it in authVerify's callback, as ApiFailureOf. The
// session cap's refusal has its own line, which the sheets show first.
inline ApiLine AddedSignInVerifyLine(const std::optional<urnet::AuthVerifyResult>& result,
                                     const std::optional<std::string>& err) {
  const bool refused = result && result->error;
  if (!err && result && !refused) return ApiLine{"", ""};
  return VerifyFailureLine(urnet::verifyRefusalKindForError(
      err, result.has_value(), refused ? SdkText(result->error->code) : std::string(),
      refused ? SdkText(result->error->message) : std::string()));
}

struct AuthResult {
  bool ok = false;
  bool verification_required = false;
  std::string error;
  // Wallet sign-in authenticated but the wallet has no network yet: the host
  // kept the signed wallet_auth (see CreateNetworkWithPendingWallet) and the
  // UI routes into the create-network page instead of dead-ending.
  bool wallet_needs_network = false;
  // Google/Apple/Microsoft/X (the provider's web flow) authenticated but the
  // identity has no network yet: the host kept the identity token (see
  // CreateNetworkWithPendingSso) and the UI routes into the create-network
  // page the same way.
  bool sso_needs_network = false;
  // With sso_needs_network: the new account's network name as the server
  // suggests it (sdk AuthLoginResult.NetworkName, an X sign-in's handle), ""
  // for none. The create page's name field starts with it and stays editable.
  std::string networkName = {};
  // The account exists under other sign-in methods (comma-joined), so this
  // attempt cannot sign it in; the UI names them (login_error_auth_allowed).
  std::string authAllowed = {};
  bool sso = false;  // the outcome of an sso attempt (its generic error copy)
  // With verification_required: whether the server sent the code (its
  // send_error); the verify page must not say a code was sent otherwise.
  VerifySendNotice sendNotice = {};
  // The network's concurrent client limit refused this device's client (the
  // sdk's AuthNetworkClientError.ClientLimitPrompt): the sign-in screens say
  // what to do (client_limit::SignInRefusalBody) instead of the server's words.
  client_limit::Prompt clientLimitPrompt = client_limit::Prompt::None;
  // The account's cap of active sessions refused the sign-in, or this device's
  // client after it (the sdk's SessionErrorCodeLimitReached): the sign-in
  // screens say where to sign sessions out (session_limit::SignInRefusalBody)
  // instead of the server's words. Nothing is kept to try again.
  bool sessionLimit = false;
  // The person's Team takes only its provider's sign-in (the sdk's
  // TeamSsoRequiredErrorCode), so their own way was refused: refusalText says
  // what to do, in this app's words.
  bool teamRequired = false;
  // The sdk's attempt of browserProvider (Microsoft or X) refused the return
  // (SdkHost::FinishApiSignIn): the sign-in screen words it itself
  // (sso::BrowserFailureTextFor), and a cancel says nothing. `error` keeps the
  // sdk's words, for the log.
  sso::BrowserFailure browserFailure = sso::BrowserFailure::None;
  std::string browserProvider = {};
  // A refused sso sign-in or sign-up: the server's own words (sdk
  // SignInRefusalText of its message, BrowserSignInRefusalText of a refused
  // Microsoft or X return), "" when it sent none a person can read (none, or
  // a bare code). The screen shows them, and its own line only for "" (owner
  // 2026-12-06, Question 90); `error` keeps the raw words, for the log.
  // With apiFailed, the same for every other sign-in call, by the sdk's one
  // rule (urnet::signInErrorText): "" for a call that failed too.
  std::string refusalText = {};
  // The api call failed or refused the sign-in (SdkHost's SignInCallFailed and
  // SignInRefused): a screen shows refusalText, or its own line for "", never
  // `error` (Go's words, a raw response body). False for a failure of the
  // app's own flow (a wallet's), which carries its words in `error`.
  bool apiFailed = false;
  // The account exists (its token came back) and only this device's client is
  // missing: the screen's primary action retries that step alone
  // (SdkHost::RetryClientStep), never the create or the verify again.
  bool clientStepPending = false;
  // A failed verify (SdkHost::VerifyCode): the sdk's kind for it
  // (urnet::verifyRefusalKindForError), which the verify page words in this app's
  // line, never the server's English (owner 2026-12-08). "" otherwise.
  std::string verifyRefusalKind = {};
  // The code ended the password from the sign-up: it was entered on another
  // network, and the sdk no longer had the password to send with it (its
  // AuthVerifyResult.PasswordRetired). The window says so once signed in.
  bool passwordRetired = false;
  // A call that failed (SignInCallErrored): the sdk's kind of its error
  // (api_error, urnet::apiErrorKindFor), read on the sdk's thread, and the
  // server's wait; `failed` for a failure the app made itself ("no result"),
  // "" for a refusal or a success. Screens word an outcome_unknown as
  // "couldn't confirm", never as failed (owner decision 2).
  std::string apiErrorKind = {};
  // A call that failed (SignInCallErrored): the sdk's sign-in kind of its
  // error (urnet::signInFailureKindForError, ApiFailureText.hpp
  // sign_in_failure): too many tries (a 429), no answer, busy (a 503), else
  // failed; "" for a refusal, a success, or a failure the app made itself.
  // Screens word it with SignInFailureKindLine.
  std::string signInFailureKind = {};
  int64_t retryAfterMillis = 0;
};

// One attempt of a sign-in through the api's start url, the sdk's: Microsoft's
// (urnet::MicrosoftSignInAttempt, oauth_microsoft.go) or X's
// (urnet::XSignInAttempt, oauth_x.go). The two bound types make the same
// calls; this holds either as one. Its values never change once made.
struct ApiSignInAttempt {
  std::string provider;  // sso::kProviderMicrosoft or sso::kProviderX
  std::string state;
  std::string nonce;
  // the api's start url with the attempt's state and nonce, "" without an api
  // url
  std::function<std::string(const std::string& apiUrl)> startUrl;
  // the identity token of a usable return, "" for none; a refusal throws with
  // the sdk's words, which start with a BrowserSignInErrorCode*
  std::function<std::string(const std::string& returnUrl)> finish;
};

// Outcome of the authLogin account discovery (macOS LoginInitialViewModel
// routing; same shape as the Windows SdkHost): an existing password account
// goes to the password step, an unknown user auth goes to sign-up, an
// account under another sign-in method reports the allowed methods.
enum class LoginRoute {
  Login,          // the discovery itself yielded a session (jwt)
  Password,       // existing account: prompt for the password
  Create,         // no account: create a network
  Verify,         // account exists but is unverified: enter the code
  IncorrectAuth,  // the user auth belongs to another sign-in method
  Error,
};

struct LoginRouting {
  LoginRoute route = LoginRoute::Error;
  std::string userAuth;     // echoed user auth (password / create / verify)
  std::string authAllowed;  // comma-joined methods (IncorrectAuth)
  std::string error;        // raw, never shown: for the log
  // Error: the server's words for its refusal (AuthResult::refusalText), "" for
  // the screen's own line
  std::string refusalText;
  // Error, from the client limit (AuthResult::clientLimitPrompt)
  client_limit::Prompt clientLimitPrompt = client_limit::Prompt::None;
  // Error, from the account's cap of active sessions (AuthResult::sessionLimit)
  bool sessionLimit = false;
  // Error, from a call that failed (AuthResult::apiErrorKind, retryAfterMillis)
  std::string apiErrorKind;
  int64_t retryAfterMillis = 0;
  // Error, from a call that failed: its sign-in kind (AuthResult::signInFailureKind)
  std::string signInFailureKind;
};

// Change notifications for the connect drawer (charts, block actions, dns,
// blocker, contracts, connection controls). Fired on SDK listener threads, on
// the GTK thread holding mutex_ for a write it made (the blocker, the kill
// switch's routeLocal, a connect's location), and from StartTunnel/Logout for
// DeviceLifecycle, so the UI must marshal onto the GTK loop and re-read
// through the SdkHost accessors.
enum class DrawerEvent {
  DeviceLifecycle,  // device (remote) created or destroyed
  Throughput,       // new throughput points (charts)
  BlockActions,     // block action window changed
  BlockStats,       // allowed/blocked counts changed
  Overrides,        // block action overrides ("split rules") changed
  DnsSettings,      // dns resolver settings changed
  DnsStatus,        // dns resolver status changed (state, verification, selection)
  DnsLookups,       // the DNS sheet's recent lookups changed (open while it shows)
  TransportSettings,          // client transport policy changed (transport bar footer + editor)
  ProviderTransportSettings,  // provider transport policy changed
  Blocker,          // block-ads-and-trackers toggle changed
  RouteLocal,       // routeLocal changed (the kill switch, inverted)
  Contracts,        // egress/ingress contract details changed
  Location,         // connect location changed
  Profile,          // performance profile changed
  Locations,        // filtered provider-location list changed (the chooser)
  Peers,            // connected network peers changed (chooser + connect page)
  ProviderIdentities,  // post-quantum identity set changed (identities list + badges)
  ProviderLocations,   // connected provider set/locations changed (locations sheet)
  ProviderSelection,   // the globe's selected provider changed (locations sheet)
  ExtenderStatus,      // extender directory / gossip status changed (connect page panel)
  // this device's own extender role changed state or setting (the connect
  // page's extender row, the earnings page's read-only row and statistics)
  ExtenderProvideStatus,
  // this device's provider status: a poll landed or failed, a stop dropped
  // one in flight, or the controller opened or closed (the earnings page's
  // reason line, demand histogram and ranking numbers)
  ProviderStatus,
  // this device's sharing against the owner's sharing limits changed: the
  // month's data, the limits, the month or the budget (the connect page's
  // Sharing limits line)
  ProvideShareStatus,
  // the device's hotspot proxy changed: the owner's choice, where it listens,
  // its credentials, or the daemon's device came or went (Settings > Hotspot
  // proxy)
  HotspotProxyStatus,
  // the Hotspot proxy sheet's controller (open while the sheet shows): a
  // device joined or left, a block, a label, the notify setting, the status,
  // or the usage, about once a second while a device moves data; also once
  // its open settled
  HotspotProxyDevices,
  // the Advanced settings in the local state changed (a signal: read again);
  // the connect page builds and sets the profile again
  AdvancedSettings,
  // the Advanced panel's controller changed its snapshot (open with the
  // presentation): a setting, the row's chips, the carriers, Fixed IP's
  // backup, a row's reason, the exit filter's status, or the speed check
  AdvancedPanel,
  // the Optimize row's controller changed its snapshot (open with the
  // presentation): its state, a run's progress or a result
  Optimize,
  // the split rules screen's controller changed its snapshot (open with the
  // presentation): a rule, the editor's modes, the presets or the counts
  SplitRules,
  // the app rules screen's controller changed its snapshot: a row, a mode,
  // the availability or include mode
  AppSplit,
};

// Outcome of StartTunnel. Everything except Started is a degraded state the
// UI must render DISTINCTLY and actionably (MIGRATION.md: "daemon
// unreachable" and "daemon too old" are never a blank or a zero — the same
// treatment as the RPC-hosted stats' gray "discovery disabled").
enum class TunnelStartResult {
  Started,
  DaemonUnreachable,  // urnetworkd not installed / not running / socket unauthorized
  DaemonTooOld,       // daemon control protocol below our supported minimum
  AppTooOld,          // daemon rejected OUR protocol: this app needs the update
  SdkMismatch,        // GUI and daemon SDK builds differ (the gob device rpc
                      // has no version field, so a drifted pair is refused at
                      // hello): update both to the same version
  Failed,             // daemon reachable but start failed (see LastTunnelError)
};

// Snapshot of live connection / throughput / provide stats. Pushed to the UI on
// SDK listener callbacks (macOS parity: listener-push, not polling). Shared shape
// with the Windows SdkHost.
struct LiveStats {
  std::string connectionStatus;
  bool connected = false;
  int64_t providerCount = 0;      // grid window current size
  // the live provider grid the hero canvas rides (empty = the bare lattice)
  std::vector<urnet::ProviderGridPoint> gridPoints;
  int64_t gridWidth = 0;
  int64_t gridHeight = 0;
  int64_t downBitsPerSecond = 0;  // remote (tunneled) ingress bit rate
  int64_t upBitsPerSecond = 0;    // remote (tunneled) egress bit rate
  bool insufficientBalance = false;
  bool provideEnabled = false;
  bool providePaused = false;
  int64_t provideClients = 0;
  // provideClients could not be read: the provider-only device's count, from
  // a daemon that predates it or a read that failed. provideClients is then 0
  // and no count is shown. Never true with a DeviceRemote, whose peers are
  // read directly.
  bool provideClientsUnknown = false;
  // the LIVE effective provide mode (protocol values: 0 none, 1 network,
  // 2 friends-and-family, 3 public — a bit set, compare per-case)
  int64_t provideMode = 0;
  // the provider holds a Network-mode provide key: with provideEnabled this
  // means the device is discoverable/connectable as a same-network peer
  bool provideHasNetworkKey = false;
};

// THE ONE CONNECT READING — every fact the connect status row is allowed to
// depend on, sampled TOGETHER from the live SDK getters at one instant.
//
// It exists because the status row used to be written from three independently
// aged copies of the same underlying bit (see Health.hpp). Nothing here is a
// cached copy of anything else: ReadConnectReading() re-reads all of it every
// time, so no field of one reading can describe a different moment than
// another field of the same reading, and no reading can outlive its producer.
struct ConnectReading {
  // When it began, among all readings (ReadingOrder.hpp): one that began before
  // the reading a surface holds is not drawn, however late it arrives.
  uint64_t readSequence = 0;
  // The connect controller's OWN status, latched to the last KNOWN value for
  // the life of the session (a freshly reopened controller reports
  // Disconnected until its first window-monitor event). Unknown = no status
  // has ever landed for this session.
  health::SdkStatus sdk = health::SdkStatus::Unknown;
  // The raw token behind `sdk`, for the Advanced status strip only. Never a
  // decision input — decisions read `sdk`.
  std::string rawStatus;
  // ConnectViewController::GetConnected(): a destination is SELECTED.
  bool destinationSelected = false;
  // A DeviceRemote is still bound over the CURRENT control session.
  bool tunnelBound = false;
  // The connect controller's display state (ConnectSnapshot.DisplayState),
  // latched to the last KNOWN value for the life of the session as `sdk` is,
  // so the page, the strip and the tray read the sdk's one verdict, its
  // degrade hold included. Unknown = no controller has said one this session.
  health::Display display = health::Display::Unknown;
  bool insufficientBalance = false;
  // A controller status is in hand: the presentation is open, or this session
  // latched one before it closed. False for a session started while the
  // window was hidden, where the tray keeps the session's own claim.
  bool statusObserved = false;
  // The SDK's diagnosis of the forming window (WindowStatus.StallReason),
  // read only while it can matter: a session up, the controller not saying
  // CONNECTED, the presentation open. "" otherwise.
  std::string stallReason;
  // The SDK's notice that the selected location has no post-quantum exits
  // right now (owner, 2026-11-24): set only while post-quantum encryption is
  // on, the selection is a location or a group, the connection is not
  // CONNECTED, and the SDK's check found exits there without post-quantum but
  // none with it. The status row says so in place of connecting, with its two
  // choices, and so does the tray. Read from the presentation controller while
  // the window shows (ConnectViewController::getPostQuantumUnavailable), and
  // with none from the device's own notice as its listener last said it
  // (Device::getPostQuantumUnavailable); no rpc either way, false with no
  // session.
  bool postQuantumUnavailable = false;
  // the notice's location, by its name as the location list shows it
  std::string postQuantumUnavailableLocation;
  // The device clock (sdk WindowStatus.DeviceClockWrong and
  // DeviceClockSkewMillis; DeviceClock.hpp): the computer's clock is measured
  // more than 5 minutes off URnetwork's, and by how much, to the minute,
  // positive when it is ahead. Carried whenever a session is up, connected or
  // not, with the presentation open or not (as the device's window status
  // listener last said it): the message shows while connected and the tray
  // says it with the window hidden. false and 0 otherwise.
  bool deviceClockWrong = false;
  int64_t deviceClockSkewMillis = 0;

  // Value equality, so a consumer can skip a rebuild when nothing moved. It
  // compares EVERY field on purpose: a partial comparison would be one more
  // place that can decide two different readings are the same one. Not
  // readSequence, which says when it was read and not what was read.
  bool operator==(const ConnectReading& o) const {
    return sdk == o.sdk && rawStatus == o.rawStatus &&
           destinationSelected == o.destinationSelected && tunnelBound == o.tunnelBound &&
           display == o.display && insufficientBalance == o.insufficientBalance &&
           statusObserved == o.statusObserved &&
           stallReason == o.stallReason &&
           postQuantumUnavailable == o.postQuantumUnavailable &&
           postQuantumUnavailableLocation == o.postQuantumUnavailableLocation &&
           deviceClockWrong == o.deviceClockWrong &&
           deviceClockSkewMillis == o.deviceClockSkewMillis;
  }
  bool operator!=(const ConnectReading& o) const { return !(*this == o); }

  health::Signals ToSignals(bool disconnectRequested) const {
    health::Signals s;
    s.sdk = sdk;
    s.destinationSelected = destinationSelected;
    s.tunnelBound = tunnelBound;
    s.display = display;
    s.insufficientBalance = insufficientBalance;
    s.disconnectRequested = disconnectRequested;
    return s;
  }
};

// ONE consistent reading of the SDK's smart-routing (reliability) state: the
// exit window, the destination->exit routing table, the settings in effect and
// the counters. Taken under a single SdkHost lock hold so the parts can
// never describe different sessions — separate reads can straddle a device
// teardown and then join a destination ip against an exit that belonged to a
// device which no longer exists.
//
// EVERY field distinguishes UNKNOWN from a real answer, because on this
// surface a fabricated zero is the failure mode:
//   * `settings`/`metrics` nullopt = "nothing was read". It is NOT "every knob
//     is off / every counter is zero". The app never writes the settings.
//   * the two list fields nullopt = "never read, or the getter threw"; an
//     EMPTY list is a real answer ("this device has no exits"). A caller must
//     render the two differently — "unknown" and "none" are different facts.
//   * remoteConnected has no third state to carry: a read that threw reads as
//     false, which is why the getter failure is also logged (g_warning).
struct ReliabilitySnapshot {
  bool haveDevice = false;       // a DeviceRemote existed when the read ran
  bool remoteConnected = false;  // the daemon's device rpc is attached
  std::optional<urnet::ReliabilitySettings> settings;
  std::optional<urnet::ReliabilityMetrics> metrics;
  std::optional<urnet::ExitList> exits;
  std::optional<urnet::DestinationExitList> destinationExits;
};

// How much of the snapshot to pay for. Each field is one SYNCHRONOUS device
// rpc, so the scope is the difference between a 3-rpc poll and a 5-rpc one.
enum class ReliabilityRead {
  ExitsOnly,  // remoteConnected + the two exit tables (Home's Advanced inspector)
  Full,       // + settings/metrics
};

// ---- the kill switch -------------------------------------------------------
// What the three toggles now drive. THREE legs, in this order
// (docs/parity/settings.md §113, windows SdkHost::SetKillSwitch):
//
//   1. LocalState  routeLocal = !on   — the persistent truth; survives a crash
//                                       and is what the next start_tunnel and
//                                       the next device creation replay.
//   2. DeviceRemote routeLocal = !on  — the SDK's SOFT leg, over the device
//                                       rpc: a branch inside sendPacket, so it
//                                       never sees IPv6, the deliberately
//                                       route-excluded LAN, another adapter's
//                                       resolver, or a dead daemon.
//   3. urnetworkd  set_kill_switch(on) — the ENFORCEMENT leg: the nftables
//                                       ruleset (`table inet urnetwork`). This
//                                       is the leg the toggles never had, and
//                                       without it the UI claimed a protection
//                                       that was not in force.
//
// Leg 3 is a blocking control-socket round trip (up to 30 s against a wedged
// daemon), so it runs on a worker thread; legs 1 and 2 stay on the caller's
// thread so a re-read right after the call already reflects them.
//
// The daemon reports what it ACTUALLY installed. Never assume the request
// took, and never render Failed as Off.
struct KillSwitchStatus {
  // The standing preference (== !routeLocal). This is what the toggle shows.
  bool requested = false;
  // What the daemon says is installed. Meaningful ONLY when installed_known.
  ctl::KillSwitchState installed = ctl::KillSwitchState::Off;
  // false => the daemon did not answer, so `installed` is a default and NOT a
  // fact. "Unknown" and "off" are different states and must render differently.
  bool installed_known = false;
  // A floor is really up (Armed or Connected).
  bool in_force = false;
  // The floor up is a connect's in flight, not the kill switch's
  // (ctl::StatusReply::connecting): the line shows the user's setting then,
  // never "armed" and never a block left under an off switch (owner decision
  // 2026-12-18). Meaningful only when installed_known.
  bool connecting = false;
  // The daemon's own tunnel state, so the UI can tell the daemon's DELIBERATE
  // "requested, nothing connected, so nothing is blocked yet" (TunnelHost::
  // SetKillSwitch refuses to cut a machine off that never connected) apart
  // from a real "the tunnel is up and the floor is missing".
  ctl::TunnelState tunnel_state = ctl::TunnelState::Stopped;
  // How the control channel stands — the UI maps this to remediation copy
  // (not installed / not running / not authorized / version skew).
  DaemonSessionState session = DaemonSessionState::Unreachable;
  // WHY the channel is Unreachable. Meaningful only while
  // session == Unreachable, and the reason the UI can stop saying "the service
  // is not running" at a socket that is right there and merely refuses this
  // user (EACCES — the installers create the `urnetwork` group empty, so this
  // is the state a FRESH INSTALL lands in). See DaemonUnreachableReason.
  DaemonUnreachableReason unreachable_reason = DaemonUnreachableReason::None;
  // The daemon's kill_switch_detail, or the transport error. "" when there is
  // nothing to explain. NOT localized: it is a daemon string, and the UI pairs
  // it with its own localized lead sentence.
  std::string detail;
  // A leg-3 write is still in flight. The toggle stays where the user put it
  // and the state line says so — it must never flap.
  bool pending = false;
};

// The ONE classification the three surfaces share, so they cannot disagree
// about what the same status means. Pure.
//
// THREE STATES THAT USED TO BE ONE. `installed_known == false` used to fall
// into NotInForce, whose copy asserts "your traffic is not being blocked" and
// whose remediation says the service is not running. Both are claims, and in
// the state that matters most they are the OPPOSITE of the truth: the nftables
// table is not process-bound, so a floor installed by an earlier session is
// still blocking this machine when the daemon is gone, and a daemon that is
// running but merely refuses THIS user (EACCES) is not a daemon that is
// stopped. "Cannot tell" is now its own state and says so.
enum class KillSwitchDisplay {
  Off,       // not requested, and nothing is installed: nothing to say
  Applying,  // a leg-3 write is in flight, in EITHER direction
  InForce,   // requested AND a floor is installed
  // NOT requested and a floor is installed anyway — a removal that failed, or
  // a floor re-armed from the crash marker under a switch the user turned off.
  // The user is CUT OFF while the control reads "off"; this is the state the
  // UI said nothing at all about.
  InForceUnrequested,
  ArmedAtNextStart,  // requested, no tunnel: the daemon deliberately holds off
  // requested, the daemon ANSWERED, and it installed nothing while the tunnel
  // is up. A real defect, and the only state entitled to claim "not blocked".
  NotInForce,
  // requested, and the daemon could not be asked at all. NOT "off": what is
  // installed is genuinely unknown, and the user may be cut off by our own
  // floor right now. Carries the recovery command, because the app cannot lift
  // a floor it cannot reach the daemon to lift.
  Unknown,
  Failed,  // requested, the daemon TRIED and could not — never render as Off
};

inline KillSwitchDisplay ClassifyKillSwitch(const KillSwitchStatus& s) {
  // A write in flight outranks everything, in either direction: the last
  // reading describes a state the daemon is in the middle of leaving. (This
  // deliberately also covers !requested — turning the switch OFF is a write
  // that can fail, and it used to render as silence.)
  if (s.pending) return KillSwitchDisplay::Applying;
  if (!s.requested) {
    // Silence is correct ONLY when the daemon has told us nothing is up.
    // A floor still standing under an off switch is not a nuance, it is the
    // user's network being blocked with no explanation on screen. The floor of
    // a connect in flight is the connect's, and the switch is off: say that.
    if (s.installed_known && s.in_force && !s.connecting) {
      return KillSwitchDisplay::InForceUnrequested;
    }
    return KillSwitchDisplay::Off;
  }
  if (s.installed_known && s.installed == ctl::KillSwitchState::Failed) {
    return KillSwitchDisplay::Failed;
  }
  if (s.in_force) return KillSwitchDisplay::InForce;
  // The daemon could not be asked. Unknown, never "not in force".
  if (!s.installed_known) return KillSwitchDisplay::Unknown;
  // The daemon answered "off" with the switch on. That is EXPECTED while
  // nothing is connected — switching it on with no tunnel must not cut the
  // machine off the network — and a defect once the tunnel is up.
  if (s.tunnel_state != ctl::TunnelState::Up) return KillSwitchDisplay::ArmedAtNextStart;
  return KillSwitchDisplay::NotInForce;
}

class SdkHost {
 public:
  // urnet::version(), for a control session opened before Initialize (the
  // exemption's, GuiScope.hpp): every hello is exact-match checked on it.
  static std::string SdkVersion();

  SdkHost();
  ~SdkHost();

  using AuthStateHandler = std::function<void(bool loggedIn, uint64_t epoch)>;
  using JwtRefreshedHandler = std::function<void()>;
  // The ONE connection feed. It replaced a string push whose five call sites
  // could only ever emit "DESTINATION_SET" or "DISCONNECTED" — a vocabulary
  // with no word for "connected" — beside a separate, visibility-gated stats
  // push that carried the real status and was never read for the status row.
  using ConnectReadingHandler = std::function<void(ConnectReading reading)>;
  using StatsHandler = std::function<void(const LiveStats& stats)>;
  using DrawerEventHandler = std::function<void(DrawerEvent event)>;
  // The slow-internet feed (SlowInternet.hpp): the device's transport delay,
  // available only while its remote is connected.
  using TransportDelayHandler = std::function<void(slow_internet::Reading reading)>;
  // The client limit feed (ClientLimitNotice.hpp): the device's client limit
  // hold, available only while its remote is connected.
  using ClientLimitHandler = std::function<void(client_limit::Reading reading)>;
  // A device joining or leaving the hotspot proxy (sdk PROXY-DEVICES.md).
  using HotspotProxyDeviceEventHandler = std::function<void(hotspot_proxy::DeviceEvent event)>;

  bool Initialize(const std::string& storageDir, const std::string& logDir);
  // Why the last Initialize failed, as the SDK said it; empty after a success.
  // The startup shows it (StartupFailure.hpp): a failed start has no window.
  const std::string& InitializeError() const { return initializeError_; }
  bool IsLoggedIn();

  // The tray menu's network rows (sidecar DESIGN-UI.md D1 to D3; read through
  // NetworkMenuOpened below) belong to the signed-in session. `session` hears
  // that session by its auth epoch (nullopt signed out), at once and at every
  // sign-in, sign-out, server switch and registration; each change closes the
  // sdk's menu controller first, so a new session's rows are read on a
  // controller of its own. Main loop, as are its deliveries.
  void SetNetworkMenuSessionHandler(std::function<void(std::optional<uint64_t>)> session);
  // Whether `epoch` is still the signed-in session the menu belongs to.
  bool TrayNetworkMenuAuthCurrent(uint64_t epoch);
  // App page worker only. Opens a distinct handle for the signed-in
  // device. Its owner closes it with the page or the session.
  urnet::Sidecar OpenDesktopSidecar(uint64_t epoch);
  // The sdk's host of the sidecar, one for the app's life (sidecar/Host.hpp draws it). It
  // follows the server in use, the sign-in and its ends, and the device, as this class has
  // them, and runs in this process unless the person's own `ur daemon` does. Its calls return
  // at once, on any thread. Null before Initialize, and where the sdk made none.
  const std::shared_ptr<const urnet::SidecarDesktopHost>& desktop() const { return desktop_; }
  // The member's Api for the sign-in `epoch`, or none where that is no longer the
  // signed-in one. Off the main loop.
  urnet::Api ApiFor(uint64_t epoch);
  // The Api of the server in use, signed in or not; the same one until the server
  // changes. Off the main loop.
  urnet::Api ApiInUse();

  // Account discovery for the email-first login flow (Api::authLogin with just
  // the user_auth): says whether the auth belongs to a password account, to
  // another sign-in method, or to nobody (-> sign-up). The callback fires on
  // an SDK thread with the routing decision.
  void StartLogin(const std::string& userAuth, std::function<void(LoginRouting)> done);
  void LoginWithPassword(const std::string& userAuth, const std::string& password,
                         std::function<void(AuthResult)> done);
  void LoginWithCode(const std::string& authCode, std::function<void(AuthResult)> done);

  // Sign in with a BIP-39 seedphrase (macOS LoginSeedphraseView / windows
  // parity): authLogin{seedphrase}, normalized (lowercase, single-spaced)
  // before it leaves the process. Nothing may log the phrase.
  void LoginWithSeedphrase(const std::string& seedphrase,
                           std::function<void(AuthResult)> done);

  // Instant (seedphrase-only) account: networkCreate with nothing but the
  // terms consent mints a network whose only credential is a seedphrase. The
  // phrase is shown BEFORE the device is registered — Confirm registers the
  // held jwt, Discard drops it — so a dismissed sheet cannot leave a
  // signed-in account nobody can ever recover.
  struct InstantAccount {
    bool ok = false;
    std::string error;  // raw, never shown: for the log
    // the server's words for its refusal (AuthResult::refusalText), "" for the
    // screen's own line
    std::string refusalText;
    std::string seedphrase;  // the caller zeroes its copy after display
    // the account's cap of active sessions refused it (AuthResult::sessionLimit)
    bool sessionLimit = false;
    // a call that failed (AuthResult::apiErrorKind, retryAfterMillis)
    std::string apiErrorKind;
    int64_t retryAfterMillis = 0;
  };
  // Instant accounts can be referred too: a validated referral code rides
  // along on the create (empty = none).
  void CreateInstantAccount(const std::string& referralCode,
                            std::function<void(InstantAccount)> done);
  void ConfirmInstantAccount(std::function<void(AuthResult)> done);
  void DiscardInstantAccount();

  // ---- network server (iOS NetworkServerSheet / windows parity) ------------
  // Which network API this client talks to — on this fork, the difference
  // between the official bringyour.com and a self-hosted deployment.
  struct NetworkServer {
    std::string hostName;
    std::string apiUrl;      // live, derived or overridden
    std::string connectUrl;  // live platform (connect) url
    // the EXPLICIT overrides in force, or empty when the urls are derived
    std::string configuredApiUrl;
    std::string configuredConnectUrl;
    // What "the default network" means for THIS process: the compiled-in
    // host, or URNETWORK_NETWORK_HOST when set — never silently production.
    std::string defaultHostName;
    bool managerAvailable = false;
  };
  NetworkServer CurrentNetworkServer();
  // Point the client at `hostName`, with optional explicit api/connect url
  // overrides (empty = derive from the host). Changes which LocalState — and
  // so which stored jwt — is in force: tears the live device down and
  // re-derives Api/LocalState. Offered from the SIGNED-OUT screen only.
  // Fires the auth-state handler with the new space's stored auth.
  //
  // Writes the host's values OVER what the space already stores under that
  // key, so re-applying the same server (or returning to one used before)
  // keeps the VLESS server and the private extender saved in it. The space is
  // made active, so the next launch binds it, except the space of the launch's
  // URNETWORK_NETWORK_HOST override, which its host is keyed to with the
  // override's env and which stays bound for this process only.
  //
  // The switch runs on the command queue (the editors' writes, below): false
  // at once, and `done` never called, with no host or while a sign-out runs;
  // else `done` gets on the main loop whether it switched, after the auth-state
  // handler. A sign-in or sign-out made before it runs leaves it unswitched.
  // Main loop.
  bool ApplyNetworkServer(const std::string& hostName, const std::string& apiUrl,
                          const std::string& connectUrl, std::function<void(bool ok)> done);
  // The active space serialized for the daemon's start_tunnel: the daemon
  // must build its DeviceLocal in the SAME space or the DeviceRemote would
  // sync against a device registered in a different network ("" = default).
  std::string NetworkSpaceJson();

  // ---- VLESS (sdk vless_settings_ui.go) --------------------------------------
  // The VLESS server of the ACTIVE network space: the space the api/auth calls
  // dial and the one start_tunnel hands urnetworkd. Settings > VLESS and the
  // login screen's network sheet (before sign-in) both edit it here. The
  // daemon imports the space at its next tunnel start, so a save reaches the
  // VPN the next time it connects.
  //
  // Never empty while a space exists: with nothing stored the SDK answers the
  // new-form defaults (443, tcp, reality, vision, chrome, off). nullopt only
  // with no space, or when the read threw.
  std::optional<urnet::VlessSettings> GetVlessSettings();
  // "" when saved -- applied in place, so the space and everything derived
  // from it stay valid. A vless_error_* id when ENABLED settings do not
  // validate; nothing was saved then. Settings that are off are saved as typed,
  // and off with no address and no id clears them. nullopt with no space to
  // save to, or when the call threw. An edit (the editors' writes, below):
  // `done` gets the answer and, saved, the settings as stored, on the main
  // loop. Main loop.
  using VlessSaveDone = std::function<void(std::optional<std::string> answer,
                                           std::optional<urnet::VlessSettings> stored)>;
  void SetVlessSettings(const urnet::VlessSettings& settings, VlessSaveDone done);
  // The SDK's free functions, wrapped so an SDK exception never reaches a view.
  // They touch no host state. ParseVlessLink: nullopt when the call failed (the
  // caller says something went wrong); otherwise Settings (enabled) or an
  // Error id. VlessSettingsLink: "" when the settings do not validate.
  // ValidateVlessSettings: "" or the error id of the first problem (whether the
  // settings are enabled does not matter), the C ABI's URNET_ERROR_ID_INTERNAL
  // when the call failed.
  static std::optional<urnet::VlessLinkResult> ParseVlessLink(const std::string& link);
  static std::string VlessSettingsLink(const urnet::VlessSettings& settings);
  static std::string ValidateVlessSettings(const urnet::VlessSettings& settings);

  // ---- bootstrap DNS-over-HTTPS servers (sdk control_doh_ui.go) ---------------
  // `https://<ip literal>/<path>` servers in the active network space, tried
  // ahead of the built-in DoH servers for the lookups of the space's own names,
  // for networks that block the built-in ones. Account > Extenders and the
  // login screen's network sheet (before sign-in: a fresh install behind such a
  // network cannot sign in without them) both edit them here. Like VLESS they
  // need no tunnel; the daemon imports the space at its next tunnel start.
  //
  // The servers, v4 then v6, normalized; empty is the built-in servers alone.
  // nullopt only with no space, or when the read threw.
  std::optional<std::vector<std::string>> GetControlDohUrls();
  // "" when saved -- applied in place, so the space and everything derived
  // from it stay valid; an empty list clears them. A control_doh_error_* id
  // when a line does not validate or there are too many; nothing was saved
  // then. nullopt with no space to save to, or when the call threw. An edit,
  // as the VLESS server's: `done` gets the answer and, saved, the servers as
  // stored. Main loop.
  using ControlDohSaveDone = std::function<void(std::optional<std::string> answer,
                                                std::optional<std::vector<std::string>> stored)>;
  void SetControlDohUrls(const std::vector<std::string>& urls, ControlDohSaveDone done);
  // The SDK's preset for a country (extender::kControlDohChinaCountryCode),
  // v4 first; empty when there is none or the call threw. No host state.
  static std::vector<std::string> RegionalControlDohUrls(const std::string& countryCode);

  // ---- connection region (sdk control_doh_ui.go, ConnectionRegion.hpp) -------
  // The space's ingress country: how this app resolves URnetwork's own names,
  // never the tunnel's (egress) dns. Login screen and Custom DNS both edit it
  // here; a save applies in place from the next lookup (the Api the sign-in
  // calls go through is the space's own, so they use it at once), and it stays
  // on this device. "" is Other / Undisclosed, and is also the answer with no
  // space or when the call threw.
  std::string GetIngressCountryCode();
  // Answers the stored value: a code without a recommendation stores "". An
  // edit (the editors' writes, below): the answer is the sdk's rule, at once,
  // and the write runs on the command queue. Main loop.
  std::string SetIngressCountryCode(const std::string& countryCode);
  // The regions with a recommendation, lower case, in the SDK's order; the
  // resolvers a region uses (encrypted DoH ahead of the defaults, and the plain
  // last resort for URnetwork's names). Empty when none or the call threw.
  static std::vector<std::string> IngressCountryCodes();
  // The connection region picker's codes in the SDK's order
  // (urnet::connectionRegionOrder): "" (Other / Undisclosed) first, then
  // `codes` by `names`, paired by index, collated for `languageTag`. Empty
  // when the call threw.
  static std::vector<std::string> ConnectionRegionOrder(const std::vector<std::string>& codes,
                                                        const std::vector<std::string>& names,
                                                        const std::string& languageTag);
  static std::vector<std::string> IngressDohUrls(const std::string& countryCode);
  static std::vector<std::string> IngressPlainDnsServers(const std::string& countryCode);
  // A call to URnetwork failed at the network level (urnet::isCantReachError):
  // the handler runs, off the main loop, with the error. The window offers the
  // connection region picker; nothing changes the region by itself.
  using ApiUnreachableHandler = std::function<void(const std::string& error)>;
  void SetApiUnreachableHandler(ApiUnreachableHandler h) { onApiUnreachable_ = std::move(h); }

  // Sign in with a Solana wallet (Phantom/Solflare) via the ur.io/wallet-connect
  // browser bridge: connect -> sign a challenge -> authLogin{wallet_auth}. The
  // urnetwork:// callback must be routed back in via HandleDeepLink.
  void SignInWithSolana(WalletConnect::Provider provider, std::function<void(AuthResult)> done);

  // Sign in with a Bittensor wallet (a bittensor::kChooserWallets id,
  // BittensorWalletFlow.hpp) through an SDK BittensorWalletSession: the wallet
  // signs on the ur.io bridge, one hop in the system browser. The proof ->
  // authLogin{wallet_auth} with blockchain urnet::TAO. Same deep-link routing as
  // Solana (HandleDeepLink).
  void SignInWithBittensor(const std::string& walletId, std::function<void(AuthResult)> done);

  // Sign in with Google or Apple through the provider's own web flow
  // (SsoBridge.hpp): the host mints a state + nonce for the attempt, the api's
  // callback returns the provider's identity token on
  // urnetwork://oauth/<provider>, and only a return echoing that state with a
  // token minted for that nonce reaches
  // authLogin{auth_jwt_type, auth_jwt}. A new identity (no network) reports
  // sso_needs_network and the create page finishes with
  // CreateNetworkWithPendingSso. Microsoft (sso::kProviderMicrosoft) and X
  // (sso::kProviderX) sign in the same way through the sdk's attempt
  // (ApiSignInAttempt), which mints the state and nonce, builds the api's start
  // url and judges the return (FinishApiSignIn); a return it refused reports
  // browserFailure. A new X account reports the server's network name with
  // sso_needs_network (AuthResult::networkName).
  void SignInWithSso(const std::string& provider, std::function<void(AuthResult)> done);

  // ---- the single sign-on stack (SsoStack.hpp) ------------------------------
  // What the add sheet shows: the sdk's DefaultSignInMethods this build runs
  // (urnet::signInStack with no api list over sso::BuildSignInMethods). Nothing
  // is asked: an app that is signed in reads no list of the api's (owner
  // 2026-12-07: "we can't ping the api when the app opens"), and the server
  // refuses a service that is off.
  static std::vector<std::string> DefaultSignInStack();

  // The sign-in screen's buttons over the network space in use, for the
  // providers this build runs (sso::BuildSignInMethods). Opening it asks the
  // server nothing: its start does, and only the screen's showing starts it
  // (SignInMethodsFeed). None before Initialize, or when the sdk made none.
  // Never waits on mutex_.
  std::optional<urnet::SignInMethodsViewController> OpenSignInMethods();

  // The same bridge as a plain SIGNER (no sign-in): fetch a wallet challenge for
  // `walletAddress` (empty = whichever wallet the bridge picks), open the bridge
  // with purpose "connect", and hand back the ss58 address, the sr25519
  // signature and the exact message that was signed. The Earnings page uses it
  // to attach a Bittensor coldkey to the UR protocol (POST /sn/wallet verifies
  // the signature server-side). Same deep-link routing as sign-in.
  struct WalletSignature {
    bool ok = false;
    std::string address;
    std::string signature;
    std::string message;
    std::string error;
  };
  void SignBittensorConnect(const std::string& walletId, const std::string& walletAddress,
                            std::function<void(WalletSignature)> done);

  // The same signer for the network payout consent (NetworkConsent.hpp,
  // CONSENT.md A1): a session with purpose "consent" takes `challenge`, the
  // SnNetworkConsentChallenge result, as it came, so `walletId` signs exactly
  // its message with its coldkey (the session binds the coldkey and the
  // expiry), on the bridge. `done` gets the session's proof
  // (address, signature and the issued message) or the refusal; an expired
  // challenge reads "challenge_expired: ...". Same deep-link routing, flow
  // numbering and superseding as SignBittensorConnect.
  void SignBittensorConsent(const std::string& walletId,
                            const urnet::SnNetworkConsentChallengeResult& challenge,
                            std::function<void(WalletSignature)> done);

  // The same signer for the Top 200 spot's key (SnFleetClaimHost.hpp): a session
  // with purpose "fleet" takes the claim snapshot's wallet_message as it came,
  // and `walletId` signs it with the coldkey the snapshot names. The session
  // waits 30 minutes; a wallet flow started meanwhile takes its place, and its
  // answer is then "superseded by ..." (bridge::IsSuperseded).
  void SignFleetAuthorization(const std::string& walletId, const std::string& message,
                              const std::string& coldkeySs58,
                              std::function<void(WalletSignature)> done);

  // ---- the one-tap Top 200 spot and Convert to TAO --------------------------
  // Both of the SDK's controllers work on this process's own network space: the
  // Api, the chain and the keys on this device, which are there from the sign-in
  // to the sign-out. The DeviceRemote is there only while the tunnel is up, so
  // the claim is given it as it comes (BindRemoteDeviceLocked) and told as it
  // goes (TeardownDeviceLocked), for this device's own place in the spot.
  //
  // Each opens on the command queue, since the space is read under mutex_, and
  // `opened` runs on the main loop, with null when there is none (signed out
  // meanwhile, or the SDK made none). Main loop only.
  void OpenFleetClaim(
      urnet::SnFleetClaimStore store,
      std::function<void(std::shared_ptr<urnet::SnFleetClaimViewController>)> opened);
  // Ends the claim (a sign-out, another sign-in): no device reaches it any more.
  // Never waits on mutex_.
  void CloseFleetClaim(const std::shared_ptr<urnet::SnFleetClaimViewController>& claim);
  // Keeps what was closed as long as this host lives: a goroutine of the SDK may
  // still be in a closed controller's store or listener, whose callbacks the C++
  // wrapper holds.
  void KeepClosed(std::shared_ptr<void> closed);
  void OpenBittensorConvert(
      urnet::BittensorLocalKeyStore store,
      std::function<void(std::shared_ptr<urnet::BittensorConvertViewController>)> opened);

  // ---- add a sign-in method to the signed-in network (AddSignInFlow.hpp) ----
  // Account > Login methods. Each runs the login's own flow (the provider's web
  // flow, the wallet bridge, the Bittensor session with purpose "add") but ends
  // in POST /auth/add-auth on the current session: never authLogin, so the
  // session's jwt is never replaced and the app never signs in as the added
  // identity. A browser return is answered to the flow that opened it: an add's
  // return never reaches a sign-in and a sign-in's never reaches the add.
  // `done` runs on whatever thread the answer arrives on; callers marshal with
  // PostToMain. A newer add, or any other wallet or sso flow, answers a waiting
  // add "superseded by ..." (bridge::IsSuperseded).
  struct AddSignInResult {
    bool ok = false;
    std::string error;
    // the sdk's attempt (Microsoft's or X's) refused the return: the sheet
    // words it itself, as the sign-in screen does (AuthResult::browserFailure)
    sso::BrowserFailure browserFailure = sso::BrowserFailure::None;
    // a refused sso add's server words, "" for none a person can read; the
    // sheet shows them before its own line (AuthResult::refusalText)
    std::string refusalText = {};
  };
  void AddSignInWithSso(const std::string& provider, std::function<void(AddSignInResult)> done);
  void AddSignInWithSolana(WalletConnect::Provider provider,
                           std::function<void(AddSignInResult)> done);
  void AddSignInWithBittensor(const std::string& walletId,
                              std::function<void(AddSignInResult)> done);
  // The sheet closed: a waiting add is dropped unanswered, and a late return
  // for it is ignored.
  void CancelAddSignIn();
  // POST /auth/add-auth with `args` on the current session.
  void AddAuthMethod(const addsignin::Args& args, std::function<void(AddSignInResult)> done);

  // Route a urnetwork:// deep link (wallet callback, later OAuth) into the host.
  void HandleDeepLink(const std::string& url);

  // ---- sign-up / verify / password reset (Phase 3) --------------------------
  // Create a full network (sign-up): verification_required routes to the
  // verify page; by_jwt goes straight through RegisterNetworkClient.
  void CreateNetwork(const std::string& networkName, const std::string& userAuth,
                     const std::string& password, const std::string& referralCode,
                     std::function<void(AuthResult)> done);
  // Create a network bound to the wallet_auth captured by a wallet sign-in
  // that had no network yet (name + terms, no password).
  void CreateNetworkWithPendingWallet(const std::string& networkName,
                                      const std::string& referralCode,
                                      std::function<void(AuthResult)> done);
  bool HasPendingWalletAuth();
  // Create a network bound to the identity token captured by an sso sign-in
  // that had no network yet (name + terms, no password).
  void CreateNetworkWithPendingSso(const std::string& networkName,
                                   const std::string& referralCode,
                                   std::function<void(AuthResult)> done);
  bool HasPendingSsoAuth();

  // ---- a sign-up or sign-in to finish (linux audit LIN-2 to LIN-4) ---------
  // A sign-in whose device client did not register after its account answered
  // with its token (a create, a verify, a sign-in): RetryClientStep registers
  // it again with the same token, never by creating or verifying the account
  // again, which would be a new sign-up refused for the person's own account,
  // or a spent code. Kept for any failure of the client step but a sign-out
  // or the account's cap of active sessions; a sign-in that goes through and
  // a sign-out end it. Any thread.
  bool HasPendingClientStep() const;
  void RetryClientStep(std::function<void(AuthResult)> done);
  // A sign-in to finish (owner decision 10): a pending client step, or a
  // stored sign-in without this device's client, as a new account leaves it
  // when the app quits on its phrase sheet or its client step failed before a
  // restart. FinishSigningIn registers this device alone, with that token.
  // Main loop.
  bool CanFinishSigningIn();
  void FinishSigningIn(std::function<void(AuthResult)> done);
  // Registers this device with a token the server gave for one of the person's networks
  // (Team's switcher), once the network before it is signed out. One that fails is
  // finished as any other. Main loop.
  void SignInWith(const std::string& byJwt, std::function<void(AuthResult)> done);
  // A new account's sign-in was saved before its phrase was confirmed (owner
  // decision 10): its network id, on the main loop. Set once, before any
  // sign-up.
  void SetSignInSavedHandler(std::function<void(const std::string& networkId)> handler) {
    onSignInSaved_ = std::move(handler);
  }
  // An email, phone, sign-in provider or wallet sign-up whose create ended in
  // an unknown outcome (outcome_unknown, in_progress) or a busy server
  // (retry_shortly), kept exactly as sent, in memory only: a wallet's signed
  // challenge included, never a key (owner decision 6). The sdk keeps its
  // key for its resume window (urnet::defaultSignUpResumeSettings), and
  // RetryPendingSignUp sends the same request again, which resumes it: the
  // server answers with what the first copy did. A definitive answer, a
  // sign-out and DropPendingSignUp end it. Any thread.
  bool HasPendingSignUp() const;
  void RetryPendingSignUp(std::function<void(AuthResult)> done);
  // Which sign-up waits: a page holds its form only for its own.
  enum class SignUpKind { Password, Sso, Wallet };
  std::optional<SignUpKind> PendingSignUpKind() const;
  // What the page does with it now (SignUpRetryPolicy.hpp), on the main
  // loop's clock: resend, wait, or past the window discover first.
  signup::Decision PendingSignUpDecision() const;
  // The sign-up's details changed, which makes a new sign-up: the waiting one
  // is dropped (the page warned first).
  void DropPendingSignUp();
  // Past the resume window a resend would be a new sign-up, refused for an
  // account the first copy made: the discovery sign-in finds it first
  // (API-FOR-APPS.md section 5, AND-2).
  struct SignUpDiscovery {
    enum class Found {
      None,          // no account: a new sign-up may start
      SignedIn,      // the provider's token found it: `result` is the sign-in
      Password,      // an email or phone account: sign in to it with its password
      WalletSignIn,  // a wallet's: a new wallet sign-in finds it
      Unknown,       // the discovery failed: the account may exist
    };
    Found found = Found::None;
    std::string userAuth;  // Password
    AuthResult result;     // SignedIn
  };
  void DiscoverPendingSignUp(std::function<void(SignUpDiscovery)> done);
  // The recovery-phrase sign-up the sdk keeps waiting to resume, across a
  // restart (Api::pendingSignUp(true)): the switches it was sent with, which
  // the instant page holds the form to (owner decision 7; the referral code,
  // linux audit Q3), and how much longer it waits. None when none waits.
  struct PendingInstantSignUp {
    bool productUpdatesOptOut = false;
    std::string referralCode;
    int64_t remainingMillis = 0;
  };
  std::optional<PendingInstantSignUp> WaitingInstantSignUp();

  // Verify-code entry (Api::authVerify) and resend (Api::authVerifySend).
  // The sdk sends the password from the sign-up with the code, so that it stays
  // the person's on another network too, and holds it in memory for the code
  // step alone: leaving the step ends it (Api::dropSignUpPassword).
  void VerifyCode(const std::string& userAuth, const std::string& code,
                  std::function<void(AuthResult)> done);
  void DropSignUpPassword();
  void ResendVerifyCode(const std::string& userAuth,
                        std::function<void(VerifySendNotice notice)> done);
  // The reset link send's outcome, decided like a verification code send.
  void SendPasswordResetLink(const std::string& userAuth,
                             std::function<void(VerifySendNotice notice)> done);
  // The sign-up form's network name check, which the sdk's
  // NetworkNameValidationViewController runs: it debounces, checks, times out
  // and re-runs a failed check, and decides whether the name allows create
  // (sdk network_name_check.go). The form reports each edit of its name field
  // (SetCreateNetworkName, "" to start the form over), draws
  // CreateNetworkNameCheck, and hears each change through the one listener it
  // sets, which runs on an sdk thread.
  void SetCreateNetworkName(const std::string& networkName);
  urnet::NetworkNameCheckSnapshot CreateNetworkNameCheck();
  void SetCreateNetworkNameListener(std::function<void()> changed);

  // ---- crash reports ---------------------------------------------------------
  // The crashes a former run left are taken at the start (Initialize), and the
  // sdk's CrashReportViewController decides whether to ask to send them. The
  // window starts it once its first screen shows; it goes on over the network
  // space in use. `changed` runs on the main loop after each change, and the
  // window reads CrashReportPromptShows then. The answer is given once: false
  // forgets the reports, unsent. Main loop.
  void StartCrashReports(std::function<void()> changed);
  bool CrashReportPromptShows();
  void AnswerCrashReportPrompt(bool send);

  // ---- balance plumbing ------------------------------------------------------
  // Offline claims from the stored jwt (Pro / GuestMode / network name).
  // On the main loop both answer the stored sign-in a read off it last
  // published for the sign-in now, and never read it there (StoredSignIn);
  // off the main loop they read it.
  std::optional<urnet::ByJwt> ParseByJwt();
  // The stored jwt itself, which the sdk's Pro decision reads its claim from
  // (urnet::SubscriptionProTracker); "" when none was read. Never logged.
  std::string StoredByJwt();
  // The jwt that names who is signed in: the stored one, and this device's
  // client where the account's sign-in isn't stored (AccountSignIn.hpp). ""
  // for none. Never logged.
  std::string StoredClaimsJwt();
  // A sign-in was let in with this token: its network is the one that signed in
  // last from here on, though the client step may still fail and leave its
  // person on the sign-in page. Any thread.
  void NoteSignIn(const std::string& byJwt);
  // The network signed in now, else the one that signed in last: whose new
  // recovery phrase the window shows (recovery_phrase::ShowsNewPhrase). "" for
  // none, and for a token that doesn't say. In memory only.
  std::string LastSignInNetworkId();
  // The low-data warning's two decisions for a balance just loaded, made in
  // this order for the same balance: the warning to show (nullopt for none,
  // and while signed out; urnet::lowDataWarningForBalance over this sign-in's
  // LocalState, where it remembers each threshold once per balance period),
  // and whether the warning that showed last is over (false while signed out;
  // urnet::lowDataWarningEndedForBalance, the one rule every app uses).
  // Returns at once: the sdk decides and stores them under the LocalState's
  // auth lock, which every write of the stored sign-in holds through its sync
  // to disk, so they are made on a worker of their own (lowDataDecider_), one
  // balance at a time in the order asked, and the sdk's once per threshold
  // holds as it did on the main loop. `done` runs on the main loop; the caller
  // drops an answer a sign-out or a new session overtook. Main loop.
  using LowDataWarningDecided =
      std::function<void(std::optional<urnet::LowDataWarning> warning, bool ended)>;
  void DecideLowDataWarning(urnet::SubscriptionBalanceResult result, LowDataWarningDecided done);
  // Refresh the jwt when the sdk's Pro decision asks for it (mac parity:
  // Device::refreshToken). It renews the device's client token, not the
  // stored jwt. No-op without a device.
  void RefreshJwt();

  // Sign out of URnetwork (owner decisions 2026-10-05: the tunnel and the
  // provider stop as on Quit, the app keeps running, signed out; and each
  // network starts fresh). A sign-in method being added is cancelled, so its
  // late return cannot add it to the next account. Signed out at once
  // (signedOut_), so a reconcile or a connect that runs after this starts
  // nothing for the account; the local credentials are logged out and the
  // api's credential cleared; the DeviceRemote goes, as Shutdown takes it
  // down; then the sign-out is recorded as owed (SignOut.hpp) and delivered:
  // Quit's stop_tunnel, which also lifts the kill-switch floor, then logout,
  // which deletes the daemon's device identity and what its sdk stored for
  // the account, unless the daemon runs another user's session. A delivery
  // that does not complete (no daemon, a refusal) leaves it owed in a marker
  // that outlives the app: the provider reconcile, which the health poll
  // runs, delivers it first, and nothing starts until it has been delivered.
  // The sign-out completes in the app either way.
  void Logout();

  // Quit-path teardown: bring the device and the daemon tunnel down WITHOUT
  // touching stored auth. Quitting the app is not signing out — Logout()'s
  // localState wipe deletes the jwt, and for a guest network the jwt is the
  // only credential, so quit-as-logout permanently destroys the account and
  // any balance it purchased.
  void Shutdown();
  // Shutdown on a thread of its own, then `done` on the main loop: it takes
  // mutex_ and closes the device, which wait for a connect command still held
  // in its rpc, and the main loop must not (QuitSequence.hpp). Once only; a
  // second call runs nothing. Joined in ~SdkHost. Main loop.
  void ShutdownOffMainLoop(std::function<void()> done);
  // Ends the sidecar daemon this process runs, on a thread of its own, then `done` on
  // the main loop: it takes no new work, finishes the act under way and closes its
  // files, within the sdk's bound (urnet::SidecarInAppCloseMillis). At once where none
  // runs. For good, and once only. Joined in ~SdkHost. Main loop.
  void EndSidecar(std::function<void()> done);
  // Whether quitting now loses an enclave that is being made in the person's cloud. False
  // while the person's own `ur daemon` runs, which goes on.
  bool QuitLosesEnclave();
  // The same for a mail that this computer is still sending, which then waits for the next start.
  bool QuitStopsMail();

  // Daemon session: connect → hello (protocol enforced both ways) →
  // start_tunnel → bind the DeviceRemote to the daemon's device RPC. The
  // tunnel itself (DeviceLocal, tun fd, IoLoop) lives in urnetworkd.
  // `reason` names the gesture in the journal (a static string, never shown).
  // `destination` is where the connect after it goes (nullopt or a best
  // available one: best available): the daemon sets it on its device before
  // the first captured packet (owner rule 2026-12-16; SessionDestination.hpp).
  // `prompt` is the target's (ConnectTarget::prompt).
  TunnelStartResult StartTunnel(const char* reason,
                                const std::optional<urnet::ConnectLocation>& destination,
                                ctl::Prompt prompt);
  // Human-readable detail for the last non-Started result ("" when none).
  std::string LastTunnelError();
  // The device rpc's host:port this session dialed, "" with none.
  std::string RpcHostPort();
  // ---- the connect commands (ConnectCommandQueue.hpp) -----------------------
  // A connect, a disconnect and the start in front of a connect run on the
  // command queue's worker, in the order they were made, never on the GTK
  // thread: on a DeviceRemote a setter holds the device's state lock through
  // its rpc, for up to the 60 s rpc timeout, and a start_tunnel waits on the
  // control socket. The calls below return at once; the window shows the
  // tap's own state meanwhile (MainWindow, connect_tap::Fold).
  //
  // Where a start connects: the location the user chose (SelectedLocation),
  // read on the worker when the command runs and before the start, or the
  // location given (nullopt there is the best available).
  struct ConnectTarget {
    bool selection = true;
    std::optional<urnet::ConnectLocation> location;
    // Press for a start that the person has just pressed for: only that one may
    // bring up the system's password window (owner decision 1233).
    ctl::Prompt prompt = ctl::Prompt::Never;
  };
  // What a queued start came to, read on the worker right after it, so each
  // field describes that start: the result, the authorization verdict its own
  // replies produced (None when it sent nothing), why the daemon could not be
  // reached, and LastTunnelError.
  struct StartOutcome {
    TunnelStartResult result = TunnelStartResult::Failed;
    DaemonAuthOutcome authOutcome = DaemonAuthOutcome::None;
    DaemonUnreachableReason unreachableReason = DaemonUnreachableReason::None;
    std::string lastError;
  };
  // The start path of every connect tap (MainWindow::StartTunnelUi): StartTunnel,
  // then ConnectBestAvailable or Connect to the target, as one queued connect.
  // `done` runs on the main loop with the start's outcome. False, with nothing
  // queued, while a sign-out runs. Main loop.
  bool StartAndConnect(const char* reason, const ConnectTarget& target,
                       std::function<void(StartOutcome)> done);
  // THE START GATE'S HOLD (owner rule 2026-12-16; connect/CODESTYLE.md "Capture
  // starts at Connect, not at the first working provider"). While the start
  // gate reads a stale balance for a press (MainWindow::ConnectBlockedByBalance
  // answered WAITING, up to 5 s, the tap showing Connecting), the service holds
  // this machine's traffic (hold_connect, TunnelHost::HoldConnect) with the
  // kill switch the start will carry, so nothing the user sends leaves on the
  // ordinary route between the press and the start. Queued as a connect is, so
  // the start or the release the gate's answer queues runs after it. A service
  // that predates the verb, or cannot hold, changes nothing: the connect goes
  // on as before. Main loop.
  void HoldForStartGate();
  // The gate answered BLOCKED, or its wait ended with nothing to start: the
  // service lifts the hold and the machine is back exactly as it was before the
  // press. Only a hold this app placed, and only while no start came after it
  // (the service's own record decides); never the user's Disconnect, so it arms
  // nothing. Queued, as device work that always runs. Main loop.
  void ReleaseStartGateHold();
  // A command is queued or running, or its result has not applied yet. While
  // one is, the GTK thread makes no device read (each would wait on the
  // device's state lock the command holds). Main loop.
  bool CommandsBusy() const { return commands_.Busy(); }
  // Runs on the main loop each time the last connect or disconnect command
  // has applied, with the reading the worker took after it: the device's own
  // word, which ends the tap's held state, whatever device work (a provider
  // reconcile, the presentation's controllers) is still queued behind it. A
  // reading from before a sign-out is never handed on (the default reading
  // is). Main loop.
  void SetTapSettledHandler(std::function<void(ConnectReading)> handler) {
    onTapSettled_ = std::move(handler);
  }
  // Runs on the main loop each time the queue settles, with the reading the
  // worker took after the last command (the same guard): the reads the GTK
  // thread held back may run now. Main loop.
  void SetCommandsSettledHandler(std::function<void(ConnectReading)> handler) {
    onCommandsSettled_ = std::move(handler);
  }
  // `then` runs on the main loop once every command queued so far has run (a
  // quit waits on it, bounded, for a disconnect the user tapped). Main loop.
  void WhenCommandsDrained(std::function<void()> then) { commands_.WhenDrained(std::move(then)); }
  // The app is ending (QuitSequence.hpp): from here no connect is admitted and
  // the queued ones are skipped, while disconnects still run, so nothing
  // starts a tunnel behind the quit's teardown or a session's end. Main loop.
  void RefuseConnects() { commands_.BeginSignOut(); }

  // Both connect calls ask the connect gate first (SetConnectGate) and do
  // nothing when it blocks; the connect itself is queued.
  void ConnectBestAvailable();
  // Retry's first half: the session replaced by the app itself, the user's
  // traffic held behind the service's floor until the start after it is up
  // (stop_tunnel with hold; owner rule 2026-12-16). Queued as a disconnect is.
  void RestartHeld();
  // Connect to a chosen provider location (country/region/city/device/peer). The
  // chooser passes an SDK-supplied ConnectLocation as-is, or one built from a peer
  // (client id + display name). No-op with the tunnel down (no connect VC).
  void Connect(const std::optional<urnet::ConnectLocation>& location);
  // The start-connect gate (MainWindow::ConnectBlockedByBalance over the sdk's
  // StartGate), installed by MainWindow. Returns true when the connect must not
  // happen now: it shows the upgrade path itself, or, while the sdk reads a
  // stale balance, waits and then calls retry, which repeats the same connect
  // past the gate once the answer admits it. Called on the caller's thread (the
  // GTK main loop) before mutex_ is taken, so it may touch window state.
  using ConnectGate = std::function<bool(std::function<void()> retry)>;
  void SetConnectGate(ConnectGate gate) { connectGate_ = std::move(gate); }
  // A location row's click, from the chooser and the Network page (nullopt is
  // the best-available row). It runs the start path the window installs
  // (SetRowConnect), which starts a tunnel when there is none, as the Connect
  // button does: Connect alone drives only a session that is already up, so
  // after a Disconnect, or a stop by the daemon, a row click started nothing.
  //
  // Coalesced, as on Windows (RowConnectCoalescer.hpp): the click runs once it
  // has been the last one for 1.2 s, and a click on the location the session
  // is already driving is no connect and drops a newer click still settling.
  // Main loop only.
  void ConnectFromRow(const std::optional<urnet::ConnectLocation>& location);
  // Drops a row click still settling. The immediate gestures supersede it: the
  // Connect button and the tray (MainWindow), Disconnect and Logout.
  void CancelRowConnect(const char* why);
  // The start path a row click runs: MainWindow::StartTunnelUi with the row's
  // location. Without one a row click only connects.
  using RowConnect = std::function<void(const std::optional<urnet::ConnectLocation>& location)>;
  void SetRowConnect(RowConnect run) { rowConnect_ = std::move(run); }
  // Queued, like a connect: the daemon's stop_tunnel, the controller's
  // disconnect, a fresh reading, then the provider reconcile, on the worker.
  void Disconnect();
  // Own presentation-only SDK view controllers only while the GTK window is
  // visible. The DeviceLocal, tunnel and packet loop remain alive in the tray.
  // Queued behind the commands (apple 852baf62): opening and closing the
  // controllers and their subs take the device's state lock, which a held
  // command keeps. The open publishes a fresh reading once it is done.
  void SetPresentationActive(bool active);

  // Provide/earn: control mode "never"|"always"|"network"|"auto"|"manual".
  // "network" is the private provider: the provider is always on, but provides
  // ONLY to same-network peers — never publicly.
  void SetProvideControlMode(const std::string& mode);
  std::string GetProvideControlMode();
  bool ProvideEnabled();

  // The owner's sharing limits (feature 10): the most this device shares with
  // others a second and in a calendar month (UTC), 0 for no limit. Read and
  // written through the device, whose DeviceLocal in the daemon keeps them in
  // the daemon's space, where its provider-only device starts under them too,
  // and applies them at once; a write while the daemon is out of contact is
  // queued and replayed at the next sync. With no device nothing takes them
  // (the daemon has no verb for them), so the getter answers nullopt, which the
  // connect page's Sharing limits section renders as hidden, and the setter,
  // never called while it is hidden (N1), drops the write. A read that throws
  // reads as nullopt too, and so do the limits until the device has synced
  // once: the DeviceRemote answers {0, 0} then, which reads as No limit.
  // The setter writes the limit it is given and leaves one passed as nullopt as
  // the device has it, which the sdk sees to (setProvideShareMaxBytesPerSecond).
  std::optional<urnet::ProvideShareLimits> GetProvideShareLimits();
  void SetProvideShareLimits(std::optional<int64_t> maxBytesPerSecond,
                             std::optional<int64_t> monthlyByteCount);
  // This month's sharing against the limits, from the device; nullopt with no
  // device. Changes arrive as DrawerEvent::ProvideShareStatus: the SDK tells
  // the data growing at most once a second, and a change of the limits, the
  // month or the budget at once, and fires none on registration, so the page
  // re-reads it on DeviceLifecycle.
  std::optional<urnet::ProvideShareStatus> GetProvideShareStatus();
  // The same as DrawerEvent::ProvideShareStatus' listener told it, for that
  // event's handler: asking the device again in answer to its listener told the
  // listener again, for as long as the device shared (ToldValue.hpp). The other
  // Told getters below are the same for their events. Each reads like its
  // getter when the event came from no listener. Main loop.
  std::optional<urnet::ProvideShareStatus> ToldProvideShareStatus();

  // The hotspot proxy (Settings > Hotspot proxy): an HTTP and a SOCKS5 proxy
  // on this computer's hotspot or shared connection that shares the tunnel
  // with the devices on it. urnetworkd runs it next to the session's
  // DeviceLocal (TunnelHost.cpp starts it with the device), and the sdk
  // decides everything about it: off until the owner turns it on, where it
  // listens, the credentials, and dials through the tunnel only. With no
  // device the reading's status is nullopt and the writes are dropped; a read
  // that throws reads as nullopt too. Changes arrive as
  // DrawerEvent::HotspotProxyStatus, also when the daemon's device comes or
  // goes, and as DrawerEvent::HotspotProxyDevices from the sheet's
  // controller; the SDK fires none on registration, so the sheet re-reads on
  // DeviceLifecycle.
  //
  // The Hotspot proxy sheet's devices (sdk ProxyViewController,
  // PROXY-DEVICES.md): the devices using the proxy with their usage, the
  // blocked addresses and the notify setting, from a controller open only
  // while the sheet shows and the presentation is open (as the DNS sheet's
  // lookups), started while it is open, so a hidden sheet costs no usage
  // pushes across the rpc. Its getters read the controller's own copy, never
  // the device.
  struct HotspotProxyReading {
    // nullopt with no device: nothing reaches the proxy
    std::optional<hotspot_proxy::Status> status;
    // nullopt while no controller is open: none yet, the sheet hidden, or the
    // presentation closed
    std::optional<hotspot_proxy::Devices> devices;
  };
  // The status from the sheet's controller while it is open (its copy, no
  // rpc), else through the device; the devices only from the controller.
  HotspotProxyReading ReadHotspotProxy();
  // The owner's choice, which the daemon keeps in its space, through the
  // sheet's controller as its other writes (below); a write while the daemon
  // is out of contact is queued and replayed at the next sync.
  void SetHotspotProxyEnabled(bool enabled);
  // New credentials, which disconnect the devices signed in with the old
  // ones, through the sheet's controller. Not queued: dropped while the
  // daemon is out of contact.
  void RegenerateHotspotProxyCredentials();
  // The sheet shows or hides: its controller opens and closes behind the
  // commands, as the DNS sheet's lookups' do (SetDnsLookupsShown). A show ends
  // with DrawerEvent::HotspotProxyDevices, so the sheet reads the controller
  // it opened, or none. Main loop.
  void SetHotspotProxyDevicesShown(bool shown);
  // A device's actions and the notify setting, through the sheet's
  // controller, on the command queue in the order made, after the open the
  // sheet's show queued (the controller runs them in call order too); what
  // they change comes back as
  // DrawerEvent::HotspotProxyDevices. Dropped with no controller. Disconnect
  // closes the device's connections and blocks its address until Allow; a
  // label is the owner's name for the device ("" removes it). The remote drops
  // Disconnect, Allow and a label while the daemon is out of reach, and queues
  // the setting. Main loop.
  void DisconnectHotspotProxyDevice(const std::string& deviceId);
  void AllowHotspotProxyDevice(const std::string& deviceId);
  void SetHotspotProxyDeviceLabel(const std::string& deviceId, const std::string& label);
  void SetHotspotProxyNotifyOnJoin(bool notifyOnJoin);
  // A join notification's link (sdk "Tapping a join notification"): whether
  // the sdk reads it as the devices screen's, and its opening, which names the
  // device the sheet shows first (the controller's focus). A link may come
  // from any process, so it only opens the screen; it never acts on a device.
  static bool IsHotspotProxyDevicesLink(const std::string& link);
  void OpenHotspotProxyLink(const std::string& link);
  // Whether the system lets the app's notifications through
  // (DesktopNotifications.hpp), which the controller's
  // getNotificationsBlocked answers from with the notify setting.
  void SetHotspotProxySystemNotificationsAllowed(bool allowed);

  // Keep providing while disconnected (ProvideLifecycle.hpp). With no tunnel
  // session the daemon's provider-only device is the provider; this keeps it in
  // step with the stored provide mode — started, re-moded, or stopped
  // (provide::DisconnectedProviderStep) — and drops a device bound to a
  // session the daemon no longer runs, the rule StartTunnelLocked applies. A
  // live tunnel session is left alone: its device provides. Runs after
  // Disconnect, on a provide mode or provider policy change, after a network
  // space value is saved, and from the window's health poll while
  // disconnected; `userInitiated` restarts the retry pacing, and
  // `settingsChanged` sends start_provider even to a running provider, which
  // the daemon replaces when the request differs (a saved DoH server list
  // changes the network space it was built from). Asks the daemon nothing for a
  // mode that does not provide once nothing is known to run. Main loop.
  void ReconcileProvider(const char* reason, bool userInitiated = false,
                         bool settingsChanged = false);
  // The health poll's reconcile, decided on the status reply its worker has
  // just read rather than on a read of its own, so a steady tick waits on
  // nothing. A device still bound is read afresh (ReconcileProviderLocked).
  void ReconcileProvider(const char* reason, const ctl::StatusReply& polled);
  // A provider device runs: a tunnel session's (a DeviceRemote is bound) or,
  // with none, the daemon's provider-only device as its status last said. The
  // Earnings page derives a local idle reason only then
  // (providerstatus::SessionIdleReasonFor).
  bool ProviderRuns();

  // The network country (P052). urnetworkd reads the country of the mobile
  // network this machine is on from ModemManager and publishes it in `status`
  // (network_country_code). The sdk's value is per process, so this applies it
  // here too: this process's own sign-in and api dials draw their extender
  // names from the same spoof list as the daemon's devices. A redacted status
  // (another user's session) or a daemon that predates the field gives "".
  // While the daemon cannot be asked, the last value stays. Main loop: the
  // window's health poll calls it with the status its worker read.
  void FollowDaemonNetworkCountry(const ctl::StatusReply& status);

  // "Send feedback with logs" while disconnected (support inbox 2090). The
  // logs that matter are urnetworkd's, and the DeviceRemote reaches them only
  // while a tunnel session runs. This asks the daemon to upload its own logs
  // for `feedbackId` (ControlProtocol.hpp upload_logs), connected or not, with
  // this session's client credentials as start_provider carries them. The
  // daemon answers once it admitted the upload, which then runs on its own
  // thread: Accepted (its outcome is followed in status, FollowDaemonLogUpload),
  // Busy (one is in flight already), or NotTaken when it cannot be asked,
  // predates the verb or refused, and then the DeviceRemote's UploadLogs
  // carries them as before while one is bound (logupload::GuiStepAfterDaemon).
  // This process's own newest glog files ride with the request, by
  // descriptor, into the daemon's zip (PassedLogFiles.hpp).
  //
  // Returns at once: the session's read under mutex_, the round trip (bounded
  // by the control client's receive timeout) and the DeviceRemote's rpc run on
  // logUploadAsk_ (logupload::GuiAsk), and the answer is logged on the main
  // loop. They ran on the main loop, in the send's completion, and froze the
  // window while urnetworkd did not answer (monitor alert 220). False while an
  // earlier ask is still out. Main loop.
  bool RequestLogUpload(const std::string& feedbackId);
  // The outcome of the upload RequestLogUpload left pending, once the daemon's
  // status names it finished (logupload::CompletionFor): logged, and the wait
  // ends. Main loop (MainWindow::ApplyDaemonHealth, with the poll's status).
  void FollowDaemonLogUpload(const ctl::StatusReply& status);
  // A Reset extenders urnetworkd refused because a bring-up owned its session
  // (OwedExtenderReset), sent again, once, on the reset's worker when the
  // status shows that bring-up settled. It asks for no dialog, so the daemon
  // refuses it rather than prompt (beside another user's live session, or
  // where authorizing it would need a dialog), and it is then dropped. Main
  // loop (MainWindow::ApplyDaemonHealth, with the poll's status).
  void FollowDaemonExtenderReset(const ctl::StatusReply& status);

  // ---- Advanced Mode (the windows D5 standing-state contract) --------------
  // A STANDING STATE, not an event: loaded from app_prefs at startup into an
  // atomic (surfaces may build ~25s later), authority readable any time,
  // persist-FIRST-publish-second on write, and a replay call for late-built
  // surfaces. Bind-then-replay everywhere — change-notification-only provably
  // loses the restored-from-disk value.
  bool CurrentAdvancedMode();
  void SetAdvancedMode(bool on);
  void SetAdvancedModeHandler(std::function<void(bool)> h);
  void RefreshAdvancedMode();  // replay the current value to the handler

  // ---- Appearance (owner 2026-12-07) ----------------------------------------
  // Dark, Light, or Auto, the default, which follows the desktop's color
  // scheme; the theme host applies it (ThemeHost.hpp). The sdk keeps it in the
  // network space's local state (LocalState getAppearance / setAppearance),
  // across sign-outs and signed out. A standing state, like advanced mode:
  // the handler gets the value in force at every change, on the main loop,
  // and RefreshAppearance replays it to a handler bound late. A change is the
  // user's (SetAppearance, published at once while the write queues behind
  // the commands) or the sdk's (its listener, a signal only: the value is
  // read again, so a write's late echo never shows over a newer tap), and a
  // new network space publishes its own. Main loop.
  theme::Appearance CurrentAppearance();
  void SetAppearance(theme::Appearance appearance);
  void SetAppearanceHandler(std::function<void(theme::Appearance)> handler);
  void RefreshAppearance();

  // ---- Advanced provider settings (owner 2026-12-07; sdk b01066b9) ----------
  // A location Fixed IP's backup may be (the sdk's rule).
  static bool CanBeFixedIpBackup(const urnet::ConnectLocation& location);
  // The connect options as a profile: the sdk builds it from them and the
  // advanced settings and saves it in one step (LocalState
  // SaveConnectOptionsPerformanceProfile: Auto's most, residential, the
  // carrier, Fixed IP's backup, post-quantum encryption), then it is applied
  // as SetPerformanceProfile does. On the command queue, so it reads the
  // advanced settings every edit before it left. The connect page calls it at
  // each option and at each AdvancedSettings event.
  void SetConnectOptions(const std::string& windowType, bool fixedIp, bool allowDirect);
  // The no-post-quantum-exits notice's second choice: the Advanced editor's
  // switch off (LocalState SetPostQuantumEncryption). The AdvancedSettings
  // event it tells builds the profile again.
  void TurnOffPostQuantum();
  // Whether a profile keeps one exit (the Fixed IP switch's reading).
  static bool IsFixedIpProfile(const std::optional<urnet::PerformanceProfile>& profile);
  // Whether Fixed IP can be on for a window type (sdk 1a47a783 CanUseFixedIp:
  // auto, quality, speed and unset all can, the owner 2026-12-08: "Allow it
  // in Auto"). The switch follows this, never a mode check of the app's own;
  // interim until the sdk's AdvancedSettingsViewController says it.
  static bool CanUseFixedIp(const std::string& windowType);

  // ---- the Advanced panel (sdk AdvancedSettingsViewController, 654649d9) ---
  // The connect options' Advanced row and its editor draw one controller of
  // the sdk's and nothing else (connect CODESTYLE, SDK): its snapshot holds
  // the settings with the steppers' bounds, the row's chips, the carriers
  // (asked only while the editor's picker wants them), Fixed IP's backup, which
  // rows pick and why one is greyed, the exit filter's status, and the speed
  // check (its button, and its rows with what each draws). The controller is
  // open with the presentation while a device is there, asking nothing of the
  // api until the picker wants the carriers; each change of its snapshot is
  // DrawerEvent::AdvancedPanel (read again).
  // The snapshot as last read; a zero one (Loaded false) with no controller.
  urnet::AdvancedSettingsSnapshot AdvancedPanel();
  // One of the controller's actions (its Set*, Step*, SetCarriersWanted,
  // ReloadCarriers, ResetToDefaults, TestConnectedProviders, StopTest,
  // RemoveSlowProviders, RemoveProvider), queued behind the commands as the
  // editor's writes were; nothing with no controller. The snapshot follows
  // from what it changed.
  void AdvancedPanelAction(std::function<void(const urnet::AdvancedSettingsViewController&)> action);

  // ---- the connect page's Optimize row (sdk OptimizeViewController) ----------
  // One tap tests the connected providers and removes the slow ones (owner,
  // 2026-12-26). The run is the device's, in the daemon: it starts by itself
  // for each new window, with this window shown or not, and goes on when the
  // controller closes. The controller only reads it, is open with the
  // presentation while a device is there, and shows a run already going from
  // its first snapshot; each change is DrawerEvent::Optimize (read again).
  // The snapshot its listener last told, else as read (ToldValue.hpp); a zero
  // one (Shown false) with no controller, and from a daemon that has no
  // Optimize.
  urnet::OptimizeSnapshot Optimize();
  // The row's tap, queued behind the commands; nothing with no controller.
  void StartOptimize();

  // ---- Settings' earnings email row (sdk earnings_email.go) ------------------
  // The switch beside product updates (owner 2026-12-09: "Keep it, add a
  // toggle (Recommended)") draws one controller of the sdk's and nothing else
  // (connect CODESTYLE, SDK): AccountPreferencesViewController's earnings
  // email row, which says whether the row shows, the switch, a change on its
  // way and the last change's error. The controller is opened on the account
  // api, so the row draws while signed in, connected or not: at a sign-in's
  // first refresh, again for a new Api, and closed at the sign-out and as the
  // Api is replaced. Its calls make no rpc and never wait on mutex_: the main
  // loop makes them.
  struct EarningsEmailRow {
    std::optional<urnet::EarningsEmailView> view;  // none: no controller, or signed out
    std::string error;  // the last change's urnet::EarningsEmailError*, "" for none
  };
  // The row as the controller has it now. Main loop.
  EarningsEmailRow CurrentEarningsEmail();
  // The user's switch. The controller takes it only while the row shows and
  // no change is on its way; nothing with no controller. Main loop.
  void UpdateEarningsEmail(bool checked);
  // The setting read again, with the preferences beside it, or the controller
  // opened, whose start reads: Settings loaded, or back in front (the email's
  // unsubscribe link stops it outside the app). Main loop.
  void RefreshEarningsEmail();
  // Told when the row changed and when its controller closed: read it again.
  // Fired on sdk threads, on the main loop inside UpdateEarningsEmail and at a
  // sign-out, and on the command queue's worker as the Api is replaced: the
  // handler must only marshal.
  void SetEarningsEmailHandler(std::function<void()> h) { onEarningsEmail_ = std::move(h); }

  // Also tells the tray menu's network rows the session they belong to
  // (SetNetworkMenuSessionHandler) before the handler hears it.
  void SetAuthStateHandler(AuthStateHandler h);
  bool AuthEpochCurrent(uint64_t epoch) const {
    return account_sign_in::Current(epoch, signInEpoch_.load(), accountSignIn_.load());
  }
  // The session the window shows now: a launch is in one before any change is reported.
  uint64_t AuthEpoch() const { return signInEpoch_.load(); }
  // Reads the stored sign-in again off the main loop, for a credential that the sdk took out of
  // it, or put in it, by itself. `then` runs on the reader's thread and only marshals.
  void ReadStoredSignInAgain(std::function<void()> then) { ReadStoredSignInOffMain(std::move(then)); }
  // The bound device refreshed its jwt. Told on the stored sign-in's reader
  // thread once the refresh's stored sign-in is read and published, so the
  // handler's ParseByJwt answers it; the handler must only marshal.
  void SetJwtRefreshedHandler(JwtRefreshedHandler h) { onJwtRefreshed_ = std::move(h); }
  // The connection feed. Fired on every event that can change any part of the
  // reading, and NEVER gated on window visibility by its consumer: the copies
  // this replaced diverged precisely because one of them was gated and the
  // other was not.
  void SetConnectReadingHandler(ConnectReadingHandler h) { onReading_ = std::move(h); }
  // Snapshot on demand. Used on window re-show and by the page's 1 Hz poll, so
  // no part of the reading can persist on screen after its producer goes quiet.
  // Locked, exactly as the SdkHost::Connected() it replaced was — the callers
  // are UI-thread callers that already take this lock through the other feed
  // accessors (BlockActions, SelectedLocation, ContractRows).
  ConnectReading CurrentConnectReading();
  // The reading of no session, a signed-out window's, numbered as of now: a
  // reading that began before the sign-out is older than it.
  ConnectReading SignedOutReading() {
    ConnectReading reading;
    reading.readSequence = readNumbers_.Next();
    return reading;
  }
  // The daemon reported the tunnel gone. Latches until the next start_tunnel;
  // a plain field on a copied reading is self-reverting, because the next SDK
  // push re-derives tunnelBound from getters that cannot see the daemon.
  void NoteDaemonTunnelGone();
  // Live stats push (connection/throughput/provide). Fired on SDK listener
  // callbacks; the UI marshals onto the GTK loop and gates on window visibility.
  void SetStatsHandler(StatsHandler h) { onStats_ = std::move(h); }
  LiveStats CurrentStats();  // snapshot on demand (e.g. resync when window shows)
  // Connect drawer change feed. The handler may be invoked while the SdkHost
  // lock is held — it must only marshal, never call back into SdkHost.
  void SetDrawerEventHandler(DrawerEventHandler h) { onDrawerEvent_ = std::move(h); }
  // The slow-internet feed. Device-lifetime, like the connect location's
  // listener: the tray and the desktop notification follow it while the
  // window is hidden, so its consumer must not gate it on visibility. Every
  // reading is whole; unavailable while no device is bound, its remote is
  // disconnected, or the daemon reported its tunnel gone. Fired on SDK
  // threads and on the command queue's worker, under the feed's own lock and
  // in the order the readings were taken (each carries its serial): the
  // handler must only marshal, never call back into SdkHost.
  void SetTransportDelayHandler(TransportDelayHandler h) { onTransportDelay_ = std::move(h); }
  // Reads the delay again: the SDK tells a level change only, and the numbers
  // move within a level. A changed reading goes out through the handler. A
  // push since the read wins, and a read that fails changes nothing. Main loop.
  void RefreshTransportDelay();
  // The client limit feed (ClientLimitNotice.hpp). Device-lifetime, like the
  // slow-internet feed: the desktop notification follows it while the window
  // is hidden, so its consumer must not gate it on visibility. Every reading is
  // whole; unavailable while no device is bound, its remote is disconnected (a
  // DeviceRemote whose daemon is gone answers with its last readout), or the
  // daemon reported its tunnel gone. Fired on SDK threads and on the command
  // queue's worker, under the feed's own lock and in the order the readings
  // were taken (each carries its serial): the handler must only marshal, never
  // call back into SdkHost.
  void SetClientLimitHandler(ClientLimitHandler h) { onClientLimit_ = std::move(h); }
  // The hotspot proxy's joins and leaves, each in order, for the join
  // notification (hotspot_proxy::JoinNotices). Device-lifetime, like the
  // slow-internet feed: the notification follows them while the window sits
  // in the tray, so its consumer must not gate it on visibility. A join
  // carries the notify setting as it was at the join. The daemon runs the
  // proxy and the app posts (the daemon has no screen), so a join while the
  // app is not running is not notified, and events from while the remote was
  // away are not replayed. Fired on SDK threads: the handler must only
  // marshal, never call back into SdkHost.
  void SetHotspotProxyDeviceEventHandler(HotspotProxyDeviceEventHandler h) {
    onHotspotProxyDeviceEvent_ = std::move(h);
  }
  // Ends the bound device's client limit hold, so it dials the platform again
  // at once instead of waiting out the hold (Device.RetryClientLimit): the
  // notice's Retry, and the plan turning Pro under a hold. On the command
  // queue's worker, since the device answers over its rpc. The sdk ends at most
  // one hold per ClientLimitRetryMinInterval (30 s) and none with no hold in
  // force, so a repeated press cannot become a retry storm; a refused redial
  // starts a new hold, which the feed reports. `reason` names the press in the
  // log and must outlive the call (a literal). Main loop.
  void RetryClientLimit(const char* reason);
  // Ends the hold at once after a change that raised the limit: the plan
  // turning Pro under a hold (Device.RetryClientLimitAfterChange). Unlike
  // RetryClientLimit the sdk starts its retry floor over, so retries refused
  // before the purchase never keep a paid plan waiting out the hold; it allows
  // one such retry per 30 s. A daemon on an older sdk gets RetryClientLimit
  // instead (the sdk's remote device falls back). On the command queue's
  // worker; `reason` as for RetryClientLimit. Main loop.
  void RetryClientLimitAfterChange(const char* reason);

  // ---- the device list (ManageDevicesSheet; client limit SDK-API.md) --------
  // What the sheet renders: every snapshot of the list it has open.
  struct ManageDevicesUpdate {
    urnet::ManageDevicesSnapshot snapshot;
    // the list holds a network credential to list and remove devices with
    bool canManage = false;
  };
  using ManageDevicesHandler = std::function<void(ManageDevicesUpdate)>;
  // Opens the sdk's device list for the sheet, one at a time (a second replaces
  // the first): on the bound device while there is one, so a removal that frees
  // a slot ends the device's client limit hold at once (the sdk retries it);
  // else on the in-process Api with the stored sign-in token, where there is no
  // device to add again. `forSignIn`: the list of the sign-in the network's
  // client limit refused last (HasRefusedSignIn), on the Api with that
  // sign-in's token, whose removal runs its registration again; nothing without
  // one. Every snapshot goes to `handler` on an sdk thread or the command
  // queue's worker (it only marshals), the first as soon as the list is open,
  // with canManage false when there is nothing to open it with. A teardown of
  // the device a list was opened on opens it again on the Api, so the sheet
  // keeps a list. Opened on the command queue's worker: the device is read under
  // mutex_. Main loop.
  void OpenManageDevices(bool forSignIn, ManageDevicesHandler handler);
  // The open list's Refresh and RemoveDevice: the sdk runs each on a goroutine
  // of its own, so both return at once.
  void RefreshManageDevices();
  void RemoveManagedDevice(const std::string& clientId);
  // Its search, its filter (ManageDevicesFilter*) and the rows at its two ends:
  // the sdk waits, reads and decides, so each edit and scroll may call. The
  // search and the filter stay with a list that a teardown opens again.
  void SearchManagedDevices(const std::string& query);
  void FilterManagedDevices(const std::string& filterId);
  void LoadMoreManagedDevices();
  void LoadEarlierManagedDevices();
  // The sheet closed: the open list is closed, and its handler hears nothing
  // more. Main loop.
  void CloseManageDevices();

  // ---- the tray menu's network rows (NetworkMenuPresentation.hpp) ----------
  //
  // The sdk's NetworkMenuViewController on the account api (owner,
  // 2026-12-01): this device, the network's other devices and its listeners,
  // which it reads only while the menu shows, at most once a minute. It opens
  // at a signed-in menu's first opening in its session, again for a new Api,
  // and closes at every change of the session (SetNetworkMenuSessionHandler).
  // These never wait on mutex_, which a command holds through its rpcs:
  // opening the controller reads the Api, which is mutex_'s, only when it can
  // take it at once, and otherwise tries again after the menu settings'
  // controllerRetryMs while the menu stays open. The tray calls them on the
  // main loop.
  void NetworkMenuOpened();
  void NetworkMenuClosed();
  // The newest snapshot in plain values; inactive signed out. Signed in it is
  // active: Loading until the controller has read, and a failed load when its
  // readout does not read.
  networkmenu::Snapshot NetworkMenu();
  // Each change of the snapshot, on an sdk thread (it only marshals). Set
  // once, before the tray is made.
  void SetNetworkMenuChangedHandler(std::function<void()> handler) {
    onNetworkMenuChanged_ = std::move(handler);
  }
  // ---- the account's sign-in beside this device's (AccountSignIn.hpp) ----
  // Whether the calls that administer the account have a sign-in. Main loop.
  bool HasAccountSignIn() const { return !api_ || api_->hasNetworkCredential(); }
  // From here every sign-in of the screens is for the account's pages: its
  // answer is kept beside the device's client, which stays as it is, and
  // AuthResult::ok says so. Main loop.
  void BeginAccountSignIn() { accountSignIn_.store(++accountSignIns_); }
  // The screens are the app's own sign-in again. An attempt still out is
  // dropped. Main loop.
  void EndAccountSignIn() { accountSignIn_.store(0); }
  // A sign-in the network's client limit refused is kept, so its device list
  // can run its registration again after a removal (RegisterNetworkClient):
  // true while there is one. A sign-in that goes through, another refused
  // sign-in and a sign-out end or replace it.
  bool HasRefusedSignIn() const;
  // The network's client limit refused a sign-in's client (any sign-in screen,
  // or the device list's retry of it), on the main loop: the window offers the
  // sign-in's device list. Set once, before any sign-in.
  using ClientLimitRefusalHandler = std::function<void(client_limit::Prompt prompt)>;
  void SetClientLimitRefusalHandler(ClientLimitRefusalHandler h) {
    onClientLimitRefusal_ = std::move(h);
  }
  // What the device list's retry of the refused sign-in answered, on the main
  // loop: signed in (the auth handler has flipped the view), refused again (the
  // refusal handler has said so too), or another failure. Set once.
  using RefusedSignInRetryHandler = std::function<void(AuthResult result)>;
  void SetRefusedSignInRetryHandler(RefusedSignInRetryHandler h) {
    onRefusedSignInRetry_ = std::move(h);
  }

  // ---- connect drawer accessors (all locked; graceful with no device) ------
  // The device (remote) exists only while a tunnel session runs. Reads fall
  // back to the persisted LocalState where one exists so the drawer shows the
  // restored preferences; writes go to the device when present (forwarded
  // over the device rpc; the daemon side persists the blocker/dns/overrides)
  // and to LocalState otherwise so the next device creation restores them.
  //
  // The editors' writes (every setter here and below that the main loop
  // calls): each returns at once, and its device, daemon and local-state work
  // runs on the command queue, after the commands made before it, in the
  // order made. It takes mutex_ there, which a command holds across its rpc
  // to the daemon (up to the 60 s rpc timeout, 150 s for a start under
  // polkit), and the local state writes under the sdk's auth lock; on the main
  // loop either stopped the window until the command ended. Until it applies,
  // the main loop's reads answer what it writes (KeepOnMain); one whose
  // outcome the caller shows answers it on the main loop, in a completion.
  // The location the user chose. The connect view controller's selection,
  // which it keeps across a Disconnect, and with the presentation closed the
  // device's connect location, are Windows' reads; the connect location
  // persisted in the LocalState, and then the persisted default location (the
  // last choice, which ConnectViewController.Connect saves and a Disconnect
  // leaves), are Linux's, for a closed presentation and for no device. What
  // the provider row shows and a Connect press connects to.
  std::optional<urnet::ConnectLocation> SelectedLocation();
  // The location the device is connected to (with no device, the persisted
  // connect location): what the DNS recommendation reads its country from.
  std::optional<urnet::ConnectLocation> ConnectedLocation();
  std::optional<urnet::PerformanceProfile> GetPerformanceProfile();
  // Main loop only. GetPerformanceProfile has answered a reading in this
  // sign-in: until then its nullopt may only say that mutex_ was taken.
  bool PerformanceProfileRead();
  // Persists to LocalState and applies to the device: unlike the other device
  // settings, DeviceLocal does not persist the profile itself (macOS parity).
  void SetPerformanceProfile(const std::optional<urnet::PerformanceProfile>& profile);
  bool GetBlockerEnabled();
  void SetBlockerEnabled(bool enabled);
  // Always use extenders (sdk EXTENDER-ALWAYS.md), the extender panel's
  // switch: while it is on the device connects only through extenders. It is
  // always available (owner, 2026-12-04). With a device it is the device's
  // answer, which holds a write queued while urnetworkd is out of contact,
  // and a write goes to the device over the rpc; the DeviceRemote keeps it in
  // this app's local state and replays it to the next session's device. With
  // none it is the account's saved setting (LocalState), and a write saves it
  // there, which the next session's DeviceRemote queues for its device.
  bool GetAlwaysUseExtenders();
  void SetAlwaysUseExtenders(bool on);
  // Kill switch = !routeLocal (apple SettingsForm parity): with routeLocal
  // off the device DROPS tun-captured packets whenever no provider connection
  // is up, instead of falling back to local egress. Persisted in the GUI's
  // LocalState (the daemon's DeviceLocal neither persists nor restores it)
  // and re-applied over the device rpc at StartTunnel.
  //
  // READ ONLY, and only the SOFT leg. Every UI writer must go through
  // SetKillSwitch below instead — a bare setRouteLocal leaves the daemon's
  // nftables floor untouched, which is precisely the bug this replaces.
  bool GetRouteLocal();

  // ---- kill switch (the three legs; see KillSwitchStatus above) ------------
  using KillSwitchDone = std::function<void(KillSwitchStatus)>;

  // The standing preference, no daemon I/O: !routeLocal, device-preferred and
  // falling back to LocalState (parity rule: with neither, claim the
  // PERMISSIVE default, never the strict one). Readable signed out, with no
  // tunnel and with no daemon — this is the toggle's position.
  bool CurrentKillSwitch();
  // The last snapshot published by a write or a read-back. No I/O: safe on the
  // GTK main loop and safe to call from a build path before any daemon
  // round trip has happened (installed_known is then false).
  KillSwitchStatus CurrentKillSwitchStatus();

  // Legs 1+2 SYNCHRONOUSLY (so an immediate CurrentKillSwitch() read-back
  // already reflects them), then leg 3 on a worker thread. `done` runs ON THE
  // GTK MAIN LOOP exactly once with the state READ BACK from the daemon after
  // the write — not with the value that was asked for. It may land after the
  // caller was destroyed, so `done` must carry its own epoch/liveness guard,
  // the same contract as RequestReliability.
  //
  // Requests are queued and served in order: a rapid double-toggle costs two
  // round trips and the LAST one wins. Nothing is ever dropped — a dropped
  // kill-switch write is a machine left in a state nobody asked for.
  void SetKillSwitch(bool on, KillSwitchDone done = {});
  // Read-back only: no write, same completion contract. Call it after a
  // tunnel state change (the floor moves between Armed and Connected on its
  // own) and when a surface comes back on screen.
  void RefreshKillSwitchStatus(KillSwitchDone done = {});
  // The traffic dns settings. Reads come from the device when present, else
  // the GUI's mirror. Writes apply over the device rpc and mirror what the
  // device took into the GUI's LocalState, as the transport policies do: the
  // daemon's DeviceLocal persists its own copy, but the two processes do not
  // share local state, so a bound device's sync takes the mirror when it
  // differs, and a pick made with the tunnel down reaches the tunnel (connect
  // ADBLOCK3RD.md F2, DnsMirror.hpp). Changes arrive as DrawerEvent::DnsSettings.
  std::optional<urnet::DnsResolverSettings> GetDnsResolverSettings();
  void SetDnsResolverSettings(const urnet::DnsResolverSettings& settings);
  // The device's dns resolver status (sdk dns_resolver_status.go): whether the
  // selected resolver answers, has failed over to URnetwork's dns or fails
  // closed, the selected preset's verification, and this connection's blocked
  // lookups. nullopt with no device (tunnel down). Changes arrive as
  // DrawerEvent::DnsStatus, but for the blocked count, which changes with no
  // callback: GetDnsBlockedCount reads it, 0 with no device.
  std::optional<urnet::DnsResolverStatus> GetDnsResolverStatus();
  // for DrawerEvent::DnsStatus' handler (ToldProvideShareStatus)
  std::optional<urnet::DnsResolverStatus> ToldDnsResolverStatus();
  int64_t GetDnsBlockedCount();
  // The DNS sheet's recent lookups (sdk DnsLookupViewController), oldest
  // first, in the local traffic list's window (5 minutes, the newest 200).
  // Their controller is open only while the sheet shows and the presentation
  // is open, so nullopt otherwise and with no device. Changes arrive as
  // DrawerEvent::DnsLookups. Memory only: never logged or kept.
  std::optional<urnet::DnsLookupList> DnsLookups();
  // The DNS sheet shows or hides: the lookups' controller opens and closes
  // behind the commands, as the presentation's do (SetPresentationActive). A
  // show ends with DrawerEvent::DnsLookups, so the sheet reads the controller
  // it opened, or none. The list starts at its top. Main loop.
  void SetDnsLookupsShown(bool shown);
  // Whether the DNS sheet's list is at its top or scrolled away from it. Away,
  // DnsLookups keeps the rows it had, less the ones that age out, and
  // DnsLookupsPendingCount counts the newer ones for the "N new" chip; the
  // count is 0 at the top and with no controller. A change ends with
  // DrawerEvent::DnsLookups. The sheet calls this as it scrolls, so it never
  // waits for a device command: the controller is told on the command queue,
  // behind the commands, where the list is when the report runs. One opened
  // later, with the sheet still on screen, is told as it opens. Main loop.
  void SetDnsLookupsAtTop(bool atTop);
  int64_t DnsLookupsPendingCount();
  // Compare-and-set, for the editors (apple's editor safety): the write goes
  // ahead only while `stillShown` holds for the settings as they read now,
  // checked and written under one hold of mutex_, on the command queue.
  // Otherwise nothing is written, and `done` gets written false and the
  // settings as they read, for the editor to re-seed from: an editor drafted
  // from settings that have changed since it opened (another surface, the
  // daemon's sync, a read that failed when it opened) never overwrites them.
  // Written, `done` gets what the device took. `stillShown` runs on the
  // command queue's worker under mutex_ and must not call back into SdkHost;
  // `done` runs on the main loop. Main loop.
  using DnsSettingsWriteDone =
      std::function<void(bool written, std::optional<urnet::DnsResolverSettings> current)>;
  void SetDnsResolverSettingsIf(
      std::function<bool(const std::optional<urnet::DnsResolverSettings>&)> stillShown,
      const urnet::DnsResolverSettings& settings, DnsSettingsWriteDone done);
  // The same for the client (`provider` false) or the provider transport policy.
  using TransportSettingsWriteDone =
      std::function<void(bool written, std::optional<urnet::TransportSettings> current)>;
  void SetTransportSettingsIf(
      bool provider,
      std::function<bool(const std::optional<urnet::TransportSettings>&)> stillShown,
      const urnet::TransportSettings& settings, TransportSettingsWriteDone done);
  // Transport policy (client: the carrier this device uses to reach providers;
  // provider: the carrier it uses while providing for others). Reads come from
  // the device when present (the daemon's truth over the rpc, the pending /
  // last-known policy offline), else the GUI's persisted mirror; nullopt =
  // never edited (the editor drafts from the SDK default). Writes apply over
  // the device rpc AND mirror into the GUI's LocalState -- the daemon's
  // DeviceLocal persists its own copy, but the two processes do not share
  // local state, so StartTunnel seeds the device from the mirror (an edit made
  // with the tunnel down survives a relaunch and lands on the next start; the
  // apple TransportSettingsStore/DeviceManager.initDevice pattern). Changes
  // arrive as DrawerEvent::TransportSettings / ProviderTransportSettings.
  std::optional<urnet::TransportSettings> GetTransportSettings();
  void SetTransportSettings(const urnet::TransportSettings& settings);
  std::optional<urnet::TransportSettings> GetProviderTransportSettings();
  void SetProviderTransportSettings(const urnet::TransportSettings& settings);
  // Runtime Auto capability from the daemon process that owns the memory
  // budget. Nil while no device/last-known status exists.
  std::optional<urnet::TransportStatus> GetTransportStatus();
  std::optional<urnet::TransportStatus> GetProviderTransportStatus();
  std::optional<urnet::ThroughputPointList> ThroughputPoints();
  int64_t ThroughputWindowSeconds();
  // The window's remote traffic partitioned by transport, ready to render (the
  // SDK's TransportDistribution: shares in the stable order with cumulative
  // boundaries, whole percents, used/enabled flags). Read on the same
  // Throughput tick as the points; nullopt with the tunnel down.
  std::optional<urnet::TransportDistribution> ClientTransportDistribution();
  std::optional<urnet::TransportDistribution> ProviderTransportDistribution();
  // The provider and the extender series of the same controller, read on the
  // same Throughput tick as ThroughputPoints (EXTENDER.md O3, O5): the provider
  // points carry the provider's Local and Block routes, the extender points
  // the traffic this device's extender role relayed, in the Remote route only.
  // nullopt with no session, except that both series (and the provider
  // distribution above) of the daemon's provider-only device stand in while no
  // DeviceRemote is bound (provider_stats; see DaemonProviderStats).
  std::optional<urnet::ThroughputPointList> ProviderThroughputPoints();
  std::optional<urnet::ThroughputPointList> ExtenderThroughputPoints();
  // The device reports provider packet stats: the half of the provider
  // statistics gate (O8) the provide control mode does not decide. With no
  // session, the provider-only device's answer as the daemon last gave it, and
  // false without one. The extender role's running state is not read here: it
  // is the Enabled of the pushed ProviderExtenderProvideStatus.
  bool HasProviderStats();
  // The same fact asked of the DEVICE, one device rpc, for the forced re-reads
  // right after a contract view controller opens (a device arriving, the
  // window coming back): a new controller's provider stats stay nil until its
  // first sample, while the device answers at once. Provider presence is fixed
  // per device, so the two agree once the controller has sampled. With no
  // device, the provider-only device's answer as HasProviderStats gives it.
  bool DeviceHasProviderStats();
  std::optional<urnet::BlockActionList> BlockActions();
  std::optional<urnet::BlockStats> BlockStatsSnapshot();
  std::optional<urnet::BlockActionOverrideList> BlockActionOverrides();
  void AddBlockActionOverride(const urnet::BlockActionOverride& override_);
  void RemoveBlockActionOverride(const std::string& overrideId);

  // ---- split tunnel (sdk SPLIT-TUNNEL.md) ----------------------------------
  // The split rules screen, the inspector's quick actions and the app rules
  // screen draw two controllers of the sdk's and nothing else (connect
  // CODESTYLE, SDK): SplitRulesViewController (host rules, the typed editor,
  // presets, the activity's editor choices and quick actions) and
  // AppSplitViewController (app rows and modes by this platform's
  // capabilities, availability, include mode). With no device they are the
  // space's, over its stored rules (LocalState.OpenSplitRulesViewController
  // and OpenAppSplitViewController), from the space's first read on, so the
  // rules show and change before the first connect of a run; the next device
  // applies what they wrote when it loads. While a device is there they open
  // with its presentation, since the device keeps the rules in memory and a
  // write to the stored list would not reach it. Each change of a snapshot is
  // DrawerEvent::SplitRules or AppSplit (read again).
  //
  // The Linux adapter (SplitTunnelEnforcement on the same device) makes the
  // launcher copies follow the plan: an "(outside VPN)" copy per bypassed app,
  // and in include mode a "(VPN only)" copy per app kept in the tunnel
  // (ExcludeLauncher.hpp PlanCopies). With no device the copies follow the
  // stored rules' plan (NewSplitTunnelPlan) after each change of them.
  // urnetworkd's own adapter applies the plan's mode and bypassed hosts to its
  // ruleset. The copies a build before the sdk rules wrote are imported once
  // as bypass rules (LocalState.MigrateSplitTunnelRules) before each device
  // is made and before the stored rules' controllers open.
  //
  // The snapshots as last read; unloaded ones with no controller.
  urnet::SplitRulesSnapshot SplitRules();
  urnet::AppSplitSnapshot AppSplit();
  // The rule editor's check of a typed host against the values already in the
  // rule; nullopt with no controller.
  std::optional<urnet::SplitHostValidation> ValidateSplitHost(const std::string& raw,
                                                              const urnet::StringList& existing);
  // An activity row's editor choices and quick actions, from the rules in
  // force now; nullopt with no controller.
  std::optional<urnet::SplitEditorChoices> SplitEditorChoicesFor(const urnet::BlockAction& action);
  std::optional<urnet::SplitQuickActions> SplitQuickActionsFor(const urnet::BlockAction& action);
  // A quick action's press (urnet::SplitQuickKind*): `done` gets, on the main
  // loop, the id of a rule it made (for the press's Undo), or "" when it
  // removed one or did nothing.
  void RunSplitQuickAction(const urnet::BlockAction& action, const std::string& kind,
                           std::function<void(std::string)> done);
  // One of the split rules controller's writes (CreateHostRule, UpdateHostRule,
  // RemoveRule, ApplyPreset, RouteLocally), queued behind the commands; nothing
  // with no controller. The snapshot follows.
  void SplitRulesAction(std::function<void(const urnet::SplitRulesViewController&)> action);
  // An app row's mode (urnet::SplitMode*; Default removes the rule), queued
  // behind the commands. The snapshot follows.
  void SetSplitAppMode(const std::string& appId, const std::string& mode);
  // The apps this host offers (AppLaunchers.hpp ScanInstalledApps), for the
  // app rules screen's rows. Main loop.
  void SetInstalledApps(const std::vector<launchers::InstalledApp>& apps);
  // urnetworkd's answer on per-app rules here (AppSplit.hpp, the health
  // poll): the capabilities' availability, for the screens and the adapter.
  // Main loop.
  void SetAppSplitAvailability(const appsplit::State& state);
  std::string ClientId();
  // Per-peer, per-contract rows for this device's own (client) traffic, straight
  // from the single-feed SDK ContractDetailsViewController. One row per peer client
  // id; each row carries its send + receive contracts (newest first) un-aggregated
  // and the two summed bit rates. The VC owns the direction-resolved grouping,
  // closing/eject lifecycle, rows-update throttle AND the FINAL display ordering --
  // the at-top activity sort plus the scrolled-away freeze -- so the sheet renders
  // the rows as-is (shared with apple/android). Report the scroll position with
  // SetContractsAtTop (true at the very top); ContractsPendingCount is the "N new"
  // count of rows collected while scrolled away (0 at the top). nullopt/0 with the
  // tunnel down. (Client + provider are two instances of the same single-feed VC;
  // only the client feed is wired -- a provider sheet would open its own VC via
  // openProviderContractDetailsViewController.)
  std::optional<urnet::ContractPeerRowList> ContractRows();
  void SetContractsAtTop(bool atTop);
  int64_t ContractsPendingCount();

  // ---- location/provider chooser ---------------------------------------------
  // LocationsViewController buckets provider locations into sections, owns the
  // search and decides what the list says over its rows; PeerViewController
  // surfaces the connected, provide-enabled network peers pinned atop the
  // chooser. Both live only while the tunnel runs; reads return nullopt/empty
  // otherwise.
  // The controller's snapshot: the rows that show and the notice over them
  // (sdk LocationsSnapshot).
  std::optional<urnet::LocationsSnapshot> GetLocationsSnapshot();
  // The provider-list search, shared by the chooser and the Network page and
  // kept across view controllers: a controller opened later runs it too. Each
  // surface passes its own box when it shows, which also retries a failed load
  // (the controller's setQuery). Never waits behind a device command on the
  // main loop: the run is queued behind the commands, and one queued already,
  // not run yet, runs the query wanted when it runs.
  void FilterLocations(const std::string& query);
  // ---- exit location preferences (sdk exit_location_preferences.go) ----
  // The user's favorite places, collections and exits, the newest first, from
  // the GUI's LocalState; empty while signed out.
  std::vector<urnet::ConnectLocation> FavoriteLocations();
  // Keeps or forgets a favorite, an edit (the editors' writes above): until it
  // applies the main loop's reads answer the list as the sdk will write it
  // (ExitLocationEdit.hpp), and after, the list it read back, so one the sdk
  // refused (best available, or past its bound) shows as it is.
  void SetFavoriteLocation(const urnet::ConnectLocation& location, bool favorite);
  // The excluded exit locations (countries, regions, cities a connection's
  // picks avoid), the newest first.
  std::vector<urnet::ConnectLocation> ExcludedExitLocations();
  // Excludes or includes a place, as a favorite is kept, then has the connect
  // controller apply the change to a connection in place, on the command
  // queue (excludedExitLocationsChanged); a change the sdk refused applies
  // nothing.
  void SetExcludedExitLocation(const urnet::ConnectLocation& location, bool excluded);
  std::optional<urnet::NetworkPeerList> ConnectedProvidePeers();
  // count of ALL connected peers (online, provide or not)
  int64_t ConnectedPeerCount();
  // The network has more devices than the platform lists live: the two above
  // are empty then and say nothing of who is online (PeersListOff.hpp).
  bool PeersListOff();

  // ---- post quantum identity (PQI) -----------------------------------------
  // The providers with an established, identity-verified e2e session, as the
  // rows of the SDK's shared PostQuantumIdentityViewController (the apple
  // PostQuantumIdentityStore binds the same one): each with its canonical key
  // hash and the grouped form a row shows. The VC lives only while the tunnel
  // runs; reads return nullopt otherwise. Changes arrive as
  // DrawerEvent::ProviderIdentities.
  std::optional<urnet::PostQuantumIdentityRowList> ProviderIdentityRows();
  // The controller's identicon png of `key` (whose canonical hash is `hash`)
  // at `size` pixels, rendered on the controller's own goroutine, never on
  // the caller's thread: empty until rendered. The first ask queues the
  // render, and DrawerEvent::ProviderIdentities follows once it is ready. A
  // main-loop read while a command is outstanding answers this raster's last
  // value (ReadOnMain) and asks nothing; the next refresh asks again.
  std::vector<uint8_t> IdenticonPng(const std::vector<uint8_t>& key, const std::string& hash,
                                    int size);

  // ---- connected provider locations ------------------------------------------
  // Where each provider in the current connect window is, in the SDK's shared
  // DISPLAY ORDER: west to east about the providers' centroid, then the ones
  // with no coordinates. That is the order the list renders and the order the
  // globe's wheel steps through. It is NOT sorted by connected duration, so the
  // location override finds its target by stamp (OldestPlottableIndex) rather
  // than by taking the first row. Read from the provider-locations view
  // controller, so the rows and the selection always come from one snapshot;
  // nullopt with the tunnel down. Changes arrive as DrawerEvent::ProviderLocations
  // -- the listener is signal-only, so re-read the getter on every notification.
  std::optional<urnet::ConnectedProviderLocationList> ConnectedProviderLocations();
  // Drops a provider from the connection by its EGRESS client id and excludes it
  // from re-discovery for the rest of this connection. No-op with no device.
  // Returns at once: the removal is an rpc to the daemon, so it is device work
  // on the command queue, after the commands made before it. A removed
  // selection moves there and arrives as DrawerEvent::ProviderSelection. Main
  // loop.
  void RemoveConnectedProvider(const std::string& clientId);

  // ---- the globe's selection and scroll wheel --------------------------------
  // The SDK's shared ProviderLocationsViewController, which every URnetwork app
  // binds so they all traverse the globe identically. StepProviderSelection
  // moves along the plottable providers ordered west to east relative to their
  // centroid and CLAMPS at the ends: stepping past the extreme west or east
  // sticks there instead of cycling round the globe. Changes arrive as
  // DrawerEvent::ProviderSelection; "" means nothing is selected.
  //
  // Safe on the main loop: they reach the view controller through
  // ProviderLocationsController(), never under mutex_, which a command holds
  // across its rpc, and the selection is the controller's own state, so they
  // make no rpc. The read is live, not a main-loop snapshot (ReadOnMain), so it
  // answers a tap or a step at once while commands are outstanding.
  std::string SelectedProviderClientId();
  void SetSelectedProviderClientId(const std::string& clientId);
  void StepProviderSelection(int steps);

  // The same controller decides whether a row can be pinned and builds its
  // connect location. The device getters return cached state on the main loop.
  std::optional<urnet::StayOnExit> StayOnExitOf(const std::string& clientId);
  std::optional<urnet::ConnectLocation> StayOnExitLocation(const std::string& clientId);
  std::string StayingExtenderIp();

  // ---- extenders (EXTENDER.md K4 to K8, N2 to N8) ---------------------------
  // The extender directory + gossip status, read off the DEVICE (K5: it lives
  // on DeviceLocal and reaches DeviceRemote over the rpc with the last value
  // cached, exactly as the provider family transport status), so the connect
  // page's panel reads the DAEMON's directory rather than this process's.
  // nullopt with no device, which the panel draws as the disconnected network
  // (Windows' rule). Changes arrive as DrawerEvent::ExtenderStatus, coalesced
  // by the SDK to one callback per second.
  std::optional<urnet::ExtenderStatus> GetExtenderStatus();
  // for DrawerEvent::ExtenderStatus' handler (ToldProvideShareStatus)
  std::optional<urnet::ExtenderStatus> ToldExtenderStatus();

  // The status of this device's OWN extender role (EXTENDER.md N2, N3), read
  // off the DEVICE like GetExtenderStatus, because the role runs in the
  // daemon's DeviceLocal. DeviceRemote reads it through the rpc with the last
  // value cached, and answers the unsupported status against a device process
  // that lacks the method. With no device, the daemon's provider-only device's
  // as provider_stats last read it, only while the daemon takes the switch's
  // write (provide::ExtenderSwitchSourceFor); nullopt otherwise, which the
  // connect page's row renders as hidden. Changes arrive as
  // DrawerEvent::ExtenderProvideStatus: the SDK coalesces them to one callback
  // per epoch (a second) after any change of the setting, the provide state or
  // the role, and fires none on registration, so the pages re-read the status
  // on DeviceLifecycle; the provider_stats poll raises the same event.
  std::optional<urnet::ExtenderProvideStatus> GetExtenderProvideStatus();
  // The extender role of the device that provides, for the earnings page's
  // read-only row and the running state behind its extender statistics:
  // GetExtenderProvideStatus with a session, and while no DeviceRemote is
  // bound the daemon's provider-only device's, as provider_stats last read it
  // (a change there raises the same DrawerEvent::ExtenderProvideStatus).
  // nullopt with neither, and from a daemon that predates the field. The
  // connect page's row keeps GetExtenderProvideStatus: its switch must stay
  // hidden over a daemon that cannot take its write (N1).
  std::optional<urnet::ExtenderProvideStatus> ProviderExtenderProvideStatus();
  // The two above for DrawerEvent::ExtenderProvideStatus' handlers
  // (ToldProvideShareStatus): with a session its listener's status, which is
  // both rows', and with none, where the provider_stats poll raises the event,
  // each one's own reading.
  std::optional<urnet::ExtenderProvideStatus> ToldExtenderProvideStatus();
  std::optional<urnet::ExtenderProvideStatus> ToldProviderExtenderProvideStatus();
  // The provider extender setting of the daemon's space, through the device:
  // the queued or last-known value while the daemon is out of contact, so the
  // toggle never snaps back during a daemon restart (N2). With no device, the
  // provider-only device's as provider_stats last read it, while the daemon
  // takes the switch's write; otherwise the setting's default, on (N4) --
  // nothing draws it then, the row is hidden.
  bool GetProvideExtender();
  // Writes the setting through the device, which persists and applies it at
  // once; queued and replayed at the next sync while the daemon is unreachable
  // (N2, N4). With no device, to the daemon (set_provide_extender), which
  // persists it in the same space a tunnel session's device reads, and the
  // setting is read back at once, written or refused. The GUI's own LocalState
  // is not the daemon's space and is never written. Otherwise the write is
  // dropped: the row is hidden then, and the setter is never called while the
  // row is hidden (N1).
  void SetProvideExtender(bool on);
  // The lag.dev speed tests switch under the Extender switch (lag.dev/PLAN.md
  // C4, decision 18): whether its write has a taker now
  // (provide::MeasurementsSwitchSourceFor), the measurements setting, and its
  // write. Read and written as the provider extender setting is: through the
  // device, which persists it in the daemon's space and applies it at once
  // (queued while the daemon is out of contact), or with no device through the
  // daemon (set_measurements_enabled) while provider_stats said it takes it.
  // The page shows the switch only beside the Extender row and while it has a
  // taker, and never writes it hidden (N1). The setting's default is on.
  bool MeasurementsSwitchWritable();
  bool GetMeasurementsEnabled();
  void SetMeasurementsEnabled(bool on);
  // The router port mapping switch under the speed tests switch (connect
  // EXTENDER.md S8): whether its write has a taker now
  // (provide::PortMappingSwitchSourceFor), the role's router port mapping
  // setting, and its write. Read and written as the measurements setting is:
  // through the device, or with no device through the daemon
  // (set_provide_extender_port_mapping) while provider_stats said it takes it.
  // The page shows the switch only beside the Extender row and while it has a
  // taker, and never writes it hidden (N1). The setting's default on every app
  // is off (owner, 2026-11-11), and it reads off whenever nothing answers.
  bool PortMappingSwitchWritable();
  bool GetProvideExtenderPortMapping();
  void SetProvideExtenderPortMapping(bool on);

  // The SDK's shared ExtenderViewController (K7: "encoding, decoding and
  // applying live in the sdk, one implementation for every app"). Opened with
  // the rest of the presentation, so every call below returns nullopt with the
  // window hidden or the tunnel down and the account section renders its
  // no-device state rather than an empty form.
  //
  // The controller works on the device's space, and a DeviceRemote's space is
  // this process's own (networkSpace_), not urnetworkd's. A settings save
  // changes this process's space and restarts its extender client and node in
  // place. urnetworkd takes the saved values at its next start_tunnel or
  // start_provider import, which carries them in network_space_json, not
  // directly: until then the tunnel and the provider-only device keep the
  // values they were started with. A share is built from this process's
  // directory, and an import adds its addresses there; those addresses never
  // reach the daemon, while an import's settings travel like a save.
  //
  // The save and the import write the space, the directory and the extender
  // client, so they are edits (the editors' writes above): each reaches
  // `done` on the main loop with what the sdk took, or nullopt. The share's
  // build and decode read the controller's own state in memory, so they answer
  // at once, through ExtenderController(), never mutex_. Main loop.
  std::optional<urnet::ExtenderSettings> GetExtenderSettings();
  using ExtenderSettingsSaveDone =
      std::function<void(std::optional<urnet::ExtenderSettings> applied)>;
  void SetExtenderSettings(const std::string& dnsName, const std::string& gossipUrl,
                           const std::vector<std::string>& hosts, ExtenderSettingsSaveDone done);
  std::optional<urnet::ExtenderShareResult> BuildExtenderShare(bool includeSettings);
  std::optional<urnet::ExtenderShareDecodeResult> DecodeExtenderShare(const std::string& text);
  using ExtenderImportDone = std::function<void(std::optional<urnet::ExtenderImportResult> result)>;
  void ImportExtenderShare(const std::string& text, bool useSettings, ExtenderImportDone done);

  // The LEGACY private extender (F1: NetExtender stays), an advanced override
  // on the network space values, read and saved through the space's own
  // getPrivateExtender and setPrivateExtender, the sdk's one rule for every
  // app: it trims both fields, a blank address clears the whole value with its
  // secret, and it saves in place (sdk updateInPlaceValues), writing nothing
  // when nothing changed, so networkSpace_ and everything derived from it stay
  // valid.
  //
  // This writes the GUI's own space, the one its api/auth calls dial. urnetworkd
  // builds its devices from the space the GUI sends with start_tunnel and
  // start_provider, so a tunnel takes a private extender set here at its next
  // connect, and a running provider-only device at once (the save sends
  // start_provider again). The settings the view controller above saves are
  // in this same space and reach the daemon the same way, at its next import,
  // except that their save sends no start_provider.
  std::optional<urnet::NetExtender> GetPrivateExtender();
  // An edit (the editors' writes above): `done` gets on the main loop whether
  // it was saved. Main loop.
  void SetPrivateExtender(const std::string& ip, const std::string& secret,
                          std::function<void(bool saved)> done);

  // Account > Extenders' Reset extenders (connect EXTENDER.md E7): back to a
  // fresh install's extender state. Resets this process's own network space
  // (NetworkSpace::resetExtenders: what the space learned and what the user
  // added go, the dns name, gossip url and root keys return to their defaults,
  // the cleared values are persisted with the reset's id, and the space's
  // extender client and node relearn), then hands the space's key and the id
  // to urnetworkd (reset_extenders), which applies the reset to the space it
  // holds under that key, the one its tunnel session's device and its
  // provider-only device run in. Not the device rpc: the verb covers the
  // provider-only device and no session too. A daemon that is unreachable or
  // does not take it applies the reset at its next import of this space
  // (start_tunnel, start_provider), whose values carry the id, except that one
  // refusing it because a bring-up owns its session gets it again once that
  // bring-up settled (FollowDaemonExtenderReset). The bootstrap DoH servers, the
  // gossip mode and the provider extender setting stay.
  //
  // Runs on a worker, never on the main loop: the sdk joins the space's old
  // extender client, and the daemon may put a polkit dialog in front of the
  // verb. `done` runs on the main loop. False, with `done` never called,
  // without a network space or while a reset is in flight.
  struct ExtenderResetOutcome {
    bool reset = false;        // this process's space was reset
    bool daemonReset = false;  // urnetworkd applied it to the space it holds
  };
  bool ResetExtenders(std::function<void(ExtenderResetOutcome)> done);

  // ---- this device's provider status (support part P008) -------------------
  // The SDK's ProviderStatusViewController: GET /network/provider-status about
  // once a minute while it polls, publishing how often the network offered
  // this device to clients per minute over the last hour, the numbers it is
  // ranked by and the first reason holding it back. Opened with the rest of
  // the presentation (SubscribeDrawer), but only while the provide control
  // mode is not never, and closed with it or when the mode becomes never.
  // Changes arrive as DrawerEvent::ProviderStatus after every poll, success or
  // failure, after a stop that dropped a poll in flight, and when the
  // controller opens or closes.
  struct ProviderStatusSnapshot {
    bool open = false;    // a controller exists
    bool loaded = false;  // a poll has succeeded
    std::string lastFetchError;  // the last failed poll's error, "" once one succeeds
    // this device's status; nullopt before a poll, or when the device is not
    // one of the network's provider clients
    std::optional<urnet::ProviderStatus> status;
    // the network's data in the newest settled SN25 epoch that SN25 did not
    // pay for want of a payout wallet, the unpaid data provided (feature 14),
    // and that epoch (getUnpaidByteCount, getProvidedEpoch); 0 and 0 before a
    // settled epoch, and from a server or a daemon that predates them
    int64_t providedEpoch = 0;
    int64_t unpaidByteCount = 0;
  };
  // The controller's state, read together under the lock. With no DeviceRemote
  // it is the controller the daemon runs on its provider-only device, as
  // provider_stats last read it.
  ProviderStatusSnapshot ProviderStatusNow();
  // Polling follows the Earnings destination on screen: true starts the
  // controller (one poll at once, then about once a minute), false stops it
  // and keeps its last snapshot. Remembered across the controller's close and
  // reopen. It also paces provider_stats, which reads the provider-only
  // device's statistics from the daemon at once and then about once a second
  // while polling.
  void SetProviderStatusPolling(bool polling);
  // provider_stats on the same pace while the connect destination is on
  // screen, for its Extender switch over the provider-only device. It never
  // keeps the provider status controller polling the API.
  void SetProviderExtenderPolling(bool polling);

  // ---- reliability / exits (Home's Advanced inspector + the Developer page) --
  // The locked, BLOCKING read. Every field behind it is a synchronous device
  // rpc over the loopback mTLS channel to urnetworkd — three for ExitsOnly,
  // seven for Full — and the whole batch runs under mutex_, the same lock the
  // UI-thread accessors take. So:
  //
  //   NEVER call this on the GTK main loop.
  //
  // Call it only from a thread that already exists for SDK work (the Developer
  // page's serial FIFO bridge), or use RequestReliability below, which owns
  // the thread and the marshal for you. Each getter is guarded individually: a
  // throwing rpc costs its own field (which then reads as UNKNOWN), never the
  // whole snapshot. No device is not an error — the snapshot then carries
  // haveDevice=false, a DEFINITE "no session" the caller can render, rather
  // than silence.
  ReliabilitySnapshot ReadReliability(ReliabilityRead scope = ReliabilityRead::Full);

  // The GTK-safe form: runs ONE ReadReliability(scope) on a worker thread and
  // delivers the snapshot to `done` ON THE MAIN LOOP (PostToMain).
  //
  // SINGLE-FLIGHT for the whole host and across both scopes: while a read is
  // outstanding this returns false IMMEDIATELY and `done` is never invoked, so
  // a poll whose read is slower than its own interval cannot stack requests
  // behind mutex_ — the caller simply skips that tick and asks again on the
  // next one. Returns true when the read was started, and then `done` runs
  // exactly once unless the main loop is gone by the time it lands.
  //
  // Call from the main loop. `done` must carry its OWN liveness/epoch guard:
  // the completion can land after the calling page was destroyed, and this
  // host has no way to know that.
  bool RequestReliability(ReliabilityRead scope,
                          std::function<void(ReliabilitySnapshot)> done);

  // One daemon `status` read on a worker, for the window's health poll, and
  // `done` on the GTK main loop with the reply (nullopt when the daemon did
  // not answer). The poll used to read on the main loop every 5 s, so a
  // daemon that accepts the socket but no longer answers held the window for
  // the control client's 30 s receive timeout on every tick (Windows D4).
  // Single-flight: false, and no `done`, while a read is in flight, so a slow
  // daemon costs ticks rather than a queue. `done` may land after its caller
  // has moved on, so it carries its own staleness guard.
  bool RequestDaemonStatus(std::function<void(std::optional<ctl::StatusReply>)> done);

  // How the control session stood when the status was last asked for, and the
  // service's version where it said one: what the service's banner goes by
  // (ServiceSetup.hpp). Told before each RequestDaemonStatus's `done`. Main loop.
  struct ServiceSession {
    DaemonSessionState state = DaemonSessionState::Unreachable;
    DaemonUnreachableReason unreachableReason = DaemonUnreachableReason::None;
    std::string version;
  };
  // The browser came back from X for a claim on a network's name (WalletConnect.hpp). The
  // address has a code in it: it goes to the name's page alone.
  void SetNameReturnHandler(std::function<void(const std::string& url)> handler) {
    wallet_.on_name_return = std::move(handler);
  }

  void SetServiceSessionHandler(std::function<void(const ServiceSession&)> handler) {
    onServiceSession_ = std::move(handler);
  }

  // The daemon's runs (DaemonRuns.hpp), from the health poll's read: whether
  // its status read reached the daemon. Reports them to the sdk's tunnel start
  // backoff, wanted while signed in, and returns whether the connect page says
  // the service keeps stopping as it starts (vpn_tunnel_keeps_stopping): three
  // runs in a row that went away before the sdk's stable uptime, while the
  // daemon is gone. Never starts anything: systemd restarts the daemon, and the
  // tunnel starts only on the user's press. Main loop only; false when the
  // sdk's backoff cannot be made.
  bool ObserveDaemonRun(bool answered);

  // ---- Top 200 fleet binding (Top200Binding.hpp, support inbox 7934) --------
  // Both run ONE device rpc on a worker (the DeviceRemote forwards them over
  // the existing loopback device rpc to the daemon's DeviceLocal, which holds
  // the client key; nothing new listens and no key leaves the daemon) and
  // deliver `done` on the GTK main loop. They share one single-flight worker:
  // false, and no `done`, while either is in flight. `done` may land after the
  // sheet closed, so it carries its own liveness guard.
  //
  // This device's client id (uuid form) and Ed25519 client public key (0x
  // hex). Both "" with no bound device (no tunnel session, the daemon not
  // reachable); the key alone "" when the daemon's device has none.
  bool RequestSnFleetIdentity(
      std::function<void(std::string clientId, std::string clientKey)> done);
  // Signs the binding text as given (the sheet validated it first). `error`
  // carries the sdk's text when the sign threw; an empty `signature` with no
  // error is the sheet's to refuse (top200::FinishSign).
  bool RequestSignSnFleetBinding(std::string bindingJson,
                                 std::function<void(std::string signature, std::string error)> done);

  // Exposed so the (full-parity) UI/view models can drive the SDK directly.
  urnet::Api& api() { return *api_; }
#ifdef UR_DEVELOPER_SHELL
  // A test's sign-in, with its stand-in for the api (tests/SidecarPressTest.cpp).
  void SignedInForTests(urnet::Api api) {
    api_.emplace(std::move(api));
    events_ = std::make_unique<ClientEventQueue>(0, "test", "en");
    signedOut_.store(false);
    hasClientJwt_.store(true);
  }
#endif
  // The app-wide client event queue (ClientEvents.hpp): every product event
  // the onboarding optimization loop reads goes through this one facade.
  // Valid after Initialize().
  ClientEventQueue& events() { return *events_; }
  // The network space's in-app re-engagement rules (sdk reengage_in_app.go;
  // ReengageHost shows what they decide): one urnet::ReengageInApp per space,
  // beside the event queue it records on, made with the space in Initialize
  // and again wherever the space is replaced (ApplyNetworkServer,
  // SetPrivateExtender). Its state is a file in the space's local state dir,
  // so a sign-out (LocalState.logout) clears it with the space's other
  // settings. Null before Initialize, or when the SDK made none. The sdk
  // object is safe for concurrent use; reengageMutex_ guards only which one is
  // current, so a main-loop caller never waits on mutex_.
  std::shared_ptr<urnet::ReengageInApp> Reengage();
  // The network space's start gate (sdk connect_start_gate.go): whether a
  // connect gesture may start, the out-of-balance latch that outlives a
  // Disconnect, and the start that waits on a stale balance. One per space,
  // made with the space in Initialize and taken again wherever the space is
  // replaced (ApplyNetworkServer, SetPrivateExtender). Null before Initialize.
  // The sdk object is safe for concurrent use; startGateMutex_ guards only
  // which one is current, so a main-loop caller never waits on mutex_.
  std::shared_ptr<urnet::ConnectStartGate> StartGate();
  // The signed-in network's crypto invoice (CryptoInvoiceHost.hpp): the upgrade
  // sheets and the onboarding start it and show it, the window signs it in and
  // out. Main loop.
  CryptoInvoiceHost& CryptoInvoice() { return *cryptoInvoice_; }

  // What the server reports of hosted proxies (ProFeaturesNotice.hpp), as
  // MainWindow's controller last read it: every Get Pro sheet's benefits
  // sentence follows it, the onboarding's too. Main loop only.
  const pro_features::HostedProxies& CurrentHostedProxies() const { return hostedProxies_; }
  void SetHostedProxies(const pro_features::HostedProxies& hostedProxies) {
    hostedProxies_ = hostedProxies;
  }
  // Where the crypto invoice controller saves the invoice and the last payment
  // method: a directory of the GUI's own per network server, under the SDK's
  // storage root (CryptoInvoiceStorage.hpp). Main loop.
  std::string CryptoInvoiceStorageDir() const;
  // The sign-up pages' "Periodic product updates" switch, read at submit:
  // the next network create carries product_updates=false when it is off
  // (absent = opted in), and signup.optout_changed records the opt-out.
  void SetProductUpdatesOptOut(bool optOut);
  // urnetwork://onboarding/<step> deep links (the campaign emails' buttons):
  // routed to the window, which owns the destinations. Fired on the GTK loop.
  void SetOnboardingLinkHandler(std::function<void(const std::string& url)> handler) {
    onOnboardingLink_ = std::move(handler);
  }
  // ur://cloud... links: AWS's console comes back to the app by one. Never log it.
  void SetCloudLinkHandler(std::function<void(const std::string& url)> handler) {
    onCloudLink_ = std::move(handler);
  }
  // urnetwork://top200/... deep links (the ur.io Top 200 page's "Open in the
  // app", Top200Binding.hpp ParseSignLink): routed to the window, which opens
  // the sign sheet pre-filled. Never signs.
  void SetTop200LinkHandler(std::function<void(const std::string& url)> handler) {
    onTop200Link_ = std::move(handler);
  }
  // ---- signing in through a Team (TeamSignIn.hpp) ----------------------------
  // The one of this app, on whichever page it shows. Main loop.
  team_sign_in::TeamSignIn& teamSignIn() { return *teamSignIn_; }
  // The person's last sign-in of their own, a new account's included, was
  // linked to their Team, which signed in in its place. Main loop.
  bool SignedInToTeam() const { return signedInToTeam_; }
  // An Owner whom the Team's provider keeps out gets a repair of it with the
  // refusal of their own sign-in, and with nothing else (sdk GetTeamRepair):
  // its page opens then. Fired on the GTK loop.
  void SetTeamRepairHandler(std::function<void(urnet::TeamRepairViewController repair)> handler) {
    onTeamRepair_ = std::move(handler);
  }
  // "There is a session I can drive", NOT "I am holding a handle".
  //
  // A urnet::DeviceRemote handle belongs to this process and nothing
  // invalidates it when the daemon-side DeviceLocal disappears (a service
  // restart or reinstall, another client's stop_tunnel, the IoLoop ending).
  // Reporting the handle alone is what let MainWindow::ToggleConnect skip the
  // start path entirely and drive a dead rpc: no start_tunnel was ever sent,
  // no error was ever produced, and the daemon journal stayed empty.
  //
  // So it is also gated on the control session being the SAME one the device
  // was bound over. That is an O(1) atomic read — no daemon round trip — so
  // this stays callable from the GTK main loop and from every page that folds
  // on it. False from here means "ask StartTunnel", and StartTunnel does the
  // authoritative check (a `status` round trip) before it rebuilds anything.
  bool hasDevice() {
    return deviceBound_.load() && deviceControlGeneration_ == control_.SessionGeneration();
  }
  // A device the GTK thread may use through device() now: bound, and no
  // connect command outstanding. The commands run on the queue's worker, and
  // a sign-out's teardown, a start's stale drop and the bind deadline close
  // and release device_ there; commands are only queued from the main loop,
  // so with none outstanding device_ cannot change under a main-loop call.
  // Main loop.
  bool DeviceSteady() { return !CommandsBusy() && hasDevice(); }
  // Only behind DeviceSteady() on the main loop (see there).
  urnet::DeviceRemote& device() { return *device_; }
  // The bound device for a worker thread (the Developer page's bridge), with
  // `lock` holding mutex_ for as long as the caller keeps it: no teardown on
  // the command queue's worker closes or releases the device meanwhile, and a
  // main-loop read answers its kept value instead of waiting (ReadOnMain).
  // nullptr, with the lock released, when no device is bound. Off the main
  // loop only; nothing under the lock may call back into SdkHost.
  urnet::DeviceRemote* LockedDevice(std::unique_lock<std::mutex>& lock);
  // The daemon control channel, shared with the location-override writer
  // (DaemonGeoClueWriter) — one socket, one hello, one version check.
  ControlClient& Control() { return control_; }

 private:
  // Requires mutex_. Run right after every `api_ =`: the Api just taken from
  // the space reports this app's client info (NetworkSpaceConfig.hpp
  // ReportClientInfo).
  void AdoptSpaceApiLocked();
  // Makes desktop_ over the space in use. Requires mutex_ and networkSpace_.
  void StartDesktopLocked();
  uint64_t CaptureAuthEpoch();
  bool NetworkServerChangeAllowed();
  void RegisterNetworkClient(const std::string& byJwt, std::function<void(AuthResult)> done,
                             uint64_t authEpoch);
  // The same for a sign-in that the person made on the sign-in pages: a Team's
  // provider that waits for their account is linked to it first, and the
  // Team's credential then signs in in its place. What comes from outside (an
  // auth code, a switch of networks, a stored sign-in) is never linked, and
  // goes to RegisterNetworkClient.
  void RegisterOwnSignIn(const std::string& byJwt, std::function<void(AuthResult)> done,
                         uint64_t authEpoch);
  // Their own way was refused for the Team's: the words, and an Owner's repair.
  AuthResult TeamRequired();
  // The same for an attempt made for the account's pages.
  void KeepAccountSignIn(const std::string& byJwt, std::function<void(AuthResult)> done,
                         uint64_t authEpoch);
  void FinishNetworkClientRegistration(const std::string& byClientJwt,
                                        const std::optional<std::string>& clientId,
                                        std::function<void(AuthResult)> done, uint64_t authEpoch);
  // Shared routing for NetworkCreateResult (sign-up + wallet sign-up).
  void HandleNetworkCreateResult(std::optional<urnet::NetworkCreateResult> result,
                                 std::optional<std::string> err,
                                 std::function<void(AuthResult)> done,
                                 uint64_t authEpoch);
  // The body of StartTunnel(). Requires mutex_, so the recovery inside
  // ConnectBestAvailable can rebuild a session it has just discovered is dead
  // without re-entering a non-recursive lock. Every outcome logs, and the
  // failing ones leave a renderable sentence in lastTunnelError_.
  TunnelStartResult StartTunnelLocked(const char* reason,
                                      const std::optional<urnet::ConnectLocation>& destination,
                                      ctl::Prompt prompt = ctl::Prompt::Never);
  // The json of the destination a start sends (StartTunnelRequest::
  // connect_location_json): `target`, or best available, stamped with the
  // excluded exit locations as the connect view controller stamps its connect
  // (session_destination::ForSelection). Requires mutex_.
  std::string StartDestinationJsonLocked(const std::optional<urnet::ConnectLocation>& target);
  // ---- the two doors onto a tunnel that is ALREADY UP ----------------------
  // Door 1. Loads the remembered session (metadata from disk, the mTLS client
  // key and the pinned cert from the Secret Service) and, when it still
  // describes the tunnel the daemon reports, re-adopts it with attach_tunnel
  // instead of building a new one.
  //
  // nullopt means THE DOOR DID NOT OPEN — no record, an unreadable one, a
  // locked keyring, a record for a session that is not the live one, or a
  // daemon that refused the attach — and StartTunnelLocked must fall back to a
  // fresh start_tunnel, which is always available and is why none of those
  // failures can leave the user unable to connect. A value means the door was
  // taken and is the whole result of the start. Requires mutex_.
  std::optional<TunnelStartResult> TryAttachRememberedSessionLocked(
      const std::string& clientJwt, const ctl::StatusReply& status, ctl::Prompt prompt);
  // The DeviceRemote half, shared by BOTH doors: the 12025 reservation, the
  // pinned construction, the listeners and the bind watchdog. On failure it has
  // already torn down every partial resource and stopped the daemon-side
  // tunnel. `rememberOnSync` arms the session to be written to the store on the
  // first proof it works (false on the attach door, whose record is already
  // stored). Requires mutex_.
  TunnelStartResult BindRemoteDeviceLocked(const std::string& clientJwt,
                                           const RpcSessionRecord& session,
                                           bool rememberOnSync);
  // Commits the armed session once the pinned DeviceRemote reports
  // remote_connected. Best-effort by design — see the definition. Requires
  // mutex_.
  void RememberSyncedSessionLocked();
  // Tear down the device/tunnel/view-controllers without touching the stored
  // auth (Logout clears auth too; the guest upgrade only swaps the device).
  void TeardownDeviceLocked();
  // After a teardown that leaves the person signed in (a stale device, a bind
  // that failed, the bind watchdog): put the stored user jwt back on the api,
  // as Initialize does. Binding a DeviceRemote replaces the api's user jwt
  // with the device's client jwt, and closing it (the SDK's
  // Api.closeDeviceOwner) clears that and leaves none, so without this every
  // client-class call (referral code, preferences, the subscription balance)
  // goes out unauthorized until the next device binds. Requires mutex_.
  void RestoreApiAuthorizationLocked();
  // the device persists the override, else local state does; false when
  // there is neither
  bool AddBlockActionOverrideLocked(const urnet::BlockActionOverride& override_);
  void SetupWalletCallbacks();
  // Whether `flow` is still the newest wallet flow (walletFlows_); logs the drop
  // when it is not. Takes mutex_.
  bool WalletFlowIsCurrent(uint64_t flow);
  // POST /auth/wallet-challenge on api_, which sends the signed-in network's
  // credential when there is one. `purpose` is empty for a sign-in or a network
  // creation, and bittensor::kPurposeAdd for a wallet being added
  // (bridge::ChallengePurpose).
  void RequestWalletChallenge(
      const std::string& blockchain, const std::string& walletAddress,
      const std::string& purpose,
      std::function<void(std::optional<std::string> message, std::string error)> done);
  void FailWalletOperation(const std::string& error);
  // A Google or Apple return refused for the sso sign-in in flight: its screen
  // gets the refusal as an sso one, with the server's words (`refusalText`,
  // "" for none) and the raw `error` for the log. Takes mutex_.
  void FailSsoSignIn(const std::string& error, const std::string& refusalText);
  // One Bittensor proof: a new SDK session for `walletId` and `purpose`, its
  // challenge (bound to `expectedAddress` when set), then -- on the main loop,
  // while `flow` is still the newest -- `prepare(message)` (false aborts; it
  // answers the flow itself) and the bridge tab. Failures before that answer the
  // waiting flow (FailWalletOperation), or `fail` when given -- which also hears a
  // superseded flow (the create-network flow, whose slot is set by `prepare`).
  // A consent (SignBittensorConsent) brings its challenge, the
  // SnNetworkConsentChallenge result, instead of /auth/wallet-challenge, and so
  // does a spot's key approval (SignFleetAuthorization), signed by
  // `expectedAddress`.
  void StartBittensorSession(
      const std::string& walletId, const std::string& purpose, const std::string& expectedAddress,
      uint64_t flow, std::function<bool(const std::string& message)> prepare,
      std::function<void(const std::string& error)> fail = nullptr,
      std::optional<urnet::SnNetworkConsentChallengeResult> consent = std::nullopt,
      std::optional<std::string> fleetMessage = std::nullopt);
  void FinishCreateNetworkWithWallet(const std::string& signature);
  // blockchain: "solana" (ed25519, base64 signature) | urnet::TAO (sr25519, hex)
  void AuthLoginWithWallet(const std::string& address, const std::string& signature,
                           const std::string& message, const std::string& blockchain);
  void SubscribeStats();   // caller holds mutex_; opens presentation controllers
  void SubscribeDrawer();  // caller holds mutex_; opens presentation controllers
  // Runs the wanted search on the open locations view controller when it
  // moved or the last answer failed. Requires mutex_.
  void RunWantedLocationFilterLocked();
  void ClosePresentationLocked();
  // The provider status controller's two halves (P008). The open is a no-op
  // with no device, with one already open or with the mode never, and starts
  // the controller when polling; the close drops its listener first, then
  // hands it back with the typed close. Both require mutex_.
  void OpenProviderStatusLocked(const std::string& provideControlMode);
  void CloseProviderStatusLocked();
  // The DNS sheet's lookups controller. The open is a no-op unless the sheet
  // shows and the block action controller, whose window the lookups share, is
  // open; the close drops its listener first. Both require mutex_.
  void OpenDnsLookupsLocked();
  void CloseDnsLookupsLocked();
  // The Hotspot proxy sheet's controller. The open is a no-op unless the sheet
  // shows and the presentation is open with a device, and starts it; the close
  // drops its listener first. Both require mutex_.
  void OpenHotspotProxyDevicesLocked();
  void CloseHotspotProxyDevicesLocked();
  // Runs `action` on the sheet's controller on the command queue, holding
  // mutex_; dropped with none. `what` names it in the log, never its device.
  void RunHotspotProxyDevicesAction(const char* what,
                                    std::function<void(const urnet::ProxyViewController&)> action);
  // Tells the open controller what SetDnsLookupsAtTop was last told. Requires
  // mutex_.
  void ReportDnsLookupsAtTopLocked();
  // The bound device's extender role, nullopt when the read throws. Requires
  // mutex_ and a device.
  std::optional<urnet::ExtenderProvideStatus> DeviceExtenderProvideStatusLocked();
  // What the connect page's Extender switch reads and writes now
  // (provide::ExtenderSwitchSourceFor). Requires mutex_.
  provide::ExtenderSwitchSource ExtenderSwitchSourceLocked() const;
  // What the lag.dev speed tests switch reads and writes now
  // (provide::MeasurementsSwitchSourceFor). Requires mutex_.
  provide::ExtenderSwitchSource MeasurementsSwitchSourceLocked() const;
  // What the router port mapping switch reads and writes now
  // (provide::PortMappingSwitchSourceFor). Requires mutex_.
  provide::ExtenderSwitchSource PortMappingSwitchSourceLocked() const;
  void EmitDrawerEvent(DrawerEvent event);
  LiveStats ReadStats();  // read the current snapshot from the SDK getters
  void PublishStats();    // ReadStats() -> onStats_
  // Re-reads EVERY field from the live SDK getters. Takes no lock (same
  // contract as ReadStats): it is called from SDK listener threads, from the
  // GTK loop, and with mutex_ already held, both by the locked paths that
  // change the session (StartTunnelLocked, Connect, Disconnect, the teardowns)
  // and by the listeners a connect write tells inline on the GTK thread (the
  // connect view controller's status, snapshot and grid, a DeviceRemote's
  // location). The degrade hold is the sdk's (the controller's snapshot),
  // whose listener brings the reading taken when a running hold ends.
  ConnectReading ReadConnectReading();
  ConnectReading ReadConnectFacts();
  void PublishConnectReading();  // ReadConnectReading() -> onReading_

  // ---- kill switch internals ------------------------------------------------
  // Requires mutex_. The soft legs, in the parity order: LocalState FIRST
  // (persistent truth), then the device.
  void ApplyRouteLocalLocked(bool routeLocal);
  // Requires mutex_. !routeLocal, device-preferred, LocalState fallback.
  bool KillSwitchRequestedLocked();
  struct KillSwitchRequest {
    bool apply = false;  // false = read-back only
    bool wanted = false;
    KillSwitchDone done;
  };
  void EnqueueKillSwitch(KillSwitchRequest request);
  void RunKillSwitchRequest(KillSwitchRequest request);  // ON THE WORKER
  void KillSwitchWorkerMain();
  void StopKillSwitchWorker();  // destructor: drain + join

  // ---- device rpc mTLS ------------------------------------------------------
  // The construction + setRpcServer pair lives INSIDE StartTunnel's existing
  // try on purpose (a throw from malformed material must land in the catch
  // that already tears down and stops the daemon-side tunnel), so there is no
  // separate Pin* helper. These three bound the case nothing throws for.
  void ArmRpcBindWatchdogLocked();     // requires mutex_
  void CancelRpcBindWatchdogLocked();  // requires mutex_; also bumps the epoch
  void OnRpcBindDeadline();            // MAIN LOOP; epoch-guarded

  // THE UNPINNED DIAL WINDOW, AND WHY THERE IS A SOCKET IN THIS CLASS.
  //
  // urnet::newDeviceRemoteWithDefaults is the ONLY DeviceRemote constructor
  // the shipped binding exposes (urnetwork_sdk.hpp:19882 — and the .so exports
  // exactly one such symbol, urnet_new_device_remote_with_defaults). It builds
  // its dialer with EMPTY clientPem/serverCertPem against the SDK's built-in
  // ctl::kDeviceRpcPort address (sdk/device_rpc.go:290 over
  // deviceRpcDefaultAddress, :117) and starts the dial goroutine before it
  // returns (:487). setRpcServer cannot run first — there is no object yet —
  // and when it does run it blocks on the state lock the constructor left held
  // for InitialLockTimeout (1 s, :134). So the plain-ws dial is not a race: it
  // ALWAYS happens, two or three times, on every DeviceRemote we build.
  //
  // We cannot make the first dial pinned. We CAN make sure it has nowhere to
  // land: bind 127.0.0.1:<kDeviceRpcPort> ourselves and never listen() on it,
  // which reserves the address against every other process and makes each
  // connect() to it fail immediately with ECONNREFUSED. Holding it FAILS the
  // start when it cannot be taken, because the alternative is handing the
  // occupant this device's rpc session — and, once synced, the account bearer
  // token, since the DeviceRemote proxies the Api's authenticated HTTP over
  // that same connection (sdk/device_rpc.go:437-438).
  //
  // NOT listen()ing is deliberate: a listening socket we never accept() from
  // parks the dial in the accept queue until RpcConnectTimeout (30 s), and
  // that dial holds the lock setRpcServer needs — a 30-second freeze of the
  // GTK main loop instead of an instant refusal.
  //
  // Requires mutex_. Idempotent; once taken the reservation is held for the
  // life of the process (each new DeviceRemote reopens the same window).
  bool HoldDeviceRpcDefaultPortLocked(std::string* error);
  void ReleaseDeviceRpcDefaultPort();

  // The private extender's save itself (SetPrivateExtender): false when it
  // could not run. Requires mutex_.
  bool SetPrivateExtenderLocked(const std::string& ip, const std::string& secret);
  // The extender role's switches' writes, to each switch's taker (the device,
  // or the daemon with none). Each requires mutex_.
  void SetProvideExtenderLocked(bool on);
  void SetMeasurementsEnabledLocked(bool on);
  void SetProvideExtenderPortMappingLocked(bool on);
  // An edit of the overrides as the main loop answers them now, kept as its
  // answer until the queued write applies (the editors' writes). Main loop.
  void EditBlockActionOverrides(const std::function<void(urnet::BlockActionOverrideList&)>& edit);
  // The editors' settings, read and written with mutex_ held (the public
  // accessors and the compare-and-set writes share them).
  std::optional<urnet::DnsResolverSettings> GetDnsResolverSettingsLocked();
  // Returns what the device took (it refuses a selection it cannot apply
  // without a word), or with no device what the mirror took.
  std::optional<urnet::DnsResolverSettings> SetDnsResolverSettingsLocked(
      const urnet::DnsResolverSettings& settings);
  // The GUI's mirror of the dns settings meets the daemon's at a sync of the
  // pinned pair (DnsMirror.hpp), and the mark of this network space's mirror.
  void ReconcileDnsMirrorLocked();
  std::string DnsMirrorMarkKeyLocked();
  bool DnsMirrorMarkedLocked();
  void SetDnsMirrorMarkedLocked(bool marked);
  std::optional<urnet::TransportSettings> GetTransportSettingsLocked();
  void SetTransportSettingsLocked(const urnet::TransportSettings& settings);
  std::optional<urnet::TransportSettings> GetProviderTransportSettingsLocked();
  void SetProviderTransportSettingsLocked(const urnet::TransportSettings& settings);

  // ---- main-loop reads (MainRead.hpp) ----
  // A read made on the main loop answers without waiting on mutex_ while a
  // command may hold it across its rpc (main_read::SourceFor), with the last
  // value it gave under `key`; off the main loop it reads under mutex_ as
  // before. Every public getter that takes mutex_ goes through it.
  template <typename T>
  T ReadOnMain(const char* key, const std::function<T()>& readLocked);
  // Keeps `value` as the main loop's answer for `key` until the next read
  // under mutex_: an edit written or queued from the main loop, so a read
  // before it applies says what it writes. Main loop.
  template <typename T>
  void KeepOnMain(const char* key, T value);
  // The thread running the GTK main loop (the default context's owner).
  static bool OnMainLoop();
  // The values the main loop's reads last gave, by key. Main loop only.
  main_read::Snapshots mainReads_;
  // The stored client jwt is non-empty: what IsLoggedIn reads besides
  // signedOut_, without mutex_ (set where the jwt is stored or switched).
  std::atomic<bool> hasClientJwt_{false};

  // ---- the stored sign-in (ParseByJwt, StoredByJwt) ----
  // The auth/session and stored-sign-in regression fixtures copy this block.
  //
  // The sdk's LocalState reads the stored sign-in from disk under its auth
  // lock, which every write holds through its sync to disk: a sign-in, a jwt
  // refresh, a network token renewal, a sign-out's wipe (factury crash/ios
  // ROOT-CAUSES I2; apple 2ff20d93). So the main loop never reads it: it
  // answers what a read off the main loop last published for the sign-in now
  // (signInEpoch_), and asks for another read, which the next call answers.
  //
  // A read runs where the stored sign-in changes, before anything is told of
  // the change: the launch (Initialize, before any window), a sign-in's two
  // writes, a sign-out's wipe (LogoutNow), a space's LocalState replaced, the
  // device's jwt refresh and the Api's account sign-in required (both on the
  // reader thread, then told). Each read takes its revision when it is asked
  // for and publishes only while no newer one has, so a read asked before a
  // sign-out or of a replaced space never shows; and from a sign-out
  // (HoldStoredSignIn) until its wipe was read, none but that read publishes.
  struct StoredSignIn {
    // a read, or a sign-out (none), decided it; false while nothing has for
    // the sign-in now
    bool known = false;
    std::string byJwt;        // LocalState.getByJwt: the network's sign-in token
    std::string byClientJwt;  // LocalState.getByClientJwt: this device's client token
    std::string instanceId;   // LocalState.getInstanceId
    // LocalState.parseByJwt, and the client's where byJwt isn't stored
    std::optional<urnet::ByJwt> claims;
  };
  // One read of the stored sign-in from `localState`, waiting on its auth lock
  // and the disk: one snapshot of the envelope, its claims parsed from it. A
  // read that fails answers none, as each getter did (logged).
  static StoredSignIn ReadStoredSignIn(const urnet::LocalState& localState);
  // A read asked for: its revision, the sign-in it is for, and the LocalState
  // it reads.
  struct StoredSignInAsk {
    uint64_t revision = 0;
    uint64_t epoch = 0;
    std::shared_ptr<urnet::LocalState> localState;
  };
  // Requires storedSignInMutex_.
  StoredSignInAsk AskStoredSignInLocked();
  // Publishes what `ask` read, unless a newer read has, or a sign-out holds
  // the value and this is not its wipe's read (`wipe`, which ends the hold).
  // Takes storedSignInMutex_.
  void PublishStoredSignIn(const StoredSignInAsk& ask, StoredSignIn read, bool wipe);
  // Reads the stored sign-in on this thread, publishes it and returns it.
  // Off the main loop, but for the launch's read (Initialize).
  StoredSignIn ReadStoredSignInNow(bool wipe = false);
  // Reads it on storedSignInReader_, publishes it, and then runs `then` there:
  // a listener's tell finds the read published.
  void ReadStoredSignInOffMain(std::function<void()> then = nullptr);
  // The main loop's answer: the stored sign-in published for the sign-in
  // now, else none. Asks for another read unless one is asked or a sign-out
  // holds the value. Main loop.
  StoredSignIn PublishedStoredSignIn();
  // The stored sign-in for code under mutex_: on the main loop the published
  // one (PublishedStoredSignIn), never a read; off it a read now.
  StoredSignIn StoredSignInLocked();
  // localState_ was replaced: the reads go to the new one, and a read of the
  // old one asked for before never publishes. Requires mutex_.
  void AdoptStoredSignInLocalStateLocked();
  // A sign-out began (Logout): the sign-in now has no stored sign-in until
  // the wipe's read publishes. Main loop.
  void HoldStoredSignIn();
  // A sign-out's tail ended (its apply): a hold its wipe's read did not end
  // (the tail threw) ends, and the next read decides. Main loop.
  void EndStoredSignInHold();
  // Leaf lock: held only to copy or swap the values below, never across a
  // call out.
  std::mutex storedSignInMutex_;
  // a handle of its own on localState_'s LocalState, for the reads and the
  // low-data warning's decisions off mutex_
  std::shared_ptr<urnet::LocalState> storedSignInLocalState_;  // guarded
  StoredSignIn storedSignIn_;               // guarded: the read published
  uint64_t storedSignInEpoch_ = 0;          // guarded: the sign-in it was read for
  uint64_t storedSignInRevision_ = 0;       // guarded: the newest read asked for
  uint64_t storedSignInShownRevision_ = 0;  // guarded: the read published
  bool storedSignInHeld_ = false;           // guarded: a sign-out's wipe not read yet
  bool storedSignInRefreshAsked_ = false;   // guarded: the main loop's ask not landed
  // The reads the main loop and the listeners ask for. Stopped in ~SdkHost:
  // its jobs hold `this`.
  OrderedWorker storedSignInReader_;

  // ---- the low-data warning (DecideLowDataWarning) ----
  // The two decisions over `localState`, on lowDataDecider_ only: each waits
  // on the sdk's auth lock. One that throws decides none (logged).
  static std::optional<urnet::LowDataWarning> LowDataWarningForBalance(
      const urnet::LocalState& localState, const urnet::SubscriptionBalanceResult& result);
  static bool LowDataWarningEndedForBalance(const urnet::LocalState& localState,
                                            const urnet::SubscriptionBalanceResult& result);
  // DecideLowDataWarning's worker: every balance asked is decided, one at a
  // time, in the order asked. Stopped in ~SdkHost: its jobs hold `this`.
  OrderedWorker lowDataDecider_;

  // A command for the queue: `work` on the worker, then the reading it takes
  // there (see SetCommandsSettledHandler), then `apply` on the main loop.
  // False, with nothing queued, for a connect while a sign-out runs. Main loop.
  bool RunCommand(ConnectCommandQueue::Kind kind, std::function<void()> work,
                  std::function<void()> apply = nullptr);
  // A hold this app placed for its start gate (HoldForStartGate) that no start
  // has taken over yet, as far as this app knows: what a release is sent for.
  // The service keeps the authoritative record; a release it no longer holds
  // is a no-op there. Requires mutex_.
  bool startGateHeld_ = false;
  // Sends the release when startGateHeld_. Requires mutex_, on the worker.
  void ReleaseStartGateHoldLocked(const char* why);
  // The commands' bodies, on the queue's worker. Each takes mutex_ itself.
  void ConnectBestAvailableNow();
  void ConnectNow(const std::optional<urnet::ConnectLocation>& location);
  void DisconnectNow();
  // Removes the rpc bind watchdog's source unless it fired. Requires mutex_.
  void RemoveRpcBindWatchLocked();
  // The id of the watchdog source that fired last (it removed itself).
  std::atomic<unsigned int> rpcBindFiredId_{0};
  // Logout's device, daemon and credential teardown, on the worker.
  void LogoutNow();
  // The server half of a sign-out, and of a sign-in abandoned after the server
  // created its client, while api_ still holds the network credential. The
  // server does not deactivate a client when its session is revoked, so a
  // client left behind counts toward the network's active top-level clients
  // until the idle reap. The Locked ones require mutex_, on the worker.
  void ServerSignOutLocked();
  void RemoveAbandonedClientLocked(const std::optional<std::string>& clientId);
  // Records a client a sign-in abandoned on the main loop, which never takes
  // mutex_, for the next sign-out tail to remove.
  void NoteAbandonedClient(const std::optional<std::string>& clientId);
  // The worker. Stopped first in ~SdkHost: the work it runs holds `this`.
  ConnectCommandQueue commands_;
  // ShutdownOffMainLoop's thread, joined in ~SdkHost before the queue stops.
  std::thread shutdownWorker_;
  // EndSidecar's thread, joined there too.
  std::thread sidecarEnder_;
  std::function<void(ConnectReading)> onCommandsSettled_;
  std::function<void(ConnectReading)> onTapSettled_;
  // The reading the last command's worker took, and the sign-in it was taken
  // in. Main loop.
  ConnectReading lastCommandReading_;
  uint64_t lastCommandReadingEpoch_ = 0;
  // Advanced by each sign-out (Logout), so a reading taken before one is
  // never handed on as the next account's.
  std::atomic<uint64_t> signInEpoch_{0};
  // The open sign-in for the account's pages, 0 for none (BeginAccountSignIn).
  std::atomic<uint64_t> accountSignIn_{0};
  uint64_t accountSignIns_ = 0;  // main loop
  // Only fast in-memory auth publication belongs under this lock. Logout
  // takes it on GTK's loop, so SDK calls, storage and callbacks stay outside.
  std::mutex authStateMutex_;
  bool authAttemptSinceLogout_ = false;  // guarded by authStateMutex_
  // Clients NoteAbandonedClient recorded, the newest kept. Guarded by
  // authStateMutex_; taken after mutex_ (FinishNetworkClientRegistration's order).
  std::vector<std::string> abandonedClientIds_;

  std::mutex mutex_;
  // the tray menu's network controller, its listener and the Api handle it
  // was opened on; never waited on with mutex_ held, and taken after mutex_
  // where both are held (NetworkMenuOpened's controller opening, the server
  // switch). The handler first, so the listener that calls it is gone before
  // it is
  std::function<void()> onNetworkMenuChanged_;
  std::mutex networkMenuMutex_;
  std::optional<urnet::NetworkMenuViewController> networkMenuVc_;
  std::optional<urnet::Sub> networkMenuSub_;
  uint64_t networkMenuApi_ = 0;
  void CloseNetworkMenu();
  std::string initializeError_;  // InitializeError(); the main thread's alone
  std::optional<urnet::NetworkSpaceManager> spaceManager_;
  std::optional<urnet::NetworkSpace> networkSpace_;
  std::optional<urnet::Api> api_;
  // Closes the menu's controller and tells the tray the session it may show.
  // Main loop.
  void ResetTrayNetworkMenu(std::optional<uint64_t> epoch);
  // Opens the controller on the current Api if there is none and says the menu
  // opened, never waiting on mutex_ (NetworkMenuOpened). Main loop.
  void OpenNetworkMenuController();
  const tray_network_menu::Settings trayMenuSettings_ = tray_network_menu::DefaultSettings();
  std::function<void(std::optional<uint64_t>)> networkMenuSession_;
  std::optional<uint64_t> trayMenuEpoch_;
  // the menu is open, NetworkMenuOpened to NetworkMenuClosed; main loop
  bool networkMenuOpen_ = false;
  unsigned int trayMenuStartRetry_ = 0;
  std::unique_ptr<ClientEventQueue> events_;
  // Reengage(): the current space's rules, made by RenewReengageLocked, which
  // requires mutex_ (it reads networkSpace_). Declared after events_, so they
  // go before the queue they record on.
  void RenewReengageLocked();
  std::mutex reengageMutex_;
  std::shared_ptr<urnet::ReengageInApp> reengage_;  // guarded by reengageMutex_
  // StartGate(): the current space's gate, taken by RenewStartGateLocked,
  // which requires mutex_ (it reads networkSpace_)
  void RenewStartGateLocked();
  std::mutex startGateMutex_;
  std::shared_ptr<urnet::ConnectStartGate> startGate_;  // guarded by startGateMutex_
  // OpenSignInMethods(): a handle of its own on the current space, taken by
  // RenewSignInSpaceLocked, which requires mutex_ (it reads networkSpace_)
  void RenewSignInSpaceLocked();
  std::mutex signInSpaceMutex_;
  std::shared_ptr<urnet::NetworkSpace> signInSpace_;  // guarded by signInSpaceMutex_
  // After api_, so it closes its controller before the Api goes (~SdkHost).
  std::unique_ptr<CryptoInvoiceHost> cryptoInvoice_;
  // The storage root Initialize was given, and the host of the network space
  // bound now (Initialize, ApplyNetworkServer). Both written and read on the
  // main loop only, so CryptoInvoiceStorageDir never waits on mutex_.
  std::string storageRoot_;
  std::string activeSpaceHost_;
  std::function<void(const std::string& url)> onOnboardingLink_;
  std::function<void(const std::string& url)> onTop200Link_;
  std::function<void(const std::string& url)> onCloudLink_;
  std::unique_ptr<team_sign_in::TeamSignIn> teamSignIn_;
  bool signedInToTeam_ = false;
  std::function<void(urnet::TeamRepairViewController)> onTeamRepair_;
  bool productUpdatesOptOut_ = false;  // the next create's product_updates
  // the sign-up pages' opt-out onto a create's args (absent = opted in)
  void ApplySignupPreferences(urnet::NetworkCreateArgs& args) const;
  // POST /network/auth-client with the device's time zone (IANA) and locale
  // (BCP 47) on the args: the campaign engine schedules its emails in the
  // user's local time. Sent as extra json fields until the C ABI's
  // AuthNetworkClientArgs carries them.
  void AuthNetworkClientWithLocale(const urnet::AuthNetworkClientArgs& args,
                                   urnet::AuthNetworkClientCallback callback);
  std::optional<urnet::AsyncLocalState> asyncLocalState_;
  std::optional<urnet::LocalState> localState_;
  // The remote face of the daemon's DeviceLocal. Exists only while a tunnel
  // session was successfully started; every accessor below falls back to
  // LocalState without it, exactly as before the split.
  std::optional<urnet::DeviceRemote> device_;
  std::optional<urnet::ConnectViewController> connectVc_;
  std::optional<urnet::ContractViewController> contractVc_;  // live throughput feed
  // single-feed per-peer per-contract rows for this device's own (client) traffic;
  // the VC owns the display ordering + scrolled-away freeze + "N new" pending count
  // (a provider sheet would open a second, provider-feed VC -- none exists yet)
  std::optional<urnet::ContractDetailsViewController> clientContractDetailsVc_;
  std::optional<urnet::BlockActionViewController> blockActionVc_;  // block actions/stats feed
  // the DNS sheet's recent lookups, open while the sheet shows; the listener
  // is held apart from presentationSubs_ so a hide can drop it alone
  std::optional<urnet::DnsLookupViewController> dnsLookupVc_;
  std::optional<urnet::Sub> dnsLookupsSub_;
  bool dnsLookupsShown_ = false;  // the DNS sheet is on screen (guarded by mutex_)
  // whether the sheet's list is at its top, written on the main loop without
  // mutex_, and whether telling the controller waits for the queue to settle
  std::atomic<bool> dnsLookupsAtTop_{true};
  std::atomic<bool> dnsLookupsAtTopOwed_{false};
  // the Hotspot proxy sheet's devices, open while the sheet shows; the
  // listener is held apart from presentationSubs_ so a hide can drop it alone
  std::optional<urnet::ProxyViewController> proxyVc_;
  std::optional<urnet::Sub> proxyDevicesSub_;
  bool proxyDevicesShown_ = false;  // the sheet is on screen (guarded by mutex_)
  // the sign-up form's name check listener (SetCreateNetworkNameListener),
  // copied out under its own lock by the sdk thread that calls it. Declared
  // before the Sub below, so the Sub is destroyed first.
  std::mutex networkNameListenerMutex_;
  std::function<void()> networkNameChanged_;
  // guards networkNameVc_ and networkNameSub_: the form calls the check on the
  // main loop, which should not wait on mutex_. Taken after mutex_, never
  // before.
  std::mutex networkNameVcMutex_;
  // sign-up network-name availability (SDK shared view controller)
  std::optional<urnet::NetworkNameValidationViewController> networkNameVc_;
  // its listener, which calls the form's (networkNameChanged_)
  std::optional<urnet::Sub> networkNameSub_;
  // The sign-up name check over the api in use now (api_), with the form's
  // listener; it closes the last one. Caller holds mutex_.
  void OpenNetworkNameVcLocked();
  // the crashes kept on this device; set once, by Initialize
  std::optional<urnet::CrashReportStore> crashReports_;
  // the window's handler (StartCrashReports), copied out under its own lock by
  // the sdk thread that calls it. Declared before the Sub below, so the Sub is
  // destroyed first.
  std::mutex crashReportsChangedMutex_;
  std::function<void()> crashReportsChanged_;
  // guards crashReportVc_ and crashReportSub_: the window reads and answers on
  // the main loop, which should not wait on mutex_. Taken after mutex_, never
  // before.
  std::mutex crashReportVcMutex_;
  std::optional<urnet::CrashReportViewController> crashReportVc_;
  std::optional<urnet::Sub> crashReportSub_;
  // Takes the crashes a former run left in the log directory. It throws
  // nothing: the app starts without them.
  void TakeCrashReports(const std::string& storageDir, const std::string& logDir);
  // Tells the window to read again. Any thread.
  void CrashReportsChanged();
  // The controller over the api in use now (api_), once the window started it;
  // it closes the last one. Caller holds mutex_.
  void OpenCrashReportVcLocked();
  void CloseCrashReportVc();
  std::optional<urnet::LocationsViewController> locationsVc_;  // provider chooser feed
  std::optional<urnet::PeerViewController> peerVc_;  // connected provide-enabled peers
  // post quantum identity feed: own identity key hash + verified provider identities
  std::optional<urnet::PostQuantumIdentityViewController> pqiVc_;
  // the provider globe's selection + scroll wheel, shared across every app.
  // A shared_ptr under providerLocationsMutex_, a leaf held only to copy or
  // swap it: the sheet calls it on the main loop, which must not wait on
  // mutex_, and the command worker removes through it. Set and reset with
  // mutex_ held too, so the code under mutex_ reads it as it is; every other
  // reader takes a reference through ProviderLocationsController(), which
  // keeps the C handle registered for its call while a teardown drops ours.
  std::shared_ptr<urnet::ProviderLocationsViewController> providerLocationsVc_;
  std::mutex providerLocationsMutex_;
  // A reference to providerLocationsVc_, null with no presentation.
  std::shared_ptr<urnet::ProviderLocationsViewController> ProviderLocationsController();
  // extender settings, share and import (the SDK owns the payload format)
  // A shared_ptr under extenderMutex_, a leaf held only to copy or swap it, as
  // the provider-locations controller's: the share's build and decode reach it
  // on the main loop, which must not wait on mutex_. Set and reset with
  // mutex_ held too, so the code under mutex_ reads it as it is.
  std::shared_ptr<urnet::ExtenderViewController> extenderVc_;
  std::mutex extenderMutex_;
  // The Top 200 claim that takes the device as it comes and goes, null with none
  // open (OpenFleetClaim). The leaf lock is held only to copy or swap it.
  std::shared_ptr<urnet::SnFleetClaimViewController> fleetClaim_;
  std::mutex fleetClaimMutex_;
  std::vector<std::shared_ptr<void>> closed_;  // KeepClosed; main loop only
  std::shared_ptr<urnet::SnFleetClaimViewController> FleetClaim();
  // A reference to extenderVc_, null with no presentation.
  std::shared_ptr<urnet::ExtenderViewController> ExtenderController();
  // this device's provider status (P008), open with the presentation while the
  // provide control mode is not never. Its listener is held apart from
  // presentationSubs_ so a mode change to never can drop it before the close.
  std::optional<urnet::ProviderStatusViewController> providerStatusVc_;
  std::optional<urnet::Sub> providerStatusSub_;
  bool providerStatusPolling_ = false;  // the Earnings destination is on screen
  bool providerExtenderPolling_ = false;  // the connect destination is on screen
  // control channel to urnetworkd (tunnel lifecycle + location override)
  ControlClient control_;
  std::string lastTunnelError_;
  // The network-provide-key bit, cached off addProvideSecretKeysListener:
  // DeviceRemote has no getProvideSecretKeys getter (it is DeviceLocal-only),
  // so like the Windows GUI the listener feeds this atomic and ReadStats
  // reads it.
  std::atomic<bool> provideHasNetworkKey_{false};
  // ---- the provider-only device (ReconcileProvider) -------------------------
  // Requires mutex_. settingsChanged: the provider policy was just edited,
  // which only a new device picks up. polled: a status the caller has just
  // read, used in place of a read here while no device is bound.
  void ReconcileProviderLocked(const char* reason, bool userInitiated, bool settingsChanged,
                               const ctl::StatusReply* polled = nullptr);
  // After a saved network space value (DoH servers, VLESS, the private
  // extender, the server): the reconcile with settingsChanged, posted to the
  // main loop. Takes no lock, so callers may hold mutex_.
  void ReconcileProviderAfterSpaceChange(const char* reason);
  // Caches what the daemon's status says about the provider-only device and
  // republishes the stats when it changed. Requires mutex_.
  void NoteDaemonProviderLocked(const ctl::StatusReply& status);
  provide::ProviderStepBackoff providerBackoff_;  // guarded by mutex_
  // A status has been read since launch, so "nothing runs" is known rather
  // than assumed (guarded by mutex_).
  bool providerStateKnown_ = false;
  // Set by Shutdown: a reconcile already queued (a posted Disconnect follow-up,
  // a poll in the same dispatch) must not start a provider the quit just
  // stopped (guarded by mutex_).
  bool providerReconcileClosed_ = false;

  // ---- the sign-out the daemon is owed (SignOut.hpp) -------------------------
  // Set by Logout and cleared when a sign-in stores its credential or a space
  // with one is chosen: until the asynchronous local logout lands, the stored
  // jwt still names the account that left, so IsLoggedIn, the reconcile and the
  // start read this first. Atomic: the sign-in's commit lands on the sdk's
  // thread.
  std::atomic<bool> signedOut_{false};
  // set once, by Initialize on the main loop before any window
  std::shared_ptr<const urnet::SidecarDesktopHost> desktop_;
  // The daemon as a delivery sees it: the session ensured, the status read for
  // this uid, and stop_tunnel. Requires mutex_.
  signout::Daemon SignOutDaemonLocked();
  // Deliver an owed sign-out ahead of a reconcile or a start, paced by
  // signOutBackoff_ unless a person asked (userInitiated). Requires mutex_.
  void SettleSignOutLocked(const char* reason, bool userInitiated);
  // The marker file (SignOutOwedPath in SdkHost.cpp).
  static signout::Marker SignOutMarker();
  // Loaded by Initialize (guarded by mutex_).
  signout::Obligation signOut_{SignOutMarker()};
  provide::ProviderStepBackoff signOutBackoff_;  // guarded by mutex_
  // What ReadStats shows with no DeviceRemote: the provider-only device's
  // running bit, live tier, network-key bit and client count as `status` last
  // said, the count -1 while not said. Atomic for the same reason
  // provideHasNetworkKey_ is.
  std::atomic<bool> daemonProviderRunning_{false};
  std::atomic<int64_t> daemonProviderMode_{0};
  std::atomic<bool> daemonProviderNetworkKey_{false};
  std::atomic<int64_t> daemonProviderClientCount_{-1};
  // The provider-list search FilterLocations last asked for. Under its own
  // mutex: written per keystroke on the main loop. locationsFilterOwed_: a run
  // waits for the command queue to settle.
  std::mutex locationsQueryMutex_;
  std::string wantedLocationQuery_;
  std::atomic<bool> locationsFilterOwed_{false};
  // The provider-only device's connected, providing network peers as that
  // status last listed them (ConnectablePeers); nullopt while it lists none, a
  // daemon predating the list included. What ConnectedProvidePeers answers
  // with no session. Guarded by mutex_.
  std::optional<urnet::NetworkPeerList> daemonProviderPeers_;
  // The network country last applied to this process (FollowDaemonNetworkCountry).
  // Main loop only.
  std::string followedNetworkCountry_;
  // The daemon's id of the log upload this process waits on
  // (RequestLogUpload), 0 for none. Main loop only, like the calls that read
  // and write it: the ask's answer sets it there.
  int64_t pendingLogUploadId_ = 0;
  // RequestLogUpload's ask, one at a time off the main loop; ~SdkHost joins
  // it.
  logupload::GuiAsk logUploadAsk_;
  // The Reset extenders owed to urnetworkd (FollowDaemonExtenderReset). Main
  // loop only: a press's answer is noted from the main loop, where the health
  // poll takes it. Never persisted, so a GUI that quits drops it.
  OwedExtenderReset owedExtenderReset_;
  // ---- the provider-only device's statistics (provider_stats) ---------------
  // What the daemon's view controllers on the provider-only device last said,
  // in the SDK's types. The provider statistics accessors, ProviderStatusNow,
  // ExtenderThroughputPoints and ProviderExtenderProvideStatus read it while no
  // DeviceRemote is bound, so the Earnings page's plots, its "no traffic yet"
  // line, the provider status and the extender row describe the device that is
  // providing, and the connect page's Extender switch reads it while the daemon
  // takes its write. Fetched at once and then about once a second while the
  // Earnings or the connect destination is on screen and the daemon's status
  // says that device runs.
  struct DaemonProviderStats {
    bool hasProviderStats = false;
    std::optional<urnet::ThroughputPointList> providerPoints;
    std::optional<urnet::TransportDistribution> providerDistribution;
    ProviderStatusSnapshot status;
    // the status part as it arrived, so an unchanged poll emits nothing
    std::string statusJson;
    // the device's extender role and the series of what it relayed; nullopt
    // from a daemon that predates them
    std::optional<urnet::ExtenderProvideStatus> extenderProvideStatus;
    std::optional<urnet::ThroughputPointList> extenderPoints;
    // the role's part as it arrived, for the same reason as statusJson
    std::string extenderProvideStatusJson;
    // the provider extender setting beside the role, the connect page's
    // switch, and that the daemon takes its write; false from a daemon that
    // predates them, which keeps that switch hidden
    bool provideExtender = false;
    bool provideExtenderWritable = false;
    // the lag.dev measurements setting beside them, the speed tests switch, and
    // that the daemon takes its write; on and false from a daemon that predates
    // them, which keeps that switch hidden
    bool measurementsEnabled = true;
    bool measurementsEnabledWritable = false;
    // the router port mapping setting beside them, the switch under the speed
    // tests switch, and that the daemon takes its write; off and false from a
    // daemon that predates them, which keeps that switch hidden
    bool provideExtenderPortMapping = false;
    bool provideExtenderPortMappingWritable = false;
  };
  // Requires mutex_. One tick of the poll (provide::DaemonProviderStatsStep).
  void PollDaemonProviderStatsLocked();
  // Requires mutex_. Arms the poll's timer while a destination wants it, reading
  // at once when `readNow`, and disarms it once none does.
  void ScheduleProviderStatsPollLocked(bool readNow);
  // Requires mutex_. Forgets the snapshot and tells the pages when there was one.
  void DropDaemonProviderStatsLocked();
  std::optional<DaemonProviderStats> daemonProviderStats_;  // guarded by mutex_
  unsigned int providerStatsPollId_ = 0;  // g_timeout source id; 0 = unarmed
  // The poll's tick runs on the main loop and the poll on this worker, which
  // takes mutex_ and asks the daemon; one at a time (providerStatsPollBusy_,
  // set by the tick, cleared once it ran). Stopped in ~SdkHost: its jobs hold
  // `this`.
  std::atomic<bool> providerStatsPollBusy_{false};
  OrderedWorker providerStatsPoller_;
  // ControlClient::SessionGeneration() of the daemon connection that answered
  // provider_stats with ctl::kErrorUnknownVerb: it predates the verb, and is
  // not asked again until the connection is rebuilt. 0 = none (guarded by
  // mutex_).
  uint64_t providerStatsUnsupportedGeneration_ = 0;
  // RequestReliability's worker. Two guards, deliberately separate:
  //   * reliabilityBusy_ is the single-flight gate and is cleared BY THE WORKER
  //     as soon as the read returns — lock-free, and never under the mutex
  //     below (the joiner holds that one, so taking it on the worker would
  //     deadlock). Clearing it before the marshal also means a blocked or
  //     vanished main loop cannot wedge the next read.
  //   * reliabilityWorkerMutex_ guards ONLY the thread object: assigning over
  //     a still-joinable std::thread is std::terminate.
  std::atomic<bool> reliabilityBusy_{false};
  std::mutex reliabilityWorkerMutex_;
  std::thread reliabilityWorker_;
  // RequestDaemonStatus' worker, guarded the same two ways.
  std::atomic<bool> daemonStatusBusy_{false};
  std::function<void(const ServiceSession&)> onServiceSession_;
  std::mutex daemonStatusWorkerMutex_;
  std::thread daemonStatusWorker_;
  // ObserveDaemonRun's state, main loop only: the runs the health poll saw,
  // the sdk's backoff they are reported to (made on the first read), and the
  // wanted state it was last given.
  daemon_runs::Tracker daemonRuns_;
  std::optional<urnet::TunnelStartBackoff> daemonRunBackoff_;
  bool daemonRunWanted_ = false;
  // The Top 200 fleet identity read and sign's worker, guarded the same two
  // ways; ~SdkHost joins it.
  std::atomic<bool> snFleetBusy_{false};
  std::mutex snFleetWorkerMutex_;
  std::thread snFleetWorker_;
  // Runs `work` on snFleetWorker_ when it is free and posts the completion it
  // returns to the main loop (RequestSnFleetIdentity, RequestSignSnFleetBinding).
  bool StartSnFleetWorker(std::function<std::function<void()>()> work);
  // ResetExtenders' worker, guarded the same two ways: extenderResetBusy_ is
  // its single-flight gate, cleared by the worker before it marshals `done`,
  // and extenderResetWorkerMutex_ guards only the thread object, which ~SdkHost
  // joins.
  std::atomic<bool> extenderResetBusy_{false};
  std::mutex extenderResetWorkerMutex_;
  std::thread extenderResetWorker_;

  // ---- kill switch ----------------------------------------------------------
  // The last published snapshot (guarded by mutex_). Seeded requested-only at
  // construction, so a surface built before any daemon round trip reads
  // installed_known=false — UNKNOWN, which is the honest answer, rather than a
  // fabricated "off".
  KillSwitchStatus killSwitchStatus_;
  // Leg 3 lives on ONE serial worker with a FIFO queue, deliberately not the
  // single-flight gate the reliability read uses: a skipped reliability read
  // costs a stale pane, a skipped kill-switch write costs a machine in a state
  // nobody asked for. The worker is started lazily and joined in ~SdkHost.
  std::mutex killSwitchMutex_;
  std::condition_variable killSwitchCv_;
  std::deque<KillSwitchRequest> killSwitchQueue_;
  std::thread killSwitchWorker_;
  bool killSwitchQuit_ = false;
  // Writes accepted but not yet answered. A read-back that was already in
  // flight when a write was issued must not publish pending=false and let the
  // line claim the PREVIOUS request's floor for a round trip — on this control
  // a momentary "in force" over a pending "turn it off" is exactly the lie
  // being removed.
  std::atomic<int> killSwitchWritesPending_{0};

  // ---- device rpc mTLS ------------------------------------------------------
  // Bumped on every DeviceRemote construction and on every teardown; the bind
  // watchdog carries the value it was armed with and does nothing when it no
  // longer matches, so a completed-then-restarted session cannot tear down its
  // successor.
  std::atomic<uint64_t> rpcSessionGeneration_{0};
  unsigned int rpcBindWatchId_ = 0;        // g_timeout source id; 0 = unarmed
  // Re-establish tries since the service link last agreed (OnRpcBindDeadline).
  std::atomic<int> rpcRebinds_{0};
  uint64_t rpcBindWatchGeneration_ = 0;    // the session the armed watchdog belongs to
  std::string rpcHostPort_;                // what THIS session dialed ("" when none)
  // A session that has been bound but has NOT yet proved it works. Written to
  // the store (disk metadata + Secret Service secrets) by
  // RememberSyncedSessionLocked on the first remote_connected edge, and dropped
  // on teardown — so nothing is ever remembered that did not demonstrably
  // pair, and a pairing that silently mismatched cannot be offered to the next
  // launch as something to attach to. Empty on the attach door: that record is
  // already stored.
  std::optional<RpcSessionRecord> unsavedSession_;
  // ControlClient::SessionGeneration() at the moment device_ was bound. A
  // different value now means the control connection was rebuilt — the daemon
  // restarted — so the DeviceLocal this device_ talks to is gone. Atomic
  // because hasDevice() reads it without mutex_.
  std::atomic<uint64_t> deviceControlGeneration_{0};
  // device_ is engaged: set with it, under mutex_, and read without the lock
  // by hasDevice() on the main loop while the worker may be setting it.
  std::atomic<bool> deviceBound_{false};
  // device_ has synced with the daemon's device once, so its getters answer
  // what that device holds (GetProvideShareLimits).
  std::atomic<bool> deviceSynced_{false};
  // The reservation described by HoldDeviceRpcDefaultPortLocked: a bound,
  // NEVER-listening socket on 127.0.0.1:<ctl::kDeviceRpcPort>. -1 = not held.
  int deviceRpcDefaultPortFd_ = -1;
  bool presentationActive_ = false;
  // ---- the slow-internet feed (SlowInternet.hpp) ----------------------------
  // Its own lock, never mutex_: the device's listeners call in on SDK threads,
  // and a DeviceRemote tells some of them from inside a write the GTK thread
  // makes holding mutex_. Nothing else is taken under it. Declared before
  // subs_, whose listeners call in, so they close first.
  std::mutex delayMutex_;
  slow_internet::Feed delayFeed_;          // guarded by delayMutex_
  slow_internet::Reading delayPublished_;  // guarded by delayMutex_: the last one handed on
  uint64_t delaySerial_ = 0;               // guarded by delayMutex_
  TransportDelayHandler onTransportDelay_;
  // Registers the device's transport delay and remote listeners in subs_ (a
  // device-lifetime feed) and reads both values once after registering.
  // Requires mutex_ and a device.
  void BindTransportDelayLocked();
  // The bound device is gone, or its daemon's tunnel is: unavailable.
  void ClearTransportDelay();
  // Hands on the feed's reading when it changed. Requires delayMutex_.
  void PublishTransportDelayLocked();
  // ---- the client limit feed (ClientLimitNotice.hpp) -------------------------
  // Its own lock, for the slow-internet feed's reason; declared before subs_
  // the same way.
  std::mutex clientLimitMutex_;
  client_limit::Feed clientLimitFeed_;          // guarded by clientLimitMutex_
  client_limit::Reading clientLimitPublished_;  // guarded by clientLimitMutex_
  uint64_t clientLimitSerial_ = 0;              // guarded by clientLimitMutex_
  ClientLimitHandler onClientLimit_;
  // Registers the device's client limit and remote listeners in subs_ (a
  // device-lifetime feed) and reads both values once after registering.
  // Requires mutex_ and a device.
  void BindClientLimitLocked();
  // The bound device is gone, or its daemon's tunnel is: unavailable.
  void ClearClientLimit();
  // Hands on the feed's reading when it changed. Requires clientLimitMutex_.
  void PublishClientLimitLocked();
  // ---- the device's no-post-quantum-exits notice -----------------------------
  // Device::getPostQuantumUnavailable as the device's listener last said it,
  // for the readings taken with no presentation controller (the window
  // hidden), so the tray says it there. Its own lock, for the slow-internet
  // feed's reason; declared before subs_ the same way.
  std::mutex postQuantumNoticeMutex_;
  // moved by each bind: a call from a device torn down since changes nothing
  uint64_t postQuantumNoticeGeneration_ = 0;  // guarded by postQuantumNoticeMutex_
  // moved by each push: the bind's read loses to a push that lands meanwhile
  uint64_t postQuantumNoticeRevision_ = 0;  // guarded by postQuantumNoticeMutex_
  // the notice's location name ("" when it names none); nullopt is no notice
  std::optional<std::string> devicePostQuantumNotice_;  // guarded by postQuantumNoticeMutex_
  // Registers the device's notice listener in subs_ (a device-lifetime feed)
  // and reads the notice once after registering. Requires mutex_ and a device.
  void BindPostQuantumNoticeLocked();
  // ---- the device clock (DeviceClock.hpp) ---------------------------------------
  // The window status as the device's listener last said it: its device clock
  // fields and its stall reason. A change of any of them publishes a reading,
  // so the clock message follows the device while connected, where no other
  // event comes, and with the window hidden, for the tray. A reading takes the
  // clock from here, with no device rpc, or with the presentation open and the
  // attempt building, from the window status it reads for the stall reason
  // (ReadConnectFacts). Its own lock, declared before subs_ the same way.
  std::mutex deviceClockMutex_;
  // moved by each bind: a push from a device torn down since changes nothing
  uint64_t deviceClockGeneration_ = 0;  // guarded by deviceClockMutex_
  // moved by each push: the bind's read loses to a push that lands meanwhile
  uint64_t deviceClockRevision_ = 0;    // guarded by deviceClockMutex_
  bool deviceClockWrongSeen_ = false;   // guarded by deviceClockMutex_
  int64_t deviceClockSkewSeen_ = 0;     // guarded by deviceClockMutex_
  std::string stallReasonSeen_;         // guarded by deviceClockMutex_
  // Registers the device's window status listener in subs_ (a device-lifetime
  // feed) and reads the window status once after registering. Requires mutex_
  // and a device.
  void BindDeviceClockLocked();
  // ---- the hotspot proxy's joins (SetHotspotProxyDeviceEventHandler) ---------
  HotspotProxyDeviceEventHandler onHotspotProxyDeviceEvent_;
  // Registers the device's hotspot proxy device event listener in subs_ (a
  // device-lifetime feed, one per device). Requires mutex_ and a device.
  void BindHotspotProxyDeviceEventsLocked();
  // ---- the device list (OpenManageDevices) -----------------------------------
  // What the open list was opened on.
  enum class ManageDevicesOwner { None, Device, Api, SignIn };
  // The open list, behind its own leaf lock (order: mutex_, then this one).
  // Every call on the list returns at once (the sdk works on goroutines), and
  // its listener takes no lock of this host's, so the lock is never held across
  // a wait, and a listener the list calls from inside start, refresh or
  // removeDevice cannot deadlock against it.
  mutable std::mutex manageDevicesMutex_;
  urnet::ManageDevicesViewController manageDevicesVc_;
  ManageDevicesOwner manageDevicesOwner_ = ManageDevicesOwner::None;
  urnet::Sub manageDevicesSub_;
  // the sheet's, shared with the listener, which copies it
  std::shared_ptr<ManageDevicesHandler> manageDevicesHandler_;
  bool manageDevicesForSignIn_ = false;
  std::string manageDevicesQuery_;
  std::string manageDevicesFilterId_;
  // Moved by every open and close, outside any lock: a list opened, or a
  // snapshot sent, for an older open is dropped.
  std::atomic<uint64_t> manageDevicesGeneration_{0};
  // Opens the list of open `generation` (on the worker, mutex_ held).
  void OpenManageDevicesLocked(uint64_t generation);
  // Closes the open list: through the device it was opened on while it is
  // still bound (every device change goes through TeardownDeviceLocked, which
  // moves the list off it first), else by itself. Caller holds mutex_ and
  // manageDevicesMutex_.
  void CloseManageDevicesVcLocked();
  // Opens the list on the Api (no device): with the refused sign-in's token
  // and its retry, or the stored sign-in token and none. Caller holds mutex_
  // and manageDevicesMutex_; false when there is no token to open it with.
  bool OpenManageDevicesOnApiLocked(bool forSignIn);
  // Subscribes the open list's listener and starts it, which hands the sheet
  // its first snapshot. Caller holds manageDevicesMutex_.
  void StartManageDevicesLocked(uint64_t generation);
  // The device a list was opened on is being torn down: open it again on the
  // Api. Caller holds mutex_; device_ is still the bound one.
  void ReopenManageDevicesOffDeviceLocked();
  // ---- the refused sign-in (RegisterNetworkClient) ---------------------------
  // The sign-in token and auth epoch of the sign-in the network's client limit
  // refused last, behind its own leaf lock. In memory only: the Api already
  // holds the token.
  struct RefusedSignIn {
    std::string byJwt;
    uint64_t epoch = 0;
  };
  mutable std::mutex refusedSignInMutex_;
  std::optional<RefusedSignIn> refusedSignIn_;
  // The sign-in whose client step failed last, under the same leaf lock
  // (HasPendingClientStep): its token and epoch, in memory only.
  std::optional<RefusedSignIn> pendingClientStep_;
  // LastSignInNetworkId's, behind its own leaf lock
  std::mutex lastSignInMutex_;
  std::string lastSignInNetworkId_;
  ClientLimitRefusalHandler onClientLimitRefusal_;
  RefusedSignInRetryHandler onRefusedSignInRetry_;
  // The sign-up RetryPendingSignUp sends again (HasPendingSignUp), under
  // pendingSignUpMutex_, a leaf lock.
  struct WaitingSignUp {
    urnet::NetworkCreateArgs args;  // as sent
    SignUpKind kind = SignUpKind::Password;
    std::string userAuth;             // Password: the email or phone
    std::string ssoType, ssoJwt;      // Sso: the provider's token
    int64_t startedAtMs = 0;          // its first request, monotonic ms
    int64_t failedAtMs = 0;           // its last create's failure
    std::string apiErrorKind;         // ...and that failure's kind
    int64_t retryAfterMillis = 0;
    uint64_t epoch = 0;
  };
  mutable std::mutex pendingSignUpMutex_;
  std::optional<WaitingSignUp> pendingSignUp_;
  // Sends a sign-up's create and keeps it waiting after an unknown outcome
  // or a busy server; `startedAtMs` is its first request's.
  void SendSignUp(urnet::NetworkCreateArgs args, WaitingSignUp waiting,
                  std::function<void(AuthResult)> done);
  // The policy's settings: the app's hold and the sdk's resume window.
  static signup::Settings SignUpSettings();
  std::function<void(const std::string& networkId)> onSignInSaved_;
  // A new account's sign-in, saved as it is created, before its phrase is
  // confirmed (owner decision 10): the token on the Api and in the
  // LocalState, as RegisterNetworkClient writes it, on the command worker.
  // Nothing for a sign-in a sign-out retired.
  void SaveSignIn(const std::string& byJwt, uint64_t authEpoch);
  // The device list freed a slot for it (ManageDevicesSignInRetry, on a
  // goroutine of the sdk's): its registration again, with the same token and
  // epoch. Its outcome reaches the window through the auth handler and
  // onRefusedSignInRetry_.
  void RetryRefusedSignIn();
  std::vector<urnet::Sub> subs_;
  std::vector<urnet::Sub> presentationSubs_;
  // what the presentation's status listeners last told (SubscribeDrawer),
  // dropped with them
  ToldValue<std::optional<urnet::DnsResolverStatus>> toldDnsStatus_;
  ToldValue<std::optional<urnet::ExtenderStatus>> toldExtenderStatus_;
  ToldValue<std::optional<urnet::ExtenderProvideStatus>> toldExtenderProvideStatus_;
  ToldValue<std::optional<urnet::ProvideShareStatus>> toldProvideShareStatus_;

  WalletConnect wallet_;
  // Guarded by mutex_: set on the UI thread (SignInWithSolana/Bittensor),
  // consumed on wallet deep-link and SDK callback threads (on_error /
  // AuthLoginWithWallet) — always taken under the lock, invoked outside it.
  std::function<void(AuthResult)> walletAuthDone_;
  uint64_t walletAuthEpoch_ = 0;
  // Identity from a wallet sign-in with no network. Its first signature was
  // consumed by AuthLogin; CreateNetworkWithPendingWallet always fetches and
  // signs a new address-bound challenge before submitting it.
  std::optional<urnet::WalletAuthArgs> pendingWalletAuth_;
  uint64_t pendingWalletAuthEpoch_ = 0;
  std::string pendingWalletNetworkName_;
  std::string pendingWalletReferralCode_;
  std::function<void(AuthResult)> walletCreateDone_;
  std::function<void(WalletSignature)> walletSignDone_;  // SignBittensorConnect
  // The Bittensor wallet the last sign-in used (guarded by mutex_): the
  // create-network signature asks the same wallet.
  std::string bittensorWalletId_;
  // Guarded by mutex_: every wallet flow start takes the next number, and a step
  // that runs later (a challenge arriving after its fetch) opens the bridge only
  // while its flow is still the newest (WalletBridgeRoute.hpp FlowCounter).
  bridge::FlowCounter walletFlows_;
  // The sso attempt in flight (guarded by mutex_): the provider it was opened
  // for and the state + nonce minted for it; cleared by the first return that
  // echoes the state. walletAuthDone_ carries its completion, so the shared
  // error path (FailWalletOperation / on_error) covers it too.
  std::string ssoProvider_;
  std::string ssoState_;
  std::string ssoNonce_;
  // Who opened the sso attempt (guarded by mutex_): a sign-in (walletAuthDone_)
  // or an add (ssoAddDone_). A verified return goes only to its owner
  // (addsignin::RouteSso).
  addsignin::Owner ssoOwner_ = addsignin::Owner::None;
  std::function<void(AddSignInResult)> ssoAddDone_;
  // The Microsoft or X attempt in flight (guarded by mutex_), none for Google
  // and Apple: the sdk's attempt (ApiSignInAttempt), whose state and nonce are
  // ssoState_ and ssoNonce_ and which judges its return, and the wallet flow it
  // started; a return after a newer flow started is dropped. ssoOwner_ and
  // walletAuthDone_ / ssoAddDone_ carry its owner and completion as for Google
  // and Apple. Shared, so a return is judged outside the lock.
  std::shared_ptr<ApiSignInAttempt> apiAttempt_;
  uint64_t apiAttemptFlow_ = 0;
  // urnetwork://oauth/<microsoft|x>: the attempt in flight judges a return of
  // its own provider, and a verified identity token goes to its owner as a
  // Google one does (on_sso).
  void FinishApiSignIn(const std::string& provider, const std::string& returnUrl);
  // A wallet being added (guarded by mutex_): its signature goes to add-auth
  // (bridge::SignatureRoute::AnswerAdd), never to authLogin.
  std::function<void(AddSignInResult)> walletAddDone_;
  addsignin::WalletChain walletAddChain_ = addsignin::WalletChain::Solana;
  // Answers a waiting add (wallet and sso) with `reason`. Takes mutex_.
  void CancelPendingAddSignIn(const std::string& reason);
  // The same for a signature request another one takes the place of: a spot's key
  // approval may wait for half an hour, and only the newest session's return is
  // taken (bridge::IsSuperseded is how its caller reads this).
  void CancelPendingWalletSign(const std::string& reason);
  // Identity from an sso sign-in with no network: the token and its type,
  // consumed by CreateNetworkWithPendingSso.
  bool pendingSsoAuth_ = false;
  uint64_t pendingSsoAuthEpoch_ = 0;
  std::string pendingSsoType_;
  std::string pendingSsoJwt_;
  void AuthLoginWithSso(const std::string& provider, const std::string& jwt);
  // The instant account's jwt, held between CreateInstantAccount and the
  // seedphrase sheet's confirm (guarded by mutex_; a secret — never log it).
  std::optional<std::string> pendingInstantJwt_;
  uint64_t pendingInstantAuthEpoch_ = 0;

  // Advanced Mode standing state (D5): the atomic is the authority between
  // the disk read at startup and any later toggle.
  std::atomic<bool> advancedMode_{false};
  pro_features::HostedProxies hostedProxies_;  // SetHostedProxies
  bool advancedModeLoaded_ = false;
  std::function<void(bool)> onAdvancedMode_;
  // the Appearance handler (main loop), and the listener on localState_'s
  // appearance, replaced with it (mutex_)
  std::function<void(theme::Appearance)> onAppearance_;
  std::optional<urnet::Sub> appearanceSub_;

  // localState_ was replaced: the appearance listener moves to the new one,
  // and the new one's appearance is published. Requires mutex_.
  void AdoptAppearanceLocalStateLocked();

  // the listener on localState_'s advanced settings, replaced with it (mutex_)
  std::optional<urnet::Sub> advancedSub_;
  // SetConnectOptions' builds, counted as they are asked for: the last one's
  // profile answers the main loop's reads (main loop)
  uint64_t connectOptionsGeneration_ = 0;
  // the Advanced panel's controller (mutex_) and its listener: the device's,
  // with the presentation, or with no device the saved settings'
  std::optional<urnet::AdvancedSettingsViewController> advancedPanelVc_;
  std::optional<urnet::Sub> advancedPanelSub_;
  bool advancedPanelStored_ = false;
  // the Optimize row's controller and its listener (Optimize)
  std::optional<urnet::OptimizeViewController> optimizeVc_;
  std::optional<urnet::Sub> optimizeSub_;
  ToldValue<urnet::OptimizeSnapshot> toldOptimize_;

  // ---- split tunnel ----
  // The two screens' controllers and the adapter's enforcement (mutex_), and
  // their listeners: the space's over its stored rules with no device, the
  // device's with its presentation (splitSource_ says which).
  enum class SplitTunnelSource { None, Stored, Device };
  SplitTunnelSource splitSource_ = SplitTunnelSource::None;
  std::optional<urnet::SplitRulesViewController> splitRulesVc_;
  std::optional<urnet::Sub> splitRulesSub_;
  std::optional<urnet::AppSplitViewController> appSplitVc_;
  std::optional<urnet::Sub> appSplitSub_;
  std::optional<urnet::SplitTunnelEnforcement> splitEnforcement_;
  // urnetworkd's answer on per-app rules and the installed apps last scanned,
  // the capabilities' and the rows' inputs (mutex_; set from the main loop
  // through the commands).
  appsplit::State appSplitState_;
  std::optional<urnet::SplitInstalledAppList> installedApps_;
  // The same answer as the main loop last handed it on (main loop).
  appsplit::State appSplitStateMain_;
  // The capabilities of this host: Linux's matrix, the daemon's availability
  // (and this GUI's own: the launcher installed, the unified hierarchy), and
  // URnetwork's own desktop id. Requires mutex_.
  urnet::SplitTunnelCapabilities SplitCapabilitiesLocked() const;
  // Opens the device's three (in place of the stored rules' controllers),
  // re-configures and closes whichever are open. Require mutex_.
  void OpenSplitTunnelLocked();
  void ApplySplitCapabilitiesLocked();
  void CloseSplitTunnelLocked();
  // Opens the two screens' controllers over the space's stored rules while
  // there is no device and none is open, the launcher copies imported first;
  // the reopen reads the stored rules again (a sign-in). Require mutex_.
  void OpenStoredSplitTunnelLocked();
  void ReopenStoredSplitTunnelLocked();
  // The import of the pre-sdk launcher copies into the local state the device
  // is made from. Requires mutex_.
  void MigrateSplitTunnelRulesLocked();
  // The adapter: the launcher copies to the plan. Main loop.
  void ReconcileLaunchers(const urnet::SplitTunnelPlan& plan);
  // With no device, the launcher copies to the stored rules' plan, read
  // behind the commands. Main loop.
  void ReconcileStoredLaunchers();

  // the Advanced panel's controller, opened with the presentation while a
  // device is there and closed with it; with no device open over the space's
  // saved settings, from its first read on. Require mutex_.
  void OpenAdvancedPanelLocked();
  void CloseAdvancedPanelLocked();
  void OpenOptimizeLocked();
  void CloseOptimizeLocked();

  // Settings' earnings email row: the handler, then its controller, the Api
  // handle it was opened on and its listener, under accountPreferencesMutex_,
  // a leaf held only to copy or swap them, as the extender controller's (the
  // main loop calls the controller without mutex_). The listener last, so it
  // closes before the controller and the handler.
  std::function<void()> onEarningsEmail_;
  std::mutex accountPreferencesMutex_;
  std::shared_ptr<urnet::AccountPreferencesViewController> accountPreferencesVc_;
  uint64_t accountPreferencesApi_ = 0;
  std::optional<urnet::Sub> accountPreferencesSub_;

  // Settings' earnings email controller on the account api. The open is a
  // no-op with one open on the Api in use, closes one left from the last
  // account when signed out, and starts the one it opens; the close drops the
  // listener first, then stops and closes it and tells the handler. Both take
  // accountPreferencesMutex_ alone, never mutex_: the open runs on the main
  // loop, the close there (a sign-out, a replaced Api's) and on the worker
  // (ApplyNetworkServer).
  void OpenAccountPreferences();
  void CloseAccountPreferences();
  // The controller open on the Api in use now; null with none, or with one on
  // a replaced Api. Main loop, which reads api_ as the pages do.
  std::shared_ptr<urnet::AccountPreferencesViewController> AccountPreferencesController();

  AuthStateHandler onAuth_;
  ConnectGate connectGate_;
  RowConnect rowConnect_;
  // The settling row click and its timer (ConnectFromRow); main loop only.
  RowConnectCoalescer<std::optional<urnet::ConnectLocation>> rowConnects_;
  unsigned int rowConnectTimerId_ = 0;  // g_timeout source id; 0 = unarmed
  void ArmRowConnectTimer(int64_t delayMillis);
  void OnRowConnectDue();
  void RunRowConnect(const std::optional<urnet::ConnectLocation>& location);
  JwtRefreshedHandler onJwtRefreshed_;
  ApiUnreachableHandler onApiUnreachable_;
  // Hands a failed call's transport error to onApiUnreachable_ when it is a
  // network-level failure (urnet::isCantReachError, the SDK's one rule).
  void NoteApiError(const std::optional<std::string>& err);
  ConnectReadingHandler onReading_;
  // Numbers every connect reading as it begins (ReadConnectFacts).
  reading_order::Numbers readNumbers_;
  // The last KNOWN connect-controller status of the CURRENT session, held as
  // the enum's integer value. A controller reopened on window re-show reports
  // Disconnected until its first window-monitor event
  // (connect_view_controller.go:89), and letting that regress the reading
  // would flash "Connecting to providers" across a carrying tunnel every time
  // the window is shown. It is SESSION-scoped, not sticky: ReadConnectReading
  // clears it the moment the session stops being up, so it can never outlive
  // the thing it describes.
  // Kept by the reading's number (ReadingOrder.hpp).
  reading_order::Kept<health::SdkStatus> lastKnownSdk_{health::SdkStatus::Unknown};
  // ...and its display state (ConnectSnapshot.DisplayState), latched the same
  // way for the same reason: the session's last word stands while the window
  // is hidden, and a reopened controller cannot regress it.
  reading_order::Kept<health::Display> lastKnownDisplay_{health::Display::Unknown};
  // The daemon stopped the tunnel underneath us (PollDaemonHealth saw it).
  // Forces tunnelBound false in EVERY subsequent reading until a new
  // start_tunnel clears it — see ReadConnectReading. Atomic because the poll
  // runs on the GTK loop and readings are published from SDK threads.
  std::atomic<bool> daemonTunnelGone_{false};
  StatsHandler onStats_;
  DrawerEventHandler onDrawerEvent_;
};

}  // namespace urnw
