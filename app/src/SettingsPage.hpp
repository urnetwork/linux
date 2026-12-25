// SettingsPage — the SETTINGS destination of the Windows-parity shell
// (windows SettingsPage.{h,cpp} + SettingsSheets.cpp; spec
// docs/parity/settings.md). "Preferences in three columns": three EQUAL
// full-bleed panes separated by 1px rules, every row code-built from the kit
// so the whole destination is one row species per list.
//
//   Pane A "General" — what the app DOES: the General group (product updates,
//     with an email field for a network with no email login, automatic
//     update checks, a check now with the last check's outcome), the
//     Appearance group (Dark, Light or Auto), then
//     the Connections group (kill switch + its
//     two honesty disclosures, blocked locations, VLESS, app split rules, the
//     hotspot proxy, the VPN service row).
//   Pane B "Device" — what this machine IS: the Device group (name, spec),
//     Post Quantum Identity, then Advanced (the advanced-mode toggle and
//     Save logs).
//   Pane C "About" — what the app IS: the version rows (App version opens
//     the bundled release notes, ReleaseNotesSheet.hpp), Licenses, and Stay
//     in touch.
//
// A foldable pane owns no content without a second door (SettingsFold.hpp):
// while About is folded an "About" group at the foot of pane A carries the
// version rows, Licenses and Stay in touch (the default window is narrower
// than About's gate, the attributions some licenses require must never
// depend on the window being wide, and the DePIN Hub and protocol links have
// no other door), and while Device is folded an "Advanced" group after it
// carries the advanced-mode toggle. Exactly one copy of each shows.
//
// Neither the account-subject sections (security / referrals / plan / danger)
// nor Sign out live here: R4 moved them to the ACCOUNT destination's hosts.
// This page owns General/Connections/Device/PQI/Advanced/About only.
//
// THREE INVARIANTS THIS PAGE IS BUILT AROUND:
//
//  1. The advanced-mode toggle is the one writer and it only writes (both of
//     its doors, pane B's and pane A's fold copy). It calls
//     SdkHost::SetAdvancedMode (persist first, publish second) and never
//     applies anything itself; the standing value comes back through the
//     host's handler into SetAdvancedMode(bool) below — the SAME path a
//     disk-restored value takes, so toggle-now and on-at-launch cannot render
//     differently. One echo guard keeps that apply, which writes both, from
//     re-entering the handler as a user edit.
//  2. Every async field terminates in exactly one of six states (FieldState):
//     NoSession / NoDevice / Loading / Loaded / Empty / Failed. NoDevice
//     exists because "signed in but the service is not up" must not say
//     "please login" — that is a lie. A dash is never an answer.
//  3. The kill switch reads BACK rather than trusting a write: it is the one
//     toggle where a wrong state costs privacy. Kill switch == !routeLocal;
//     the inversion lives in SdkHost, never in this view.
//
// Fold table (windows MainWindow::ApplyBreakpoint): >= 1400 dip three panes;
// 900..1399 About folds; < 900 Device folds too and only General remains.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <vector>
#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "AppSplit.hpp"
#include "PaneKit.hpp"
#include "ProFeaturesNotice.hpp"
#include "SdkHost.hpp"
#include "Ui.hpp"
#include "UpdateChecker.hpp"
#include "sidecar/settings/SettingsRows.hpp"

namespace urnw {

// Reused sheets (docs/parity/linux-reuse.md): the provider-identities list
// already exists in this tree and is opened as-is.
class ProviderIdentitiesSheet;
// Built for this destination, file-local to SettingsPage.cpp (spec §6.1/§6.2).
class SettingsDeviceNameSheet;
class SettingsBlockedLocationsSheet;
class SettingsExcludedExitLocationsSheet;
class LicensesSheet;
// The bundled release note, which the App version row opens
// (ReleaseNotesSheet.hpp).
class ReleaseNotesSheet;
// The VLESS editor (VlessSheet.hpp); the login screen's network sheet opens
// its own instance for the same space.
class VlessSheet;
// The app rules (AppSplitSheet.hpp, the sdk's AppSplitViewController).
class AppSplitSheet;
// The hotspot proxy the daemon runs for the devices on this computer's
// hotspot (HotspotProxySheet.hpp).
class HotspotProxySheet;

// §2.1 — the six terminal states of every async field on this destination and
// its sheets. NoDevice is NOT a nicety: "signed in but the service is not up"
// rendered as "please login" is a lie, and a dash cannot distinguish nothing
// from not-loaded from failed. Namespace scope because the page and its two
// sheets all terminate in it.
enum class SettingsFieldState { NoSession, NoDevice, Loading, Loaded, Empty, Failed };

class SettingsPage : public Gtk::Box {
 public:
  explicit SettingsPage(SdkHost& host);
  ~SettingsPage() override;

