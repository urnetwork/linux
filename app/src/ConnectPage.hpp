// HOME / CONNECT — the three-pane destination (docs/parity/connect-page.md):
//
//   Pane A  CONNECT     330dip rail: status row, the hero canvas, the selected
//                       provider row, the connect action, provide + connect
//                       options, the second doors to pane C's sheets while
//                       pane C is folded, network peers.
//   Pane B  ACTIVITY    star: live throughput header, the transport
//                       distribution bar under it (opens the transport
//                       settings editor) + the routing-decision list,
//                       filtered by verdict and search and foldable by host
//                       (selectable in Advanced Mode, each row with a menu of
//                       the inspector's quick actions).
//   Pane C  STATISTICS  380dip: session figures, contracts, split rules, DNS
//                       (and the connection inspector, with its quick
//                       actions, in Advanced Mode).
//
// Panes are floor-to-ceiling and separated by 1px rules, never gaps. The fold
// table is ConnectFold.hpp's, taken in ApplyFold on the panes' own width:
// Advanced >=1042 three panes (activity keeps 330dip beside the rails), >=640
// two, <640 one; Simple is always one pane capped at 480dip and centred.
//
// One writer per surface (windows discipline): ApplyConnectStatus renders the
// aggregate health to the status row, the hero state, the button label AND
// the window status strip from ONE reading, so the hero can never lag the
// line above it.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "ClientLimitNotice.hpp"
#include "ConnectCanvas.hpp"
#include "ConnectionFilter.hpp"
#include "ContractsSheet.hpp"
#include "DataInfoSheet.hpp"
#include "DeviceClock.hpp"
#include "DnsSheet.hpp"
#include "ExtenderPanel.hpp"
#include "ExtenderProvidePresentation.hpp"
#include "InsufficientBalanceNotice.hpp"
#include "IpFamilyStatusRow.hpp"
#include "OptimizeRow.hpp"
#include "PaneKit.hpp"
#include "ProFeaturesNotice.hpp"
#include "ProvideSharePresentation.hpp"
#include "SdkHost.hpp"
#include "SlowInternet.hpp"
#include "SplitRulesSheet.hpp"
#include "ConnectTap.hpp"
#include "TapSequenceGate.hpp"
#include "TransferChart.hpp"
#include "TransportBar.hpp"
#include "TransportSheet.hpp"
#include "Ui.hpp"

namespace urnw {

class ConnectPillStack;
class ConnectPillToast;
class SlowInternetPill;

class ConnectPage : public Gtk::Box {
 public:
  explicit ConnectPage(SdkHost& host);
  // Orphans every marshaled completion (see alive_) before any member dies:
  // SdkHost::RequestReliability delivers on the main loop and cannot know this
  // page is gone.
  ~ConnectPage() override;

  // live feeds (MainWindow relays; all already marshaled to the GTK loop)
  void ApplyStats(const LiveStats& stats);
  // THE CONNECTION FEED, AND THE ONLY ONE. It replaced SetConnected(bool) +
  // SetConnectionStatus(string): two setters, two members, two freshnesses,
  // and a third copy in stats_.connected beside them — which is how the status
  // row came to describe a session none of the three was looking at. See
  // Health.hpp for what those three actually meant.
  void ApplyConnectReading(const ConnectReading& reading);
  // A tap waiting on the command queue, or a start waiting on its balance
  // (MainWindow::NoteTap): the status reads it (connect_tap::Fold) until the
  // queue settles, over any reading from before the tap.
  void SetTapPending(connect_tap::Pending pending);
  // The command queue settled: a reseed held back while it was busy runs now.
  void OnCommandsSettled();
  // What the system service needs, at the top of the page (ServiceSetup.hpp). While
  // it shows, the line that the service keeps stopping is left out: one cause is
  // said once.
  void SetServiceBanner(Gtk::Widget& banner);
  // The daemon-session line under the status row ("" = healthy).
  // TODO(wiring): MainWindow owns the SCM/daemon probe and still renders it in
  // the LEGACY column's daemonStatusLabel_; it must relay every change here
  // (connectPage_->SetDaemonNotice(text)) or a user whose urnetworkd is
  // missing/stopped/mismatched reads only "Disconnected" on the new Home.
  void SetDaemonNotice(const Glib::ustring& notice);
  // The daemon's dead-tunnel failsafe counts down on the live tunnel
  // (failsafe_notice::ShowsArmedWarning): the notice line warns that it will be
  // turned off unless something gets through, when no daemon notice holds it.
  void SetFailsafeArmed(bool armed);
  // The daemon holds the live tunnel's traffic while it waits for a provider
  // (failsafe_notice::ShowsProviderWait): the held line shows.
  void SetProviderWait(bool waiting);
  // urnetworkd keeps stopping as it starts (SdkHost::ObserveDaemonRun): a line
  // of its own under the daemon notice, in the failure colour, so it never
  // hides that notice's actionable words.
  void SetServiceKeepsStopping(bool keepsStopping);
  // An administrator stopped urnetworkd (StatusReply::system_stopped; owner
  // decision 2026-12-18): the pill stack's system stop notice says the VPN was
  // turned off outside the app, in the kill switch notice's place, which holds
  // nothing until the user connects and does not show (the sdk's rules,
  // ApplyPillStack).
  void SetSystemStopped(bool systemStopped);
  // The out-of-balance held alert under the connect action (urnetwork/android#483):
  // shown when balance_notice::HeldAlert holds, with Upgrade and Disconnect.
  void ApplyBalanceNotice(const balance_notice::Signals& signals);
  // The client limit notice under the connect action (ClientLimitNotice.hpp):
  // while the platform holds the device off and a connection is requested,
  // what to do, with Get Pro on a free plan and Retry. The connect action's
  // Disconnect stays the way out; nothing here disconnects.
  void ApplyClientLimitNotice(const client_limit::Notice& notice);
  // The Pro features notice under it (ProFeaturesNotice.hpp; owner decision
  // 2026-11-11): a network without Pro whose hosted proxies hold SOCKS or
  // WireGuard, or whose hosted proxies as a whole need Pro, now or from
  // `endTimeMillis`, while the sdk's controller says so (its MainPrompt), with
  // the special needs line, Get Pro, Manage devices and a close. Nothing here
  // disconnects or holds a connect back.
  void ApplyProFeaturesNotice(const pro_features::Notice& notice, int64_t endTimeMillis);
  // The Pro ending notice under them (DataPlanAlerts.hpp ProEndingDue): a
  // year of Pro that will not renew on its own, from 14 days before its end
  // (a coin's year: the grace's end, never before its paid term ends), titled
  // with the end's medium date, with Renew and a close for the UTC day.
  void ApplyProEndingNotice(bool shows, const std::string& endDate);
  // The device clock message (DeviceClock.hpp), under the status row: the
  // sentence that says how far off and the dual-boot line under it.
  // Prominent (a connect stalled on the clock, where "Can't reach URnetwork"
  // would have been raised): in the alerts' voice, with a close. Banner (the
  // clock is wrong while connected): in the supporting lines' voice, no close.
  // A tap opens the date and time settings where the desktop has them
  // (`opensSettings`). None hides it.
  struct DeviceClockView {
    device_clock::Prominence prominence = device_clock::Prominence::None;
    std::string message;
    std::string dualBoot;
    bool opensSettings = false;
  };
  void ApplyDeviceClockNotice(const DeviceClockView& view);
  // The low-data notice above it (DataPlanAlerts.hpp DataLow, BannerShows): a
  // free plan with a fifth or less of the day's data left, with what is left
  // and when it refreshes (`body`), Get Pro and a close for the rest of the
  // UTC day (parity P10: a banner, no longer a dialog).
  void ApplyDataLowNotice(bool shows, const std::string& body);
  // The plan's say over the status row (health::WithPlan): Pro, a data limit,
  // and a purchase being confirmed. Asked before the reading it goes with, so
  // the row never paints the wrong word in between.
  void SetBalancePlan(bool pro, bool dataLimit, bool confirming);
  // The sdk start gate's out of balance, or its last balance read with nothing
  // left (getOutOfBalance, getBalanceExhausted): with nothing connected the
  // main control is the upgrade on it (urnet::connectMainControlFor).
  void SetStartGateUpgrade(bool upgrade);
  // The balance recovery (balance_notice::BalanceRecovery): in the held alert
  // whether the data is reserved (with the reserved amount) or used up, and
  // under it "You'll be reconnected when data is available again." with, for
  // a refused start, Cancel.
  void ApplyBalanceRecovery(const balance_notice::RecoveryLines& lines, int64_t reservedByteCount);
  // The slow-internet pill at the top right (SlowInternetPill.hpp), from the
  // reading MainWindow has gated on the session. Applied whether or not the
  // window shows: it moves only while it is on screen.
  void ApplySlowInternet(const slow_internet::Reading& reading);
  // The drawer's change feed (SdkHost::DrawerEvent), dispatched per group:
  // every case re-reads through the SdkHost accessors on the GTK thread and
  // re-applies ONE surface.
  void OnHostEvent(DrawerEvent event);
  // DrawerEvent::Optimize, also while a command runs: the row draws the
  // snapshot its listener told (SdkHost::Optimize), so nothing here waits on
  // the device.
  void OnOptimizeEvent() { ApplyOptimize(); }
  // Re-seed every pane B/C cache from the Current* getters (login, tab entry,
  // window re-show). Idempotent.
  void Resync();
  // A sign-out: the activity view's filters and selection back to their
  // defaults, its row menu and a pending Undo gone, so the next account's
  // session starts fresh (SignOut.hpp).
  void ResetForSignOut();

