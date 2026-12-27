// GTK4 (gtkmm4) main window. Auth pages (email-first sign-in with authLogin
// account discovery, password step, create network, verify, password reset)
// and home, toggled through a Gtk::Stack by auth state and the
// login-flow navigation; wired directly to the single-process SdkHost. SDK
// callbacks are marshaled onto the GTK main loop with PostToMain (Ui.hpp).
// libadwaita widgets (AdwHeaderBar, AdwViewStack, C API) are layered in as the
// UI grows to full parity; this subset uses gtkmm widgets so it compiles
// standalone. SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "AdvancedSheet.hpp"
#include "ApiKeysPage.hpp"
#include "AuthLogout.hpp"
#include "AuthViews.hpp"
#include "BrowserSignInGate.hpp"
#include "ConnectPage.hpp"
#include "DataInfoSheet.hpp"
#include "DataPlanAlerts.hpp"
#include "DeviceClock.hpp"
#include "EventGate.hpp"
#include "FailsafeNotice.hpp"
#include "HomeShell.hpp"
#include "InsufficientBalanceNotice.hpp"
#include "AccountPage.hpp"
#include "AccountSignInGate.hpp"
#include "SheetsAside.hpp"
#include "DeveloperPage.hpp"
#include "EarningsPage.hpp"
#include "NetworkPage.hpp"
#include "SettingsPage.hpp"
#include "UpdateChecker.hpp"
#include "SupportPage.hpp"
#include "LocationOverride.hpp"
#include "LocationsSheet.hpp"
#include "LoginCarousel.hpp"
#include "ManageDevicesSheet.hpp"
#include "NetworkServerSheet.hpp"
#include "ConnectionRegion.hpp"
#include "ConnectionRegionSheet.hpp"
#include "Onboarding.hpp"
#include "ProFeaturesNotice.hpp"
#include "ProviderLocationsSheet.hpp"
#include "RedeemCodeSheet.hpp"
#include "ReferralsPage.hpp"
#include "ConnectTap.hpp"
#include "SdkHost.hpp"
#include "SeedphraseSheet.hpp"
#include "ServiceSetup.hpp"
#include "SessionsPage.hpp"
#include "SlowInternet.hpp"
#include "SsoButtons.hpp"
#include "TeamSignInPart.hpp"
#include "sidecar/account/TeamRepair.hpp"
#include "ProCelebration.hpp"
#include "GuestConversionSheet.hpp"
#include "PlanChangeSheet.hpp"
#include "ReengageHost.hpp"
#include "SubscriptionBalance.hpp"
#include "SuspendClock.hpp"
#include "TrialReminder.hpp"
#include "UpgradeSheet.hpp"
#include "UrMotion.hpp"
#include "sidecar/ComputeBar.hpp"
#include "sidecar/ComputeBarFeed.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/ScreenWindow.hpp"
#include "sidecar/ShellFrame.hpp"
#include "sidecar/account/DeletedNetwork.hpp"
#include "sidecar/account/LeftData.hpp"
#include "sidecar/account/SignOutAsk.hpp"

namespace urnw {

class MainWindow : public Gtk::ApplicationWindow {
 public:
  explicit MainWindow(SdkHost& host);
  ~MainWindow() override;

  // THE ACTION IS A PARAMETER. `disconnect` is the action that wrote the label
  // the user clicked, carried with the press by ConnectPage::on_connect_action.
  // It is not re-derived here, because this window's own answer (connected_ =
  // SdkHost::Connected(), which additionally requires the DeviceRemote to be
  // bound to the CURRENT control session) is a different, stricter question
  // than the one the page put on the button — and in every state where they
  // disagree, re-deriving turns a Disconnect press into a connection attempt.
  void ToggleConnect(bool disconnect);
  // The no-argument form is for callers with NO button in front of the user —
  // the tray menu — which must therefore ask the page what the press means.
  void ToggleConnect();
  // the Failed state's press: disconnect, then connect to the same selection
  void RetryConnect();
  bool connected() const { return connected_; }
#ifdef UR_DEVELOPER_SHELL
  // The sidecar's shell opens or closes while the app runs, as its gate has it.
  void ShowShellPreview(bool open) { sidecar_->ShowPreview({}, open); }
#endif
  // The out-of-balance notification's Disconnect button ("app." +
  // kBalanceNoticeDisconnectAction, registered in main.cpp). Disconnect only:
  // it never starts a connection.
  static constexpr const char* kBalanceNoticeDisconnectAction = "balance-notice-disconnect";
  void DisconnectFromBalanceNotice();
  // The one-tap Bittensor key's Key screen, on Earnings: Back up first (sign
  // out, account deletion) and the reminder's notification ("app." +
  // BittensorKeyHost::kReminderAction, registered in main.cpp). Signed out:
  // nothing.
  void OpenEarningsKeyScreen();
  // The Top 200 claim's notification (SnFleetClaimHost::kReminderAction): shows
  // the window on Earnings, with the Top 200 screen open.
  void OpenTop200Claim();
  // The trial reminder's notification ("app." + kTrialReminderAction,
  // registered in main.cpp): the window, on Account, where the plan and the
  // trial show. Signed out: the window alone.
  static constexpr const char* kTrialReminderAction = "trial-reminder";
  void OpenTrialReminder();
  // The hotspot proxy's join notification ("app." + kHotspotProxyLinkAction,
  // registered in main.cpp, its target the event's link): the window, on
  // Settings, with the Hotspot proxy sheet shown and the controller told the
  // link, so its device comes first. A link the sdk does not read as the
  // devices screen's is dropped. Signed out: the window alone.
  static constexpr const char* kHotspotProxyLinkAction = "hotspot-proxy-link";
  static constexpr const char* kHotspotProxyLinkTargetType = "s";
  void OpenHotspotProxyLink(const Glib::VariantBase& target);
  // A notification of the sidecar's (sidecar/NoticeTarget.hpp): the window, on the page
  // it is about. Signed out, or the shell closed: the window alone.
  void OpenSidecarNotice(const Glib::VariantBase& target);
  // Closing just hid the window to the tray: the first time ever, a
  // notification says the app is still running there (TrayPolicy.hpp).
  void NoteHiddenToTray();
  // The window's size and maximized state, for the next run to open at
  // (WindowGeometry.hpp): when the window closes, when the app quits, and
  // shortly after a resize.
  void SaveGeometry();
  // The screenshot hook (main.cpp URNETWORK_SHOOT) renders this window when a
  // URNW_ONBOARDING_PREVIEW review has it open, else null.
  Gtk::Window* PreviewSheet() const { return onboarding_ ? onboarding_.get() : nullptr; }
  // The tray: the session (its Connect/Disconnect item), whether a provider
  // is proven (its icon) and the state's words (its tooltip), on change.
  // `hasStatus`: signed in, so there is a connection status to act on; the
  // tray offers no Connect/Disconnect without one (tray_policy::ConnectItemFor).
  std::function<void(bool sessionUp, bool proven, const std::string& status, bool hasStatus)>
      on_tray_state;
  // The tray's recovery items (failsafe_notice::TrayRecoveryFor), pushed from
  // the health poll when they change.
  std::function<void(failsafe_notice::TrayRecovery)> on_tray_recovery_change;
  // Quits as the tray's Quit does.
  std::function<void()> on_quit;
  // The two items' actions, for a session this window does not hold: stop the
  // daemon's tunnel, and turn the kill switch off.
  void ForceTunnelOff();
  void LiftKillSwitch();
  // The tray's slow-internet icon level (1 to 4, 0 for none) and its tooltip
  // line ("Slow internet"), on change (Tray::SetSlow).
  std::function<void(int level, const std::string& text)> on_tray_slow;
  // The tray's device clock line in its tooltip (DeviceClock.hpp): the message
  // while it shows, "" for none, on change (Tray::SetDeviceClock).
  std::function<void(const std::string& text)> on_tray_clock;
  // Settings' "Notify me when my internet is slow": off withdraws the
  // notification at once and posts none.
  void SetSlowInternetNotify(bool on);
  // The app is ending: the slow-internet notification goes with it, and none
  // is posted after.
  void WithdrawSlowInternetNotice();