  // nav-select + auth-change API loads (windows LoadSettings, which fires on
  // navigation to Settings AND to Account). Bumps the stale-async epoch, then:
  // local device state with no round trips, and — only with a session — the
  // preferences and device-info reads. With no session every server-backed
  // field lands on NoSession and NOTHING is left on a spinner. This no-session
  // branch IS the Settings-owned half of windows ResetForSignOut (the account
  // half lives on the Account destination).
  void Load();

  // The D5 apply path: MainWindow's advanced-mode handler calls this with the
  // standing value (bind-then-replay, so a disk-restored true is never lost).
  // Writes both toggles under the echo guard so the apply cannot echo back
  // out through SdkHost as a user edit.
  void SetAdvancedMode(bool on);

  // The Appearance setting's value in force (the host's handler, through
  // MainWindow): the segmented row shows it under its echo guard. The row's
  // toggles only write (SdkHost::SetAppearance) and never apply anything.
  void SetAppearance(theme::Appearance appearance);

  // The window's updater (UpdateChecker.hpp). The auto-check toggle writes
  // its preference through it, Check now asks it for a check, and every
  // snapshot it publishes is replayed into the line under Check now (the last
  // check's outcome) and the "Update available" row: Install / Relaunch for
  // the AppImage, the release page plus the package-manager command for every
  // other install. Bind-then-replay, like the advanced-mode handler.
  void SetUpdateChecker(UpdateChecker* checker);
  void ApplyUpdate(const UpdateChecker::Snapshot& snap);

  // The spec's pane-fold table (1400 / 900 dip). A folded pane is hidden
  // together with its rule — never left as a zero-width column.
  void ApplyBreakpoint(int widthDip);

  // Whether app rules can take effect on this machine, as urnetworkd's status
  // says (AppSplit.hpp; MainWindow's health poll). While it is unavailable the
  // App split rules row says so under its title; the sheet draws the
  // controller's availability, which SdkHost takes from the same status.
  void SetAppSplit(const appsplit::State& state);
  // What the row that leads to hosted proxies does, as the server reports them
  // (ProFeaturesNotice.hpp): its note, and whether a click opens the ur.io page
  // or the window's Get Pro.
  void SetHostedProxiesEntry(pro_features::Entry entry);
  // The app rules controller's snapshot changed, or a device came or went:
  // the row's note and an open sheet are drawn again.
  void OnAppSplitEvent();

  // PUBLIC because the Network destination's detail pane is a SECOND door to
  // the same sheet; the blocked list is a network-API read this page owns.
  void ShowBlockedLocationsSheet();
  void OpenBlockedLocationsSheet();  // once the account's sign-in is there
  void SetBlockedLocationsAuthEpoch(uint64_t epoch);
  // `over`: a sheet it opens over (the Advanced editor's Excluded locations
  // row); none is the window
  void ShowExcludedExitLocationsSheet(Gtk::Window* over = nullptr);

  // The one-time product-updates prompt's Open Settings (ReengageHost), once
  // the window has navigated here (so Load ran): the General pane opens at
  // the product-updates row, the email field takes the focus when the read
  // shows it, and a tick turned on in this visit records the prompt as where
  // it was turned on. The next Load (a navigation, a sign-in or -out) ends
  // the visit.
  void ShowProductUpdatesFromPrompt();
  // Settings came to the front of the user again: the preferences are read
  // again, quietly, because an address is confirmed from the mail, outside
  // the app.
  void RefreshPreferences();

  // Feed slots the window's DrawerEvent dispatcher forwards (already
  // marshalled onto the GTK loop). RouteLocal keeps the kill switch honest
  // when it is changed from the connect surface; ProviderIdentities cascades
  // into the identities sheet while it is open.
  // TODO(sdk-wiring): SdkHost::SetSettingsObserver — a dedicated slot so this
  // page does not ride the drawer feed once the host grows one.
  void OnRouteLocalEvent();
  void OnProviderIdentitiesEvent();
  // The hotspot proxy's status changed, a device came or went, or the command
  // queue settled: the Hotspot proxy sheet re-reads the status while it
  // shows.
  void OnHotspotProxyEvent();
  // The Hotspot proxy sheet, shown: a join notification's click
  // (MainWindow::OpenHotspotProxyLink).
  void OpenHotspotProxySheet() { ShowHotspotProxySheet(); }
  // The earnings email row's controller told a change, or closed (the host's
  // SetEarningsEmailHandler, already marshalled onto the GTK loop): the row is
  // drawn again from it.
  void OnEarningsEmailEvent() { ApplyEarningsEmail(); }