  void SetAdvancedMode(bool on);   // structural: Simple <-> Advanced
  // The provide mode picker, opened from the earnings page (its provide mode
  // row, the extender row and the idle line's Change): in Simple mode it sits
  // in the collapsed "More options" group, so the group opens, and the current
  // mode's button takes the focus, which scrolls it into view.
  void RevealProvideControls();
  void ApplyBreakpoint(int widthDip);
  void SetPresentationActive(bool active);
  void Tick();  // the shared ~10fps clock: canvas dot transitions

  // What will the next press DO? This is the same expression that writes the
  // button's label, cached by ApplyConnectStatus, so the word on the button and
  // the action behind it are one reading and cannot drift. The tray asks this;
  // the button does not need to, because its press carries the answer.
  bool ConnectActionIsDisconnect() const { return actionIsDisconnect_; }
  // Does this page offer Disconnect at all: the main action, or the failed
  // state's Disconnect beside Retry. Buy data's reading of "the tunnel is
  // running or connecting" (plan_alerts::BuyDataRouteFor).
  bool ConnectOffersDisconnect() const { return actionIsDisconnect_ || disconnectBeside_; }

  // Retire an outstanding Disconnect intent. The page's own presses do this for
  // themselves; this exists for the presses that never touch a page widget —
  // the tray's Connect item — which would otherwise start a session while the
  // page still held "Disconnecting…" over it.
  void ClearDisconnectIntent();

  // Is a Disconnect the user asked for still in flight? Read by MainWindow so
  // an EXPECTED teardown is not reported to the user as the daemon dropping
  // the session on its own.
  // A disconnect the user asked for is in flight: the page's own press, or
  // one (the tray's, the balance notice's) still on the command queue.
  bool DisconnectPending() const {
    return disconnectRequestedAtUs_ != 0 || tapPending_ == connect_tap::Pending::Disconnect;
  }

  // THE PRESS CARRIES ITS OWN ACTION. `disconnect` is the action that wrote the
  // label the user actually clicked, captured at press time — not something the
  // window re-derives afterwards. It has to be, because this page consumes the
  // press and re-renders BEFORE relaying it, so any question asked after the
  // relay gets the POST-press reading, a different answer to the one the user
  // gave by clicking a labelled button. Prefer this over on_toggle_connect.
  std::function<void(bool disconnect)> on_connect_action;
  // The Failed state's press (the button reads Retry): MainWindow stops the
  // session and connects to the same selection again.
  std::function<void()> on_retry_connect;
  // the legacy void toggle: still used by the tray, which has no button in
  // front of the user and must therefore ask (ConnectActionIsDisconnect).
  // Only consulted when on_connect_action is unwired.
  std::function<void()> on_toggle_connect;
  // the selected-provider row opens the chooser (owned by MainWindow)
  std::function<void()> on_open_locations;
  // pane C's "Connected to N providers" row opens the globe sheet, which
  // MainWindow owns (it carries the GeoClue location-override controller); the
  // page cannot own that sheet itself. Assigned in MainWindow::BuildHome
  // beside the other two (MainWindow.cpp: on_open_provider_locations ->
  // OpenProviderLocations).
  std::function<void()> on_open_provider_locations;
  // The connect options' Advanced row (owner 2026-12-07): the window opens
  // the Advanced editor (AdvancedSheet.hpp).
  std::function<void()> on_open_advanced;
  // The easter egg: five taps on the connected dot, each within two seconds
  // of the previous, play the Pro celebration (the window owns the flight).
  // Silent: no counter, no toast, no announcement; taps while not connected
  // are ignored.
  std::function<void()> on_connected_icon_tap;
  // the held alert's Upgrade (the window owns the guest fork and the sheet)
  std::function<void()> on_open_upgrade;
  // the held alert's Buy data and Redeem, for a paying account at its limit
  // (the window opens ur.io's data packs, and its redeem sheet)
  std::function<void()> on_buy_data;
  std::function<void()> on_redeem_data_code;
  // the Pro ending notice's Renew (where its renewal is turned back on, or
  // bought again) and close (for the rest of the UTC day)
  std::function<void()> on_pro_ending_renew;
  std::function<void()> on_pro_ending_dismiss;
  // the low-data notice's Get Pro (the D2 offer) and close (for the rest of
  // the UTC day)
  std::function<void()> on_data_low_get_pro;
  std::function<void()> on_data_low_dismiss;
  // the device clock message's tap (the date and time settings) and its
  // prominent form's close (it steps down to the banner)
  std::function<void()> on_device_clock_open;
  std::function<void()> on_device_clock_close;
  // the held alert's Disconnect: the user disconnect path only, never connects
  std::function<void()> on_balance_disconnect;
  // the held alert's Why?: the "About your data" sheet the window owns
  std::function<void()> on_open_data_info;
  // the recovery row's Cancel: a refused start is not run by itself any more
  std::function<void()> on_cancel_balance_recovery;
  // the client limit notice's Get Pro (the window's upgrade path, the guest
  // fork included) and Retry (the device dials again at once: SdkHost::
  // RetryClientLimit)
  std::function<void()> on_client_limit_upgrade;
  std::function<void()> on_client_limit_retry;
  // its Manage devices on a Pro plan (the window's device list)
  std::function<void()> on_client_limit_manage_devices;
  // the same list, from the peers of a network that has too many to show
  std::function<void()> on_open_manage_devices;
  // the Pro features notice's Get Pro (the client limit notice's upgrade
  // path), Manage devices (the same device list, which lists the proxies) and
  // close (the sdk's dismissal, which holds while the prompt stays the same)
  std::function<void()> on_pro_features_upgrade;
  std::function<void()> on_pro_features_manage_devices;
  std::function<void()> on_pro_features_dismiss;
  // The window's status strip, which shows on every destination what this page
  // says: the status row's word and dot after each render (the word the hero is
  // named by, "Disconnecting…" included), and the provider row's text.
  std::function<void(const Glib::ustring& text, const std::string& dotHex)> on_status_rendered;
  std::function<void(const Glib::ustring& text)> on_location_rendered;
  // Raises both with what the page shows now, for a listener wired after the
  // page's first render.
  void RepublishStatus();