  // ---- in-app re-engagement (ReengageHost) ----------------------------------
  // An autostart launch (main.cpp's serve): a connection reminder that came
  // due while the app was not running is posted now.
  void OnAutostartLaunch();
  // The connection reminder's notification was clicked ("app." +
  // ReengageHost::kReminderAction, registered in main.cpp, with its target):
  // the window shows on Connect, and the sdk hears which reminder it was.
  void OpenFromReengageReminder(const Glib::VariantBase& target);
  // The app begins to end (main.cpp's endApp): a connection still up is
  // recorded, and no reminder is posted after.
  void NoteAppEnding();

 private:
  void BuildChrome();         // 48px title bar: 20px app icon + PP NeueBit wordmark
  void BuildLogin();          // initial step: user auth discovery + the other entry points
  void BuildPasswordStep();   // password step of the email-first login
  void BuildSeedphraseStep(); // sign in with a 12/24-word phrase (windows parity)
  void BuildInstantStep();    // instant (seedphrase-only) account (windows parity)
  void BuildHome();
  // StartTunnel + render the daemon session state. "Daemon unreachable" and
  // "daemon too old" are DISTINCT actionable lines (MIGRATION.md) — the same
  // gray treatment as the app's other unavailable states, never a blank.
  // Once the tunnel is up it is pointed at `target`, or at the best available
  // provider when the target is none or flagged best available: a tunnel with
  // no destination installs routes, DNS and the filter and then carries
  // nothing, while looking identical to a working one.
  // `reason` names the gesture in the journal (a static string).
  //
  // The start and the connect are queued (SdkHost::StartAndConnect), so this
  // returns at once and the tap shows connecting meanwhile (connect_tap); the
  // notice is shown once the start's outcome is back (ShowStartOutcome).
  void StartTunnelUi(const char* reason, const std::optional<urnet::ConnectLocation>& target);
  // The same, to the location selected when the start runs (the Connect
  // button, the tray, connect on launch, a sign-in, Retry). Read on the worker
  // before the start, because a start that builds a new device answers
  // SelectedLocation from that device.
  void StartTunnelUi(const char* reason);
  // `gesture` is the press's kind for the start gate (urnet::ConnectGesture*).
  void StartTunnelUi(const char* reason, const char* gesture,
                     const SdkHost::ConnectTarget& target);
  // The start's notice, from what it came to: a distinct line per daemon
  // failure, and none for a start that went through.
  void ShowStartOutcome(const SdkHost::StartOutcome& outcome);
  // A tap's own state, until the command queue settles (connect_tap.hpp):
  // folded into the tray's and the page's readings.
  void NoteTap(connect_tap::Pending pending);
  // The last connect or disconnect command applied: the tap's state ends and
  // the device's reading lands, whatever device work is still queued.
  void OnTapSettled(const ConnectReading& reading);
  // The queue settled: the latest reading, the feeds the GTK thread held back
  // meanwhile, and the drawer events it deferred, all land.
  void OnCommandsSettled(const ConnectReading& reading);
  void BuildAuthPages();  // create network / verify / password reset
  void OnGetStarted();  // authLogin discovery -> password / create / inline error
  void OnSignIn();
  void OnUseCode();     // auth-code login: a modal sheet, not an inline field
  // A single sign-on stack button (Google and Apple through their own web
  // flow, Microsoft and X through the api's; SdkHost::SignInWithSso).
  void OnSso(const std::string& provider);
  // ---- signing in through a Team (TeamSignIn.hpp) ---------------------------
  // Its part of a sign-in page; the window tells every one of them.
  TeamSignInPart* MakeTeamPart(TeamSignInPart::Place place);
  // It changed, or the sign-in pages came or went.
  void ShowTeamSignIn();
  // An admin lets the person in first, or their account wasn't linked: told
  // before their own sign-in goes on.
  void ShowTeamNotice();
  // An Owner whom the Team's provider keeps out repairs it (TeamRepair.hpp).
  void OpenTeamRepair(urnet::TeamRepairViewController repair);
  void OnSolanaChooser();  // ONE Solana button -> a Phantom/Solflare chooser
  void OnSolana(WalletConnect::Provider provider);
  void OnBittensor();
  void OnBittensorWallet(const std::string& walletId);
  void OnWalletAuth(const AuthResult& result);  // shared tail of both wallet sign-ins
  void OnSeedphraseChanged();
  void OnSeedphraseSubmit();
  void OnInstantSubmit();
  // android disables every sign-in affordance while any one is in flight
  void SetLoginBusy(bool busy);
  // narrow <-> wide login (the app-wide 1000dip breakpoint): the wide layout
  // reparents the carousel into the art pane beside a fixed 544dip form column
  void ApplyLoginBreakpoint(bool wide);
  // The signed-in twin of ApplyLoginBreakpoint: fan the window's content width
  // out to every destination so their pane folds actually fire (each page owns
  // its own thresholds; the window only measures).
  void ApplyPageBreakpoint(int widthDip);
  void FoldPages(int widthDip);
  // The sidecar's gate opened or closed: the five sections take the rail's place,
  // or give it back (sidecar/ShellFrame.hpp).
  void ApplySections();
  // Every sign-in and sign-out goes through here: the sidecar's host and the compute bar's
  // feed hear of it together.
  void TellSidecarSignIn(std::optional<uint64_t> signIn);
  void OpenComputeBalance(Gtk::Widget& bar);
  void LeaveComputePage(sidecar::Section section, std::vector<sidecar::Route> routes);
  // Settings, whose update row says how this install gets the newest version, after a look.
  void ShowUpdate();
  void ApplySidecarSettings();
#ifdef UR_DEVELOPER_SHELL
  void AddDeveloperShellSwitch();
#endif
  // Poll the daemon's own view of the tunnel. Nothing else does: the app learns
  // about the daemon only when the user presses something, so a session the
  // daemon tore down PROTECTIVELY (proven-unprotected traffic, or an
  // amplification storm) never reached the user while they sat idle — they kept
  // a green "Connected" while blocked or unprotected. This is the consumer for
  // that state.
  bool PollDaemonHealth();
  // The poll's reply, on the main loop: the follow-ups, the strip's daemon
  // facts and the protective-teardown verdict.
  void ApplyDaemonHealth(const std::optional<ctl::StatusReply>& status);

 protected:
  // GTK4 has no size-allocate signal; the window's own vfunc is the only place
  // the real (maximized, tiled, WM-resized) content width is observable.
  void size_allocate_vfunc(int width, int height, int baseline) override;