  // The snackbar surface belongs to the shell (windows binds SettingsPage's
  // snackbar_ to the SUPPORT destination's InfoBar — a flagged quirk this port
  // deliberately fixes by emitting to the window-level bar). error=true is the
  // persistent treatment (Warning/Error stay until dismissed).
  std::function<void(const Glib::ustring& message, bool error)> on_snackbar;
  // "Notify me when my internet is slow" changed (already saved): the window
  // applies it to the notification at once.
  std::function<void(bool on)> on_slow_internet_notify;

  // Whether the system service is there for what was just pressed. False brings the
  // dialog that sets it up in its place (ServiceSetup.hpp).
  std::function<bool()> on_require_service;
  // Both doors to Blocked locations use the window's sheet guard.
  std::function<bool()> sheet_open;
  std::function<void(bool open)> on_sheet_open_changed;
  // "Trial reminder" changed (already saved): the window applies the sdk's
  // reminder plan at once.
  std::function<void(bool on)> on_trial_reminder;
  // "Data and plan alerts" changed (already saved): off withdraws the low-data
  // and Pro ending notifications at once (DataPlanAlerts.hpp).
  std::function<void(bool on)> on_data_plan_alerts;
  // "Connection reminders" changed (the sdk has it already): the window plans
  // the reminders again (ReengageHost).
  std::function<void(bool on)> on_reminders_changed;

  // The auto-connect offer (ReengageHost), the one door to two of these
  // settings outside this page. Linux connects automatically with both on:
  // Launch URnetwork on system startup, so a sign-in starts the app, and
  // Connect automatically when the app starts, so that start connects.
  // Whether this install can offer it: launch at startup can be set (the
  // daemon package's template is there). Without it there is no sign-in
  // launch to offer.
  static bool LaunchAtStartupAvailable();
  // Both are on already.
  static bool AutoConnectOn();
  // The offer's Turn on, the user's tap as each switch is: each turned on by
  // its own switch's write, and both rows then show what was saved.
  void TurnOnAutoConnect();
  // Device > Manage devices: the window's device list (ManageDevicesSheet),
  // where a removal frees a slot of the network's concurrent client limit.
  std::function<void()> on_open_manage_devices;
  // Runs what it is given once the app has the account's sign-in, which the window asks
  // for where there is none (AccountSignIn.hpp).
  std::function<void(std::function<void()> then)> with_account_sign_in;
  // Stay in touch > Rate URnetwork: the feedback page. The row shows while the
  // sidecar's shell has Support's place for the conversation (ShowSurveyRow).
  std::function<void()> on_open_survey;
  void ShowSurveyRow(bool shown);
  // Whether the app itself receives this computer's mail and runs Bot here: what quitting
  // it ends then stands under the switch that starts it with the computer.
  void ShowStartupLine(bool runsHere);
  // The sidecar's rows, in their titled groups after Connections: which there are is
  // its shell's to say (sidecar/settings/SettingsRows.hpp). None without it.
  void ShowSidecarRows(std::vector<sidecar::SettingsGroup> groups);
  std::function<void(const sidecar::Route& route)> on_open_sidecar_row;
  // The hosted proxies row of an account that needs Pro for one: the window's
  // Get Pro.
  std::function<void()> on_hosted_proxies_upgrade;

 private:
  // ---- construction --------------------------------------------------------
  void BuildGeneralSection(Gtk::Box& host);
  void BuildAppearanceSection(Gtk::Box& host);
  void BuildConnectionsSection(Gtk::Box& host);
  void BuildDeviceSection(Gtk::Box& host);
  void BuildIdentitySection(Gtk::Box& host);
  void BuildAdvancedSection(Gtk::Box& host);
  void BuildAdvancedFoldSection(Gtk::Box& host);
  Gtk::Switch* AddAdvancedModeToggle(Gtk::Box& host);
  // The version rows and Stay in touch, each built twice like Licenses.
  void BuildVersionSection(Gtk::Box& host);
  void BuildStayInTouchSection(Gtk::Box& host);
  std::vector<Gtk::Widget*> surveyRows_;
  Gtk::Box* sidecarRows_ = nullptr;
  std::vector<sidecar::SettingsGroup> sidecarGroups_;
  // The "Licenses" row (built twice: in About, and in pane A's fold copy).
  void AddLicensesRow(Gtk::Box& host);