 private:
  // one DNS status row: a state dot, the resolver name, On/Off
  struct DnsStatusRow {
    Gtk::Widget* root = nullptr;
    Gtk::Label* dot = nullptr;
    Gtk::Label* state = nullptr;
  };

  void BuildPaneA();
  void BuildPaneB();
  void BuildPaneC();
  void BuildInspectorGroup();
  void BuildDataUsageGroup();
  void BuildContractsGroup();
  void BuildSplitRulesGroup();
  void BuildDnsGroup();
  DnsStatusRow MakeDnsStatusRow(const Glib::ustring& title);

  void ApplyConnectStatus();       // THE one writer
  // The hero and the button share one press handler: it captures the action
  // that wrote the label, records a disconnect intent when that action is
  // "disconnect", re-renders, and only then relays.
  void RelayConnectPress();
  // The failed state's Disconnect beside Retry: records the disconnect intent,
  // re-renders and relays a disconnect, never a retry.
  void RelayFailedDisconnectPress();
  // Is a Disconnect press still in flight? Settles the intent as a side effect
  // (clears it once the reading really is down, or after kDisconnectIntentUs so
  // a teardown that never completes cannot freeze the page on "Disconnecting").
  bool DisconnectIntentLive();
  void ApplyMoreOptionsVisibility();
  void SyncProvideControlMode();
  void ApplyProvideControlMode();
  void ApplyBlockerUi();
  void ApplyKillSwitchUi();
  // The pill stack (ConnectPillStack.hpp): the pills the sdk decides for a
  // host with no controller (urnet::connectPillStackFor) from the plan, the
  // profile the connect options last read, the status the page last showed
  // (pillStackStatus_), the stored kill switch and the system stop. The kill
  // switch and system stop notices are two of its pills.
  void ApplyPillStack();
  // A press on the mode pill: the sdk's next window type through the connect
  // options' mode segment, then its toast.
  void OnModePillPressed();
  // The provider extender row under the provide control (EXTENDER.md N7): one
  // writer that reads the setting beside the status given and draws the row,
  // dropping a reading that changes nothing; the switch writes the
  // setting through the device and repaints with the guess.
  void ApplyExtenderProvideState(const std::optional<urnet::ExtenderProvideStatus>& status);
  void DrawExtenderRow(const extender::ProvideRow& row);
  void OnExtenderToggled();
  // The lag.dev speed tests switch under it (lag.dev/PLAN.md C4): drawn beside
  // the Extender row by ApplyExtenderProvideState, dropping a reading that
  // changes nothing; the switch writes the measurements setting and holds its
  // new position until the next reading.
  void DrawSpeedTestsRow(const extender::SpeedTestsRow& row);
  void OnSpeedTestsToggled();
  // The router port mapping switch under that (connect EXTENDER.md S8): drawn
  // beside the Extender row by ApplyExtenderProvideState the same way; the
  // switch writes the role's router port mapping setting and holds its new
  // position until the next reading.
  void DrawPortMappingRow(const extender::PortMappingRow& row);
  void OnPortMappingToggled();
  // The line under its description (connect EXTENDER.md S10): the role's port
  // mapping state while the switch is on, drawn beside the switch as just drawn
  // and hidden by a press until the role reports for the new position.
  void DrawPortMappingLine(const extender::PortMappingLine& line);
  // The owner's sharing limits after the provide group (feature 10): one writer
  // that re-reads the limits, shows the section while a device takes them and
  // hides it otherwise (N1), draws both pickers (ProvideSharePresentation.hpp)
  // and then the line; the line alone follows the status feed. A choice writes
  // the chosen limit alone.
  void ApplyShareLimits();
  // Reads the limits and draws the section's pickers; false while it is hidden.
  bool DrawShareLimits();
  void ApplyShareStatus(const std::optional<urnet::ProvideShareStatus>& status);
  // A picker's options and selection under the echo guard; its options are
  // replaced only when they change, and a reading that changes nothing draws
  // nothing.
  void DrawSharePicker(Gtk::DropDown& dropDown, provide_share::Picker& drawn,
                       provide_share::Picker picker);
  void OnShareLimitChosen(bool speed);
  // the selected-provider row (§2.3): stats.locationName with a selected peer
  // resolved to its device name; empty => "Best available provider"
  void ApplyLocationRow();
  // The selected location's favorite star (sdk exit_location_preferences.go):
  // filled when it is a favorite, hidden for best available. A stayed-on exit
  // is kept this way too.
  void ApplyFavoriteStar();
  void ToggleFavorite();
  // §2.8 network peers: the count line, the group count and the peer rows
  void ApplyPeerCount();
  void ApplyPeersList();
  // §2.8 connect options: seed the mode segments + the three profile toggles
  // from the device/persisted PerformanceProfile (echo-guarded), and the one
  // writer back to the SDK.
  void SeedConnectControls();
  // The mode and the three switches, which are saved as one profile: none
  // takes a change while the profile was not read (SeedConnectControls).
  void SetConnectOptionsSensitive(bool sensitive);
  void PushPerformanceProfile();
  // The window type the mode segments select (auto, quality or speed).
  std::string SelectedWindowType() const;
  // The Advanced row's chips, the Advanced panel controller's snapshot's Chips
  // (what is not default; SdkHost::AdvancedPanel): the row reads "Advanced"
  // alone without any.
  void RefreshAdvancedRow();
  void OnConnectionModeChanged();