 private:
  // run the carousel only on the initial login step while the window shows
  void UpdateCarouselRunning();
  // App focus for the purchase-confirmation poll: true while ANY of the
  // process's toplevels is active (the upgrade and redeem sheets are their
  // own transient windows). Hooks every toplevel's notify::is-active as it
  // appears and coalesces the reading onto one idle.
  void TrackAppFocus();
  void ScheduleAppFocusSync();
  void UntrackAppFocus();
  // The app came back to the user after `awayMillis`: a browser sign-in they
  // abandoned gets its affordances back (BrowserSignInGate.hpp).
  void OnAppReturned(int64_t awayMillis);
  static void OnToplevelActiveChanged(GObject* window, GParamSpec* pspec, gpointer self);
  // one label, two voices: a coral inline error vs a muted progress notice
  void SetLoginError(const Glib::ustring& text);
  // ---- connection region (ConnectionRegion.hpp) ----------------------------
  // The picker, from the login control, the can't-reach prompt or its toast.
  void OpenConnectionRegion();
  // The login control's "Connecting from: <region>" from the stored value.
  void RefreshConnectionRegionControl();
  // SdkHost's ApiUnreachableHandler, on the main loop: the login screen shows
  // the prompt under its error, a signed-in window a toast. Never changes the
  // region.
  void OnApiUnreachable(const std::string& error);
  // Signed in, the connect window's diagnosis just turned to the platform
  // being unreachable (urnet::cantReachOnStall in ApplyConnectReading): the
  // same prompt, as Windows raises it.
  void OnPlatformUnreachable();
  // Raises the prompt where the user is (region::PlaceCantReachPrompt).
  void ShowCantReachPrompt();
  // ---- the device clock (DeviceClock.hpp) -----------------------------------
  // One connect reading's clock to every surface: the Connect page's message
  // (prominent on a turn to device-clock-wrong, where the can't-reach prompt
  // would have been raised, else the banner while the clock is wrong) and the
  // tray's tooltip line. `turnedWrongOnStall` is urnet::deviceClockWrongOnStall
  // over the reading before this one and this one.
  void ApplyDeviceClock(bool turnedWrongOnStall);
  // The message's words and the page's view of them, from the tracker.
  void PushDeviceClock();
  // A tap on the message: the desktop's date and time settings
  // (device_clock::SettingsCommand), outside the GUI's scope.
  void OpenDateTimeSettings();
  device_clock::Tracker deviceClock_;
  // the settings' command, read once (the desktop does not change under a run)
  std::optional<std::vector<std::string>> dateTimeSettingsCommand_;
  const std::vector<std::string>& DateTimeSettingsCommand();
  // what the tray was last told
  bool trayClockPushed_ = false;
  std::string trayClockText_;
  void SetLoginNotice(const Glib::ustring& text);
  // the signed-out Hero Bloom (motion-overhaul §2.1): hero spring + ripple
  void RunSignedOutReveal();
  void SettleReveal();  // CancelToFinal: every ring to the settled pose
  // `networkName` starts the name field (the server's suggestion for a new X
  // account); "" leaves it empty.
  void NavigateCreate(CreateNetworkPage::Mode mode, const std::string& userAuth, bool fromHome,
                      const std::string& networkName = std::string());
  // Every create-account affordance for a legacy guest network, and every
  // purchase affordance while its server refuses its payment (the Connect
  // page's held alert, Account's plan action, the upgrade sheet), opens the
  // in-place conversion (GuestConversionSheet):
  // a sign-in is added to THIS network and verified, so its plan and balance
  // stay. Signing out would abandon the network for good (it has no login).
  // `codeUserAuth`: a sign-in added before whose code was never entered; the
  // sheet opens on its code.
  void OpenGuestConversion(const std::string& codeUserAuth = std::string());
  // What a payment in the Bot's sections has to know of the account (sidecar::Host).
  void TellSidecarAccount();
  // A guest's purchase entry: the in-place conversion first, then `checkout`
  // once it is done and the network no longer reads as a guest
  // (GuestUpgradeContinuation).
  void DivertGuestToConversion(std::function<void()> checkout);
  void OnOnboardingGuestSignInRequired();
  // A guest that has paid is asked to add a sign-in (owner, 2026-12-22): right
  // after the payment and at every start until there is one, put off for this
  // start however the request closes. The sdk says when
  // (SubscriptionBalanceStore::AsksGuestSignIn); it waits while anything else
  // is over the window.
  void OfferGuestSignIn();
  void ShowGuestSignIn();
  void OpenGuestSignIn();
  // Before a sign-out the user asks for: while it would lose what a guest paid
  // for (SubscriptionBalanceStore::AsksBeforeSignOut), a question whose first
  // button adds a sign-in and which signs out only by "Sign out anyway"; closed,
  // the user stays signed in. `signOut` runs at once for anyone else. An account
  // that was deleted, or a session another device ended, asks nothing.
  void AskBeforeSignOut(std::function<void()> signOut);
  // A sheet, a dialog or the onboarding is over the window (each is a modal
  // window of its own), or the Pro celebration plays.
  bool WindowIsCovered();
  sigc::connection guestSignInRetry_;
  // Moves on at a sign-out: an answer for the session before it opens nothing.
  std::shared_ptr<uint64_t> guestSignInSession_ = std::make_shared<uint64_t>(0);
  GtkWidget* guestSignInDialog_ = nullptr;
  GtkWidget* guestSignOutDialog_ = nullptr;
  void NavigateVerify(const std::string& userAuth);
  // The sdk reported that the server rejected this app's sign-in
  // (SdkHost::SetAuthInvalidHandler), marshaled here: the normal Logout(), once
  // per rejection, and the sign-in page's notice its cause allows.
  void OnAuthLogout(const auth_logout::Report& report);
  // The sdk reported that the server rejected the account's sign-in while this
  // device's client stays signed in (SdkHost::SetAccountSignInRequiredHandler),
  // marshaled here: the normal Logout() after this app signed its own session
  // out, else a notice that the account needs a sign-in again, with the words
  // its cause allows, the tunnel left as it is.
  void OnAccountSignInRequired(const auth_logout::Report& report);
  void ApplyAuthState(bool loggedIn);
  // The deleted network's page in the sign-in page's place, or that page again.
  void ShowDeletedNetwork();
  // ONE READING IN, EVERY WINDOW SURFACE OUT. There is no SetConnected(bool)
  // any more: a bool is what let this window's copy of "connected" age
  // independently of the page's, and of the stats copy beside it.
  void ApplyConnectReading(const ConnectReading& reading);
  // The current reading with tunnelBound forced down: what the daemon status
  // poll has just proven when it finds urnetworkd no longer carrying.
  ConnectReading DaemonTunnelGoneReading();
  void ApplyStats(const LiveStats& stats);  // the pages' live stats and the status strip
  // The status strip's Advanced fields that come from the session rather than
  // the stats: Network, Session, Routes and RPC.
  void ApplyStatusStripDetails();
  // The daemon's last status reply (PollDaemonHealth), for the strip's Routes
  // field; dropped when a session starts or ends on purpose.
  std::optional<ctl::StatusReply> daemonStatus_;
  // Bumped with every drop of daemonStatus_, so a poll reply that was in
  // flight across a start, a Disconnect or a sign-in or -out is dropped.
  uint64_t daemonStatusEpoch_ = 0;
  // Drops the last reply and any still in flight, and renders the strip
  // without it.
  void ForgetDaemonStatus();
  void OpenProviderLocations();             // the "Connected to N providers" entry point
  // Keep the device-location override pointed at the oldest connected provider
  // that has coordinates. Runs off the SDK change feed rather than from the
  // sheet, so the override keeps following the window while the sheet is closed
  // and the window is hidden to the tray.
  void SyncLocationOverrideTarget();

  SdkHost& host_;
  // subscription balance / plan / referral store (the pages' plan views, the
  // upgrade + redeem confirmation polling)
  SubscriptionBalanceStore balance_;
  // The connection reminder, the welcome-back sheet and the auto-connect
  // offer (ReengageHost), fed from the connect reading, the sign-ins and the
  // window's showing.
  ReengageHost reengage_;
  Gtk::Stack stack_;