  // ---- loads ---------------------------------------------------------------
  // No round trips: client id off the device, kill switch off LocalState.
  // Runs at build time and on every Load().
  void ApplyLocalDeviceState();
  // accountPreferencesGet -> the product-updates row. Quiet (a re-read of a
  // row on screen): no Loading line, and a failure leaves a row that shows
  // an earlier read as it is.
  void LoadPreferences(bool quiet = false);
  void LoadDeviceInfo();   // getNetworkClients -> this client's name + spec

  // ---- handlers ------------------------------------------------------------
  void OnProductUpdatesToggled();
  // The tick of the row with the email field: on with the field's address
  // (the sdk checks it first), or off.
  void OnProductUpdatesEmailToggled();
  // Sends the email row's change (urnet::newProductUpdatesSetArgs, with the
  // consent's context) and rebuilds the row from the answer.
  void SendProductUpdates(bool checked, const std::string& email);
  // The one writer of the row from the sdk's view: the tick, and for a
  // network with no email login the field, the confirmation's state line and
  // its resend.
  void RereadProductUpdates(std::function<void(std::optional<urnet::ProductUpdatesView>)> done);
  void ApplyProductUpdatesView(const urnet::ProductUpdatesView& view);
  // What may change now: nothing while a change is in flight, and the field
  // only while the tick is off (on, it shows the address on file).
  void ApplyProductUpdatesSensitivity();
  // The line under the field for a refusal (urnet::ProductUpdatesEmailError*);
  // "" clears it.
  void ShowProductUpdatesError(const std::string& code);
  // Fills the field under its echo guard; what the user typed is replaced.
  void FillProductUpdatesEmail(const std::string& email);
  void OnKillSwitchToggled();
  // The one writer for the "what is actually in force" line under the switch.
  // Deliberately never touches the switch: the switch is the request.
  void ApplyKillSwitchState();
  void OnAdvancedModeToggled(Gtk::Switch& source);
  void SaveLogsToFile();
  void ConfirmUninstallService();

  // ---- sheets --------------------------------------------------------------
  Gtk::Window* RootWindow();  // the transient parent, resolved lazily
  void ShowDeviceNameSheet();
  void ShowAppSplitRulesSheet();
  // The App split rules row's note: not available here (appSplit_), else what
  // the rules do (the controller's AppMode).
  void DrawAppSplitNote();
  void ShowHotspotProxySheet();
  void ShowIdentitySheet();
  void ShowLicensesSheet();
  void ShowReleaseNotesSheet();
  void ShowVlessSheet();

  // ---- helpers -------------------------------------------------------------
  void Snack(const Glib::ustring& message, bool error);

  SdkHost& host_;
  // stale-async guard: bumped by Load() and the destructor; a completion
  // carrying an older value is dropped before it touches the page
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);

  // ---- the pane shell ------------------------------------------------------
  kit::Pane paneA_;  // General
  kit::Pane paneB_;  // Device
  kit::Pane paneC_;  // About
  Gtk::Widget* ruleB_ = nullptr;  // A | B
  Gtk::Widget* ruleC_ = nullptr;  // B | C
  // three EQUAL columns: a horizontal size group pins the panes to one
  // request, hexpand then splits the remainder evenly between them
  Glib::RefPtr<Gtk::SizeGroup> paneSizes_;
  int lastFold_ = -1;  // 3 / 2 / 1 panes; -1 = never applied
  // pane A's second doors: the About group (version rows, Licenses) while
  // pane C is folded, the Advanced group (the toggle) while pane B is
  Gtk::Box* aboutFoldHost_ = nullptr;
  Gtk::Box* deviceFoldHost_ = nullptr;