  // ---- pane B / C writers (one per surface) --------------------------------
  // One activity row as it stands on screen, in display order and parallel to
  // connectionsHost_'s children: the parts both row forms share, the whole
  // selectable row in Advanced Mode, and the counters its meta line was
  // written from, so the clock can age the line without a feed push.
  struct ConnectionRow {
    std::string key;       // the reconcile key (ConnectionRowKey, or "g:" + host)
    std::string actionId;  // the selection's id; empty when the feed sent none
    bool group = false;       // a host's group row (group by host)
    bool selectable = false;  // root is a button (Advanced Mode)
    Gtk::Widget* root = nullptr;
    Gtk::Label* dot = nullptr;
    Gtk::Label* title = nullptr;
    Gtk::Label* meta = nullptr;
    kit::PaneListRowButton button;  // valid only when selectable
    // what the dot and the meta line show, so a push that changes neither
    // writes neither
    const ThemedRgba* dotColor = nullptr;
    std::string metaText;
    // the announcement without the selection suffix, and as last written
    Glib::ustring name;
    Glib::ustring announced;
    int64_t timeMs = 0;
    int64_t byteCount = 0;
    int64_t packetCount = 0;
    int64_t groupConnections = 0;  // the fold count; group rows only
  };
  // The reconcile's unit: one routing decision, or one host's group. Exactly
  // one of the two is set, and it is the row's kind.
  struct ConnectionItem {
    const urnet::BlockAction* action = nullptr;
    const connection_filter::Group* group = nullptr;
  };
  // a new row for a key, in the form the mode asks for (static or a button)
  ConnectionRow BuildConnectionRow(const std::string& key, const ConnectionItem& item);
  // a push's changes to a row already on screen, written in place
  void UpdateConnectionRow(ConnectionRow& row, const ConnectionItem& item);
  // the meta line at nowMs, written only when its text changed
  void WriteConnectionRowMeta(ConnectionRow& row, int64_t nowMs);
  // the row's accessible name, with ", selected" while it is the selection
  void AnnounceConnectionRow(ConnectionRow& row);
  // Reconciles the rows in place (KeyedReconcile.hpp); only the Advanced Mode
  // flip, which changes the row type, still clears the list. The verdict
  // filter and the search (ConnectionFilter.hpp) choose the rows over the
  // cached feed; resetScroll, for a filter change, reads from the top.
  void ApplyConnectionsList(bool resetScroll = false);
  void OnConnectionsVerdictChanged(connection_filter::Verdict verdict);
  // Clear: the filter, the search and the fold back to their defaults, in
  // one pass
  void OnConnectionsClearFilters();
  // a group row's click: search for the host, fold off
  void DrillIntoConnectionGroup(const std::string& host);
  // A row's menu target, owned: the decision (or a group's aggregate as one)
  // for Copy details, and what the quick actions rule on.
  struct RowTarget {
    urnet::BlockAction action;
  };
  std::optional<RowTarget> ResolveRowTarget(const std::string& key) const;
  // the row's menu (Advanced Mode): the quick actions and Copy details
  void OpenConnectionRowMenu(const std::string& key, Gtk::Widget& anchor, double x, double y);
  // the meta lines' age on the 1s clock, from each row's own counters
  void RefreshConnectionRowTimes();
  // the verdict ratio bar under the Connections header (VerdictRatio), on the
  // block-actions and block-stats pushes only
  void ApplyVerdictRatioBar();
  void ApplyConnectionSelectionVisuals();
  void SelectConnection(const std::string& id);
  void ApplySessionCardsVisibility();
  void ApplySessionRows();
  void ApplyLiveStatsGroup();  // the "Connected to N providers" entries
  void ApplyOptimize();        // the Optimize row, from the sdk's snapshot
  // THE SAME VERDICT THE HEADLINE RENDERED, for every surface that used to ask
  // its own looser version of the question (stats_.connected, connected_, or
  // the two ANDed). Never re-derived — it is what the last ApplyConnectStatus
  // put on screen.
  // "IS THERE A LIVE SESSION TO SHOW NUMBERS FOR?" — deliberately NOT
  // `state == Connected`. Blocked (out of balance) and Disconnecting are both
  // states in which the tunnel is STILL CARRYING, so gating the globe, the
  // connections list and the throughput readouts on Connected alone blanked
  // every live-session surface the moment the balance ran out, and again for
  // up to 8s during every teardown — while bytes were still moving.
  // Evaluating and Connecting are excluded on purpose: there is no provider
  // attached yet, so there is genuinely nothing to plot.
  bool ConnectedNow() const {
    return renderedState_ == health::State::Connected ||
           renderedState_ == health::State::Blocked ||
           renderedState_ == health::State::Disconnecting;
  }
  // A session is up but no provider is proven yet (or no longer is, Degraded,
  // while the SDK reconnects). The provider-count row
  // reads "Connecting to providers" here and still opens the provider
  // locations sheet, which lists whatever providers are known so far
  // (android/apple parity: the status label is the tap target in both states).
  bool ConnectingNow() const {
    return renderedState_ == health::State::Connecting ||
           renderedState_ == health::State::Evaluating ||
           renderedState_ == health::State::Degraded;
  }
  // One open contract's row, keyed by its peer's client id.
  struct ContractRowView {
    std::string clientId;
    kit::PaneListRow row;
  };
  ContractRowView BuildContractRow(const std::string& clientId);
  void UpdateContractRow(const ContractRowView& view, const urnet::ContractPeerRow& peer);
  void ApplyContractsList();
  void ApplySplitRuleCount();
  void ApplyDnsCard();
  void ApplyDnsRecommendationPill();
  void ApplyDnsSummary();
  void ApplyInspector();
  // Reason in place: its plain value, or the link for a rule-decided one
  void ApplyInspectorReason(const Glib::ustring& reason, bool link);
  void ApplyInspectorVisibility();
  // the selection in the current feed, or nullptr (none, or aged out)
  const urnet::BlockAction* SelectedConnectionAction() const;
  // ---- the per-connection quick actions (sdk SplitRulesViewController) ----
  // label, sensitivity and on state of one inspector button
  void ApplyQuickActionButton(Gtk::Button& button, const urnet::SplitQuickAction& quick);
  // one press (urnet::SplitQuickKind*), from the inspector or a row's menu,
  // confirmed by a toast with Undo when it created a rule
  void RunQuickAction(const urnet::BlockAction& action, const std::string& kind);
  void CopyConnectionDetails(const urnet::BlockAction& action);
  // the split rules controller's snapshot into pane C and an open sheet;
  // force re-applies it
  void ApplySplitRules(bool force);
  // The exit a destination ip routed through, and that exit's health, joined
  // out of the reliability snapshot (DestinationExit.DestinationIp ->
  // ClientId -> Exit). nullopt = "no recorded address of this action is in the
  // snapshot", the normal case for a host that resolved after the last
  // refresh. Absent, never guessed: an inspector that answers "which exit"
  // with a plausible WRONG exit is worse than one that says it does not know.
  struct ExitRouting {
    std::string clientId;
    int32_t flowCount = 0;
    bool haveExit = false;  // the clientId was also found in exits_
    int32_t tier = 0;
    int32_t effectiveTier = 0;
    int32_t exitFlowCount = 0;
    int32_t dialFailureCount = 0;
    bool quarantined = false;
    bool warning = false;
    std::string warningCause;
    bool proven = false;
    int64_t probeAgeSeconds = 0;
  };
  std::optional<ExitRouting> RoutingForAddresses(
      const std::optional<urnet::StringList>& addresses) const;
  // Refresh the two tables the inspector joins against, via
  // SdkHost::RequestReliability (ExitsOnly): the host owns the worker, the
  // host-wide single-flight gate and the marshal back to the main loop, so
  // nothing here may call ReadReliability directly — it is several synchronous
  // device rpcs taken under the host lock.
  void RefreshExitRouting();
  void PullThroughput();
  // Re-read every feed and apply ONLY the surfaces whose reading changed.
  // force = apply everything (build, resync, mode change).
  void RefreshFeeds(bool force);
  void RefreshAllPanes() { RefreshFeeds(true); }
  // The provider row's selection and the dns pill's connected country, read
  // together; true when either moved (or `force`).
  bool ReadLocations(bool force);
  // re-reads the peers feed and redraws what shows it; false when the peers are
  // the ones shown
  bool ReadPeers(bool force);
  // The clock-driven fallback for the change feed (see PollFeeds' comment):
  // until MainWindow routes DrawerEvent into OnHostEvent, the page's own clock
  // is the only thing that can keep panes B and C alive.
  void PollFeeds();
  // the fold decision, taken on the width the PANES share (not the toplevel)
  void ApplyFold(bool force);
  // The slow-internet pill to the right end of the rightmost pane's header:
  // pane A's with one pane (Simple Mode, or a narrow Advanced one), pane B's
  // with two, pane C's with three. Moved, never rebuilt, so a fade in flight
  // goes with it.
  void PlaceSlowPill(int panes);
  // the 100ms clock runs only while presenting AND this page is the mapped
  // destination (§5: "skip if window not visible", and a page nobody is
  // looking at must not wake the process ten times a second)
  void UpdateClock();