  // The Pro celebration (ProCelebration.hpp): the overlay above the whole
  // window, the mosaic container around the page stack, and the one clock
  // both follow. Plays once at the free -> Pro upgrade, and on a tap of the
  // Account plan label while Pro.
  ProFlightClock proFlightClock_;
  ProCelebrationOverlay* proCelebration_ = nullptr;
  PixelateBin* proPixelateBin_ = nullptr;
  bool proCelebrated_ = false;
  void LaunchProCelebration();
  // The upgrade's celebration waits while the buyer has a paid coin invoice's
  // refund code in front of them (CryptoInvoiceHost::CelebrationHeld): held
  // here, it plays once they close the success view that shows the code
  // (PlayHeldProCelebration, on the invoice host's change feed). A sign-out
  // drops it without playing.
  // The invoice host's session it was held in (CryptoInvoiceHost::Session) is
  // kept with it: a sign-out ends that session before this window hears of
  // the sign-out.
  crypto_pay::HeldCelebration proCelebrationHold_;
  void PlayHeldProCelebration();

  Gtk::Entry email_;
  Gtk::Button* getStartedBtn_ = nullptr;  // disabled while a discovery is in flight
  // A sign-in to finish (SdkHost::CanFinishSigningIn, owner decision 10):
  // shown while the login screen shows and there is one.
  Gtk::Button* finishSignInBtn_ = nullptr;
  Gtk::Label* finishSignInNotice_ = nullptr;  // finish_signing_in_notice, beside it
  void RefreshFinishSigningIn();
  void OnFinishSigningIn();
  // ---- the account's sign-in, once per start (AccountSignIn.hpp) ------------
  // The sign-in screens for the account's pages, and for what costs money, over the app that
  // stays signed in: `then` hears once whether the sign-in was kept or left.
  void OpenAccountSignIn(sidecar::Host::AccountSignInFor why = sidecar::Host::AccountSignInFor::Pages,
                         std::function<void(bool kept)> then = {});
  void CloseAccountSignIn(bool kept);
  // `then` at once where the account's calls have a sign-in, and after one
  // otherwise: for what a press opens, never for a read of the app's own.
  void WithAccountSignIn(std::function<void()> then);
  // Shows the pages that need it, or the card in their place.
  void RefreshAccountSignIn();
  void SetAccountSignInForm(bool on);
  bool accountSignInOpen_ = false;
  std::function<void(bool kept)> accountSignInThen_;
  SheetsAside sheetsAside_;  // while it is open
  std::vector<AccountSignInGate*> accountGates_;
  Gtk::Box* accountSignInHead_ = nullptr;      // Back and why, over the login's ways in
  Gtk::Label* accountSignInWhy_ = nullptr;
  Gtk::Button* createInstantBtn_ = nullptr;    // no new account in it
  Gtk::Button* networkServerLink_ = nullptr;   // ...and no other server
  // Signs in to another of the person's networks in place of this one.
  // The Team in use is being deleted from its page: as Account does it for an account.
  sidecar::Host::Window::TeamDeletion DeleteTeam();
  // The person leaves the Team in use from its page: the sign-in ends, and nothing is erased.
  std::function<void(const std::string& networkId)> LeaveTeam(const std::string& team);
  void SwitchNetwork(const std::string& byJwt, std::function<void()> stayed,
                     std::function<std::vector<sidecar::Route>()> arrive);
  bool AskToSignOut(sidecar::account::SignOutStart start);
  // `arrive`, where the sign-in went through, says which page of Account opens first.
  void FinishSignIn(const std::function<void(std::function<void(AuthResult)>)>& ask,
                    std::function<std::vector<sidecar::Route>()> arrive = {});
  void OpenArrival();
  Gtk::PasswordEntry password_;           // lives on the password step
  Gtk::Button* signInBtn_ = nullptr;      // disabled while a sign-in is in flight
  bool signingIn_ = false;
  Gtk::Label passwordUserAuth_;           // the discovered auth the password belongs to
  Gtk::Label passwordError_;
  Gtk::Label loginError_;
  // Why the sign-in page shows, or what stayed here of a network deleted here,
  // owed to it by the sign-out that brings it, until ApplyAuthState shows it
  auth_logout::SignInNotice signInNotice_;
  // The same for a Team that the person left here, by its name. "" for none.
  Glib::ustring leftTeam_;
  // The account is being deleted here, from the request until what this computer
  // keeps of it is erased. The deletion ends the session too, so a sign-out the
  // server asks for waits in heldSignOut_ and runs only where the deletion failed.
  bool deletingHere_ = false;
  std::optional<auth_logout::Report> heldSignOut_;
  AccountFlow eraseFlow_;
  AccountFlow teamDeletion_;
  // The sign-in in which this app confirmed signing its own session out from
  // Sessions (SdkHost::SignInNow as it was sent); signIn 0 until then. A later
  // sign-in is another, so it never carries over (OnAccountSignInRequired).
  auth_logout::Report ownSessionSignOut_;

  // ---- the branded initial step (windows LoginPanel parity) ----------------
  LoginCarousel* carousel_ = nullptr;
  motion::MotionBin* heroBin_ = nullptr;   // the carousel's motion wrapper (the HERO)
  Gtk::Box* artPane_ = nullptr;            // wide login: the carousel's pane
  Gtk::Box* loginPanel_ = nullptr;         // the initial step's column
  Gtk::Widget* loginFormColumn_ = nullptr; // fixed 544dip in the wide layout
  bool wideLogin_ = false;
  // reveal rings (the signed-out Hero Bloom table)
  motion::MotionBin* brandBin_ = nullptr;      // the wordmark's reveal ring (120ms beat)
  int64_t revealStartedUs_ = 0;  // monotonic start of the reveal in flight, 0 for none
  motion::MotionBin* emailGroupBin_ = nullptr;
  motion::MotionBin* getStartedBin_ = nullptr;
  motion::MotionBin* orBin_ = nullptr;
  motion::MotionBin* walletBin_ = nullptr;     // the full-width pills
  motion::MotionBin* secondaryBin_ = nullptr;  // the icon tiles (four per row)
  // the single sign-on stack, the first of the full-width pills (SsoButtons.hpp)
  SsoButtonStack* ssoStack_ = nullptr;
  std::vector<TeamSignInPart*> teamParts_;
  std::string teamState_;  // as it was shown last
  GtkWidget* teamNotice_ = nullptr;  // weak
  std::unique_ptr<sidecar::account::TeamRepairWindow> teamRepair_;
  std::vector<Gtk::Widget*> loginAffordances_;  // everything SetLoginBusy toggles
  // armed while a browser sign-in waits on its deep link
  signin::BrowserFlowGate browserSignIn_;