  // ---- Pane A: General -----------------------------------------------------
  Gtk::Switch* productUpdates_ = nullptr;
  Gtk::Label* productUpdatesState_ = nullptr;
  Gtk::Widget* productUpdatesStateRow_ = nullptr;  // hidden when the line is empty
  bool applyingPreference_ = false;  // echo guard: the load writes IsOn
  bool preferencesLoaded_ = false;   // the toggle is inert until the value is known
  // The email field's block under the tick (sdk product_updates_email.go),
  // for a network with no email login (ProductUpdatesView.ShowsEmail), whose
  // product updates have nowhere to go without an address: the field, the
  // consent line under it, why the tick stayed off, and the confirmation's
  // state with its resend. A network that signs in with an email keeps the
  // plain tick and its behaviour.
  Gtk::Widget* productUpdatesEmailRow_ = nullptr;
  Gtk::Entry* productUpdatesEmail_ = nullptr;
  // with the tick's label, the consent text the server records
  // (urnet::ProductUpdatesConsentTextVersion): never reworded, hidden or
  // trimmed while the field shows
  Gtk::Label* productUpdatesConsent_ = nullptr;
  Gtk::Label* productUpdatesError_ = nullptr;   // an alert, hidden when empty
  Gtk::Label* productUpdatesStatus_ = nullptr;  // pending or confirmed, else hidden
  Gtk::Button* productUpdatesResend_ = nullptr;  // with the pending line
  urnet::ProductUpdatesView productUpdatesView_;  // the row as last built
  bool productUpdatesUpdating_ = false;  // a change of the email row in flight
  bool applyingProductUpdatesEmail_ = false;  // echo guard: a fill is no typing
  // typed since the field was last filled: a re-read keeps it while the tick
  // is off
  bool productUpdatesEmailEdited_ = false;
  // where a tick turned on now is recorded as turned on
  // (urnet::ProductUpdatesSurface*): the prompt's, for the visit it opened
  std::string productUpdatesSurface_ = urnet::ProductUpdatesSurfaceSettings;
  // the prompt's visit: the field takes the focus once a read shows it
  bool focusProductUpdatesEmail_ = false;
  // The email row's change outlives a reload of the page, so its answer lands
  // in the row it changed: bumped by a sign-out and the destructor only.
  std::shared_ptr<uint64_t> productUpdatesEpoch_ = std::make_shared<uint64_t>(0);
  // The earnings email switch beside product updates (owner 2026-12-09),
  // drawn whole from the sdk's row (SdkHost::CurrentEarningsEmail) at each
  // change: hidden unless the row shows, at the server's setting, insensitive
  // while a change is on its way, and over the line for a change that failed.
  // The switch only asks; the server's answer moves it.
  Gtk::Switch* earningsEmail_ = nullptr;
  Gtk::Widget* earningsEmailRow_ = nullptr;
  Gtk::Label* earningsEmailError_ = nullptr;      // an alert, hidden when empty
  Gtk::Widget* earningsEmailErrorRow_ = nullptr;  // hidden with the line
  bool applyingEarningsEmail_ = false;  // echo guard: a redraw is no tap
  void ApplyEarningsEmail();
  void OnEarningsEmailToggled();
  // Local preference (trial_reminder::kEnabledPrefKey), on by default: sole
  // writer, no echo guard.
  Gtk::Switch* trialReminder_ = nullptr;
  // Local preference (plan_alerts::kAlertsPrefKey), on by default: sole
  // writer, no echo guard. The notifications only, never the in-app alerts.
  Gtk::Switch* dataPlanAlerts_ = nullptr;
  Gtk::Switch* autoCheckUpdates_ = nullptr;
  // Launch URnetwork on system startup (LaunchAtStartup.hpp): the user's
  // autostart entry, so no session gate and no pref; the row hides without
  // the template.
  Gtk::Switch* launchAtStartup_ = nullptr;
  Gtk::Widget* launchAtStartupRow_ = nullptr;
  Gtk::Widget* startupLineRow_ = nullptr;
  bool runsHere_ = false;
  bool applyingLaunchAtStartup_ = false;  // echo guard
  void ApplyLaunchAtStartup();
  void OnLaunchAtStartupToggled();
  // Check now, and the state line under it that says what the last check came
  // to (hidden while there is nothing to say); one writer, ApplyUpdateState.
  Gtk::Button* checkNow_ = nullptr;
  Gtk::Label* updateState_ = nullptr;
  Gtk::Widget* updateStateRow_ = nullptr;
  sigc::connection holdEnd_;  // re-reads the line when GitHub's hold ends
  void ApplyUpdateState(const UpdateChecker::Snapshot& snap);
  // The update notice (hidden until a newer release is known): a two-line row
  // whose action verb follows the checker's phase, plus a selectable prose
  // row carrying the command or the saved file's path.
  UpdateChecker* updates_ = nullptr;
  UpdateChecker::Snapshot updateSnapshot_;  // what the button acts on
  Gtk::Widget* updateRow_ = nullptr;
  Gtk::Label* updateTitle_ = nullptr;
  Gtk::Label* updateNote_ = nullptr;
  Gtk::Button* updateButton_ = nullptr;
  Gtk::Widget* updateCommandRow_ = nullptr;
  Gtk::Label* updateCommand_ = nullptr;
  void OnUpdateButton();
  void OpenLink(const std::string& url);