  // sheets (created on first open against the page's root window)
  // the provider locations globe, which MainWindow owns: only with a session
  void OpenProviderLocations();
  void OpenContractsSheet();
  void OpenSplitRulesSheet();
  void OpenDnsSheet();
  void OpenTransportSheet();  // the client transport policy editor
  Gtk::Window* RootWindow();

  SdkHost& host_;
  // The stale-async guard (CONTRACT.md rule 3): bumped on every reseed and on
  // presentation teardown. A worker completion captures the shared_ptr by
  // value plus the generation it started on and drops itself when they differ,
  // so a refresh in flight across a logout / mode toggle / teardown cannot
  // write into a surface that has since been rebuilt (see RefreshExitRouting).
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);
  // The other half of the guard. epoch_ alone is NOT enough for a completion
  // marshaled back from a worker: reading the epoch means dereferencing a
  // member of this page, so a completion that lands after the page is
  // destroyed would already have touched freed memory to discover it is late.
  // alive_ is held by the completion itself and is tested FIRST.
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);

  bool advanced_ = false;
  bool presenting_ = false;
  bool pageVisible_ = false;  // this destination is the mapped stack child
  bool moreOptionsExpanded_ = false;
  // set the first time a real DrawerEvent lands: the clock-driven poll then
  // drops to a slow safety net instead of carrying the page on its own.
  bool eventsWired_ = false;
  // DESIGNSTYLE "Placeholders, not pop-in": the sections whose data arrives
  // after first paint (the dns readings, the transport legend) hold a skeleton
  // of their settled box until it lands. `dnsSettled_` is "a reading has been
  // taken" — absent settings after that are the unavailable row, before it
  // they are still loading. The clock closes both after kPlaceholderCeilingUs
  // (a daemon that never answers settles on its empty states, not a shimmer).
  bool dnsSettled_ = false;
  gint64 placeholdersSinceUs_ = 0;
  void BeginPlaceholders();
  void SettlePlaceholders();
  int widthDip_ = 1120;
  int foldWidth_ = -1;  // the pane-grid width the current fold was taken on
  bool foldRecheckPending_ = false;
  // THE ONE READING pane A renders from. Every field of it was sampled at one
  // instant by SdkHost::ReadConnectReading, so no part of the status row can
  // describe a different moment than any other part.
  ConnectReading reading_;
  // The one health verdict the LAST render produced, cached so the pane B/C
  // gates that used to test stats_.connected ask the SAME question the
  // headline answered instead of a looser one beside it.
  health::State renderedState_ = health::State::Disconnected;
  // Has a reading ever been applied? Without it the FIRST push — which for a
  // signed-out or idle app equals the default-constructed reading — would be
  // skipped as "unchanged" and the panes would never be seeded.
  bool renderedApplied_ = false;
  // The action the LAST render put on the button, and the answer any caller
  // gets from ConnectActionIsDisconnect(). Written by ApplyConnectStatus from
  // the very expression that sets the label — one reading, one answer.
  bool actionIsDisconnect_ = false;
  bool actionIsRetry_ = false;  // the Failed state's action
  bool disconnectBeside_ = false;  // the Failed state's Disconnect beside Retry
  bool actionIsUpgrade_ = false;  // out of balance with nothing connected
  bool startGateUpgrade_ = false;  // SetStartGateUpgrade
  // THE USER'S INTENT, WHICH THE SDK'S CONNECTION TOKEN DOES NOT CARRY.
  // g_get_monotonic_time() microseconds at the moment a Disconnect press was
  // relayed, or 0 for "no disconnect in flight". Until the session actually
  // reads down, this is the ONLY thing on the page that knows a teardown was
  // asked for: the SDK keeps reporting a selected destination right through a
  // teardown, which is how a Disconnect press used to land on "Connecting to
  // providers". It is the one input to health::Render that does not come from
  // the SDK — and it is bounded (DisconnectIntentLive), so it cannot latch.
  gint64 disconnectRequestedAtUs_ = 0;
  connect_tap::Pending tapPending_ = connect_tap::Pending::None;
  bool resyncOwed_ = false;  // a Resync that met outstanding commands
  LiveStats stats_;
  Glib::ustring daemonNotice_;
  Gtk::Widget* serviceBanner_ = nullptr;
  bool failsafeArmed_ = false;
  bool providerWait_ = false;
  bool serviceKeepsStopping_ = false;
  std::string selectedConnectionId_;

  // ---- the feed caches (§5) --------------------------------------------------
  // Every one is an optional/absent-capable read: with no session the getters
  // return nullopt and the surfaces render "no session", never a zero.
  std::optional<urnet::BlockActionList> blockActions_;
  std::optional<urnet::BlockStats> blockStats_;
  std::optional<urnet::ContractPeerRowList> contractRows_;
  // the split rules controller's snapshot (unloaded with no controller)
  urnet::SplitRulesSnapshot splitRules_;
  std::optional<urnet::DnsResolverSettings> dnsSettings_;
  // the dns resolver's status: nullopt with no device
  std::optional<urnet::DnsResolverStatus> dnsStatus_;
  // §4.1's exit-routing cache, refreshed every 5 s in Advanced Mode. Carried
  // with the SNAPSHOT's own optionality, because on this surface a fabricated
  // zero is the failure mode: nullopt = "no session, or nothing has been read
  // yet / the rpc threw" (UNKNOWN); an EMPTY list is the real answer "this
  // device has no exits". The inspector and the "Exits" figure render those
  // two differently. UI thread only.
  std::optional<urnet::ExitList> exits_;
  std::optional<urnet::DestinationExitList> destinationExits_;
  std::string countryCode_;  // lowercased connected country (dns pill)
  std::string countryName_;
  std::optional<urnet::NetworkPeerList> peers_;  // nullopt = discovery down
  int64_t peerCount_ = 0;
  bool peersOff_ = false;  // SdkHost::PeersListOff
  // the last SelectedLocation reading: the provider row renders from this
  // cache so a peers push does not take SdkHost's lock a second time
  std::optional<urnet::ConnectLocation> selectedLocation_;
  // Cheap value fingerprints of the feeds above: the poll re-reads every
  // second, and a list REBUILD destroys hover/keyboard focus, so a surface is
  // only re-applied when its reading actually changed. -1 = never read.
  uint64_t blockActionsSig_ = ~0ull;
  uint64_t contractRowsSig_ = ~0ull;
  uint64_t splitRulesSig_ = ~0ull;
  uint64_t dnsSig_ = ~0ull;
  uint64_t locationSig_ = ~0ull;
  uint64_t profileSig_ = ~0ull;

  // The top right of the rightmost pane's header, in one pane header at a time
  // (PlaceSlowPill): the slow-internet pill, and the pill stack under it, in
  // one column that moves as one. It shows while either does, so the header
  // spaces it only then, and the stack takes the pill's place while the pill
  // is not up.
  Gtk::Box* topRight_ = nullptr;
  SlowInternetPill* slowPill_ = nullptr;
  ConnectPillStack* pillStack_ = nullptr;
  // the column's visibility following each of the two, cut in the destructor
  sigc::connection slowPillShown_;
  sigc::connection pillStackShown_;
  // the mode pill's toast, over the foot of the hero (OnModePillPressed)
  ConnectPillToast* pillToast_ = nullptr;
  // the status line rendered again at a scheme switch (theme::OnSchemeChanged)
  sigc::connection schemeChanged_;
  // The status the page last showed, in the sdk's words
  // (health::SdkStatusToken), for the pill stack's rules. Unknown, and so no
  // notice and no post-quantum readout, until ApplyConnectStatus has run.
  std::string pillStackStatus_;
  // The profile's window type ("" is Auto) and post-quantum encryption as the
  // connect options last read them (SeedConnectControls), for the pill stack.
  std::string pillWindowType_;
  bool pillPostQuantum_ = false;
  // The daemon's system stop, as the last status that answered said it
  // (SetSystemStopped).
  bool systemStopped_ = false;

  // ---- pane A ---------------------------------------------------------------
  kit::Pane paneA_;
  // The pane's own column, inside an AdwClamp: Simple Mode's 480dip is a
  // MAXIMUM, and set_size_request is a floor (it would make 480 the window's
  // minimum and cap nothing).
  Gtk::Box* paneAContent_ = nullptr;
  GtkWidget* paneAClamp_ = nullptr;
  GtkWidget* heroClamp_ = nullptr;  // hero host MaxWidth 190 (Adv) / 320
  Gtk::Label* statusDot_ = nullptr;
  TapSequenceGate connectedIconTaps_;  // the easter egg's five-tap count on the dot
  Gtk::Label* statusText_ = nullptr;
  Gtk::Label* protectionText_ = nullptr;
  Gtk::Label* trafficHeldText_ = nullptr;
  Gtk::Label* statusReasonText_ = nullptr;
  Gtk::Label* daemonNoticeText_ = nullptr;
  Gtk::Label* serviceKeepsStoppingText_ = nullptr;
  // the two choices of the no-post-quantum-exits notice (owner, 2026-11-24),
  // shown only with it; one writer, ApplyConnectStatus
  Gtk::Box* postQuantumNoticeActions_ = nullptr;
  // the out-of-balance held alert (ApplyBalanceNotice)
  Gtk::Box* heldAlert_ = nullptr;
  Gtk::Label* heldAlertTitle_ = nullptr;    // balance_notice::AlertTitle
  Gtk::Label* heldAlertBody_ = nullptr;     // balance_notice::AlertBody
  Gtk::Box* heldAlertDataActions_ = nullptr;  // Buy data and Redeem (AlertOffersData)
  Gtk::Box* heldAlertRefresh_ = nullptr;    // the refresh line and its Why?
  Gtk::Label* freeRefreshLabel_ = nullptr;  // the alert's first line
  Gtk::Label* heldAlertTraffic_ = nullptr;  // what the traffic is doing
  Gtk::Label* heldAlertDisconnectFirst_ = nullptr;  // paying needs a Disconnect first
  Gtk::Button* heldAlertUpgrade_ = nullptr;
  bool balancePro_ = false;                 // SetBalancePlan
  bool balanceDataLimit_ = false;
  bool balanceConfirming_ = false;
  FreeRefreshTicker freeRefreshTicker_;     // keeps it current while it shows
  Gtk::Label* balanceKindLabel_ = nullptr;  // reserved or used up (ApplyBalanceRecovery)
  // "You'll be reconnected when data is available again." and its Cancel
  Gtk::Box* balanceRecoveryRow_ = nullptr;
  Gtk::Button* balanceRecoveryCancel_ = nullptr;
  // the client limit notice (ApplyClientLimitNotice): its body follows the
  // plan's prompt, Get Pro shows only on a free plan, Manage devices only on Pro
  Gtk::Box* clientLimitAlert_ = nullptr;
  Gtk::Label* clientLimitBody_ = nullptr;
  Gtk::Button* clientLimitUpgrade_ = nullptr;
  Gtk::Button* clientLimitManage_ = nullptr;
  // the Pro features notice (ApplyProFeaturesNotice): its title and body
  // follow the prompt
  Gtk::Box* proFeaturesAlert_ = nullptr;
  Gtk::Label* proFeaturesTitle_ = nullptr;
  Gtk::Label* proFeaturesBody_ = nullptr;
  Gtk::Label* proFeaturesProxyNeeds_ = nullptr;  // the special needs line under it
  // the Pro ending notice (ApplyProEndingNotice): its title names the end
  Gtk::Box* proEndingAlert_ = nullptr;
  Gtk::Label* proEndingTitle_ = nullptr;
  // the low-data notice (ApplyDataLowNotice): its body says what is left
  Gtk::Box* dataLowAlert_ = nullptr;
  Gtk::Label* dataLowBody_ = nullptr;
  // the device clock message (ApplyDeviceClockNotice): the alert, the tap
  // over its two lines, the lines, and the prominent form's close
  Gtk::Box* deviceClockAlert_ = nullptr;
  Gtk::Button* deviceClockTap_ = nullptr;
  Gtk::Label* deviceClockMessage_ = nullptr;
  Gtk::Label* deviceClockDualBoot_ = nullptr;
  Gtk::Button* deviceClockClose_ = nullptr;
  Gtk::Button* hero_ = nullptr;
  ConnectCanvas* canvas_ = nullptr;
  Gtk::Label* locationText_ = nullptr;
  Gtk::Button* locationRow_ = nullptr;
  Gtk::Button* favoriteStar_ = nullptr;
  // the star said the selected location is a favorite
  bool favoriteShown_ = false;
  Gtk::Button* connectBtn_ = nullptr;
  Gtk::Button* failedDisconnectBtn_ = nullptr;  // beside Retry (disconnectBeside)
  Gtk::Button* moreOptionsToggle_ = nullptr;
  Gtk::Box* moreOptionsHost_ = nullptr;
  Gtk::Label* provideDot_ = nullptr;
  Gtk::ToggleButton* provideAuto_ = nullptr;
  Gtk::ToggleButton* provideAlways_ = nullptr;
  Gtk::ToggleButton* provideNetwork_ = nullptr;
  Gtk::ToggleButton* provideNever_ = nullptr;
  bool syncingProvide_ = false;
  Gtk::Label* discoverableText_ = nullptr;
  // "Providing to N clients" under the discoverable line (ProvideLine.hpp):
  // collapsed while there is nothing to say
  Gtk::Label* provideStatsText_ = nullptr;
  // the provider extender row and its description, directly under the provide
  // control's footer line (N7): hidden, never disabled, while the status is
  // absent or the role unsupported
  Gtk::Box* extenderRow_ = nullptr;
  Gtk::Label* extenderDot_ = nullptr;
  Gtk::Label* extenderState_ = nullptr;
  Gtk::Switch* extenderToggle_ = nullptr;
  Gtk::Label* extenderDescription_ = nullptr;
  // the reading the row last drew, so a push that changes nothing is dropped
  extender::ProvideRow extenderRowDrawn_;
  bool extenderRowApplied_ = false;
  // the lag.dev speed tests row and its switch under the Extender row: hidden,
  // never disabled, while the Extender row is hidden or the switch's write has
  // no taker
  Gtk::Box* speedTestsRow_ = nullptr;
  Gtk::Switch* speedTestsToggle_ = nullptr;
  extender::SpeedTestsRow speedTestsDrawn_;
  bool speedTestsApplied_ = false;
  // the router port mapping row and its switch directly under the speed tests
  // row: hidden, never disabled, while the Extender row is hidden or the
  // switch's write has no taker, and off until a reading says otherwise
  Gtk::Box* portMappingRow_ = nullptr;
  Gtk::Switch* portMappingToggle_ = nullptr;
  extender::PortMappingRow portMappingDrawn_;
  bool portMappingApplied_ = false;
  // its status line inside the row, under the description: hidden while the
  // switch is off or the role reports nothing it has a line for
  Gtk::Label* portMappingLine_ = nullptr;
  extender::PortMappingLine portMappingLineDrawn_;
  bool portMappingLineApplied_ = false;
  // the owner's sharing limits (feature 10), directly after the provide group:
  // the group header, the two picker rows, the line of this month's sharing
  // and the help line; hidden, never disabled, while no device takes the
  // limits (N1)
  kit::PaneGroupHeader shareLimitsHeader_;
  Gtk::Widget* shareSpeedRow_ = nullptr;
  Gtk::DropDown* shareSpeedPicker_ = nullptr;
  Gtk::Widget* shareMonthlyRow_ = nullptr;
  Gtk::DropDown* shareMonthlyPicker_ = nullptr;
  Gtk::Label* shareStatusText_ = nullptr;
  Gtk::Label* shareLimitsHelp_ = nullptr;
  // the limits as last read or written (nullopt while no device takes them),
  // and each picker as drawn, whose options a choice is read back from
  std::optional<urnet::ProvideShareLimits> shareLimits_;
  provide_share::Picker shareSpeedDrawn_;
  provide_share::Picker shareMonthlyDrawn_;
  // connect options (§2.8): the 3-item connection-mode segmented control and
  // the two PerformanceProfile toggles, all echo-guarded
  Gtk::ToggleButton* modeAuto_ = nullptr;
  Gtk::ToggleButton* modeWeb_ = nullptr;
  Gtk::ToggleButton* modeStreaming_ = nullptr;
  Gtk::Switch* fixedIpToggle_ = nullptr;
  Gtk::Switch* anonToggle_ = nullptr;
  // the options have shown the stored profile once (SeedConnectControls):
  // until then a change of the advanced settings builds no profile from them
  bool controlsSeeded_ = false;
  // the Advanced row under them: the button, and the chips it shows
  Gtk::Button* advancedRow_ = nullptr;
  Gtk::FlowBox* advancedChips_ = nullptr;
  Gtk::Label* advancedStatus_ = nullptr;
  // the chips drawn, as their json: a snapshot with the same chips draws nothing
  bool advancedChipsDrawn_ = false;
  std::string advancedChipsSig_;
  // network peers: the count line over the peer rows
  Gtk::Label* peersMeta_ = nullptr;
  Gtk::Button* peersLine_ = nullptr;
  Gtk::Label* peersDot_ = nullptr;
  Gtk::Label* peersText_ = nullptr;
  Gtk::Box* peersHost_ = nullptr;
  // the provider count under the headline while pane C, which carries it, is
  // folded, and the Optimize row under it
  Gtk::Stack* providerCountSlot_ = nullptr;
  Gtk::Button* statusCountLine_ = nullptr;
  Gtk::Label* statusCountText_ = nullptr;
  OptimizeRow* optimizeRow_ = nullptr;
  // the second doors to pane C's sheets, shown while pane C is folded
  // (ApplyFold); the DNS and globe doors follow pane C's own rules for them
  Gtk::Box* foldDoorsHost_ = nullptr;
  Gtk::Button* foldDoorDns_ = nullptr;
  Gtk::Button* foldDoorGlobe_ = nullptr;
  Gtk::Switch* blockerToggle_ = nullptr;
  Gtk::Switch* killSwitchToggle_ = nullptr;
  // What urnetworkd says is REALLY in force, under the switch. A dedicated
  // wrapped line: the row's own note is trimmed to one ellipsized line, and a
  // truncated failure disclosure is the same defect as no disclosure.
  Gtk::Label* killSwitchNote_ = nullptr;
  // ONE echo guard around every programmatic control write (§2.8): each
  // handler returns while it is set, so a feed-driven write cannot loop back
  // into the SDK.
  bool updatingControls_ = false;

  // ---- pane B: activity ------------------------------------------------------
  Gtk::Widget* paneBRule_ = nullptr;
  Gtk::Widget* paneCRule_ = nullptr;
  kit::Pane paneB_;
  kit::Pane paneC_;
  TransferChart* remoteChart_ = nullptr;
  // the window's remote traffic by transport, directly under the remote
  // chart; its click opens the transport settings sheet
  TransportBar* transportBar_ = nullptr;
  // Windows' next two rows: the window's providers by address family, fed by
  // the stats push's grid, then the extender network, fed by the device's
  // extender status. Neither is tappable.
  IpFamilyStatusRow* ipFamilyStatusRow_ = nullptr;
  ExtenderPanel* extenderPanel_ = nullptr;
  Gtk::Label* connectionsCount_ = nullptr;
  Gtk::Box* connectionsArea_ = nullptr;
  Gtk::Box* connectionsHost_ = nullptr;
  Gtk::Widget* connectionsEmpty_ = nullptr;
  Gtk::DrawingArea* verdictRatioBar_ = nullptr;
  connection_filter::Ratio verdictRatio_;  // what the bar last drew
  Gtk::ScrolledWindow* connectionsScroll_ = nullptr;
  // the rows on screen. The selection is held by block-action id, never by
  // index: rows move as the feed moves.
  std::vector<ConnectionRow> connectionRows_;
  // the mode the rows on screen were built for (static or selectable)
  bool connectionRowsSelectable_ = false;
  // the activity filter (ConnectionFilter.hpp): the verdict segments, the
  // search field, the group-by-host switch and the Clear in the Connections
  // header, all echo-guarded by updatingControls_; the query is
  // NormalizeQuery's
  Gtk::ToggleButton* verdictAll_ = nullptr;
  Gtk::ToggleButton* verdictBlocked_ = nullptr;
  Gtk::ToggleButton* verdictTunnelled_ = nullptr;
  Gtk::ToggleButton* verdictBypassed_ = nullptr;
  Gtk::Entry* connectionsSearch_ = nullptr;
  Gtk::Button* connectionsClear_ = nullptr;
  Gtk::Switch* connectionsGroupToggle_ = nullptr;
  // the rows' one menu, parented to connectionsArea_ and refilled per open
  Gtk::Popover* rowMenu_ = nullptr;
  connection_filter::Verdict verdictFilter_ = connection_filter::Verdict::All;
  std::string connectionsQuery_;
  bool connectionsGrouped_ = false;

  // ---- pane C: statistics / inspector ----------------------------------------
  Gtk::Box* inspectorGroup_ = nullptr;
  Gtk::Button* inspectorClear_ = nullptr;
  Gtk::Label* inspectorTitle_ = nullptr;
  Gtk::Label* inspectorDot_ = nullptr;
  Gtk::Label* inspectorVerdict_ = nullptr;
  // the quick actions' row and buttons, and the state each was last drawn
  // in: a press acts on exactly what its button showed
  Gtk::Widget* inspectorActions_ = nullptr;
  Gtk::Button* inspectorBlockButton_ = nullptr;
  Gtk::Button* inspectorRouteButton_ = nullptr;
  Gtk::Button* inspectorCopyButton_ = nullptr;
  // the quick actions' confirmations, one at a time
  ToastSlot quickToast_;
  // the fields over Reason and under it, rebuilt on every render
  Gtk::Box* inspectorRowsAbove_ = nullptr;
  Gtk::Box* inspectorRowsBelow_ = nullptr;
  // Reason, built once: its plain value or its link to the split rules
  // sheet, and the reason they were last written with
  Gtk::Widget* inspectorReasonRow_ = nullptr;
  Gtk::Label* inspectorReasonValue_ = nullptr;
  Gtk::Button* inspectorReasonLink_ = nullptr;
  Gtk::Label* inspectorReasonLinkText_ = nullptr;
  Glib::ustring inspectorReasonText_;
  TransferChart* blockedChart_ = nullptr;
  TransferChart* localChart_ = nullptr;
  Gtk::Box* liveStatsGroup_ = nullptr;
  Gtk::Button* providerCountLine_ = nullptr;
  Gtk::Label* providerCountText_ = nullptr;
  Gtk::Box* sessionHost_ = nullptr;
  std::vector<kit::PaneKeyValueRow> sessionRows_;  // sessionHost_'s rows, in order
  Gtk::Box* contractsHost_ = nullptr;
  // contractsHost_'s rows, in order (none while it holds the sentence), and the
  // mode they were built for
  std::vector<ContractRowView> contractRowViews_;
  bool contractRowViewsAdvanced_ = false;
  Gtk::Label* splitRuleCountText_ = nullptr;
  Gtk::Box* splitRulesHost_ = nullptr;
  Gtk::Widget* dnsPillRow_ = nullptr;
  Gtk::Label* dnsPillDot_ = nullptr;
  Gtk::Label* dnsPillText_ = nullptr;
  Gtk::Widget* dnsSummaryRow_ = nullptr;  // "DNS: AdGuard DNS · Ad blocking"
  Gtk::Label* dnsSummaryText_ = nullptr;
  Gtk::Label* dnsNoticeLine_ = nullptr;   // a dropped selection, a failing provider
  Gtk::Button* dnsEditButton_ = nullptr;  // desensitized with no settings
  Gtk::Box* dnsRowsPanel_ = nullptr;
  DnsStatusRow dnsDohRow_;
  DnsStatusRow dnsUnencryptedRow_;
  DnsStatusRow dnsLocalRow_;
  DnsStatusRow dnsFallbackRow_;
  Gtk::Widget* dnsUnavailableRow_ = nullptr;

  // the reused detail sheets (linux-reuse.md: REUSE-AS-IS), built lazily
  // against the page's root window on first open
  std::unique_ptr<ContractsSheet> contractsSheet_;
  std::unique_ptr<SplitRulesSheet> splitRulesSheet_;
  std::unique_ptr<DnsSheet> dnsSheet_;
  std::unique_ptr<TransportSheet> transportSheet_;

  // The shared ~10fps clock (windows: one drawer clock at 100ms): advances the
  // hero's grid-dot transitions, feeds the charts, and drives the feed poll.
  // Started/stopped by presentation state AND by this page being the mapped
  // destination — never by focus.
  sigc::connection tick_;
  int tickCount_ = 0;
};

}  // namespace urnw