  // ---- seedphrase + instant steps (windows parity) -------------------------
  Gtk::TextView* seedphraseView_ = nullptr;
  Gtk::Label* seedphraseCount_ = nullptr;
  Gtk::Button* seedphraseSubmit_ = nullptr;
  Gtk::Label* seedphraseError_ = nullptr;
  bool seedphraseLoggingIn_ = false;
  Gtk::CheckButton* instantTerms_ = nullptr;
  Gtk::Switch* instantProductUpdates_ = nullptr;  // "Periodic product updates", default on
  Gtk::Button* instantCreate_ = nullptr;
  Gtk::Label* instantError_ = nullptr;
  bool creatingInstant_ = false;
  // The instant account exists and only this device's client is missing
  // (AuthResult::clientStepPending): Create reads Finish signing in, and
  // registers the client alone (SdkHost::RetryClientStep), never a second
  // account.
  bool instantClientStep_ = false;
  // the instant account's phrase sheet was confirmed (the phrase is saved),
  // so its saved sign-in marks nothing unconfirmed
  bool instantPhraseConfirmed_ = true;
  void FinishInstantSignIn();
  void ShowInstantClientStepFailure(const AuthResult& r);
  // A recovery-phrase sign-up waits to resume: the form is held to it
  // (HoldInstantToWaitingSignUp), Create waits out a hold, and the sdk's
  // window ends the hold.
  bool instantWaiting_ = false;
  bool instantHolding_ = false;
  sigc::connection instantHoldTimer_;
  sigc::connection instantWindowTimer_;
  sigc::connection instantSlowTimer_;  // the still-working notice
  void ArmInstantSlowNotice();
  void HoldInstantToWaitingSignUp(const std::string& kind, int64_t retryAfterMillis);
  void ReleaseInstantHold(bool windowEnded);
  // the optional referral code on the instant path, always visible above
  // Create Account (android/apple parity)
  ReferralCodeBox* instantReferralCode_ = nullptr;
  std::unique_ptr<SeedphraseSheet> seedphraseSheet_;
  std::unique_ptr<NetworkServerSheet> networkServerSheet_;
  std::unique_ptr<ConnectionRegionSheet> connectionRegionSheet_;
  Gtk::Button* connectionRegionBtn_ = nullptr;   // "Connecting from: <region>"
  Gtk::Button* cantReachBtn_ = nullptr;          // the can't-reach prompt
  region::CantReachPrompt cantReach_;
  ToastSlot cantReachToast_;
  // The user auth the discovery routed to the password step (normalized echo);
  // the password sign-in, forgot-password, and reset flows all key off it.
  std::string loginUserAuth_;
  bool discoveringLogin_ = false;

  HomeShell* shell_ = nullptr;       // the signed-in nav shell (windows NavigationView home)
  // Windows-parity destinations (docs/parity/*.md); the rest are placeholders
  // until their pages land.
  ConnectPage* connectPage_ = nullptr;
  NetworkPage* networkPage_ = nullptr;
  SettingsPage* settingsPage_ = nullptr;
  DeveloperPage* developerPage_ = nullptr;
  SupportPage* supportPage_ = nullptr;
  EarningsPage* earningsPage_ = nullptr;
  AccountPage* accountPage_ = nullptr;
  ReferralsPage* referralsPage_ = nullptr;  // reached from Account's Referrals row
  SessionsPage* sessionsPage_ = nullptr;    // reached from Account's Sessions row
  ApiKeysPage* apiKeysPage_ = nullptr;      // reached from Account's API keys row
  // The sidecar, and the shell its gate opens; null while it is closed.
  std::unique_ptr<sidecar::Host> sidecar_;
  // The compute balance: what every bar under a transfer balance's draws, what fills it,
  // and its page over the introduction. All of it only while the shell is open.
  sidecar::ComputeBarSource computeBar_;
  std::unique_ptr<sidecar::ComputeBarFeed> computeFeed_;
  std::unique_ptr<sidecar::ScreenWindow> computePage_;
  // While nobody is signed in: the page of an account or Team that was deleted and still
  // has its data here (S19). It stands in the sign-in page's place while it has something
  // to say, and names the network by the sign-in that the server ended.
  std::unique_ptr<sidecar::account::DeletedNetworkPane> deletedNetwork_;
  std::unique_ptr<sidecar::account::LeftDataOffer> leftData_;
  std::vector<sidecar::Route> arrival_;  // opens once the shell is there
  // what the system service needs: its banner and dialog
  std::unique_ptr<ServiceSetup> service_;
  std::unique_ptr<sidecar::account::SignOutAsk> signOut_;  // made by the first question
  std::unique_ptr<sidecar::ShellFrame> sections_;
  // The in-app updater (UpdateChecker.hpp): built after the pages, bound to
  // Settings (the notice + the auto-check toggle) and Developer (the manual
  // check), then started. Its worker is joined when the window goes.
  std::unique_ptr<UpdateChecker> updates_;
  // Account's Redeem row opens it (lazily built).
  std::unique_ptr<RedeemCodeSheet> redeemSheet_;
  // Every upgrade entry point opens it through OpenUpgrade (lazily built).
  std::unique_ptr<UpgradeSheet> upgradeSheet_;
  // The next OpenUpgrade's sheet says when the free data refreshes: set only
  // around the start-connect block's opening (ConnectBlockedByBalance).
  bool nextUpgradeFreeRefresh_ = false;
  // The crypto invoice's change feed (CryptoInvoiceHost::Subscribe), relayed to
  // Account's "Payment in progress" row.
  int cryptoInvoiceSubscription_ = 0;
  // Account's "Payment in progress" is mapped, and is counted as a viewer of
  // the invoice (ApplyCryptoRowViewer)
  bool cryptoRowShown_ = false;
  bool cryptoRowViewer_ = false;
  gulong cryptoRowSuspendedHandler_ = 0;  // notify::suspended on this window
  // the paid invoice's delivery, after the change's other subscribers; and
  // its retry once the sheet's card purchase it would not interrupt is closed
  sigc::connection cryptoPaidFollowUp_;
  sigc::connection cryptoPaidRetry_;
  // The location/provider chooser behind the Connect page's location row
  // (lazily built); refreshed from the drawer event feed while it is open.
  std::unique_ptr<LocationsSheet> locationsSheet_;
  void OpenLocationChooser();
  // the chooser, made at its first use
  LocationsSheet& Locations();
  // The Advanced editor behind the connect options' Advanced row (lazily
  // built; owner 2026-12-07): the window gives it the plan, the upgrade flow,
  // Settings' excluded locations and the chooser picking a backup exit.
  std::unique_ptr<AdvancedSheet> advancedSheet_;
  void OpenAdvanced();
  std::unique_ptr<DataInfoSheet> dataInfoSheet_;  // lazily built
  // A monthly card plan's change to yearly (lazily built).
  std::unique_ptr<PlanChangeSheet> planChangeSheet_;
  void OpenPlanChange();
  std::unique_ptr<GuestConversionSheet> guestConversionSheet_;  // lazily built
  // a payment in the Bot's sections that waits for the guest's sign-in
  std::function<void(bool added)> signInThen_;
  bool signInAdded_ = false;
  GuestUpgradeContinuation guestUpgrade_;
  std::unique_ptr<OnboardingWindow> onboarding_;
  void OpenOnboardingIfPending();
  // urnetwork://onboarding/<connect|widgets|offer|feedback> (the campaign
  // emails' buttons): Connect, Account (the closest page to Widgets), the
  // offer page (the upgrade sheet when no offer is active), the feedback form
  // pre-filled from the link's token.
  void HandleOnboardingLink(const std::string& url);
  // urnetwork://top200/sign?binding=<base64url> (the ur.io Top 200 page's
  // "Open in the app"): Earnings, and the sign sheet with the binding in its
  // field (top200::ParseSignLink). It only pre-fills: the user reviews and
  // signs. Dropped while signed out.
  void HandleTop200Link(const std::string& url);
  // connect.first, once per network (remembered in the prefs)
  void NoteConnected();
  // Last width (in dip) fanned out to the destinations. Pages fold their own
  // panes; nothing else in the app measures the window for them.
  int pageWidthDip_ = -1;
  // One modal sheet at a time across the whole signed-in shell (the windows
  // rule): a page asks before presenting and reports its own open/close.
  bool sheetOpen_ = false;