  // ---- Pane A: Appearance -------------------------------------------------
  // Dark | Light | Auto, the app's segmented control (linked toggles)
  Gtk::ToggleButton* appearanceDark_ = nullptr;
  Gtk::ToggleButton* appearanceLight_ = nullptr;
  Gtk::ToggleButton* appearanceAuto_ = nullptr;
  bool applyingAppearance_ = false;  // echo guard: SetAppearance writes the toggles

  // ---- Pane A: Connections -------------------------------------------------
  // Local preference (prefs::kConnectOnLaunchKey), written by its switch and
  // by the offer's Turn on (TurnOnAutoConnect), which shows it here again
  // under the echo guard.
  Gtk::Switch* connectOnLaunch_ = nullptr;
  bool applyingConnectOnLaunch_ = false;  // echo guard
  void ApplyConnectOnLaunch();
  // Local preference (slow_internet::kNotifyPrefKey), no echo guard: its
  // switch is the sole writer.
  Gtk::Switch* slowInternetNotify_ = nullptr;
  // Connection reminders: the sdk keeps the switch with the network space's
  // settings (urnet::ReengageInApp), on by default, so a sign-out turns it on
  // again; read again on every Load, written under an echo guard.
  Gtk::Switch* reminders_ = nullptr;
  bool applyingReminders_ = false;  // echo guard
  void ApplyReminders();
  void OnRemindersToggled();
  Gtk::Switch* killSwitch_ = nullptr;
  bool applyingKillSwitch_ = false;  // echo guard
  // What is REALLY in force (SdkHost::KillSwitchStatus), rendered under the
  // switch. Hidden while the switch is off — there is nothing to disclose.
  Gtk::Label* killSwitchState_ = nullptr;
  Gtk::Widget* killSwitchStateRow_ = nullptr;
  // the WHOLE row hides together (a caption pointing at a hidden button is
  // worse than no row at all)
  Gtk::Box* serviceRowHost_ = nullptr;
  Gtk::Button* serviceUninstall_ = nullptr;

  // ---- Pane B: Device ------------------------------------------------------
  kit::PaneTwoLineRowButton deviceNameRow_;
  Gtk::Label* deviceSpecValue_ = nullptr;
  std::string clientId_;    // "" with no device
  std::string deviceName_;  // cached for the edit sheet's prefill

  // ---- Pane B: Advanced ----------------------------------------------------
  Gtk::Switch* advancedMode_ = nullptr;
  Gtk::Switch* advancedModeFold_ = nullptr;  // pane A's copy (deviceFoldHost_)
  bool applyingAdvancedMode_ = false;  // re-entrancy guard on the apply path, both toggles

  // ---- sheets --------------------------------------------------------------
  std::unique_ptr<SettingsDeviceNameSheet> deviceNameSheet_;
  std::unique_ptr<SettingsBlockedLocationsSheet> blockedSheet_;
  sigc::connection blockedSheetVisibility_;
  // SdkHost starts at epoch zero. MainWindow forwards its verified replacements.
  uint64_t blockedLocationsAuthEpoch_ = 0;
  std::unique_ptr<SettingsExcludedExitLocationsSheet> excludedExitSheet_;
  std::unique_ptr<ProviderIdentitiesSheet> identitiesSheet_;
  std::unique_ptr<LicensesSheet> licensesSheet_;
  std::unique_ptr<ReleaseNotesSheet> releaseNotesSheet_;
  std::unique_ptr<VlessSheet> vlessSheet_;
  std::unique_ptr<AppSplitSheet> appSplitSheet_;
  // The App split rules row's note (null where the row is hidden) and the
  // availability it draws (SetAppSplit).
  Gtk::Label* appSplitNote_ = nullptr;
  appsplit::State appSplit_;
  // The hosted proxies row and what it does (SetHostedProxiesEntry).
  kit::PaneTwoLineRowButton cloudProxiesRow_;
  pro_features::Entry hostedProxiesEntry_ = pro_features::Entry::Unchanged;
  std::unique_ptr<HotspotProxySheet> hotspotProxySheet_;
  std::unique_ptr<Gtk::Window> confirmDialog_;  // the uninstall confirmation
};

}  // namespace urnw