  // login-flow pages (stack children; MainWindow wires the navigation)
  CreateNetworkPage* createPage_ = nullptr;
  VerifyPage* verifyPage_ = nullptr;
  ResetPasswordPage* resetPage_ = nullptr;
  bool createPageFromHome_ = false;  // guest upgrade backs out to home, not login

  // The last reading, and the one bit every window surface derives from it:
  // "there is a session to disconnect from" (health::SessionUp). The tray's
  // label and the tray's action both read it, so they cannot disagree.
  ConnectReading reading_;
  // A tap waiting on the command queue, or a start waiting on its balance.
  connect_tap::Pending pendingTap_ = connect_tap::Pending::None;
  // Drawer events that arrived while commands were outstanding: their reads
  // would wait on the device's state lock, so they run once the queue settles.
  bool drawerEventsOwed_ = false;
  // which drawer events have a post waiting on the main loop
  EventGate drawerEventGate_;
  // Signed in (ApplyAuthState): the tray's connection has a status.
  bool signedIn_ = false;
  bool trayHasStatus_ = false;  // what the tray was last told
  // Has a reading ever been applied / pushed to the tray? Without these the
  // FIRST reading — which for an idle app equals the default-constructed one —
  // would be skipped as "unchanged" and no surface would ever be seeded.
  bool readingApplied_ = false;
  bool trayStatePushed_ = false;
  bool trayProven_ = false;
  std::string trayStatus_;
  bool connected_ = false;
  // A session this window saw has ended and no status has been read since:
  // the explanation of a failsafe stop is owed to the disconnected poll, since
  // the connect feed can report the disconnect before a poll reads the stop.
  bool stopExplanationOwed_ = false;
  // The service holds this connection's traffic after a restart it or this app
  // began by itself (failsafe_notice::ReconnectsHeldSession; owner rule
  // 2026-12-16): the window reads connecting, keeps its Disconnect, and starts
  // the session again at heldReconnect_'s pace.
  bool heldByService_ = false;
  // The health poll's half of it: true when `status` is such a hold, which this
  // has answered (the notice, the tap, the paced start); the poll then stops.
  bool ApplyHeldSession(const ctl::StatusReply& status);
  failsafe_notice::HeldReconnectPacer heldReconnect_;
  // The Connect page says the system service is not running: gone once it
  // answers a status read.
  // What the tray last offered, and whether anything was pushed yet.
  failsafe_notice::TrayRecovery trayRecovery_;
  bool trayRecoveryPushed_ = false;
  void PushTrayRecovery(const failsafe_notice::TrayRecovery& recovery);
  // The out-of-balance desktop notification (InsufficientBalanceNotice.hpp),
  // fed from the connect reading and the balance store.
  balance_notice::Tracker balanceNotice_;
  // The sdk's quiet time for it: one back within 10 minutes of the last one
  // going away shows without alerting. Main loop only.
  urnet::InsufficientBalanceNoticeQuietTime balanceNoticeQuietTime_ =
      urnet::newInsufficientBalanceNoticeQuietTime();
  void UpdateBalanceNotice();

  // ---- the client limit hold (ClientLimitNotice.hpp) -------------------------
  // The device's hold as SdkHost last published it. Its feed is NOT gated on
  // visibility: the notification follows it while the window is hidden.
  client_limit::Reading clientLimitReading_;
  // The sdk's notice policy (ClientLimitNoticeTracker): when the notification
  // posts, alerts once per connection request, re-shows quietly and goes. Main
  // loop only.
  urnet::ClientLimitNoticeTracker clientLimitNotice_ = urnet::newClientLimitNoticeTracker();
  // A toplevel of this process is active (ScheduleAppFocusSync): with the
  // window shown, the app is in front of the user and the notification is not
  // sent.
  bool appFocused_ = false;
  // The balance store's plan as the window last read it: an upgrade observed
  // in this run (loaded and free, then Pro) ends a hold that offered it, and a
  // change either way reads the Pro features in use again.
  bool clientLimitPlanLoaded_ = false;
  bool clientLimitPlanPro_ = false;
  void ApplyClientLimit(const client_limit::Reading& reading);
  // The Connect page's notice, and the notification as the sdk's tracker
  // decides it, from the hold and this window's connect request.
  void ObserveClientLimit();
  // Sends, replaces quietly or withdraws the notification for the tracker's
  // action (ClientLimitNoticeTracker update or reset).
  void ApplyClientLimitNotification(const std::string& trackerAction);

  // ---- the low-data warning (sdk LowDataWarningForBalance) --------------------
  // A warning the balance store reported, once per threshold per balance
  // period: an alert with Got it and, on a plan that is not Pro, Get Pro while
  // the window shows, and a notification while it is out of the user's sight.
  // It only informs; nothing disconnects.
  void OnLowDataWarning(const urnet::LowDataWarning& warning);
  // New data arrived since the warning showed: it is over. Withdraws the
  // notification and closes the alert, if either is up.
  void OnLowDataWarningEnded();
  void CloseLowDataDialog();
  // the warning's notification was sent, and its alert while it is open (a
  // weak pointer: the dialog clears it as it goes)
  bool lowDataNoticePosted_ = false;
  GtkWidget* lowDataDialog_ = nullptr;

  // ---- the out-of-data upsell (DataPlanAlerts.hpp, the monetize spec's D2/D3) ----
  // What opened the upsell: the held alert's Upgrade or the connect action's
  // upgrade (a tap), a connect the balance blocked, or the low-data alert's
  // Get Pro (the same offer, without the out-of-data events).
  enum class UpsellOpening { Tap, BlockedPress, LowData };
  // THE ONE ROUTE every out-of-data upgrade takes. A guest converts first. A
  // Pro plan is offered data (Buy data, Redeem), never Pro. A free plan is
  // offered the welcome offer's page while it can be redeemed; otherwise the
  // upgrade sheet's regular trial, which says when the free data refreshes
  // when `freeRefresh` (only a blocked connect's opening). A network that
  // never had the offer has it issued from out_of_data meanwhile, and its
  // price lands on the open plans: the tap never waits for the server.
  void OpenOutOfDataUpsell(UpsellOpening opening, bool freeRefresh = false);
  // The free plan's page as the offer stands now, with the out-of-data events.
  void FinishOutOfDataUpsell(UpsellOpening opening, bool freeRefresh);
  // The welcome offer's page on its own (OnboardingWindow::OpenOffer), opened
  // from out_of_data.
  void OpenOutOfDataOffer();
  // The upgrade sheet from out_of_data, the regular trial.
  void OpenOutOfDataTrial(bool freeRefresh);
  // A Pro plan with nothing to connect on (a blocked connect, the connect
  // action's upgrade): an alert with Buy data and Redeem.
  void ShowOutOfDataProDialog();
  void CloseOutOfDataProDialog();
  GtkWidget* outOfDataProDialog_ = nullptr;  // weak, as lowDataDialog_
  // Buy data (the held alert's and the Pro alert's): the event, then ur.io's
  // data packs in the browser (plan_alerts::BuyDataRouteFor): at once with
  // nothing connected, and after a disconnect, said, while the tunnel runs.
  void OnBuyDataTapped();
  // The Connect page offers Disconnect: the tunnel runs, is being made, or is
  // still being taken down (ConnectPage::ConnectOffersDisconnect).
  bool BuyDataTunnelUp() const;
  // https://ur.io/buy-data in the default browser, or a toast that it failed.
  void LaunchBuyData();
  // the wait for Buy data's disconnect to settle (kBuyDataDisconnectPollMillis)
  sigc::connection buyDataWait_;
  // Redeem a data code: the redeem sheet Account opens.
  void OpenRedeemDataCode();
  // POST /onboarding/offer/issue from out_of_data, once answered per session
  // (a call with no answer is asked again at the next out-of-data surface).
  void IssueOutOfDataOffer();
  void OnOutOfDataOfferIssued();
  bool OutOfDataOfferEligible() const;
  plan_alerts::UpsellRoute OutOfDataRouteNow() const;
  // The Connect page's held alert shows or goes (UpdateBalanceNotice): the
  // episode's shown event, and the offer issued at that moment (D2).
  void ObserveOutOfDataAlert(const balance_notice::Signals& signals);
  // upsell.out_of_data.shown/tapped with the plan and what is offered
  void SendUpsellEvent(const char* name, bool pro);
  enum class OfferIssue { None, InFlight, Answered };
  OfferIssue outOfDataIssue_ = OfferIssue::None;
  uint64_t outOfDataIssueEpoch_ = 0;  // a sign-in or sign-out drops an answer in flight
  bool upsellShownAwaitsIssue_ = false;  // the alert's shown event waits on the issue
  plan_alerts::UpsellEpisode upsellEpisode_;

  // ---- the data and plan alerts (DataPlanAlerts.hpp, the monetize spec's D4) ----
  // From every balance the store publishes: low data on a free plan (a
  // Connect page banner, a notification once a UTC day out of sight) and a
  // year of Pro that will not renew (from 14 days before its end, a coin's
  // year's being the grace's and never before its paid term ends: the Connect
  // page's banner, and a notification once per end for a gift, a grant or a
  // store's window). Each banner's close holds for the rest of the UTC day.
  // The notifications follow Settings' "Data and plan alerts".
  void ObserveDataPlanAlerts();
  void ObserveDataLow();
  void ObserveProEnding();
  // the switch turned off, or a sign-in or sign-out: the notifications go
  void WithdrawDataPlanNotifications();
  // a sign-in or sign-out: nothing of the last session's stays
  void ResetDataPlanAlerts();
  // Whether a notification may be up: true at start, since one posted before
  // a restart stays on the desktop until it is withdrawn.
  bool dataLowNoticePosted_ = true;
  bool proEndingNoticePosted_ = true;
  // where the Pro ending notice's Renew goes (plan_alerts::RenewBuysAgain)
  bool proEndingRenewBuysAgain_ = true;

  // ---- the hotspot proxy's join notification (sdk PROXY-DEVICES.md) ----------
  // A device joining or leaving the proxy the daemon runs, from SdkHost's feed,
  // which is not gated on visibility: the notification follows the joins while
  // the window sits in the tray. A join with the notify setting on posts one
  // notification naming the device, under the device's own id, so a device
  // that leaves and joins again replaces its notification.
  void OnHotspotProxyDeviceEvent(const hotspot_proxy::DeviceEvent& event);
  // the joins notified, so a join told twice posts once. Main loop only.
  hotspot_proxy::JoinNotices hotspotProxyJoins_;

  // ---- the trial reminder (TrialReminder.hpp) --------------------------------
  // Applies the sdk's reminder plan: the family's notifications kept pending
  // by the connection reminders' timer (reengage_), and a kept one whose time
  // has come shown while the plan still names it: on every state change of
  // the tracker, at a sign-in, at its time, and when Settings' switch changes.
  // Never without a session.
  void ApplyTrialReminder();
  // The timer handed the reminder back at its time.
  void OnTrialReminderDue();
  // Posts the kept reminder under its sdk id, so a cancel withdraws it; false
  // without an application to post through.
  bool PostTrialReminder(const trial_reminder::Pending& pending);
  // Keeps `kept`, and the id that outlives the run when it changes.
  void KeepTrialReminder(const trial_reminder::Kept& kept);
  // A sign-out: the departed network's reminder goes, pending or showing.
  void DropTrialReminder();
  // what the app keeps for the reminder: the id scheduled last and the
  // reminder pending in reengage_; the id of one that showed outlives the run
  trial_reminder::Kept trialReminder_;
  // The payment failed notice's Pay with crypto: the upgrade sheet's crypto
  // payment for the yearly plan (UpgradeSheet::OpenCrypto), with the guest
  // fork of every purchase.
  void OpenCryptoPayment(std::string entryPoint);

  // ---- the device list (ManageDevicesSheet) ---------------------------------
  std::unique_ptr<ManageDevicesSheet> manageDevicesSheet_;
  // The account's list (the notice's Manage devices, Settings > Device), or
  // the list of the sign-in the client limit refused, with `message` above it.
  void ShowManageDevicesSheet(bool forSignIn, const Glib::ustring& message);
  // The network's client limit refused a sign-in (SdkHost's refusal handler):
  // the sign-in's device list, where a removal frees a slot and runs the
  // sign-in again; while it is open, what the retry's refusal said.
  void OfferSignInManageDevices(client_limit::Prompt prompt);
  // What the device list's retry of the refused sign-in answered.
  void OnRefusedSignInRetry(const AuthResult& result);

  // ---- the Pro features in use (ProFeaturesNotice.hpp) ----------------------
  // The sdk's ProFeaturesViewController, one per sign-in, on the Api this
  // process holds: it reads GET /network/proxies with the network credential,
  // tunnel up or not, when it starts, hourly while open and at each refresh,
  // and decides the Connect page's notice (its MainPrompt). Opened and started
  // at a sign-in; closed at a sign-out, which resets the notice (the next
  // sign-in's alerts again). The list is read again when the window comes to
  // the front, when the plan's Pro changes and when the device list closes.
  // Main loop only.
  std::optional<urnet::ProFeaturesViewController> proFeaturesVc_;
  std::optional<urnet::Sub> proFeaturesSub_;
  // What it was opened on: the Api (a network server switch replaces it) and
  // the network the stored jwt names ("" when unknown).
  uint64_t proFeaturesApi_ = 0;
  std::string proFeaturesNetworkId_;
  // Bumped by every close: a change the listener posted before one lands
  // nowhere.
  std::shared_ptr<uint64_t> proFeaturesEpoch_ = std::make_shared<uint64_t>(0);
  // The window is in front of the user (shown, and a toplevel of the app
  // active), as the last reading said.
  bool proFeaturesInFront_ = false;
  // The prompt the Connect page's notice says, for the log.
  pro_features::Prompt proFeaturesShown_ = pro_features::Prompt::None;
  // A sign-in: the controller for its Api and network, started (it loads the
  // list). Again for the same Api and network it keeps the controller, and
  // the user's close of its notice, and reads the list again.
  void OpenProFeatures();
  // A sign-out, another sign-in or the window's end: the controller closes,
  // and nothing it posted lands. Touches no widget.
  void CloseProFeatures();
  // Reads the network's proxies again; `reason` (a literal) names why in the
  // log. Nothing while signed out or with no controller.
  void RefreshProFeatures(const char* reason);
  // The Connect page's notice from the controller's latest snapshot, with what
  // the Settings row that leads to hosted proxies and the Get Pro sheets say;
  // no notice, and both as before the server reports them, without a
  // controller.
  void ApplyProFeatures();
  // The notice's close: the sdk withdraws it while its prompt stays the same.
  void DismissProFeaturesNotice();
  // The window came to the front (shown, and the app focused): the list is
  // read again.
  void ObserveProFeaturesFront();

  // ---- Settings in front of the user ------------------------------------------
  // The window came to the front on Settings: its preferences are read again
  // (SettingsPage::RefreshPreferences), since the product-updates address is
  // confirmed from the mail, outside the app.
  void ObserveSettingsFront();
  // The window was in front of the user, as the last reading said.
  bool settingsInFront_ = false;

  // ---- the slow-internet indicator (SlowInternet.hpp) -----------------------
  // The device's transport delay as SdkHost last published it. Its feed is
  // NOT gated on visibility: the tray and the notification follow it while
  // the window is hidden.
  slow_internet::Reading slowReading_;
  // The reading every surface shows: SdkHost's, and only while a session is
  // up in this window's reading (signed in, a destination selected, the
  // tunnel bound to the current daemon session).
  slow_internet::Reading SlowShown() const;
  void ApplyTransportDelay(const slow_internet::Reading& reading);
  // Every surface from the reading: the Connect page's pill follows the level
  // as it comes, the notification and the tray through their dwell.
  void ApplySlowInternet();
  // The notification's episode and the tray's slow state, both through the
  // dwell; the dwell moves with time too, so the timer observes again at the
  // earlier deadline.
  void ObserveSlowNotice();
  // Tells the tray its slow state when it changed.
  void PushTraySlow();
  // While slow, reads the numbers again: the SDK tells a level change only.
  // Every kPillRefreshSeconds while the window is up, where the pill shows
  // them, else every kRefreshSeconds; the window showing or hiding re-arms it.
  void ScheduleSlowRefresh();
  sigc::connection slowRefreshTimer_;
  unsigned slowRefreshSeconds_ = 0;  // the period the timer was armed with
  slow_internet::NoticeTracker slowNotice_;
  slow_internet::TraySlowTracker traySlow_;
  // the machine's sleep between two observations, which is not slow time
  SleepMeter slowSleep_;
  sigc::connection slowNoticeTimer_;
  bool slowNotifyEnabled_ = true;
  // what the tray was last told
  bool traySlowPushed_ = false;
  int traySlowLevel_ = 0;
  std::string traySlowText_;
  // The start-connect gate every connect entry point asks before starting
  // anything: the sdk's (SdkHost::StartGate), with the gesture's kind
  // (urnet::ConnectGesture*). True means nothing was started: the press was
  // turned into the upgrade path, or it waits while the sdk reads a stale
  // balance, and its answer then runs retry past the gate or opens the upgrade
  // path. The sdk latches out of balance past the user's Disconnect, and blocks
  // a location change while held (owner, 2026-12-08). A blocked press leaves
  // the connection as it is.
  bool ConnectBlockedByBalance(const char* gesture, std::function<void()> retry);
  // The sdk's answer to a press that waited on the balance (main loop).
  void OnStartGateAnswered(uint64_t check, const std::string& admission);
  // A press the gate blocked: the upgrade path, and the balance recovery
  // keeps the press to run again once data is back.
  void ShowStartBlocked(std::function<void()> retry);
  // Drops a connect waiting on the balance (a disconnect, sign-in and sign-out).
  void CancelBalanceCheck();
  // Tells the sdk's start gate what the window reads: the live contract
  // status, the balance as the store last read it, the plan and a purchase
  // being confirmed (UpdateBalanceNotice).
  void FeedStartGate();
  // A connect the balance blocked, retried by itself once data is back
  // (balance_notice::BalanceRecovery): the press the gate refused (the retry
  // it was handed), or the connection held out of balance.
  balance_notice::BalanceRecovery<std::function<void()>> balanceRecovery_;
  // ObserveBalanceRecovery is running the refused press, or the gate admitted
  // a press that waited on the balance: the gate is not asked again
  bool retryingRefusedConnect_ = false;
  // Feeds the recovery after the start gate (UpdateBalanceNotice), shows its
  // lines on the Connect page, and makes the retry it decides on.
  void ObserveBalanceRecovery();
  // Another connect, the user's Disconnect, a sign-out or Cancel: nothing
  // waits on the balance any more.
  void ClearBalanceRecovery();
  // Reads whether the refusal in hand is a paying account's data limit, and tells
  // the Connect page's status row, ahead of the reading it goes with.
  void ObserveDataLimit();
  balance_notice::DataLimitGate dataLimitGate_;
  bool dataLimit_ = false;
  bool planSaysRefusal_ = false;  // a refusal stands over a Pro plan (health::WithPlan)
  bool planConfirming_ = false;   // a purchase is being confirmed (health::WithPlan)
  // The held alert's signals, as UpdateBalanceNotice builds them, and the
  // balance as the gate reads it, for the recovery and its lines.
  balance_notice::Signals BalanceSignals() const;
  balance_notice::AccountBalance CurrentAccountBalance() const;
  // Shows the recovery's lines on the Connect page (no retry).
  void ApplyBalanceRecoveryLines();
  // the press waiting on the sdk's balance read, and its count
  std::function<void()> pendingConnect_;
  bool balanceCheckPending_ = false;
  uint64_t balanceCheck_ = 0;
  // The upgrade path: guest conversion for a guest, else the upgrade sheet,
  // opened from entryPoint (URNET_PAYWALL_ENTRY_POINT_*) and, for a Pro
  // feature gate, about feature (URNET_PAYWALL_FEATURE_*, else ""): its
  // paywall.shown, once per opening.
  void OpenUpgrade(std::string entryPoint, std::string feature);
  // Account's "Payment in progress": the upgrade sheet on the saved invoice.
  void OpenCryptoInvoice();
  // The invoice's state onto Account's row (CryptoInvoiceHost's feed).
  void ApplyCryptoInvoiceRow();
  // Account's "Payment in progress" keeps the invoice's status current while
  // it is on screen (mapped) and the window is not minimized, as the sheet's
  // invoice does: a viewer of the invoice (CryptoInvoiceHost::AddVisibleViewer).
  void ApplyCryptoRowViewer();
  bool WindowSuspended();
  // A paid invoice that no sheet delivered (CryptoInvoiceHost::ClaimPaid) is
  // the main window's sheet's to deliver, after every subscriber has had the
  // change that paid it (the sheet showing the invoice claims it first): the
  // sheet opens on its success with the kept refund code
  // (UpgradeSheet::OpenPaidSuccess). A paid invoice without a code opens
  // nothing (crypto_pay::PaidFollowUpDue), as before.
  void ScheduleCryptoPaidFollowUp();
  void DeliverPaidCryptoInvoice();
  // "About your data" (DataInfoSheet): Account's info button, the Connect
  // page alert's Why?
  void OpenDataInfo();
  // tray app: skip window-widget updates while hidden (resynced on show) so a
  // hidden window doesn't churn on high-frequency SDK updates
  bool windowVisible_ = false;
  bool homeRevealed_ = false;  // Home has shown once in this window (its entrance)
  sigc::connection appFocusSync_;      // the pending coalesced focus reading
  sigc::connection geometrySave_;      // the pending save after a resize
  signin::AppFocusAway appFocusAway_;  // how long the coalesced reading was away
  sigc::connection toplevelsChanged_;  // the toplevel list's items-changed hook
  LiveStats lastStats_;  // resynced into the widgets when the window is shown

  // Device-location override (GeoClue static source). Owned here rather than by
  // the sheet so that its MANDATORY startup cleanup runs on every launch, even
  // when the feature's UI is never opened -- nothing on the system reverts
  // /etc/geolocation for us, so an override left by a killed process would
  // otherwise persist indefinitely, across reboots.
  std::unique_ptr<GeoClueLocationOverride> locationOverride_;
  std::unique_ptr<ProviderLocationsSheet> providerLocationsSheet_;
};

}  // namespace urnw
