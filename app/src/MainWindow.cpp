// SPDX-License-Identifier: MPL-2.0
#include "MainWindow.hpp"
#include "ExternalLaunch.hpp"
#include "DataInfo.hpp"
#include "DurationWords.hpp"
#include "ProFeaturesText.hpp"
#include "ProUpgradeReaction.hpp"

#include "SsoBridge.hpp"

#include <adwaita.h>
#include <glib.h>
#include <urnetwork_sdk.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <utility>

#include <glibmm/datetime.h>

#include "AppPrefs.hpp"
#include "AppSplit.hpp"
#include "BittensorKeyHost.hpp"
#include "BittensorWalletChooser.hpp"
#include "BittensorWalletFlow.hpp"
#include "ReferralRoyalty.hpp"
#include "BrandIcons.hpp"
#include "ClientLimitText.hpp"
#include "CryptoInvoiceHost.hpp"
#include "CryptoPay.hpp"
#include "DaemonUnreachableCopy.hpp"
#include "DisplayText.hpp"
#include "FailsafeNotice.hpp"
#include "Formatters.hpp"
#include "UrTheme.hpp"
#include "WalletBridgeRoute.hpp"
#include "I18n.hpp"
#include "KeyedFlow.hpp"
#include "RecoveryPhraseNotice.hpp"
#include "LocationSelection.hpp"
#include "PaymentMethodRow.hpp"  // LabelText: a line the SDK hands out
#include "SsoButtons.hpp"
#include "SsoStack.hpp"
#include "StatusStripPresentation.hpp"
#include "SubscriptionState.hpp"
#include "TeamSignInHost.hpp"
#include "ThemeHost.hpp"
#include "Top200Binding.hpp"
#include "TrayPolicy.hpp"
#include "Ui.hpp"
#include "WindowGeometry.hpp"
#include "sidecar/ComputeBarSamples.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/Measure.hpp"
#include "sidecar/Navigation.hpp"
#include "sidecar/NoticeTarget.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/JoinedInvite.hpp"
#include "sidecar/account/NameParts.hpp"
#include "sidecar/storage/Storage.hpp"

// meson passes the release's version to both binaries; the same fallback as in SdkHost.cpp
#ifndef UR_APP_VERSION
#define UR_APP_VERSION "0.0.0"
#endif

namespace urnw {

namespace {

#ifdef UR_DEVELOPER_SHELL
// A preview with this computer's own service, set up as the app of this release would.
constexpr const char* kPreviewServiceVersion = "URNETWORK_PREVIEW_SERVICE_VERSION";
#endif
constexpr const char* kOnboardingPendingKey = "onboarding_pending";
// the pending introduction was closed before its end, once
constexpr const char* kOnboardingClosedOnceKey = "onboarding_closed_once";
// the auth code sign-in's line for a sign-in whose outcome is unknown
constexpr ApiLine kCodeSignInUnconfirmedLine{
    "auth_code_outcome_unknown",
    "We couldn't confirm the sign-in. The code may have been used: get a new code and try again."};

// An RFC 3339 time as the locale's date ("10/20/2026"), "" when unreadable:
// the date a crypto year's renewal notice names.
std::string LocalDateText(const std::string& rfc3339) {
  if (rfc3339.empty()) return std::string();
  const Glib::DateTime when = Glib::DateTime::create_from_iso8601(rfc3339);
  if (!when) return std::string();
  return when.to_local().format("%x").raw();
}

// An RFC 3339 time as unix seconds, nullopt when it does not parse.
std::optional<int64_t> UnixSecondsOf(const std::string& rfc3339) {
  if (rfc3339.empty()) return std::nullopt;
  const Glib::DateTime when = Glib::DateTime::create_from_iso8601(rfc3339);
  if (!when) return std::nullopt;
  return static_cast<int64_t>(when.to_unix());
}

// The wall clock, in seconds: the data and plan alerts' UTC days and ends are
// on it.
int64_t WallClockSeconds() { return g_get_real_time() / G_USEC_PER_SEC; }

// A whole-number preference, nullopt when it was never saved.
std::optional<int64_t> PrefInt64(const char* key) {
  constexpr int64_t kNone = INT64_MIN;
  const int64_t value = prefs::Get<int64_t>(key, kNone);
  if (value == kNone) return std::nullopt;
  return value;
}

// What a sign-in screen says for a refused sign-in: when the account's cap of
// active sessions refused it, where to sign sessions out (a device that is
// signed in, Account > Sessions); when the network's client limit refused this
// device's client, what to do (an upgrade, or a freed slot: the sdk's
// prompt); never the server's words for either (with x402 on the client
// limit's were the payment terms; session_limit::SignInRefusalBody). Otherwise
// `error`: the server's words for an api call's refusal, by the sdk's one rule
// for a failed sign-in's words on every app (AuthResult::refusalText,
// urnet::signInErrorText), or the screen's own line when there are none, and
// never Go's words for a call that failed.
Glib::ustring SignInFailureText(bool sessionLimit, client_limit::Prompt clientLimitPrompt,
                                const std::string& error, const char* screenLine) {
  if (const client_limit::Text* body =
          session_limit::SignInRefusalBody(sessionLimit, clientLimitPrompt)) {
    return client_limit::BodyText(*body);
  }
  return error.empty() ? Glib::ustring(screenLine) : Glib::ustring(error);
}

Glib::ustring SignInFailureText(const AuthResult& r, const char* screenLine) {
  // a sign-in the person left, or signed out from: its answer is nobody's
  if (bridge::IsSuperseded(r.error)) return {};
  // a busy server, or a call that needs a sign-in, by the sdk's kind of the
  // call's error (linux audit LIN-12); a sign-in whose outcome is unknown
  // keeps the screen's line, since its retry sends a fresh request
  const ApiLine line = ApiFailureLine(r.apiErrorKind, ApiLine{"", screenLine},
                                      ApiLine{"", screenLine});
  if (line.key[0] != '\0') screenLine = T_(line.key, line.english);
  // too many tries (the api's attempt limit or the edge's, a 429) and no
  // answer, by the sdk's sign-in kind of the call's error, in place of the
  // screen's own line (support inbox 10236)
  if (const ApiLine kindLine = SignInFailureKindLine(r.signInFailureKind); kindLine.key[0] != '\0') {
    screenLine = T_(kindLine.key, kindLine.english);
  }
  // an api call's failure in the sdk's words; a wallet flow's own failure in
  // the words it carries
  return SignInFailureText(r.sessionLimit, r.clientLimitPrompt,
                           r.apiFailed ? r.refusalText : r.error, screenLine);
}
}  // namespace
namespace {

// Get started is enabled by the sdk's one rule for the email or phone field on
// every app (urnet::classifyUserAuth): an email address, a phone number, or a
// phone number in a format the login does not send, for which it says how to
// write it. Empty or other text keeps it disabled. The app's own rule (an "@",
// or 7 digits) sent "(555) 123-4567" as typed, and enabled Get started for
// "abc", which then did nothing.
bool UserAuthCanContinue(const std::string& userAuth) {
  const auto classification = urnet::classifyUserAuth(userAuth);
  return classification && classification->can_continue;
}

// Shown and not minimized — deliberately NOT focus (windows §7.15: the
// presentation gate stops every animation, chart, poll and carousel when the
// window is hidden, but "focus loss deliberately does NOT stop them"). Gating
// on is_active() froze the login carousel the moment the user clicked any
// other window, which reads as "the login screen is a static image".
constexpr bool WindowPresentationShouldRun(bool visible, bool mapped) {
  return visible && mapped;
}

static_assert(WindowPresentationShouldRun(true, true));
static_assert(!WindowPresentationShouldRun(true, false));
static_assert(!WindowPresentationShouldRun(false, true));

// The copy for a daemon that ANSWERED and refused on authorization grounds.
//
// THE POINT OF THIS FUNCTION: none of these may ever reach the user as a
// service that is not running or not installed. The service is running — it is
// running well enough to have made a policy decision about this account and
// told us so. Sending the user to `systemctl start` for a polkit denial is the
// single worst outcome available here, which is why the authorization verdict
// is checked BEFORE the generic failure copy and why it is carried on its own
// enum rather than folded into DaemonUnreachableReason (ControlClient.hpp says why at length).
//
// `detail` is the daemon's own message, appended only where it adds a fact the
// sentence cannot carry.
Glib::ustring DaemonAuthRefusalCopy(DaemonAuthOutcome outcome, const std::string& detail) {
  switch (outcome) {
    case DaemonAuthOutcome::Denied:
      return T_("daemon_auth_denied",
                "This device's policy does not allow this account to connect through "
                "URnetwork. An administrator can change that.");
    case DaemonAuthOutcome::ChallengeRequired:
      return T_("daemon_auth_required",
                "Connecting from this session needs administrator permission. Press "
                "Connect again to be asked, or use the session at this device's screen.");
    case DaemonAuthOutcome::Dismissed:
      // DELIBERATELY EMPTY, and this is the whole behaviour, not an omission.
      // The user was shown the polkit dialog and closed it: they changed their
      // mind. Rendering a banner (or emitting a g_warning) for a decision the
      // user just made is the product's own documented mistake —
      // docs/parity/settings.md:130, "User-declined elevation = SILENCE (the
      // user changed their mind), not an error." Any copy here is a bug.
      return {};
    case DaemonAuthOutcome::Unavailable:
      return T_("daemon_auth_unavailable",
                "This device has no polkit authorization service, so the URnetwork "
                "system service falls back to the 'urnetwork' group. Add your user to "
                "it and sign out and back in.");
    case DaemonAuthOutcome::CheckFailed: {
      Glib::ustring notice =
          T_("daemon_auth_check_failed",
             "The URnetwork system service could not check whether this account is "
             "allowed to connect, so it did not connect. Try again.");
      // The daemon's detail names the actual failure (bus error, polkitd gone,
      // an unreadable /proc entry) and there is no way to guess it from here.
      if (!detail.empty()) notice += " (" + detail + ")";
      return notice;
    }
    case DaemonAuthOutcome::TimedOut:
      return T_("daemon_auth_timeout",
                "The permission request was not answered, so nothing was connected. "
                "Press Connect to try again.");
    case DaemonAuthOutcome::NotTunnelOwner:
      return T_("daemon_tunnel_owned_by_other_user",
                "Another user on this device is connected through URnetwork. Disconnect "
                "it from their session, or take it over with administrator permission.");
    case DaemonAuthOutcome::None:
    case DaemonAuthOutcome::Authorized:
      // Not a refusal: the caller must not have asked (IsAuthRefusal gates it)
      // and falls through to the ordinary failure copy.
      break;
  }
  return {};
}

}  // namespace

MainWindow::MainWindow(SdkHost& host)
    : host_(host), balance_(host), reengage_(*this, host), crashReportPrompt_(*this, host) {
  set_title("URnetwork");
  IgnoreDismissalEcho(*this);
  // A link that could not be opened after its launch began (the portal found
  // no handler and there is no systemd-run, or systemd-run could not make its
  // scope): said here, as a refused launch is said where it was asked
  // (ExternalLaunch.hpp).
  ext_launch::SetFailureHandler([this](const std::string&) {
    ShowToast(stack_, T_("something_went_wrong", "Something went wrong."));
  });
  // The size the last run left, or the desktop default (windows shell parity:
  // 1120x820dip, min 400x480). The preview harness always opens at the default.
  window_geometry::Size size;
  const bool restore = g_getenv("URNETWORK_PREVIEW_UI") == nullptr;
  if (restore) {
    size = window_geometry::SizeToOpenAt(prefs::Get<int64_t>(window_geometry::kWidthKey, 0),
                                         prefs::Get<int64_t>(window_geometry::kHeightKey, 0));
  }
  set_default_size(size.width, size.height);
  set_size_request(window_geometry::kMinWidth, window_geometry::kMinHeight);
  if (restore && prefs::Get<bool>(window_geometry::kMaximizedKey, false)) maximize();
  // Saved again shortly after every resize and maximize as well, not only at
  // close and Quit: a logout or a SIGTERM ends the app with neither.
  if (restore) {
    const auto saveSoon = [this] {
      geometrySave_.disconnect();
      geometrySave_ = Glib::signal_timeout().connect(
          [this] {
            SaveGeometry();
            return false;
          },
          window_geometry::kSaveDebounceMillis);
    };
    property_default_width().signal_changed().connect(saveSoon);
    property_default_height().signal_changed().connect(saveSoon);
    property_maximized().signal_changed().connect(saveSoon);
  }

  BuildChrome();
  BuildLogin();
  BuildPasswordStep();
  BuildSeedphraseStep();
  BuildInstantStep();
  BuildHome();
  BuildAuthPages();

  // In-app re-engagement (ReengageHost): the welcome-back sheet's Connect is
  // the Connect page's own press, its Something else the Support page's
  // feedback form, and the offer's Turn on switches on Settings' Launch
  // URnetwork on system startup and Connect automatically when the app starts
  // through Settings, so both switches show it.
  reengage_.on_connect = [this] {
    if (shell_) shell_->Navigate("connect");
    ToggleConnect(/*disconnect=*/false);
  };
  reengage_.on_open_feedback = [this] {
    if (shell_) shell_->Navigate("support");
  };
  reengage_.auto_connect_available = [] { return SettingsPage::LaunchAtStartupAvailable(); };
  reengage_.auto_connect_on = [] { return SettingsPage::AutoConnectOn(); };
  reengage_.on_turn_on_auto_connect = [this] {
    if (settingsPage_) settingsPage_->TurnOnAutoConnect();
  };
  const auto sheetShowing = [this] {
    return sheetOpen_ || (onboarding_ && onboarding_->get_visible()) ||
           (computePage_ && computePage_->get_visible()) ||
           (namePage_ && namePage_->get_visible());
  };
  // one question at a time, whichever comes first
  reengage_.sheet_showing = [this, sheetShowing] {
    return sheetShowing() || crashReportPrompt_.IsOpen();
  };
  crashReportPrompt_.sheet_showing = [this, sheetShowing] {
    return sheetShowing() || reengage_.SheetOpen();
  };
  // The product-updates prompt opens over Connect only, and its Open Settings
  // opens Settings at the product-updates row for a visit whose tick records
  // the prompt (SettingsPage::ShowProductUpdatesFromPrompt, after the
  // navigation's Load).
  reengage_.main_screen_showing = [this] {
    return stack_.get_visible_child_name() == "home" && shell_ &&
           shell_->CurrentTag() == "connect";
  };
  reengage_.on_open_product_updates = [this] {
    if (!shell_ || !settingsPage_) return;
    shell_->Navigate("settings");
    settingsPage_->ShowProductUpdatesFromPrompt();
  };
  // the same timer keeps the trial reminder, and hands it back at its time
  reengage_.on_trial_reminder_due = [this] { OnTrialReminderDue(); };
#ifdef UR_DEVELOPER_SHELL
  // URNETWORK_PREVIEW_COMPUTE_BAR=<state> (sidecar/ComputeBarSamples.hpp) draws the
  // compute balance bar where a transfer balance's is, for the same reviews. It shows in
  // the open shell alone, so the preview opens that first
  if (const char* sample = g_getenv("URNETWORK_PREVIEW_COMPUTE_BAR"); sample && *sample) {
    computeFeed_->ShowSample(sidecar::ComputeBarSample(sample));
  }
#endif
  // URNW_ONBOARDING_PREVIEW=1 opens the onboarding flow over whatever is
  // showing, for design review without an account (no data behind it)
  if (const char* preview = g_getenv("URNW_ONBOARDING_PREVIEW"); preview && *preview) {
    const std::string tag(preview);
    const int step = std::max(1, atoi(preview));
    Glib::signal_timeout().connect_once([this, tag, step] {
      if (!onboarding_) {
        onboarding_ = std::make_unique<OnboardingWindow>(*this, host_, balance_, computeBar_);
        onboarding_->on_guest_sign_in_required = [this] { OnOnboardingGuestSignInRequired(); };
      }
      // URNW_ONBOARDING_PREVIEW_OFFER=1 seeds a sample welcome offer (no
      // session behind the preview, so nothing is issued): the offer card on
      // the plan page and the offer page print the sample's numbers
      if (const char* sample = g_getenv("URNW_ONBOARDING_PREVIEW_OFFER"); sample && *sample) {
        urnet::OnboardingOffer offer;
        offer.state = "active";
        offer.percent_off = 25;
        offer.months_free = 3;
        offer.first_year_usd = 30;
        offer.regular_year_usd = 40;
        offer.tier = "standard";
        offer.currency = "USD";
        offer.expires_at =
            Glib::DateTime::create_now_utc().add_days(5).format_iso8601();
        balance_.SetOffer(offer);
      }
      // "offer" reviews the urnetwork://onboarding/offer destination: the
      // offer page on its own
      if (tag == "offer") {
        onboarding_->OpenOffer();
      } else {
        onboarding_->OpenAt(step);
      }
    }, 800);
  }
  // AdwToastOverlay across the page stack: hosts the window's toasts (the
  // balance recovery's reconnecting notice; the detail sheets carry their own
  // overlays; see Ui.hpp ShowToast).
  GtkWidget* toastOverlay = adw_toast_overlay_new();
  adw_toast_overlay_set_child(ADW_TOAST_OVERLAY(toastOverlay), GTK_WIDGET(stack_.gobj()));
  // Home's first entrance runs on the page crossfade's duration (ApplyAuthState);
  // every other swap of this stack passes no transition.
  stack_.set_transition_duration(motion::kBaseMs);
  // The Pro celebration wraps everything: the page stack (with its toasts)
  // sits in the mosaic container, and the confetti overlay floats above it.
  // Both are inert until a flight starts (ProCelebration.hpp).
  proPixelateBin_ = Gtk::make_managed<PixelateBin>(proFlightClock_);
  proPixelateBin_->SetChild(*Glib::wrap(toastOverlay));
  auto* windowOverlay = Gtk::make_managed<Gtk::Overlay>();
  windowOverlay->set_child(*proPixelateBin_);
  proCelebration_ = Gtk::make_managed<ProCelebrationOverlay>(proFlightClock_);
  proCelebration_->on_frame = [this] {
    if (proPixelateBin_) proPixelateBin_->queue_draw();
  };
  windowOverlay->add_overlay(*proCelebration_);
  windowOverlay->set_measure_overlay(*proCelebration_, false);
  set_child(*windowOverlay);

  // Track window visibility (tray app: closing hides to tray). Skip window-widget
  // updates while hidden and resync when shown, so a hidden window doesn't churn
  // on high-frequency SDK updates. Live stats and the balance poll follow this
  // same gate (the balance store resyncs itself on show).
  auto reconcilePresentation = [this] {
    const bool presentationActive =
        WindowPresentationShouldRun(get_visible(), get_mapped());
    if (windowVisible_ == presentationActive) return;
    windowVisible_ = presentationActive;
    host_.SetPresentationActive(windowVisible_);
    // The pages' re-show reads run once the queued open has settled.
    if (windowVisible_) drawerEventsOwed_ = true;
    balance_.SetWindowVisible(windowVisible_);
    UpdateCarouselRunning();
    UpdateSignInMethods();
    if (connectPage_) connectPage_->SetPresentationActive(windowVisible_);
    if (earningsPage_) earningsPage_->SetPresentationActive(windowVisible_);
    // the Sessions controller's foreground (its visibility is the page's map)
    if (sessionsPage_) sessionsPage_->SetPresentationActive(windowVisible_);
    if (developerPage_) developerPage_->SetPresenting(windowVisible_);
    if (deletedNetwork_) deletedNetwork_->SetShown(windowVisible_);
    ShowLeftData();
    // the slow numbers are read sooner while the window shows the pill's
    ScheduleSlowRefresh();
    // a window back in front reads the network's proxies again
    ObserveProFeaturesFront();
    // ...and Settings' preferences, when it shows them
    ObserveSettingsFront();
    // ...and a sidecar that was not there is looked for again
    sidecar_->SetForeground(windowVisible_);
    computeFeed_->SetShown(windowVisible_);
    clockWatch_->SetShown(windowVisible_);
    // ...records a connection that is up, and a showing signed in asks about
    // the welcome back (once per run), then the product-updates prompt
    // (ReengageHost)
    reengage_.SetPresenting(windowVisible_);
    // the first showing asks whether to send what a crash left
    crashReportPrompt_.SetPresenting(windowVisible_);
    if (windowVisible_) {
      // The reading is RE-READ, never replayed, but not here: the queued
      // SetPresentationActive(true) above hands on the reading its own
      // controller gives once it has opened, off the GTK thread.
      ApplyStats(lastStats_);
    }
  };
  property_visible().signal_changed().connect(reconcilePresentation);
  signal_map().connect(reconcilePresentation);
  signal_unmap().connect(reconcilePresentation);
  // Focus is NOT part of the presentation gate (see above), but the purchase
  // confirmation poll also pauses on it: a hosted checkout leaves this window
  // visible behind the browser while the user pays (UPGRADE.md D1).
  TrackAppFocus();
  // The window reveal (Hero Bloom): plays once per show on the signed-out
  // frame; hiding mid-reveal must never leave a hero pinned at 0.92 —
  // CancelToFinal on unmap.
  signal_map().connect([this] {
    if (!host_.IsLoggedIn() && stack_.get_visible_child_name() == "login") {
      RunSignedOutReveal();
    }
  });
  signal_unmap().connect([this] { SettleReveal(); });
  // the carousel runs only on the initial login step, which offers a sign-in
  // to finish whenever it shows
  stack_.property_visible_child_name().signal_changed().connect([this] {
    UpdateCarouselRunning();
    UpdateSignInMethods();
    if (stack_.get_visible_child_name() == "login") {
      RefreshFinishSigningIn();
      ShowDeletedNetwork();
    }
    ShowLeftData();
  });

  // Balance/plan changes land on the GTK loop already (the store marshals);
  // fan out to the upgrade sheet's states, the pages and the balance gate.
  balance_.SetChangedHandler([this] {
    if (upgradeSheet_) upgradeSheet_->OnBalanceChanged();
    // the onboarding flow checks out through a sheet of its own, which the
    // store would never reach otherwise: it spun on "Processing payment"
    if (onboarding_) onboarding_->OnBalanceChanged();
    // a converted guest's purchase continues once the server stops reporting a guest
    guestUpgrade_.Poll(balance_.IsGuest());
    TellSidecarAccount();
    ApplyStatusStripDetails();  // the strip's Network field names a guest
    UpdateBalanceNotice();  // a Pro upgrade or a settled poll moves the gate
    // Earnings gates its upgrade door and its plan-flavoured copy on the
    // plan's two bits.
    if (earningsPage_) earningsPage_->SetBalanceState(balance_.IsPro(), balance_.IsGuest());
    // Account paints its whole plan pane from ONE relayed snapshot — the page
    // never touches the store, which is window-owned and shared with the
    // balance warning and the upgrade sheet.
    if (accountPage_) {
      AccountBalance snapshot;
      snapshot.usedByteCount = balance_.UsedByteCount();
      snapshot.pendingByteCount = balance_.PendingByteCount();
      snapshot.availableByteCount = balance_.AvailableByteCount();
      snapshot.startBalanceByteCount = balance_.StartBalanceByteCount();
      snapshot.isPro = balance_.IsPro();
      // the plan to show: never Free before the server says so (4074)
      snapshot.shownPlan = balance_.ShownPlan();
      snapshot.planReadFailed = balance_.PlanReadFailed();
      snapshot.guest = balance_.IsGuest();
      snapshot.signsInFirst = balance_.SignsInFirst();
      snapshot.buyPro = balance_.BuyPro();
      snapshot.subscriptionStoreFamily = balance_.SubscriptionStoreFamily();
      // a one-time crypto year: due for renewal, and by when
      snapshot.cryptoTermNotice = balance_.CryptoTermNoticeDue();
      snapshot.cryptoTermRenewBy = LocalDateText(balance_.CryptoTermGraceEnd());
      // the payment failed notice, the other-plan notice and the free trial's
      // status, as the sdk's tracker decides them
      snapshot.paymentFailed = balance_.PaymentFailed();
      snapshot.otherPlan = balance_.OtherPlan();
      snapshot.trial = balance_.Trial();
      snapshot.loaded = balance_.HasFetched();
      snapshot.confirming = balance_.IsPolling();
      snapshot.timedOut = balance_.PurchaseConfirmationTimedOut();
      // the referral figures, as the referral controller has them
      snapshot.referral = balance_.Referral();
      accountPage_->ApplyBalance(snapshot);
    }
    // The Refer and earn page paints its card from the same store.
    if (referralsPage_) referralsPage_->OnBalanceChanged();
    // The free -> Pro upgrade (ProUpgradeReaction.hpp): the provide control
    // mode stands, and the Pro celebration plays once per purchase. The store
    // confirms the flip after checkout (the upgrade sheet's success state
    // reads the same snapshot), and the flight plays over whatever is on screen.
    if (balance_.DidDetectUpgradeToPro() && !proCelebrated_) {
      const std::string provideControlMode = host_.GetProvideControlMode();
      const ProUpgradeReaction reaction =
          ReactToProUpgrade(true, proCelebrated_, provideControlMode);
      if (reaction.provideControlMode != provideControlMode) {
        host_.SetProvideControlMode(reaction.provideControlMode);
        // the connect page's picker shows the mode the reaction holds
        if (connectPage_) connectPage_->Resync();
      }
      if (reaction.celebrate) {
        proCelebrated_ = true;
        // a paid coin invoice's refund code on screen holds it until its
        // success is closed (the balance itself is read at once regardless)
        if (proCelebrationHold_.Celebrate(host_.CryptoInvoice().CelebrationHeld(),
                                          host_.CryptoInvoice().Session())) {
          LaunchProCelebration();
        }
      }
    }
    // The plan turned Pro in this run (the store had read a free plan, and reads
    // Pro now), as after a purchase from the client limit notice's Get Pro: a
    // device the limit holds off dials again at once instead of waiting out the
    // hold. Never at launch, where the plan starts unread, so an account that
    // was Pro already, held at the Pro limit, is not redialed on every start
    // (the sdk ends at most one hold per 30 s, and none with none in force).
    const bool planLoaded = balance_.HasFetched();
    const bool planPro = balance_.IsPro();
    const bool upgraded = clientLimitPlanLoaded_ && !clientLimitPlanPro_ && planLoaded && planPro;
    // ...and either way, a purchase or a lapse, the Pro features notice reads
    // the network's proxies again: the server reads the plan beside them live
    const bool planChanged = clientLimitPlanLoaded_ && planLoaded && planPro != clientLimitPlanPro_;
    clientLimitPlanLoaded_ = planLoaded;
    clientLimitPlanPro_ = planPro;
    // a purchase is a change the server confirmed: the change retry, past the
    // backoff of any retries refused before it
    if (upgraded && client_limit::Held(clientLimitReading_)) {
      host_.RetryClientLimitAfterChange("the plan turned Pro");
    }
    if (planChanged) {
      RefreshProFeatures(planPro ? "the plan turned Pro" : "the plan is no longer Pro");
    }
    // low data on a free plan, and a Pro that will not renew (D4)
    ObserveDataPlanAlerts();
    // a guest that has paid is asked to add a sign-in, after the celebration
    OfferGuestSignIn();
  });

  // Referral celebrations (the king-frog gold moments): the first referral
  // gets the full-screen crowning sheet; later batches get the gold snackbar.
  // The store only polls while the window is visible, so the celebration
  // always has a window to land in. The bonus is the referral snapshot's (the
  // server's terms), not a number of the app's.
  balance_.SetReferralCelebrationHandler([this](const ReferralCelebration& celebration) {
    const urnet::ReferralSnapshot& referral = balance_.Referral();
    if (celebration.isFirst) {
      ShowReferralCelebrationSheet(*this, celebration.joined, referral.referral_code);
      return;
    }
    if (shell_) {
      shell_->snackbar().Show(
          Format(TN_("referral_toast_joined",
                     "A friend joined with your code! +{1} GiB/day, for life.",
                     "{0} friends joined with your code! +{1} GiB/day each, for life.",
                     celebration.joined),
                 celebration.joined, referral.bonus_gib_per_day),
          kit::Snackbar::Severity::Gold);
    }
  });

  // Little data left (the sdk's LowDataWarningForBalance, once per threshold
  // per balance period): the alert, and the notification out of sight. The
  // store only polls while the window is visible. Nothing disconnects.
  balance_.SetLowDataWarningHandler(
      [this](const urnet::LowDataWarning& warning) { OnLowDataWarning(warning); });
  // and it goes as soon as new data arrives (owner, 2026-12-04)
  balance_.SetLowDataWarningEndedHandler([this] { OnLowDataWarningEnded(); });

  // The sdk's subscription state changed (after the changed handler above
  // repainted Account): the trial reminder follows its plan, from the id of
  // the one an earlier run showed.
  trialReminder_ = trial_reminder::KeptFrom(prefs::ReadAll());
  balance_.SetSubscriptionStateHandler([this] { ApplyTrialReminder(); });

  // Auth-state transitions are marshaled onto the GTK loop and flip the view.
  host_.SetAuthStateHandler([this](bool loggedIn, uint64_t epoch) {
    PostToMain([this, loggedIn, epoch] {
      if (!host_.AuthEpochCurrent(epoch)) return;
      if (settingsPage_) settingsPage_->SetBlockedLocationsAuthEpoch(epoch);
      TellSidecarSignIn(loggedIn ? std::optional<uint64_t>(epoch) : std::nullopt);
      ApplyAuthState(loggedIn);
    });
  });
  host_.SetApiUnreachableHandler([this](const std::string& error) {
    PostToMain([this, error] { OnApiUnreachable(error); });
  });
  host_.SetJwtRefreshedHandler([this] {
    PostToMain([this] { balance_.OnJwtRefreshed(); });
  });
  host_.SetOnboardingLinkHandler([this](const std::string& url) {
    PostToMain([this, url] { HandleOnboardingLink(url); });
  });
  host_.teamSignIn().onChange = [this] { ShowTeamSignIn(); };
  host_.SetTeamRepairHandler(
      [this](urnet::TeamRepairViewController repair) { OpenTeamRepair(std::move(repair)); });
  // the sign-in that waits for it takes it, on whichever page it is
  host_.SetCloudLinkHandler([this](const std::string& url) {
    const sidecar::Attached& attached = sidecar_->attached();
    if (!attached.sidecar) return;
    sidecar_->loops().worker([sidecar = attached.sidecar, url] {
      try {
        sidecar->cloudConsoleLink(url);
      } catch (const std::exception&) {
      }
    });
  });
  host_.SetTop200LinkHandler([this](const std::string& url) {
    PostToMain([this, url] { HandleTop200Link(url); });
  });
  // THE CONNECTION FEED, AND IT IS NOT GATED ON VISIBILITY. That asymmetry —
  // this push ungated beside a stats push gated on windowVisible_ — is how two
  // copies of one fact came to describe two different moments. There is one
  // copy now, and it carries every field, so there is nothing left to age
  // independently.
  host_.SetConnectReadingHandler([this](ConnectReading reading) {
    PostToMain([this, reading] { ApplyConnectReading(reading); });
  });
  // The slow-internet feed, ungated for the same reason: the tray and the
  // desktop notification follow it while the window sits in the tray.
  slowNotifyEnabled_ = prefs::Get<bool>(slow_internet::kNotifyPrefKey, true);
  host_.SetTransportDelayHandler([this](slow_internet::Reading reading) {
    PostToMain([this, reading] { ApplyTransportDelay(reading); });
  });
  // The client limit hold, ungated for the same reason: the notification
  // follows it while the window sits in the tray (ClientLimitNotice.hpp).
  host_.SetClientLimitHandler([this](client_limit::Reading reading) {
    PostToMain([this, reading] { ApplyClientLimit(reading); });
  });
  // The hotspot proxy's joins, ungated for the same reason: their notification
  // follows them while the window sits in the tray.
  host_.SetHotspotProxyDeviceEventHandler([this](hotspot_proxy::DeviceEvent event) {
    PostToMain([this, event] { OnHotspotProxyDeviceEvent(event); });
  });
  // Settings' earnings email row, ungated too: its controller lives with the
  // sign-in and keeps its row while the window sits in the tray, so the page
  // is drawn from it at each change and shows it as it is.
  host_.SetEarningsEmailHandler([this] {
    PostToMain([this] {
      if (settingsPage_) settingsPage_->OnEarningsEmailEvent();
    });
  });
  // A sign-in the client limit refused, whichever screen signed in, offers its
  // device list; the list's retry of it says how it went.
  // A new account's sign-in was saved before its phrase was confirmed (owner
  // decision 10): its phrase is unconfirmed until the sheet is confirmed, and
  // the Account page offers Show recovery phrase meanwhile, a restart
  // included (RecoveryPhraseNotice.hpp).
  host_.SetSignInSavedHandler([this](const std::string& networkId) {
    if (!instantPhraseConfirmed_) prefs::Set(recovery_phrase::kUnconfirmedNetworkKey, networkId);
  });
  host_.SetClientLimitRefusalHandler([this](client_limit::Prompt prompt) {
    PostToMain([this, prompt] { OfferSignInManageDevices(prompt); });
  });
  host_.SetRefusedSignInRetryHandler([this](AuthResult result) {
    PostToMain([this, result] { OnRefusedSignInRetry(result); });
  });
  // The command queue settled: a tap's held state ends with the device's own
  // reading, taken on the worker after the last command (already on the main
  // loop).
  host_.SetCommandsSettledHandler([this](ConnectReading reading) { OnCommandsSettled(reading); });
  // ...and the tap's held state ends sooner, once its own command applied.
  host_.SetTapSettledHandler([this](ConnectReading reading) { OnTapSettled(reading); });
  // Live stats (provider count / throughput / provide). Same visibility gate:
  // cache always, but only touch widgets while the window is shown.
  host_.SetStatsHandler([this](const LiveStats& stats) {
    PostToMain([this, stats] {
      lastStats_ = stats;
      if (windowVisible_) ApplyStats(stats);
    });
  });
  // Connect drawer feed (charts / block actions / dns / blocker / controls).
  // Same visibility gate: dropped while hidden, resynced on show.
  // One post waits for each event (EventGate.hpp): the handler re-reads the
  // feed whole, so a second one behind it would be the same work again.
  static_assert(static_cast<unsigned>(DrawerEvent::AppSplit) < EventGate::kMaxEvents,
                "every event has its place in the gate");
  host_.SetDrawerEventHandler([this](DrawerEvent event) {
    if (!drawerEventGate_.Queue(static_cast<unsigned>(event))) return;
    PostToMain([this, event] {
      // before any read: a change from here on posts again
      drawerEventGate_.Take(static_cast<unsigned>(event));
      // The advanced settings changed: the profile is built and set again
      // from them now, whatever the queue holds (the build itself queues
      // behind the commands), and the reads below follow when it settles.
      if (event == DrawerEvent::AdvancedSettings) {
        if (connectPage_) connectPage_->OnHostEvent(event);
        if (host_.CommandsBusy()) drawerEventsOwed_ = true;
        return;
      }
      // The Optimize row draws what its listener told and reads nothing under
      // the device's state lock, so its ring moves on while a command runs.
      if (event == DrawerEvent::Optimize) {
        if (windowVisible_ && connectPage_) connectPage_->OnOptimizeEvent();
        return;
      }
      // While commands are outstanding the re-reads below would wait on the
      // device's state lock, which the command holds through its rpc: they
      // run once the queue settles (OnCommandsSettled).
      if (host_.CommandsBusy()) {
        drawerEventsOwed_ = true;
        return;
      }
      // Panes B/C of Home read this feed. Without it they would only ever
      // refresh on a stats push: block actions, block stats, overrides,
      // contracts, DNS settings, blocker, routeLocal and location changes
      // would never reach the page at all.
      if (windowVisible_ && connectPage_) connectPage_->OnHostEvent(event);
      // ...and so do the earnings page's provider and extender statistics and
      // its read-only extender row (EXTENDER.md N7, O5), under the same gate
      if (windowVisible_ && earningsPage_) earningsPage_->OnHostEvent(event);
      // the Network destination's peers group: a session's PeerViewController,
      // or with no session the provider-only device's peers (the daemon's status)
      if (windowVisible_ && networkPage_ && event == DrawerEvent::Peers) {
        networkPage_->OnPeersEvent();
      }
      // ...and its provider list, which a session's LocationsViewController
      // feeds (the api fallback publishes for itself with no session)
      if (windowVisible_ && networkPage_ && event == DrawerEvent::Locations) {
        networkPage_->OnLocationsEvent();
      }
      // the location chooser's pinned peers and its sections, while it is open
      if (windowVisible_ && locationsSheet_ && locationsSheet_->is_visible()) {
        if (event == DrawerEvent::Locations) locationsSheet_->Refresh();
        if (event == DrawerEvent::Peers) locationsSheet_->OnPeersEvent();
      }
      if (event == DrawerEvent::ProviderSelection) {
        // a wheel step (or any other app-side selection) landing back from the
        // SDK view controller
        if (windowVisible_ && providerLocationsSheet_ && providerLocationsSheet_->get_visible()) {
          providerLocationsSheet_->Refresh();
        }
      }
      if (event == DrawerEvent::ProviderLocations || event == DrawerEvent::DeviceLifecycle) {
        // Deliberately NOT gated on window visibility: the location override
        // must keep following the connect window while the app sits in the
        // tray, or it would report a provider we stopped using.
        SyncLocationOverrideTarget();
        if (windowVisible_ && providerLocationsSheet_ && providerLocationsSheet_->get_visible()) {
          providerLocationsSheet_->Refresh();
        }
      }
      if (event == DrawerEvent::ProviderIdentities) {
        // A provider's e2e session verifying (or dropping) changes only the
        // identicon badge, not the location rows, so the locations sheet must
        // refresh on this event too or a newly sealed provider would show no
        // badge until an unrelated location change forced a rebuild.
        if (windowVisible_ && providerLocationsSheet_ && providerLocationsSheet_->get_visible()) {
          providerLocationsSheet_->Refresh();
        }
        // ...and the open Provider Identities sheet, whose rows these are and
        // whose identicons arrive with this event
        if (windowVisible_ && settingsPage_) settingsPage_->OnProviderIdentitiesEvent();
      }
      // the kill switch, changed from the connect page or the tray, or
      // installed or lifted by the daemon: Settings shows both halves of it
      if (windowVisible_ && settingsPage_ && event == DrawerEvent::RouteLocal) {
        settingsPage_->OnRouteLocalEvent();
      }
      // Settings > Hotspot proxy, while its sheet shows: the proxy's status,
      // its devices from the sheet's controller, and a device arriving or
      // leaving, which neither listener tells
      if (windowVisible_ && settingsPage_ &&
          (event == DrawerEvent::HotspotProxyStatus ||
           event == DrawerEvent::HotspotProxyDevices || event == DrawerEvent::DeviceLifecycle)) {
        settingsPage_->OnHotspotProxyEvent();
      }
      // the Advanced editor, while it shows: its controller's snapshot, and a
      // device coming or going (which opens or closes the controller)
      if (advancedSheet_ && advancedSheet_->get_visible() &&
          (event == DrawerEvent::AdvancedPanel || event == DrawerEvent::DeviceLifecycle)) {
        advancedSheet_->Refresh();
      }
      // Settings > App split rules, while its sheet shows, and the row's note:
      // the app rules controller's snapshot, and a device coming or going
      if (settingsPage_ &&
          (event == DrawerEvent::AppSplit || event == DrawerEvent::DeviceLifecycle)) {
        settingsPage_->OnAppSplitEvent();
      }
    });
  });

  // Device-location override (GeoClue static source). Built unconditionally at
  // startup so its cleanup of an override left by a previous run always
  // happens. The GUI keeps the state machine; the privileged write goes to
  // urnetworkd over the shared control channel (DaemonGeoClueWriter) — this
  // process never needs root. Those calls run on the override's own worker and
  // land here, so the launch never waits on the daemon.
  locationOverride_ = std::make_unique<GeoClueLocationOverride>(
      std::make_unique<DaemonGeoClueWriter>(host_.Control()),
      [](std::function<void()> apply) { PostToMain(std::move(apply)); });

  // The location picks (Network page, location chooser) connect through the
  // host directly; the host asks the same gate, for a location pick (another
  // location while held is a new connect, owner 2026-12-08).
  host_.SetConnectGate([this](std::function<void()> retry) {
    return ConnectBlockedByBalance(urnet::ConnectGestureLocation, std::move(retry));
  });
  // ...and a pick starts the tunnel when there is none, through the same start
  // path as the Connect button (its notices, its gate), to the row's location.
  host_.SetRowConnect([this](const std::optional<urnet::ConnectLocation>& location) {
    if (connectPage_) connectPage_->ClearDisconnectIntent();
    StartTunnelUi("location row", location);
  });

  if (host_.IsLoggedIn()) {
    // AUTO-CONNECT IS OPT IN, DEFAULT OFF. Being signed in is not a request to
    // connect: this ran on every launch of a signed-in account and brought the
    // tunnel up — urnet0, capture routes, DNS — before the user touched
    // anything. The preference is device-local (AppPrefs, not the account
    // preferences API: launch behaviour is per-device and must not wait on a
    // network round trip) and gates ONLY this call.
    //
    // Nothing about StartTunnelUi changes, and no other path to it moves. The
    // post-login handlers still connect on a fresh sign-in — that is a user
    // action with an obvious intent, not a launch.
    if (prefs::Get<bool>(prefs::kConnectOnLaunchKey, false)) StartTunnelUi("connect on launch");
    // the sign-in the app starts with; the auth-state handler says each later one
    TellSidecarSignIn(host_.AuthEpoch());
    ApplyAuthState(true);
  } else {
    ApplyAuthState(false);
  }

  // Verification hook for the Google / Apple / Microsoft / X sign-in round trip
  // (with URNETWORK_SSO_SIMULATE, WalletConnect.cpp):
  // URNETWORK_SSO_AUTOSTART=<google|apple|microsoft|x> presses that
  // pill shortly after the window shows, so the whole return path — minted
  // state + nonce, the simulated return, the login call, the error line the
  // server's rejection of an unsigned token paints — runs without a click and
  // lands in a URNETWORK_SHOOT frame. Debug only; inert without SIMULATE.
  if (const char* provider = g_getenv("URNETWORK_SSO_AUTOSTART");
      provider && g_getenv("URNETWORK_SSO_SIMULATE")) {
    const std::string p(provider);
    Glib::signal_timeout().connect_once([this, p] { OnSso(p); }, 1200);
  }

  // The preview harness (windows --preview-ui): URNETWORK_PREVIEW_UI=<tag>
  // renders the signed-in shell with NO session — API loads are skipped (no
  // jwt, no balance poll) and every panel settles on its real empty state.
  // The only way most screens are reviewable without an account.
  if (const char* preview = g_getenv("URNETWORK_PREVIEW_UI")) {
    stack_.set_visible_child("home");
    const std::string tag(preview);
    // The preview harness reviews FOLDS as much as pages: a destination's
    // widest lane only exists above its threshold, and the default 1120 is
    // below three of them.
    if (const char* w = g_getenv("URNETWORK_PREVIEW_WIDTH")) {
      const int width = std::atoi(w);
      if (width > 0) set_default_size(width, 900);
    }
    // Preview mode is a page-level contract, not a shell one: a page in
    // preview must skip its API reads and paint the state it would settle on,
    // rather than sit on a spinner forever with no session behind it.
    if (earningsPage_) earningsPage_->SetPreviewMode(true);
    if (accountPage_) accountPage_->SetPreviewMode(true);
    if (referralsPage_) referralsPage_->SetPreviewMode(true);
    if (sessionsPage_) sessionsPage_->SetPreviewMode(true);
    if (apiKeysPage_) apiKeysPage_->SetPreviewMode(true);
    // DEFERRED to idle, and guarded: a destination's Load() runs API/SDK
    // reads, and in preview there is no session — an exception escaping the
    // WINDOW CONSTRUCTOR would take the process down before anything renders
    // (measured). Navigating after the window exists is also what the real
    // app does; nothing may load from inside the constructor.
    // A short TIMEOUT rather than an idle: the connect canvas keeps the frame
    // clock busy, and a default-priority idle can starve behind redraws for
    // the whole life of the process (observed on macOS: the shoot fired with
    // the Connect page still up and this navigation never logged).
    Glib::signal_timeout().connect_once([this, tag] {
      g_message("preview: navigating to '%s'", tag.c_str());
      try {
#ifdef UR_DEVELOPER_SHELL
        if (tag.rfind("sidecar.", 0) == 0) {
          sidecar_->ShowPreview({});
          sections_->ShowPreview(tag.substr(tag.find('.') + 1));
          return;
        }
        if (g_getenv("URNETWORK_PREVIEW_COMPUTE_BAR")) sidecar_->ShowPreview({});
#endif
        if (shell_ && !tag.empty() && tag != "1") shell_->Navigate(tag);
#ifdef UR_DEVELOPER_SHELL
        // the service of the machine that takes the pictures is on none of them
        if (g_getenv(kPreviewServiceVersion) == nullptr) {
          const char* sample = g_getenv("URNETWORK_PREVIEW_SERVICE");
          service_->ShowSample(sample
                                   ? nlohmann::json::parse(sample).get<urnet::LinuxServiceSnapshot>()
                                   : urnet::LinuxServiceSnapshot{});
        }
#endif
        if (tag == "account" && accountPage_) accountPage_->ShowPreviewState();
        if (tag == "referrals" && referralsPage_) referralsPage_->ShowPreviewState();
        if (tag == "sessions" && sessionsPage_) sessionsPage_->ShowPreviewState();
        if (tag == "api_keys" && apiKeysPage_) apiKeysPage_->ShowPreviewState();
        if (tag == "wallet" && earningsPage_) shell_->Navigate("earnings");
        if ((tag == "earnings" || tag == "wallet") && earningsPage_) {
          // ORDER MATTERS: the empty settle is what a no-session preview looks
          // like, and the sample paints OVER it. Reversed, SettleAllEmpty wipes
          // the sample back to dashes.
          earningsPage_->ShowPreviewState();
          if (g_getenv("URNETWORK_PREVIEW_SAMPLE")) earningsPage_->ApplyPreviewSample();
          if (tag == "wallet") earningsPage_->ShowPreviewSnackbar();
          // the claim dialog over the sample's attached-wallet layer
          if (g_getenv("URNETWORK_PREVIEW_CLAIM")) earningsPage_->ShowPreviewClaimDialog();
        }
      } catch (const std::exception& e) {
        g_warning("preview: navigate to '%s' failed: %s", tag.c_str(), e.what());
      } catch (...) {
        g_warning("preview: navigate to '%s' failed: non-std exception", tag.c_str());
      }
      g_message("preview: navigate done");
    }, 100);
  }
}

// StartTunnel + render the daemon session state. "Service not installed", "not
// running", "out of date", "app out of date" and "builds differ" are different
// problems with different fixes (MIGRATION.md; APPIMAGE.md §11b). Each has its
// own words and its own next step in the service's banner (ServiceSetup.hpp);
// the notice below has the rest. None may render as a blank or a zero — the same
// doctrine as the gray "discovery disabled" the RPC-hosted stats use.
//
// A REFUSAL IS NOT AN ABSENCE. "The service is not running" and "the service
// ran your request and said no" are opposite facts, and the second one arrives
// through TunnelStartResult::Failed with an authorization verdict on the
// control client (DaemonAuthOutcome). It is rendered from its own copy table
// below and never through the DaemonUnreachable arm.
void MainWindow::StartTunnelUi(const char* reason) {
  if (accountSignInOpen_) {
    // every sign-in screen ends here: this one was for the account's pages, and
    // the connection is as the person left it
    g_message("auth: the account's sign-in was kept (%s)", reason);
    CloseAccountSignIn(true);
    return;
  }
  StartTunnelUi(reason, urnet::ConnectGestureConnectButton, SdkHost::ConnectTarget{});
}

void MainWindow::StartTunnelUi(const char* reason,
                               const std::optional<urnet::ConnectLocation>& target) {
  SdkHost::ConnectTarget to;
  to.selection = false;
  to.location = target;
  to.prompt = ctl::Prompt::Press;  // a row the person picked
  StartTunnelUi(reason, urnet::ConnectGestureLocation, to);
}

void MainWindow::StartTunnelUi(const char* reason, const char* gesture,
                               const SdkHost::ConnectTarget& target) {
  // Out of balance, a new connection is not started at all: no tunnel, no
  // routes, the upgrade path instead. Every caller (the Connect press, a
  // location row, Retry, connect on launch, the post-sign-in connect) passes
  // through here, and a press that waited on a stale balance runs the whole
  // start, connect included, once the sdk admits it.
  if (ConnectBlockedByBalance(gesture, [this, reason, gesture, target] {
        StartTunnelUi(reason, gesture, target);
      })) {
    return;
  }
  // Without the service nothing can start: the press brings its dialog, and a
  // start of the app's own leaves it at the banner (ServiceSetup.hpp).
  if (target.prompt == ctl::Prompt::Press && service_ &&
      !service_->Require(urnet::LinuxServiceNeedConnect)) {
    // nothing starts, so the hold its balance read had is lifted
    host_.ReleaseStartGateHold();
    // and a press that waited on its balance shows connecting by now
    if (pendingTap_ == connect_tap::Pending::Connect && !host_.CommandsBusy()) {
      NoteTap(connect_tap::Pending::None);
    }
    return;
  }
  // what the daemon said about the last session does not describe this one
  ForgetDaemonStatus();
  SdkHost::ConnectTarget start = target;
  // a press that waited on its balance runs without a new one
  if (retryingRefusedConnect_) start.prompt = ctl::Prompt::Never;
  // The start and its connect are ONE queued command
  // (SdkHost::StartAndConnect), off the GTK thread: a start_tunnel waits on
  // the control socket, and each device write holds the device's state lock
  // through its rpc. The tap shows connecting at once, held until the queue
  // settles, and the notice is shown when the start's outcome is back.
  //
  // A TUNNEL WITHOUT A DESTINATION CARRIES NOTHING, AND LOOKS EXACTLY LIKE ONE
  // THAT DOES. This is the "Connect doesn't actually forward real traffic" bug,
  // measured on the owner's machine: urnet0 up, 31 capture routes installed,
  // DNS pinned, egress witness passing, UI green — and 166 seconds with not one
  // [rel], [contract], [multi] or firstload line in the daemon journal, because
  // no provider session existed. The instant ConnectBestAvailable ran, the
  // relay came up 0.6s later.
  //
  // The cause was pairing: StartTunnelUi() has TEN call sites and exactly ONE
  // of them (ToggleConnect) also called host_.ConnectBestAvailable(). Every
  // other path — including the constructor's auto-start for an already
  // signed-in account, which is what most launches take — brought the tunnel up
  // with no destination. Pairing them here rather than at nine call sites is
  // the point: a rule that has to be remembered ten times is a rule that will
  // be missed again.
  //
  // The target is respected: a user who has chosen a specific provider must
  // not be silently moved to "best available", which the Connect button did
  // while the provider row above it named their choice. Only no choice, or a
  // choice of best available, asks the SDK to pick.
  NoteTap(connect_tap::Pending::Connect);
  if (!host_.StartAndConnect(reason, start,
                             [this](SdkHost::StartOutcome outcome) { ShowStartOutcome(outcome); })) {
    // a sign-out runs: nothing connects the account that is leaving, and a
    // hold its balance read had is lifted with it
    g_message("connect: not started, a sign-out is running");
    NoteTap(connect_tap::Pending::None);
    host_.ReleaseStartGateHold();
  }
}

void MainWindow::ShowStartOutcome(const SdkHost::StartOutcome& outcome) {
  // The notice goes to ConnectPage::SetDaemonNotice, the surface the user
  // sees: a daemon failure must never look like a silent no-op of the press.
  Glib::ustring notice;
  switch (outcome.result) {
    case TunnelStartResult::Started:
      break;  // an empty notice clears it
    case TunnelStartResult::DaemonUnreachable:
      // A service that is missing, stopped or refusing is the banner's to say:
      // it tells them apart and leads through each (ServiceSetup.hpp). A
      // failure of another kind has only its words, here.
      if (outcome.unreachableReason == DaemonUnreachableReason::Other) {
        const auto copy = CopyForDaemonUnreachableReason(outcome.unreachableReason);
        notice = T_(copy.key, copy.english);
        // LastTunnelError() is EnsureSession's own out-param, which already
        // carries strerror for this case.
        const std::string detail = outcome.lastError;
        if (!detail.empty()) notice += " (" + detail + ")";
        break;
      }
      PollDaemonHealth();
      break;
    case TunnelStartResult::DaemonTooOld:
    case TunnelStartResult::AppTooOld:
    case TunnelStartResult::SdkMismatch:
      // the banner's as well
      PollDaemonHealth();
      break;
    case TunnelStartResult::Failed: {
      const std::string error = outcome.lastError;
      // AUTHORIZATION FIRST. A refusal arrives here — the daemon was reached,
      // hello succeeded, and it answered a verb with a code — so without this
      // branch a polkit denial would render as the daemon's raw diagnostic, and
      // a daemon that omitted one would render as "Could not start the
      // connection", which says nothing about the only thing the user can act
      // on. TunnelStartResult has no enumerator for these (SdkHost.hpp is
      // outside this change), so the verdict is read from the control client
      // instead; see the serial guard in SdkHost::StartAndConnect.
      if (IsAuthRefusal(outcome.authOutcome)) {
        notice = DaemonAuthRefusalCopy(outcome.authOutcome, error);
        break;
      }
      notice = error.empty() ? Glib::ustring(T_("tunnel_start_failed",
                                                "Could not start the connection"))
                             : Glib::ustring(error);
      break;
    }
  }
  // Empty means "say nothing", and for DaemonAuthOutcome::Dismissed that is the
  // required behaviour, not an accident: no banner AND no g_warning for a user
  // who closed the password dialog themselves.
  if (!notice.empty()) g_warning("connect: %s", notice.c_str());
  if (connectPage_) connectPage_->SetDaemonNotice(notice);
}

// ---- window chrome ----------------------------------------------------------
// The 48px integrated title bar (windows R1): a 20px app icon and the
// PP NeueBit wordmark at the left; the strip is the drag region (CSD).
void MainWindow::BuildChrome() {
  auto* header = Gtk::make_managed<Gtk::HeaderBar>();
  header->set_show_title_buttons(true);
  auto* brand = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  auto* icon = Gtk::make_managed<Gtk::Image>();
  // The LOGO, loaded from the asset — not by icon name. A name lookup needs
  // an installed icon theme and renders a blank white square when it misses
  // (build tree, or an AppImage whose theme dirs the host does not know),
  // which is exactly how this shipped blank.
  if (auto logo = BrandLogoTexture()) {
    icon->set(logo);
  } else {
    icon->set_from_icon_name(kAppIconName);
  }
  icon->set_pixel_size(20);
  brand->append(*icon);
  // the product name is never translated (the store marks it so)
  auto* wordmark = Gtk::make_managed<Gtk::Label>("URnetwork");
  wordmark->add_css_class("ur-wordmark");
  brand->append(*wordmark);
  // the brand beat: the wordmark joins the reveal at 120ms, opacity-only
  brandBin_ = Gtk::make_managed<motion::MotionBin>();
  brandBin_->set_child(*brand);
  header->pack_start(*brandBin_);
  // suppress the centered window title: the wordmark at the left IS the title
  header->set_title_widget(*Gtk::make_managed<Gtk::Label>(""));
  set_titlebar(*header);
}

namespace {
Gtk::Label* MakeStepHeading(const Glib::ustring& text);

// URButton (android URButton.kt via windows UrButtonBaseStyle): one component,
// two styles. PRIMARY = BlueMedium/white; SECONDARY = white/black.
Gtk::Button* MakeUrButton(const Glib::ustring& label, bool primary) {
  auto* button = Gtk::make_managed<Gtk::Button>(label);
  button->add_css_class("ur-btn");
  button->add_css_class(primary ? "ur-btn-primary" : "ur-btn-secondary");
  return button;
}

// A login tile (LOGIN_STACK_SPEC): a SECONDARY pill in square form, the
// brand mark over a small caption. Rows of four are laid out by MakeTileRows.
Gtk::Button* MakeUrTileButton(BrandIcon::Kind kind, const Glib::ustring& caption) {
  auto* button = Gtk::make_managed<Gtk::Button>();
  button->add_css_class("ur-btn");
  button->add_css_class("ur-btn-secondary");
  button->add_css_class("ur-tile");
  button->set_hexpand(true);
  auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  content->set_halign(Gtk::Align::CENTER);
  content->set_valign(Gtk::Align::CENTER);
  content->append(*Gtk::make_managed<BrandIcon>(kind, 22));
  auto* text = Gtk::make_managed<Gtk::Label>(caption);
  text->add_css_class("ur-tile-caption");
  content->append(*text);
  button->set_child(*content);
  gtk_accessible_update_property(GTK_ACCESSIBLE(button->gobj()),
                                 GTK_ACCESSIBLE_PROPERTY_LABEL, caption.c_str(), -1);
  return button;
}

// Four tiles per row, each row's tiles stretched to fill it (a homogeneous
// row: a last row of two is two half-width tiles), the rows as wide as the
// full-width pills above.
Gtk::Box* MakeTileRows(const std::vector<Gtk::Button*>& tiles) {
  auto* rows = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  Gtk::Box* row = nullptr;
  int inRow = 0;
  for (Gtk::Button* tile : tiles) {
    if (!row || inRow == 4) {
      row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
      row->set_homogeneous(true);
      rows->append(*row);
      inRow = 0;
    }
    row->append(*tile);
    ++inRow;
  }
  return rows;
}

// Wrap a widget in a MotionBin (a reveal ring / translated element).
urnw::motion::MotionBin* WrapInBin(Gtk::Widget& child) {
  auto* bin = Gtk::make_managed<urnw::motion::MotionBin>();
  bin->set_child(child);
  return bin;
}

}  // namespace

// The initial step, in the login stack's order (LOGIN_STACK_SPEC, shared by
// every app): carousel hero, then the full-width pills — the single sign-on
// stack (Google, Apple, Microsoft, X: one shared button, each shown only while
// the api lists it, SsoStack.hpp), then Create Instant Account — then the
// remaining ways in as square icon tiles four per row (secret key, auth code,
// Bittensor, Solana), then "or", the email/phone field and Get started. The
// stack signs in through a web flow in the browser (Linux has no native
// provider flow). There is deliberately NO heading (the carousel supplies the
// headline) and NO guest button (superseded by seedphrase accounts). Wide
// (>=1000dip) the carousel moves to an art pane beside a fixed 544dip form
// column; narrow it rides atop the single column.
void MainWindow::BuildLogin() {
  loginPanel_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  loginPanel_->set_margin(16);
  loginPanel_->set_valign(Gtk::Align::CENTER);

  // the hero carousel in its motion wrapper (the reveal's HERO)
  carousel_ = Gtk::make_managed<LoginCarousel>();
  carousel_->ApplyStrings();
  heroBin_ = Gtk::make_managed<motion::MotionBin>();
  heroBin_->set_child(*carousel_);
  heroBin_->set_size_request(-1, 200);  // the narrow slot's cap
  loginPanel_->append(*heroBin_);

  // ---- for the account's pages (OpenAccountSignIn) --------------------------
  accountSignInHead_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  auto* leaveSignIn = Gtk::make_managed<Gtk::Button>();
  leaveSignIn->set_icon_name("go-previous-symbolic");
  leaveSignIn->add_css_class("flat");
  leaveSignIn->set_halign(Gtk::Align::START);
  leaveSignIn->set_tooltip_text(T_("back", "Back"));
  leaveSignIn->signal_clicked().connect([this] { CloseAccountSignIn(false); });
  accountSignInHead_->append(*leaveSignIn);
  accountSignInHead_->append(
      *MakeStepHeading(T_("account_sign_in_title", "Sign in to your account")));
  accountSignInWhy_ = Gtk::make_managed<Gtk::Label>();
  accountSignInWhy_->add_css_class("dim-label");
  accountSignInWhy_->set_wrap(true);
  accountSignInWhy_->set_xalign(0);
  accountSignInHead_->append(*accountSignInWhy_);
  accountSignInHead_->set_visible(false);
  loginPanel_->append(*accountSignInHead_);
  loginPanel_->append(*MakeTeamPart(TeamSignInPart::Place::Over));

  // ---- the full-width pills ------------------------------------------------
  auto* pillGroup = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  // a sign-in to finish comes first: its account exists, and only this
  // device's client is missing (owner decision 10)
  finishSignInBtn_ =
      MakeUrButton(T_(kFinishSigningIn.key, kFinishSigningIn.english), /*primary=*/true);
  finishSignInBtn_->set_visible(false);
  finishSignInBtn_->signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::OnFinishSigningIn));
  finishSignInNotice_ = Gtk::make_managed<Gtk::Label>(
      T_(kFinishSigningInNotice.key, kFinishSigningInNotice.english));
  finishSignInNotice_->add_css_class("dim-label");
  finishSignInNotice_->set_wrap(true);
  finishSignInNotice_->set_xalign(0);
  finishSignInNotice_->set_visible(false);
  pillGroup->append(*finishSignInNotice_);
  pillGroup->append(*finishSignInBtn_);
  // the single sign-on stack: every button until the step shows, then the
  // sdk's rows (UpdateSignInMethods)
  ssoStack_ = Gtk::make_managed<SsoButtonStack>(12);
  ssoStack_->on_press = [this](sso::Provider provider) { OnSso(sso::ProviderId(provider)); };
  ssoStack_->on_off_press = [this](sso::Provider provider) { SetLoginError(SsoOffLine(provider)); };
  ssoStack_->Apply(sso::BuildRows());
  pillGroup->append(*ssoStack_);
  auto* instant =
      MakeUrButton(T_("create_instant_account", "Create Instant Account"), false);
  instant->signal_clicked().connect([this] {
    loginError_.set_text("");
    creatingInstant_ = false;
    // a client step left pending is finished from the login screen
    instantClientStep_ = false;
    if (instantCreate_) instantCreate_->set_label(T_("create_account_2", "Create Account"));
    if (instantTerms_) {
      instantTerms_->set_active(false);
      instantTerms_->set_sensitive(true);
    }
    if (instantError_) instantError_->set_text("");
    if (instantCreate_) instantCreate_->set_sensitive(false);
    ReleaseInstantHold(false);
    // a recovery-phrase sign-up the sdk keeps waiting, a restart included:
    // the form is held to what it was sent with (owner decision 7)
    HoldInstantToWaitingSignUp(std::string(), 0);
    stack_.set_visible_child("instant");
  });
  pillGroup->append(*instant);
  createInstantBtn_ = instant;
  walletBin_ = WrapInBin(*pillGroup);
  loginPanel_->append(*walletBin_);

  // ---- the tiles: the less common ways in ----------------------------------
  auto* secretKey =
      MakeUrTileButton(BrandIcon::Kind::Key, T_("login_tile_secret_key", "Seed"));
  secretKey->signal_clicked().connect([this] {
    loginError_.set_text("");
    if (seedphraseView_) seedphraseView_->get_buffer()->set_text("");
    if (seedphraseError_) seedphraseError_->set_text("");
    OnSeedphraseChanged();
    stack_.set_visible_child("seedphrase");
    if (seedphraseView_) seedphraseView_->grab_focus();
  });
  auto* authCode = MakeUrTileButton(BrandIcon::Kind::AuthCode, T_("auth_code", "Auth code"));
  authCode->signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::OnUseCode));
  auto* bittensor = MakeUrTileButton(BrandIcon::Kind::Bittensor, T_("bittensor", "Bittensor"));
  bittensor->signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::OnBittensor));
  // ONE Solana tile, as android has: the bridge needs a provider up front,
  // so this presents a Phantom/Solflare chooser
  auto* solana = MakeUrTileButton(BrandIcon::Kind::Solana, T_("solana", "Solana"));
  solana->signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::OnSolanaChooser));
  auto* tiles = MakeTileRows({secretKey, authCode, bittensor, solana});
  secondaryBin_ = WrapInBin(*tiles);
  loginPanel_->append(*secondaryBin_);

  auto* orDivider = Gtk::make_managed<Gtk::Label>(T_("or", "or"));
  orDivider->add_css_class("dim-label");
  orBin_ = WrapInBin(*orDivider);
  loginPanel_->append(*orBin_);

  // ---- email / phone (URTextInput: a label above the underlined field) -----
  auto* emailGroup = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  auto* emailLabel = Gtk::make_managed<Gtk::Label>(T_("user_auth_label", "Email or phone"));
  emailLabel->add_css_class("ur-input-label");
  emailLabel->set_xalign(0);
  emailGroup->append(*emailLabel);
  email_.add_css_class("ur-input");
  email_.set_placeholder_text(
      T_("user_auth_input_placeholder", "Enter your email or phone number"));
  email_.signal_changed().connect([this] {
    loginError_.set_text("");
    if (getStartedBtn_) {
      getStartedBtn_->set_sensitive(!discoveringLogin_ &&
                                    UserAuthCanContinue(TrimWhitespace(email_.get_text())));
    }
  });
  email_.signal_activate().connect(sigc::mem_fun(*this, &MainWindow::OnGetStarted));
  emailGroup->append(email_);
  emailGroupBin_ = WrapInBin(*emailGroup);
  loginPanel_->append(*emailGroupBin_);

  // disabled until the field has something in it: an enabled primary button
  // over an empty field promises an action that cannot happen
  getStartedBtn_ = MakeUrButton(T_("get_started", "Get started"), /*primary=*/true);
  getStartedBtn_->set_sensitive(false);
  getStartedBtn_->signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::OnGetStarted));
  getStartedBin_ = WrapInBin(*getStartedBtn_);
  loginPanel_->append(*getStartedBin_);
  loginPanel_->append(*MakeTeamPart(TeamSignInPart::Place::Under));

  // URInlineErrorText: a line of coral body text, not an info bar
  loginError_.add_css_class("ur-error-text");
  loginError_.set_wrap(true);
  loginError_.set_xalign(0);
  loginPanel_->append(loginError_);

  // The can't-reach prompt (ConnectionRegion.hpp): shown under the error when
  // a call got no answer from URnetwork; it opens the picker and never
  // switches the region itself.
  cantReachBtn_ = Gtk::make_managed<Gtk::Button>(
      T_("cant_reach_urnetwork_choose_region",
         "Can't reach URnetwork — choose where you're connecting from"));
  cantReachBtn_->add_css_class("ur-quiet-link");
  cantReachBtn_->set_halign(Gtk::Align::START);
  if (auto* label = dynamic_cast<Gtk::Label*>(cantReachBtn_->get_child())) label->set_wrap(true);
  cantReachBtn_->set_visible(false);
  cantReachBtn_->signal_clicked().connect([this] { OpenConnectionRegion(); });
  loginPanel_->append(*cantReachBtn_);

  // "Connecting from: <region>" -- small and optional, never a step: the
  // connection region only picks how the app resolves URnetwork's own names.
  connectionRegionBtn_ = Gtk::make_managed<Gtk::Button>();
  connectionRegionBtn_->add_css_class("ur-quiet-link");
  connectionRegionBtn_->set_halign(Gtk::Align::START);
  connectionRegionBtn_->set_margin_top(8);
  connectionRegionBtn_->signal_clicked().connect([this] { OpenConnectionRegion(); });
  loginPanel_->append(*connectionRegionBtn_);
  RefreshConnectionRegionControl();

  // "Change Network API" — the very last thing on the screen, bottom LEFT,
  // small and muted, reading as plain text rather than another pill: it is a
  // developer/fork affordance, not a sign-in option. A real button (windows:
  // a HyperlinkButton), so it is focusable and announced — never a bare label
  // with a click gesture.
  auto* networkServerLink = Gtk::make_managed<Gtk::Button>(
      T_("change_network_api", "Change Network API"));
  networkServerLink->add_css_class("ur-quiet-link");
  networkServerLink->set_halign(Gtk::Align::START);
  networkServerLink->set_margin_top(8);
  networkServerLink->signal_clicked().connect([this] {
    loginError_.set_text("");
    networkServerSheet_ = std::make_unique<NetworkServerSheet>(*this, host_);
    networkServerSheet_->on_applied = [this] {
      // a switch re-derives the Api and the LocalState: the flow starts over
      // on whatever the new server says about this client
      email_.set_text("");
      loginError_.set_text("");
      loginUserAuth_.clear();
      RefreshConnectionRegionControl();  // the new space's own region
      // the new space's own sign-in buttons
      signInMethods_.Close();
      stack_.set_visible_child("login");
      UpdateSignInMethods();
    };
    networkServerSheet_->present();
  });
  loginPanel_->append(*networkServerLink);
  networkServerLink_ = networkServerLink;

  loginAffordances_ = {getStartedBtn_, instant, secretKey, authCode, bittensor, solana,
                       finishSignInBtn_};
  // every single sign-on button, shown or not: one in flight disables them all
  for (Gtk::Button* button : ssoStack_->Buttons()) loginAffordances_.push_back(button);

  // ---- wide | narrow assembly (the app-wide 1000dip breakpoint) ------------
  auto* clamp = Gtk::make_managed<Gtk::Box>();  // host for the adw clamp below
  GtkWidget* adwClamp = adw_clamp_new();
  adw_clamp_set_maximum_size(ADW_CLAMP(adwClamp), 512);
  adw_clamp_set_tightening_threshold(ADW_CLAMP(adwClamp), 512);
  adw_clamp_set_child(ADW_CLAMP(adwClamp), GTK_WIDGET(loginPanel_->gobj()));
  gtk_widget_set_hexpand(adwClamp, TRUE);
  clamp->append(*Glib::wrap(adwClamp));
  clamp->set_hexpand(true);

  auto* formScroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  formScroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  formScroller->set_child(*clamp);
  formScroller->set_hexpand(true);
  loginFormColumn_ = formScroller;
  // Its line stands under the buttons and the field, which fill a low window:
  // the page moves to a new one, and a screen reader says it.
  loginError_.property_label().signal_changed().connect([this, clamp, formScroller] {
    if (loginError_.get_text().empty()) return;
    sidecar::Announce(loginError_, loginError_.get_text());
    // the first tick comes before the frame that gives the line its room
    loginError_.add_tick_callback(
        [this, clamp, formScroller, drawn = false](const Glib::RefPtr<Gdk::FrameClock>&) mutable {
          if (!drawn) return drawn = true;
          graphene_rect_t place;
          if (gtk_widget_compute_bounds(GTK_WIDGET(loginError_.gobj()), GTK_WIDGET(clamp->gobj()), &place)) {
            formScroller->get_vadjustment()->clamp_page(place.origin.y,
                                                        place.origin.y + place.size.height);
          }
          return false;
        });
  });

  // the wide art pane: empty until the breakpoint reparents the hero here
  artPane_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL);
  artPane_->set_margin(24);
  artPane_->set_hexpand(true);
  artPane_->set_vexpand(true);
  artPane_->set_visible(false);

  auto* loginGrid = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
  loginGrid->append(*artPane_);
  loginGrid->append(*formScroller);

  GtkWidget* bpBin = adw_breakpoint_bin_new();
  gtk_widget_set_size_request(bpBin, 360, 300);  // breakpoint bins need a floor
  adw_breakpoint_bin_set_child(ADW_BREAKPOINT_BIN(bpBin), GTK_WIDGET(loginGrid->gobj()));
  AdwBreakpoint* wide = adw_breakpoint_new(adw_breakpoint_condition_new_length(
      ADW_BREAKPOINT_CONDITION_MIN_WIDTH, 1000, ADW_LENGTH_UNIT_SP));
  g_signal_connect(wide, "apply", G_CALLBACK(+[](AdwBreakpoint*, gpointer data) {
                     static_cast<MainWindow*>(data)->ApplyLoginBreakpoint(true);
                   }),
                   this);
  g_signal_connect(wide, "unapply", G_CALLBACK(+[](AdwBreakpoint*, gpointer data) {
                     static_cast<MainWindow*>(data)->ApplyLoginBreakpoint(false);
                   }),
                   this);
  adw_breakpoint_bin_add_breakpoint(ADW_BREAKPOINT_BIN(bpBin), wide);  // takes ownership

  stack_.add(*Glib::wrap(bpBin), "login");
}

// Wide login (windows ApplyBreakpoint Task 2a): move the hero between the
// narrow column's top slot and the art pane. A reparent detaches the carousel
// mid-animation, so it lands a clean slide and re-derives its metrics after.
void MainWindow::ApplyLoginBreakpoint(bool wide) {
  if (wideLogin_ == wide || !heroBin_) return;
  wideLogin_ = wide;
  g_object_ref(heroBin_->gobj());
  if (wide) {
    loginPanel_->remove(*heroBin_);
    heroBin_->set_size_request(-1, -1);
    heroBin_->set_vexpand(true);
    heroBin_->set_hexpand(true);
    artPane_->append(*heroBin_);
    artPane_->set_visible(true);
    loginFormColumn_->set_hexpand(false);
    loginFormColumn_->set_size_request(544, -1);
  } else {
    artPane_->remove(*heroBin_);
    artPane_->set_visible(false);
    heroBin_->set_vexpand(false);
    heroBin_->set_hexpand(false);
    heroBin_->set_size_request(-1, 200);
    loginPanel_->prepend(*heroBin_);
    loginFormColumn_->set_hexpand(true);
    loginFormColumn_->set_size_request(-1, -1);
  }
  g_object_unref(heroBin_->gobj());
  // the account's sign-in says why it is there in the narrow column's first lines
  heroBin_->set_visible(wide || !accountSignInOpen_);
  carousel_->HostReparented();
}

void MainWindow::size_allocate_vfunc(int width, int height, int baseline) {
  Gtk::ApplicationWindow::size_allocate_vfunc(width, height, baseline);
  if (width <= 0 || width == pageWidthDip_) return;
  pageWidthDip_ = width;
  // DEFERRED: a fold changes child visibility, and queueing a resize from
  // inside an allocation is how you get a layout loop. Idle is one frame late
  // and correct.
  Glib::signal_idle().connect_once([this, width] { ApplyPageBreakpoint(width); });
}

// The signed-in breakpoint fan-out. Every destination owns its own thresholds
// (Connect folds at 1000/640, Network/Settings/Earnings at their own); the
// window only reports the width it was actually given.
// Every few seconds while we believe a tunnel exists, ask the daemon what it
// thinks. A protective teardown publishes tunnel_state=Error with a reason and a
// code, and until now NOTHING in the app ever read it: the only Status() calls
// are on a connect press, the stale-device check, and the kill-switch read-back.
// A user sitting idle would keep a green "Connected" while the daemon had
// already stopped the session and possibly armed the kill switch.
bool MainWindow::PollDaemonHealth() {
  // The slow-internet dwell's timeout stops while the machine sleeps, and what
  // most of the last minute was moves with time: both are caught up here.
  ObserveSlowNotice();
  // On a worker (SdkHost::RequestDaemonStatus): a daemon that accepts the
  // socket but no longer answers used to hold this window for the control
  // client's 30 s timeout on every tick. A read still in flight skips the
  // tick. The one reply serves every follow-up in ApplyDaemonHealth, which
  // while disconnected used to read the status once each.
  const uint64_t epoch = daemonStatusEpoch_;
  // `this` outlives the reply: main.cpp holds the window until main returns,
  // past app->run() and with it the last main-loop dispatch
  host_.RequestDaemonStatus([this, epoch](std::optional<ctl::StatusReply> status) {
    // a start, a Disconnect or a sign-in or -out since the read: its reply
    // describes a session that is not this one (a "stopped" read before a
    // start is no stop of the session it started)
    if (epoch != daemonStatusEpoch_) return;
    ApplyDaemonHealth(status);
  });
  return true;
}

void MainWindow::ForgetDaemonStatus() {
  daemonStatus_.reset();
  ++daemonStatusEpoch_;
  ApplyStatusStripDetails();
}

void MainWindow::ApplyDaemonHealth(const std::optional<ctl::StatusReply>& status) {
  // The daemon's runs, read or missed, for the sdk's restart backoff: while
  // urnetworkd keeps stopping as it starts, the connect page says so, beside
  // whatever notice the daemon's state holds (DaemonRuns.hpp).
  const bool serviceKeepsStopping = host_.ObserveDaemonRun(status.has_value());
  if (connectPage_) connectPage_->SetServiceKeepsStopping(serviceKeepsStopping);
  // the strip's Routes, with a session or without one, when the kill
  // switch's floor can be armed with no tunnel
  if (status) {
    const balance_notice::Signals before = BalanceSignals();
    daemonStatus_ = status;
    ApplyStatusStripDetails();
    // An administrator stopped urnetworkd (owner decision 2026-12-18): the
    // connect page says the VPN was turned off outside the app until the user
    // connects. Another user's redacted status says nothing of it.
    if (connectPage_) connectPage_->SetSystemStopped(status->system_stopped && !status->redacted);
    // Whether app rules can take effect on this machine, for the app rules
    // screen, its Settings row and the launcher adapter (AppSplit.hpp; the
    // sdk capabilities' availability). A host fact, so it stays as last read
    // while the daemon does not answer and across sessions.
    host_.SetAppSplitAvailability(appsplit::FromStatus(*status));
    if (settingsPage_) settingsPage_->SetAppSplit(appsplit::FromStatus(*status));
    // the held alert says what the traffic is doing, from this reply too
    const balance_notice::Signals after = BalanceSignals();
    if (before.captured != after.captured || before.floorInForce != after.floorInForce) {
      UpdateBalanceNotice();
    }
  }
  // THE HOLD ACROSS A RESTART (owner rule 2026-12-16): a session the service
  // holds for this app to start again (ApplyHeldSession) is the user's still,
  // on whichever branch below would have explained a stop instead.
  if (status && ApplyHeldSession(*status)) return;
  if (heldByService_ && status && !status->held_for_reconnect) {
    // The hold is over: the session is up again, or the user's stop lifted it.
    heldByService_ = false;
    heldReconnect_.Reset();
    if (connectPage_) connectPage_->SetDaemonNotice({});
    if (pendingTap_ == connect_tap::Pending::Connect && !host_.CommandsBusy()) {
      NoteTap(connect_tap::Pending::None);
    }
  }
  if (!connected_) {
    // A countdown belongs to a live tunnel, and there is none; so does a wait
    // for a provider.
    if (connectPage_) {
      connectPage_->SetFailsafeArmed(false);
      connectPage_->SetProviderWait(false);
    }
    // A daemon that did not answer the worker is asked again next tick: a
    // read here would hold the window for as long as the worker's took. So is
    // one that answered while connect commands are outstanding: the calls
    // below take the lock a queued command holds through its rpc.
    if (status && !host_.CommandsBusy()) {
      // The network country the daemon reads (P052), for this process's own
      // dials: from the sign-in screen on, signed in or not.
      host_.FollowDaemonNetworkCountry(*status);
      // The outcome of a feedback's log upload, while one is pending.
      host_.FollowDaemonLogUpload(*status);
      // A Reset extenders the daemon refused during a tunnel bring-up, sent
      // again once the bring-up settled.
      host_.FollowDaemonExtenderReset(*status);
      // Disconnected is when the provider-only device is the provider: start
      // it after a launch without auto-connect, bring it back after a service
      // restart or an unexpected drop, and stop one the mode no longer wants.
      // Served by this reply, so a steady tick reads nothing on the main loop.
      host_.ReconcileProvider("health poll", *status);
    }
    // What the daemon holds while this window holds no session: the tray's
    // recovery items, and the stop of a session this window saw end, which
    // Windows explains in exactly this state. The connect feed can report the
    // disconnect before any poll reads the stop, or the daemon can be
    // restarting, so the explanation waits until a status is read.
    PushTrayRecovery(status ? failsafe_notice::TrayRecoveryFor(/*windowConnected=*/false, *status)
                            : failsafe_notice::TrayRecovery{});
    if (status && stopExplanationOwed_) {
      stopExplanationOwed_ = false;
      if (const auto failsafe =
              failsafe_notice::StoppedCopy(status->stop_reason, status->kill_switch)) {
        if (connectPage_) connectPage_->SetDaemonNotice(T_(failsafe->key, failsafe->english));
      }
    }
    return;
  }
  if (!status) return;  // unreachable is StartTunnelUi's business
  // The window holds the session, so its own Disconnect is the recovery.
  PushTrayRecovery(failsafe_notice::TrayRecoveryFor(/*windowConnected=*/true, *status));
  if (!host_.CommandsBusy()) {
    host_.FollowDaemonNetworkCountry(*status);
    host_.FollowDaemonExtenderReset(*status);
    host_.FollowDaemonLogUpload(*status);
  }
  // The dead-tunnel failsafe's countdown on the live tunnel, warned about
  // before the daemon turns it off, never after.
  if (connectPage_) {
    connectPage_->SetFailsafeArmed(
        failsafe_notice::ShowsArmedWarning(status->failsafe_armed, status->tunnel_state));
    // The hold (owner rule 2026-12-16): the daemon measured nothing getting
    // through and keeps the traffic in the tunnel while it reconnects, so the
    // page says the traffic is held and waits for a provider.
    connectPage_->SetProviderWait(
        failsafe_notice::ShowsProviderWait(status->waiting_for_provider, status->tunnel_state));
  }
  // While connect commands are outstanding the window shows the tap's own
  // state, and a Stopped read now is the queued disconnect's own stop or a
  // start not done yet, not a teardown to explain; the reading below would
  // also wait on the lock the command holds. The next tick after the queue
  // settles reads the daemon again.
  if (host_.CommandsBusy()) return;
  if (status->tunnel_state != ctl::TunnelState::Error &&
      status->tunnel_state != ctl::TunnelState::Stopped) {
    return;
  }
  // …UNLESS WE ARE THE ONES WHO ASKED. A user disconnect ends with
  // SdkHost::Disconnect -> control_.StopTunnel(), so the daemon's very next
  // status reads Stopped — indistinguishable, from here, from the protective
  // teardown this poll exists to surface. Reporting it would answer a Disconnect
  // press with "The connection stopped.", a scary notice for the thing the user
  // just asked for. The page holds the intent (it is what renders
  // "Disconnecting…"), so it is the one that can tell the two apart; settle the
  // window's own state and say nothing.
  if (connectPage_ && connectPage_->DisconnectPending()) {
    ApplyConnectReading(DaemonTunnelGoneReading());
    stopExplanationOwed_ = false;
    return;
  }
  // The daemon stopped carrying traffic without us asking. Say so, verbatim —
  // the daemon composes the plain-language reason (including whether the machine
  // is now blocked and how to lift it), and inventing our own wording here would
  // be a third place that can disagree about what happened.
  //
  // The dead-tunnel failsafe is the exception, as on Windows: its two outcomes
  // have store strings in the user's language, chosen by the kill switch the
  // daemon reports now. A kill switch that could not be armed keeps the
  // daemon's sentence, which says what is left behind.
  Glib::ustring detail =
      status->error.empty()
          ? Glib::ustring(T_("tunnel_stopped_unexpectedly", "The connection stopped."))
          : Glib::ustring(status->error);
  if (const auto failsafe =
          failsafe_notice::StoppedCopy(status->stop_reason, status->kill_switch)) {
    detail = T_(failsafe->key, failsafe->english);
  }
  g_warning("connect: the daemon stopped the session (%s): %s",
            status->error_code.empty() ? "no code" : status->error_code.c_str(),
            status->error.c_str());
  ApplyConnectReading(DaemonTunnelGoneReading());
  // Explained here: the disconnected poll owes nothing more for this stop.
  stopExplanationOwed_ = false;
  // An administrator's stop is explained by the system stop notice
  // (SetSystemStopped above), as on android and apple: the session is not
  // started again, and connecting is the user's.
  if (status->system_stopped) return;
  if (connectPage_) connectPage_->SetDaemonNotice(detail);
}

// THE HOLD ACROSS A RESTART (owner rule 2026-12-16; connect/CODESTYLE.md
// "Restarts the app starts on its own keep traffic held"). The service took the
// session down for a reason it or this app began by itself while the user was
// connected, and holds their traffic behind its floor until a start comes up.
// The user is still connected: the window says so (connecting, with its
// Disconnect, which lifts the hold) and starts the session again, paced.
//
// The hold lasts as long as the service says (held_for_reconnect), through the
// start that brings the session back: only a tunnel that is down and not
// starting is started again (ReconnectsHeldSession), and the pace grows over the
// starts that fail. Not for a signed-out app, which has nothing to start (the
// held stop of a network space switch before its sign-in), nor while the user's
// own Disconnect is in flight.
bool MainWindow::ApplyHeldSession(const ctl::StatusReply& status) {
  if (!status.held_for_reconnect || status.redacted || !host_.IsLoggedIn() ||
      (connectPage_ && connectPage_->DisconnectPending())) {
    return false;
  }
  heldByService_ = true;
  stopExplanationOwed_ = false;
  PushTrayRecovery(failsafe_notice::TrayRecoveryFor(connected_, status));
  if (connectPage_) {
    connectPage_->SetFailsafeArmed(false);
    connectPage_->SetProviderWait(false);
    connectPage_->SetDaemonNotice(T_(
        "conn_traffic_blocked",
        "No working provider right now — your traffic is held, not exposed, except apps and "
        "sites you chose to bypass. Disconnect to go back to your normal connection."));
  }
  const int64_t nowMillis = g_get_monotonic_time() / 1000;
  if (failsafe_notice::ReconnectsHeldSession(status) && !host_.CommandsBusy() &&
      heldReconnect_.Due(nowMillis)) {
    heldReconnect_.Attempted(nowMillis);
    g_message("connect: the service holds this connection's traffic after a restart it "
              "began by itself (%s); starting it again (try %d)",
              status.stop_reason.empty() ? "no reason" : status.stop_reason.c_str(),
              heldReconnect_.attempts());
    StartTunnelUi("reconnect a held connection", urnet::ConnectGestureRetry,
                  SdkHost::ConnectTarget{});
  } else {
    NoteTap(connect_tap::Pending::Connect);
  }
  return true;
}

void MainWindow::PushTrayRecovery(const failsafe_notice::TrayRecovery& recovery) {
  if (trayRecoveryPushed_ && recovery == trayRecovery_) return;
  trayRecoveryPushed_ = true;
  trayRecovery_ = recovery;
  if (on_tray_recovery_change) on_tray_recovery_change(recovery);
}

// The tray's recovery items act on the daemon directly: the window holds no
// session for its own Disconnect to end. Neither does anything once the window
// holds one again, since the item is withdrawn then.
void MainWindow::ForceTunnelOff() {
  if (connected_ || !trayRecovery_.forceTunnelOff) return;
  g_message("tray: forcing the daemon's tunnel off (recovery)");
  std::string error;
  if (!host_.Control().StopTunnel(&error, /*disconnect=*/false, /*hold=*/false,
                                  ctl::Prompt::Press)) {
    g_warning("tray: stop_tunnel failed: %s", error.empty() ? "no detail" : error.c_str());
  }
  // A status read that started before the stop describes the tunnel it
  // stopped, and would offer this item again for a tick: drop its reply.
  ++daemonStatusEpoch_;
  PollDaemonHealth();
}

void MainWindow::LiftKillSwitch() {
  if (connected_ || !trayRecovery_.liftKillSwitch) return;
  g_message("tray: turning the kill switch off (unblock this machine)");
  // All three legs, as the Settings switch turns it off, so the next connect
  // does not arm it again. The daemon's write runs on a worker; the next poll
  // reads its outcome and withdraws the item.
  host_.SetKillSwitch(false);
}

void MainWindow::ApplyPageBreakpoint(int widthDip) {
  // the shell first: its rail takes its width out of the room the pages get
  if (shell_) shell_->ApplyBreakpoint(ScaledWidth(widthDip));
  if (sections_) {
    sections_->ApplyBreakpoint(widthDip);  // it folds the pages in the room it leaves
  } else {
    FoldPages(widthDip);
  }
}

// A width as AdwBreakpoint reckons it in sp: larger text leaves less room, so
// the layouts' widths grow with it.
int MainWindow::ScaledWidth(int widthDip) {
  return static_cast<int>(widthDip / sidecar::ScaleOfSizes(sidecar::TextScale()));
}

void MainWindow::FoldPages(int width) {
  const int widthDip = ScaledWidth(width);
  if (connectPage_) connectPage_->ApplyBreakpoint(widthDip);
  if (networkPage_) networkPage_->ApplyBreakpoint(widthDip);
  if (settingsPage_) settingsPage_->ApplyBreakpoint(widthDip);
  if (earningsPage_) earningsPage_->ApplyBreakpoint(widthDip);
  if (developerPage_) developerPage_->ApplyBreakpoint(widthDip);
  if (supportPage_) supportPage_->ApplyBreakpoint(widthDip);
  if (accountPage_) accountPage_->ApplyBreakpoint(widthDip);
}

void MainWindow::ApplySections() {
  const bool open = sidecar_->state().open;
  if (!shell_ || open == (sections_ != nullptr)) return;
  if (nameBanner_) nameBanner_->set_visible(!open);
  if (!open) {
    computePage_.reset();
    shell_->CloseSections();
    sections_.reset();
    if (settingsPage_) settingsPage_->ShowSurveyRow(false);
    ApplyPageBreakpoint(pageWidthDip_);
    return;
  }
  const std::string tag = shell_->CurrentTag();
  sections_ = std::make_unique<sidecar::ShellFrame>(
      *sidecar_, sidecar::MakeAreas(), [this](const sidecar::Route& route) {
        if (route.screen == "earnings" && earningsPage_) {
          earningsPage_->ShowLedgerTab(/*leaderboard=*/route.argument == "leaderboard");
        }
        shell_->ShowPage(route.screen);
      },
      [this](int widthDip) { FoldPages(widthDip); }, [this] { ShowUpdate(); });
  HomeShell::Sections sections;
  sections.side = &sections_->side();
  sections.content = &sections_->content();
  sections.foot = &sections_->foot();
  sections.placeFor = [this](const std::string& page) -> Gtk::Stack& {
    return sections_->PlaceForAppPage(page);
  };
  sections.open = [this](const std::string& page) { sections_->OpenAppPage(page); };
  shell_->OpenSections(std::move(sections));
  // Support's tab is the conversation, so the survey is Settings' (Q-UI-16)
  if (settingsPage_) settingsPage_->ShowSurveyRow(true);
  ApplyPageBreakpoint(pageWidthDip_);
  sections_->OpenAppPage(tag);
  OpenArrival();
}

void MainWindow::TellSidecarSignIn(std::optional<uint64_t> signIn) {
  sidecar_->SetSignIn(signIn);
  computeFeed_->Follow();
}

// The compute balance, from a bar: over the account's page in the shell, whose Back leads
// there again, and over another window in one of its own. It is a page of the shell, so
// there is none while that is closed, and no bar either (decision 1429).
void MainWindow::OpenComputeBalance(Gtk::Widget& bar) {
  if (!sections_) return;
  auto* over = dynamic_cast<Gtk::Window*>(bar.get_root());
  const sidecar::Route balance{"T7"};
  if (!over || over == this) {
    sections_->Follow(sidecar::Section::Account, {sidecar::Route{"account"}, balance});
    return;
  }
  computePage_ = std::make_unique<sidecar::ScreenWindow>(
      *over, *sidecar_, sections_->areas(),
      T_("account_compute_balance", "Compute balance"), balance,
      [this](sidecar::Section section, std::vector<sidecar::Route> routes) {
        LeaveComputePage(section, std::move(routes));
      });
  computePage_->signal_hide().connect([this] {
    PostToMain([this] {
      if (computePage_ && !computePage_->get_visible()) computePage_.reset();
    });
  });
  computePage_->present();
}

// To a page that its window has no place for, after the press that asked for it.
void MainWindow::LeaveComputePage(sidecar::Section section, std::vector<sidecar::Route> routes) {
  PostToMain([this, section, routes = std::move(routes)] {
    computePage_.reset();
    if (onboarding_) onboarding_->set_visible(false);
    if (sections_) sections_->Follow(section, routes);
  });
}

void MainWindow::OpenName(const sidecar::Route& route) {
  if (!host_.IsLoggedIn() || !sidecar_) return;
  if (sections_) {
    sections_->Follow(sidecar::Section::Account, {sidecar::Route{"account"}, route});
    return;
  }
  // the page that is open already stays, with what was asked for in it
  if (namePage_ && namePage_->get_visible() && !namePage_->routes().empty() &&
      namePage_->routes().front() == route) {
    namePage_->present();
    return;
  }
  sidecar::Areas areas;
  sidecar::account::AddNames(areas);
  namePage_ = std::make_unique<sidecar::ScreenWindow>(
      *this, *sidecar_, std::move(areas), T_("name_title", "Network name"), route,
      [this](sidecar::Section, std::vector<sidecar::Route>) {
        PostToMain([this] { namePage_.reset(); });
      });
  namePage_->signal_hide().connect([this] {
    PostToMain([this] {
      if (namePage_ && !namePage_->get_visible()) namePage_.reset();
    });
  });
  namePage_->present();
}

void MainWindow::ShowUpdate() {
  if (updates_) updates_->CheckNow();
  if (shell_) shell_->Navigate("settings");
}

// Settings has the sidecar's rows while its shell is open.
void MainWindow::ApplySidecarSettings() {
  if (!settingsPage_) return;
  std::vector<sidecar::SettingsGroup> groups;
  if (sections_) {
    groups = sidecar::SettingsGroupsOf(
        sidecar_->state().settingsRows,
        [this](const sidecar::Route& route) { return sections_->HasScreen(route); },
        sidecar_->toConfirm().any ? std::optional<int64_t>(sidecar_->toConfirm().count)
                                  : std::nullopt);
  }
  settingsPage_->ShowSidecarRows(std::move(groups));
  settingsPage_->ShowStartupLine(sections_ != nullptr && sidecar_->state().inApp);
}

#ifdef UR_DEVELOPER_SHELL
void MainWindow::AddDeveloperShellSwitch() {
  constexpr const char* kPrefKey = "developer_shell";
  auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  row->set_margin(16);
  auto* title = Gtk::make_managed<Gtk::Label>("Sidecar shell, before this network has it");
  title->set_hexpand(true);
  title->set_xalign(0);
  row->append(*title);
  auto* toggle = Gtk::make_managed<Gtk::Switch>();
  toggle->set_active(prefs::Get(kPrefKey, false));
  toggle->set_valign(Gtk::Align::CENTER);
  kit::SetAccessibleLabel(*toggle, title->get_text());
  toggle->property_active().signal_changed().connect([this, toggle] {
    const bool on = toggle->get_active();
    prefs::Set(kPrefKey, on);
    // the switch's own page moves with the shell
    PostToMain([this, on] { sidecar_->SetDeveloperShell(on); });
  });
  row->append(*toggle);
  developerPage_->prepend(*row);
  sidecar_->SetDeveloperShell(toggle->get_active());
}
#endif

// Only the initial step shows the carousel, and only while the window is on
// screen — a tray app spends most of its life hidden, and a slideshow nobody
// can see is pure wakeups.
MainWindow::~MainWindow() {
  host_.SetCommandsSettledHandler(nullptr);
  host_.SetTapSettledHandler(nullptr);
  textScaleConnection_.disconnect();
  // hidden while all it tells of that is still here: Gtk would hide it after the members
  set_visible(false);
  ext_launch::SetFailureHandler(nullptr);
  host_.teamSignIn().onChange = nullptr;
  host_.SetTeamRepairHandler(nullptr);
  if (teamNotice_) gtk_window_destroy(GTK_WINDOW(teamNotice_));
  teamRepair_.reset();
  // the pages go back to the shell that owns them; then the sidecar's screens and
  // their controllers, and the sidecar
  computePage_.reset();
  namePage_.reset();
  if (sections_) shell_->CloseSections();
  sections_.reset();
  signOut_.reset();
  computeFeed_.reset();
  clockWatch_.reset();
  sidecar_.reset();
  // the Pro features controller's posts carry `this`: none lands after it
  CloseProFeatures();
  host_.CryptoInvoice().Unsubscribe(cryptoInvoiceSubscription_);
  // the row's viewer and the paid follow-up carry `this`: none outlives it
  if (accountPage_) accountPage_->on_crypto_invoice_row_shown = nullptr;
  if (cryptoRowSuspendedHandler_) g_signal_handler_disconnect(gobj(), cryptoRowSuspendedHandler_);
  if (cryptoRowViewer_) host_.CryptoInvoice().RemoveVisibleViewer();
  cryptoPaidFollowUp_.disconnect();
  cryptoPaidRetry_.disconnect();
  guestSignInRetry_.disconnect();
  ++*guestSignInSession_;  // an answer posted before this opens nothing
  geometrySave_.disconnect();
  slowNoticeTimer_.disconnect();
  instantHoldTimer_.disconnect();
  instantWindowTimer_.disconnect();
  instantSlowTimer_.disconnect();
  slowRefreshTimer_.disconnect();
  // Buy data's wait carries `this` too
  buyDataWait_.disconnect();
  UntrackAppFocus();
  host_.SetConnectGate(nullptr);  // the gate reads this window
  host_.SetRowConnect(nullptr);   // and so does the row's start path
}

void MainWindow::TrackAppFocus() {
  auto toplevels = Gtk::Window::get_toplevels();
  auto hook = [this, toplevels] {
    for (guint i = 0; i < toplevels->get_n_items(); ++i) {
      GObject* window = static_cast<GObject*>(g_list_model_get_item(toplevels->gobj(), i));
      if (!window) continue;
      // marked on the window itself, so a destroyed window takes its mark along
      if (!g_object_get_data(window, "urnw-app-focus")) {
        g_object_set_data(window, "urnw-app-focus", GINT_TO_POINTER(1));
        g_signal_connect(window, "notify::is-active", G_CALLBACK(&MainWindow::OnToplevelActiveChanged),
                         this);
      }
      g_object_unref(window);
    }
    ScheduleAppFocusSync();
  };
  toplevelsChanged_ = toplevels->signal_items_changed().connect(
      [hook](guint, guint, guint) { hook(); });
  hook();
}

void MainWindow::UntrackAppFocus() {
  // the hooks carry `this`: drop every one before the window goes away
  toplevelsChanged_.disconnect();
  appFocusSync_.disconnect();
  auto toplevels = Gtk::Window::get_toplevels();
  for (guint i = 0; i < toplevels->get_n_items(); ++i) {
    GObject* window = static_cast<GObject*>(g_list_model_get_item(toplevels->gobj(), i));
    if (!window) continue;
    if (g_signal_handlers_disconnect_by_func(
            window, reinterpret_cast<gpointer>(&MainWindow::OnToplevelActiveChanged), this) > 0) {
      g_object_set_data(window, "urnw-app-focus", nullptr);
    }
    g_object_unref(window);
  }
}

void MainWindow::OnToplevelActiveChanged(GObject*, GParamSpec*, gpointer self) {
  static_cast<MainWindow*>(self)->ScheduleAppFocusSync();
}

void MainWindow::ScheduleAppFocusSync() {
  // Moving between two of the app's windows deactivates one before the other
  // activates; reading once on idle keeps that from pausing the poll.
  if (appFocusSync_.connected()) return;
  appFocusSync_ = Glib::signal_idle().connect([this] {
    auto toplevels = Gtk::Window::get_toplevels();
    bool focused = false;
    for (guint i = 0; i < toplevels->get_n_items() && !focused; ++i) {
      GObject* window = static_cast<GObject*>(g_list_model_get_item(toplevels->gobj(), i));
      if (!window) continue;
      focused = gtk_window_is_active(GTK_WINDOW(window));
      g_object_unref(window);
    }
    balance_.SetAppFocused(focused);
    // in front, the client limit notice is on screen and no notification goes
    appFocused_ = focused;
    // and the app back in front reads the network's proxies again
    ObserveProFeaturesFront();
    // ...and Settings' preferences, when it shows them
    ObserveSettingsFront();
    // ...and looks at the Top 200 claim and an open conversion again
    if (focused && earningsPage_) earningsPage_->AppInFront();
    if (const auto away = appFocusAway_.Read(focused, g_get_monotonic_time() / 1000)) {
      OnAppReturned(*away);
    }
    return false;
  });
}

// The browser sign-ins answer only through their deep link, and a browser the
// user closed sends nothing: coming back enables the affordances again. The
// attempt stays armed, so a late return still lands in OnWalletAuth and a new
// click supersedes it (BrowserSignInGate.hpp).
void MainWindow::OnAppReturned(int64_t awayMillis) {
  if (!browserSignIn_.TakeOnReturn(awayMillis)) return;
  SetLoginBusy(false);
  // the "Opening your wallet" progress notice is stale now; an error stays
  if (loginError_.has_css_class("dim-label")) loginError_.set_text("");
}

void MainWindow::RefreshFinishSigningIn() {
  const bool finish = !accountSignInOpen_ && host_.CanFinishSigningIn();
  if (finishSignInBtn_) finishSignInBtn_->set_visible(finish);
  if (finishSignInNotice_) finishSignInNotice_->set_visible(finish);
}

// Finish signing in: this device's client alone, with the account's token
// (SdkHost::FinishSigningIn), worded by the client step's kind when it fails.
void MainWindow::OnFinishSigningIn() {
  FinishSignIn([this](std::function<void(AuthResult)> done) {
    host_.FinishSigningIn(std::move(done));
  });
}

// ---- the account's sign-in, once per start (AccountSignIn.hpp) ----------------

namespace {

std::string WhyAccountSignIn(sidecar::Host::AccountSignInFor why) {
  switch (why) {
    case sidecar::Host::AccountSignInFor::Buying:
      return T_("compute_buy_sign_in",
                "To buy, sign in to your account again. No agent on this device can buy for you.");
    case sidecar::Host::AccountSignInFor::Paygo:
      return T_("compute_paygo_sign_in",
                "To change this, sign in to your account again. No agent on this device can "
                "change it for you.");
    case sidecar::Host::AccountSignInFor::Pages:
      break;
  }
  return T_("account_sign_in_body",
            "Sign in again to see or change your account. This device stays connected, and you "
            "stay signed in to your account until you close the app.");
}

}  // namespace

void MainWindow::OpenAccountSignIn(sidecar::Host::AccountSignInFor why,
                                   std::function<void(bool kept)> then) {
  if (!signedIn_) {
    if (then) then(false);
    return;
  }
  // whoever asked before is answered: only one of them gets this sign-in
  if (const auto before = std::exchange(accountSignInThen_, std::move(then))) before(false);
  accountSignInWhy_->set_text(WhyAccountSignIn(why));
  if (accountSignInOpen_) return;
  accountSignInOpen_ = true;
  host_.BeginAccountSignIn();
  SetAccountSignInForm(true);
  // a payment's sheet would cover it, and hold the window under it
  sheetsAside_.Take(*this);
  stack_.set_visible_child("login");
  present();
}

void MainWindow::CloseAccountSignIn(bool kept) {
  if (!accountSignInOpen_) return;
  accountSignInOpen_ = false;
  host_.EndAccountSignIn();
  SetAccountSignInForm(false);
  stack_.set_visible_child("home");
  sheetsAside_.Return();
  const auto then = std::exchange(accountSignInThen_, {});
  RefreshAccountSignIn();
  if (!kept) {
    if (then) then(false);
    return;
  }
  // what stands behind the cards reads for the first time, and the server can
  // say again whether this network has the sidecar
  if (shell_ && shell_->on_navigate && !shell_->CurrentTag().empty()) {
    shell_->on_navigate(shell_->CurrentTag());
  }
  if (sidecar_) sidecar_->Retry();
  if (then) then(true);
}

// The login page as it is for an account that this device is signed in to
// already, or as the app's own. Its fields start empty either way.
void MainWindow::SetAccountSignInForm(bool on) {
  accountSignInHead_->set_visible(on);
  createInstantBtn_->set_visible(!on);
  networkServerLink_->set_visible(!on);
  heroBin_->set_visible(!on || wideLogin_);
  email_.set_text("");
  loginUserAuth_.clear();
  password_.set_text("");
  passwordError_.set_text("");
  loginError_.set_text("");
  if (seedphraseView_) seedphraseView_->get_buffer()->set_text("");
  browserSignIn_.Settle();
  discoveringLogin_ = false;
  signingIn_ = false;
  if (signInBtn_) signInBtn_->set_sensitive(true);
  SetLoginBusy(false);
}

void MainWindow::WithAccountSignIn(std::function<void()> then) {
  if (!signedIn_ || host_.HasAccountSignIn()) {
    then();
    return;
  }
  OpenAccountSignIn(sidecar::Host::AccountSignInFor::Pages, [then = std::move(then)](bool kept) {
    if (kept) then();
  });
}

void MainWindow::RefreshAccountSignIn() {
  const bool needed = signedIn_ && !host_.HasAccountSignIn();
  for (AccountSignInGate* gate : accountGates_) gate->SetNeeded(needed);
}

// Team's network switcher (DESIGN-UI.md A3, TM2): this network is signed out as Sign out
// does it, and the person's other one is signed in with the token the server gave for it.
// The sign-in page shows meanwhile, and one that fails is finished from there.
void MainWindow::SwitchNetwork(const std::string& byJwt, std::function<void()> stayed,
                               std::function<std::vector<sidecar::Route>()> arrive) {
  if (byJwt.empty()) return;
  const auto go = [this, byJwt, arrive = std::move(arrive)] {
    host_.Logout();
    // after the sign-out has shown the sign-in page
    PostToMain([this, byJwt, arrive] {
      FinishSignIn(
          [this, byJwt](std::function<void(AuthResult)> done) {
            host_.SignInWith(byJwt, std::move(done));
          },
          arrive);
    });
  };
  if (!AskToSignOut({true, go, std::move(stayed)})) go();
}

// Where the network has the sidecar, the person is asked first about what this computer
// would lose (sidecar/account/SignOutAsk.hpp), and the start's `signedOut` signs the app
// out. False where there is nothing to ask, and nothing was done. A sign-in that ended by
// itself doesn't come here.
bool MainWindow::AskToSignOut(sidecar::account::SignOutStart start) {
  if (!sidecar_->state().open) return false;
  if (!signOut_) signOut_ = std::make_unique<sidecar::account::SignOutAsk>(*this, *sidecar_);
  signOut_->Begin(std::move(start));
  return true;
}

// The page that a sign-in was for, once both the sign-in and the shell are there.
void MainWindow::OpenArrival() {
  if (arrival_.empty() || !sections_) return;
  std::vector<sidecar::Route> routes;
  routes.swap(arrival_);
  sections_->Follow(sidecar::Section::Account, std::move(routes));
}

void MainWindow::FinishSignIn(const std::function<void(std::function<void(AuthResult)>)>& ask,
                              std::function<std::vector<sidecar::Route>()> arrive) {
  SetLoginBusy(true);
  loginError_.set_text("");
  ask([this, arrive = std::move(arrive)](AuthResult r) {
    PostToMain([this, r, arrive] {
      SetLoginBusy(false);
      if (r.ok) {
        if (arrive) arrival_ = arrive();
        OpenArrival();
        StartTunnelUi("finish signing in");  // auth handler flips the view
        return;
      }
      const ApiLine line = ClientStepLine(r.apiErrorKind);
      SetLoginError(SignInFailureText(r.sessionLimit, r.clientLimitPrompt, std::string(),
                                      T_(line.key, line.english)));
      RefreshFinishSigningIn();
    });
  });
}

void MainWindow::UpdateCarouselRunning() {
  if (!carousel_) return;
  carousel_->SetActive(windowVisible_ && stack_.get_visible_child_name() == "login");
}

void MainWindow::UpdateSignInMethods() {
  if (!windowVisible_ || host_.IsLoggedIn()) {
    signInMethods_.Close();
  } else if (stack_.get_visible_child_name() == "login") {
    signInMethods_.Show();
  }
}

// The signed-out Hero Bloom (motion-overhaul spec §2.1): the hero springs
// 0.92 -> 1 under a 500ms fade while the rings unfold around it on the 40ms
// stagger grid. Delays and directions are the spec's signed-out table.
//
// The reveal fails silently by design (a wrong choreography is still a
// working window), so it leaves breadcrumbs in the log, in the Windows
// client's words: a "no animations" report is diagnosable from the log alone.
void MainWindow::RunSignedOutReveal() {
  using namespace motion;
  if (!ShouldAnimate()) {
    g_message("reveal: not armed (animations off in GTK)");
    return;
  }
  if (!heroBin_) return;
  SettleReveal();  // a reveal still running from a previous show settles first
  g_message("reveal: armed (signed-out table)");
  ArmHeroBloom(*heroBin_);
  StartHeroBloom(*heroBin_);
  revealStartedUs_ = g_get_monotonic_time();
  // the brand beat: the wordmark joins mid-hero-settle — the signed-out table's
  // AppTitleBar row (+8 -> rises up, delay 120)
  if (brandBin_) RiseIn(*brandBin_, Rise::Up, kDist8, kBrandBeatMs);
  RiseIn(*walletBin_, Rise::Down, kDist12, 240);
  RiseIn(*secondaryBin_, Rise::Down, kDist12, 280);
  RiseIn(*orBin_, Rise::Down, kDist8, 300);
  RiseIn(*emailGroupBin_, Rise::Down, kDist8, 320);
  RiseIn(*getStartedBin_, Rise::Down, kDist8, 360);
  g_message("reveal: started");
}

// CancelToFinal: every pose the reveal ever writes is either animated back to
// settled or restored right here — never left stranded (the settle invariant).
void MainWindow::SettleReveal() {
  // the last rise lands at 360 + kSlowMs; a settle before then cuts one short
  const int64_t revealMs = 360 + motion::kSlowMs;
  if (revealStartedUs_ != 0 && g_get_monotonic_time() - revealStartedUs_ < revealMs * 1000) {
    g_message("reveal: cancel-to-final while armed (hidden or superseded mid-bloom)");
  }
  revealStartedUs_ = 0;
  for (motion::MotionBin* bin : {heroBin_, brandBin_, emailGroupBin_, getStartedBin_,
                                 orBin_, walletBin_, secondaryBin_}) {
    if (bin) bin->settle();
  }
}

// ---- connection region --------------------------------------------------------

void MainWindow::OpenConnectionRegion() {
  cantReach_.Dismiss();
  cantReachBtn_->set_visible(false);
  cantReachToast_.Dismiss();
  if (!connectionRegionSheet_) {
    connectionRegionSheet_ = std::make_unique<ConnectionRegionSheet>(*this, host_);
    connectionRegionSheet_->on_changed = [this](const std::string&) {
      RefreshConnectionRegionControl();
    };
  }
  connectionRegionSheet_->Open();
}

void MainWindow::RefreshConnectionRegionControl() {
  if (!connectionRegionBtn_) return;
  connectionRegionBtn_->set_label(Format("{}: {} ▾", T_("connecting_from", "Connecting from"),
                                         ConnectionRegionName(host_)));
}

// SdkHost hands over only a failure the SDK's rule found unreachable
// (urnet::isCantReachError).
void MainWindow::OnApiUnreachable(const std::string& error) {
  (void)error;
  ShowCantReachPrompt();
}

// Signed in, the connect window's diagnosis has just turned to the platform
// being unreachable (urnet::cantReachOnStall): the same prompt as a failed
// call, as Windows raises it (support inbox 7956, 7973).
void MainWindow::OnPlatformUnreachable() {
  ShowCantReachPrompt();
}

void MainWindow::ShowCantReachPrompt() {
  cantReach_.Raise();
  const Glib::ustring prompt = T_("cant_reach_urnetwork_choose_region",
                                  "Can't reach URnetwork — choose where you're connecting from");
  // The login page's line alone left a sign-in step past it (the password or
  // seedphrase page) showing the bare failure, with the prompt on a page the
  // user could not see (ConnectionRegion.hpp PlaceCantReachPrompt).
  const region::CantReachPlacement placement =
      region::PlaceCantReachPrompt(stack_.get_visible_child_name().raw());
  if (placement.loginLine) cantReachBtn_->set_visible(true);
  if (!placement.toast) return;
  cantReachToast_.Show(stack_, prompt, T_("connection_region", "Connection region"),
                       [this] { OpenConnectionRegion(); });
}

// ---- the device clock (DeviceClock.hpp) -----------------------------------------

namespace {

// The language of the catalog the app's strings come from ("de", "pt_BR"):
// its header's Language field, English with none loaded. The duration is
// written in it, so the message reads in one language.
std::string UiLanguage() {
  return device_clock::LanguageOfCatalogHeader(g_dgettext(GETTEXT_PACKAGE, ""));
}

// How far off, in full words in the UI language, in at most its two largest
// units ("8 hours", "1 hour, 12 minutes", "55 years, 11 months";
// device_clock::MessageDuration, counted on the calendar from this computer's
// clock now); with no ICU, the catalog's compact duration ("2h 5m"), as the
// provider rows say one.
std::string ClockSkewWords(int64_t skewMillis) {
  const device_clock::Duration duration =
      device_clock::MessageDuration(skewMillis, g_get_real_time() / 1000);
  std::string words = duration_words::Format(duration, UiLanguage());
  if (!words.empty()) return words;
  const int64_t totalMinutes = device_clock::MagnitudeMinutes(skewMillis);
  const int64_t hours = totalMinutes / device_clock::kHourMinutes;
  const int64_t minutes = totalMinutes % device_clock::kHourMinutes;
  if (hours > 0) {
    return Format(T_("provider_connected_duration_hours", "{0}h {1}m"), hours, minutes);
  }
  return Format(T_("provider_connected_duration_minutes", "{}m"), minutes);
}

// The message's sentence: ahead or behind, by the skew's sign, with how far.
std::string DeviceClockSentence(int64_t skewMillis) {
  const device_clock::Text& sentence = device_clock::SentenceFor(skewMillis);
  return Format(T_(sentence.key, sentence.english), ClockSkewWords(skewMillis));
}

}  // namespace

void MainWindow::ApplyDeviceClock(bool turnedWrongOnStall) {
  device_clock::Observation observation;
  observation.signedIn = signedIn_;
  observation.sessionUp = reading_.destinationSelected && reading_.tunnelBound;
  observation.turnedWrongOnStall = turnedWrongOnStall && signedIn_;
  observation.stallReason = reading_.stallReason;
  observation.deviceClockWrong = reading_.deviceClockWrong;
  observation.skewMillis = reading_.deviceClockSkewMillis;
  const bool changed = deviceClock_.Observe(observation);
  if (turnedWrongOnStall && signedIn_) {
    g_message("device clock: the connect stalled on this computer's clock (%lld ms off)",
              static_cast<long long>(deviceClock_.notice().skewMillis));
  }
  if (changed || !trayClockPushed_) PushDeviceClock();
}

void MainWindow::PushDeviceClock() {
  const device_clock::Notice& notice = deviceClock_.notice();
  ConnectPage::DeviceClockView view;
  view.prominence = notice.prominence;
  if (notice.Shows()) {
    view.message = DeviceClockSentence(notice.skewMillis);
    view.dualBoot = T_(device_clock::kDualBoot.key, device_clock::kDualBoot.english);
    view.opensSettings = !DateTimeSettingsCommand().empty();
  }
  if (connectPage_) connectPage_->ApplyDeviceClockNotice(view);
  // the tray's tooltip says it too, the window shown or not
  const std::string trayText =
      notice.Shows() ? view.message + "\n" + view.dualBoot : std::string();
  if (on_tray_clock && (!trayClockPushed_ || trayText != trayClockText_)) {
    trayClockPushed_ = true;
    trayClockText_ = trayText;
    on_tray_clock(trayText);
  }
  ShowClockLine();
}

void MainWindow::ShowClockLine() {
  if (!shell_) return;
  const device_clock::Notice& notice = deviceClock_.notice();
  const int64_t ahead = notice.Shows() ? notice.skewMillis : signedIn_ ? sidecarClockAhead_ : 0;
  const bool said = notice.Shows() && shell_->CurrentTag() == "connect";
  shell_->SetClockLine(ahead == 0 || said ? std::string() : DeviceClockSentence(ahead),
                       !DateTimeSettingsCommand().empty());
}

const std::vector<std::string>& MainWindow::DateTimeSettingsCommand() {
  if (!dateTimeSettingsCommand_) {
    const char* currentDesktop = g_getenv("XDG_CURRENT_DESKTOP");
    dateTimeSettingsCommand_ = device_clock::SettingsCommand(
        currentDesktop != nullptr ? currentDesktop : "",
        [](const std::string& program) { return !Glib::find_program_in_path(program).empty(); });
  }
  return *dateTimeSettingsCommand_;
}

void MainWindow::OpenDateTimeSettings() {
  const std::vector<std::string>& command = DateTimeSettingsCommand();
  if (command.empty()) return;
  // in a scope of its own, never this app's (ExternalLaunch.hpp)
  if (!ext_launch::RunCommand(command)) {
    g_warning("device clock: the date and time settings could not be opened");
  }
}

// One label, two voices (windows: the muted "Opening your wallet..." progress
// line is not an error and must not read coral).
void MainWindow::SetLoginError(const Glib::ustring& text) {
  loginError_.remove_css_class("dim-label");
  loginError_.add_css_class("ur-error-text");
  loginError_.set_text(text);
}

void MainWindow::SetLoginNotice(const Glib::ustring& text) {
  loginError_.remove_css_class("ur-error-text");
  loginError_.add_css_class("dim-label");
  loginError_.set_text(text);
}

// android disables every sign-in affordance while any one is in flight.
void MainWindow::SetLoginBusy(bool busy) {
  for (Gtk::Widget* widget : loginAffordances_) {
    if (widget) widget->set_sensitive(!busy);
  }
  if (!busy && getStartedBtn_) {
    // Get started also depends on what the field holds (UserAuthCanContinue)
    getStartedBtn_->set_sensitive(UserAuthCanContinue(TrimWhitespace(email_.get_text())));
  }
}

// The password step of the email-first login (mac LoginPasswordView / Windows
// PasswordPanel): discovery said the user auth has a password account. The
// verify routing for an unverified account and the forgot-password reset both
// hang off this step, keyed on the discovered loginUserAuth_.
namespace {

// A sign-in step: a back chevron over the step's fields on a hairlined card —
// a bare column floating on the page reads as an accident (windows parity).
struct StepScaffold {
  Gtk::Box* page;  // the stack child
  Gtk::Box* card;  // append the step's fields here
};

StepScaffold MakeStepScaffold(std::function<void()> onBack, int maxWidth = 420) {
  auto* page = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  page->set_margin(24);
  page->set_valign(Gtk::Align::CENTER);
  page->set_halign(Gtk::Align::CENTER);
  page->set_size_request(maxWidth, -1);

  auto* back = Gtk::make_managed<Gtk::Button>();
  back->set_icon_name("go-previous-symbolic");
  back->add_css_class("flat");
  back->set_halign(Gtk::Align::START);
  back->signal_clicked().connect([onBack = std::move(onBack)] { onBack(); });
  page->append(*back);

  auto* card = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  card->add_css_class("ur-card-bordered");
  page->append(*card);
  return {page, card};
}

Gtk::Label* MakeStepHeading(const Glib::ustring& text) {
  auto* heading = Gtk::make_managed<Gtk::Label>(text);
  heading->add_css_class("ur-step-heading");
  heading->set_xalign(0);
  heading->set_wrap(true);
  return heading;
}

}  // namespace

void MainWindow::BuildPasswordStep() {
  auto scaffold = MakeStepScaffold([this] {
    password_.set_text("");
    passwordError_.set_text("");
    stack_.set_visible_child("login");
  });

  scaffold.card->append(*MakeTeamPart(TeamSignInPart::Place::Over));
  scaffold.card->append(
      *MakeStepHeading(T_("its_nice_to_see_you_again", "It's nice to see you again")));

  // the discovered user auth this password belongs to
  passwordUserAuth_.add_css_class("dim-label");
  passwordUserAuth_.set_xalign(0);
  passwordUserAuth_.set_ellipsize(Pango::EllipsizeMode::MIDDLE);
  scaffold.card->append(passwordUserAuth_);

  password_.add_css_class("ur-input");
  password_.set_show_peek_icon(true);
  password_.property_placeholder_text() = T_("password_label", "Password");
  // Enter submits. The GtkPasswordEntry::activate C signal is GTK 4.0; the
  // gtkmm wrapper (signal_activate) only landed in 4.18 and core24 ships 4.10,
  // so connect at the C level.
  g_signal_connect(password_.gobj(), "activate",
                   G_CALLBACK(+[](GtkPasswordEntry*, gpointer data) {
                     static_cast<MainWindow*>(data)->OnSignIn();
                   }),
                   this);
  scaffold.card->append(password_);

  signInBtn_ = Gtk::make_managed<Gtk::Button>(T_("sign_in", "Sign in"));
  signInBtn_->add_css_class("suggested-action");
  signInBtn_->signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::OnSignIn));
  scaffold.card->append(*signInBtn_);
  scaffold.card->append(*MakeTeamPart(TeamSignInPart::Place::Under));

  // password reset flow (Api::authPasswordReset behind the reset page)
  auto* forgotRow = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  auto* forgotLabel =
      Gtk::make_managed<Gtk::Label>(T_("forgot_password", "Forgot your password?"));
  forgotLabel->add_css_class("ur-caption");
  forgotRow->append(*forgotLabel);
  auto* forgot = Gtk::make_managed<Gtk::Button>(T_("reset_it", "Reset it."));
  forgot->add_css_class("flat");
  forgot->signal_clicked().connect([this] {
    passwordError_.set_text("");
    resetPage_->Configure(loginUserAuth_);
    stack_.set_visible_child("reset");
  });
  forgotRow->append(*forgot);
  scaffold.card->append(*forgotRow);

  passwordError_.add_css_class("ur-error-text");
  passwordError_.set_wrap(true);
  passwordError_.set_xalign(0);
  scaffold.card->append(passwordError_);

  stack_.add(*scaffold.page, "password");
}

// ---- seedphrase sign-in (macOS LoginSeedphraseView / windows parity) --------

namespace {
// how many whitespace-separated words are in `value` — counting rather than
// splitting: the phrase is a credential and is not copied around here
size_t CountWords(const std::string& value) {
  size_t count = 0;
  bool inWord = false;
  for (unsigned char c : value) {
    const bool space = (c == ' ' || c == '\t' || c == '\r' || c == '\n');
    if (!space && !inWord) ++count;
    inWord = !space;
  }
  return count;
}
constexpr size_t kShortSeedphraseWords = 12;
constexpr size_t kLongSeedphraseWords = 24;
}  // namespace

void MainWindow::BuildSeedphraseStep() {
  auto scaffold = MakeStepScaffold([this] {
    // nothing may leave a phrase sitting in the field
    if (seedphraseView_) seedphraseView_->get_buffer()->set_text("");
    stack_.set_visible_child("login");
  }, 440);

  scaffold.card->append(
      *MakeStepHeading(T_("sign_in_with_seedphrase", "Sign in with Seedphrase")));

  // multi-line monospace: a 24-word phrase does not fit on one line and gets
  // pasted with newlines in it. No spellcheck / prediction by construction —
  // GtkTextView has neither, which is exactly right for a credential.
  seedphraseView_ = Gtk::make_managed<Gtk::TextView>();
  seedphraseView_->add_css_class("ur-input-multi");
  seedphraseView_->set_wrap_mode(Gtk::WrapMode::WORD);
  // The phrase is the account's credential: an input method's spellcheck
  // would rewrite BIP-39 words, and one that learns what is typed would keep
  // it. The words stay visible, so the purpose stays free form.
  seedphraseView_->set_input_hints(Gtk::InputHints::NO_SPELLCHECK | Gtk::InputHints::PRIVATE |
                                   Gtk::InputHints::NO_EMOJI);
  seedphraseView_->set_size_request(-1, 120);
  seedphraseView_->get_buffer()->signal_changed().connect(
      sigc::mem_fun(*this, &MainWindow::OnSeedphraseChanged));
  auto* seedScroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  seedScroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  seedScroller->set_child(*seedphraseView_);
  scaffold.card->append(*seedScroller);

  seedphraseCount_ = Gtk::make_managed<Gtk::Label>();
  seedphraseCount_->add_css_class("ur-caption");
  seedphraseCount_->set_xalign(0);
  seedphraseCount_->set_wrap(true);
  scaffold.card->append(*seedphraseCount_);

  seedphraseSubmit_ = Gtk::make_managed<Gtk::Button>(T_("sign_in", "Sign in"));
  seedphraseSubmit_->add_css_class("suggested-action");
  seedphraseSubmit_->set_sensitive(false);
  seedphraseSubmit_->signal_clicked().connect(
      sigc::mem_fun(*this, &MainWindow::OnSeedphraseSubmit));
  scaffold.card->append(*seedphraseSubmit_);

  seedphraseError_ = Gtk::make_managed<Gtk::Label>();
  seedphraseError_->add_css_class("ur-error-text");
  seedphraseError_->set_xalign(0);
  seedphraseError_->set_wrap(true);
  scaffold.card->append(*seedphraseError_);

  stack_.add(*scaffold.page, "seedphrase");
}

void MainWindow::OnSeedphraseChanged() {
  if (!seedphraseView_ || !seedphraseSubmit_ || !seedphraseCount_) return;
  if (seedphraseError_) seedphraseError_->set_text("");
  const size_t words = CountWords(seedphraseView_->get_buffer()->get_text());
  const bool valid = (words == kShortSeedphraseWords || words == kLongSeedphraseWords);
  seedphraseSubmit_->set_sensitive(valid && !seedphraseLoggingIn_);
  if (words == 0 || valid) {
    seedphraseCount_->set_text("");
  } else {
    // the count is the whole diagnostic — "invalid seedphrase" would not tell
    // anyone that they pasted 23 words
    seedphraseCount_->set_text(
        Format(TN_("seedphrase_word_count_warning",
                   "That's {} word — a seedphrase is 12 or 24 words",
                   "That's {} words — a seedphrase is 12 or 24 words",
                   static_cast<unsigned long>(words)),
               static_cast<uint64_t>(words)));
  }
}

void MainWindow::OnSeedphraseSubmit() {
  if (!seedphraseView_ || seedphraseLoggingIn_) return;
  const std::string phrase = seedphraseView_->get_buffer()->get_text();
  const size_t words = CountWords(phrase);
  if (words != kShortSeedphraseWords && words != kLongSeedphraseWords) return;
  seedphraseLoggingIn_ = true;
  seedphraseSubmit_->set_sensitive(false);
  seedphraseError_->set_text("");
  // CLEAR THE FIELD NOW, not on re-entry: a successful sign-in never returns
  // to this step, so "cleared on re-entry" means "never cleared" — and a
  // credential sitting in a readable widget is not a trade worth making.
  seedphraseView_->get_buffer()->set_text("");

  host_.LoginWithSeedphrase(phrase, [this](AuthResult r) {
    PostToMain([this, r] {
      seedphraseLoggingIn_ = false;
      OnSeedphraseChanged();
      if (!r.ok) {
        seedphraseError_->set_text(
            SignInFailureText(r, T_("seedphrase_login_failed", "Seedphrase sign-in failed")));
        return;
      }
      StartTunnelUi("seedphrase sign-in");  // auth handler flips the view
    });
  });
}

// ---- instant (seedphrase-only) account (macOS CreateNetworkInstantView) -----

void MainWindow::BuildInstantStep() {
  auto scaffold = MakeStepScaffold([this] { stack_.set_visible_child("login"); }, 440);

  scaffold.card->append(
      *MakeStepHeading(T_("create_instant_account", "Create Instant Account")));

  auto* explainer = Gtk::make_managed<Gtk::Label>(
      T_("instant_account_explainer",
         "No email, phone, or password needed. Your account is secured by a seedphrase."));
  explainer->add_css_class("dim-label");
  explainer->set_xalign(0);
  explainer->set_wrap(true);
  scaffold.card->append(*explainer);

  auto* termsRow = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  instantTerms_ = Gtk::make_managed<Gtk::CheckButton>();
  instantTerms_->set_valign(Gtk::Align::START);
  instantTerms_->signal_toggled().connect([this] {
    if (instantError_) instantError_->set_text("");
    if (instantCreate_) {
      instantCreate_->set_sensitive(instantTerms_->get_active() && !creatingInstant_);
    }
  });
  termsRow->append(*instantTerms_);
  auto* termsText = Gtk::make_managed<Gtk::Label>();
  termsText->set_markup(MarkdownLinksToPango(
      T_("i_agree_to_urnetwork_s_terms_and_services_https",
         "I agree to URnetwork's [Terms and Services](https://ur.io/terms) and "
         "[Privacy Policy](https://ur.io/privacy)")));
  termsText->add_css_class("dim-label");
  termsText->add_css_class("caption");
  termsText->set_wrap(true);
  termsText->set_xalign(0);
  termsText->set_hexpand(true);
  termsRow->append(*termsText);
  scaffold.card->append(*termsRow);

  // the marketing opt-out, on by default (every page that creates a network)
  auto* updatesRow = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  instantProductUpdates_ = Gtk::make_managed<Gtk::Switch>();
  instantProductUpdates_->set_valign(Gtk::Align::CENTER);
  instantProductUpdates_->set_active(true);
  updatesRow->append(*instantProductUpdates_);
  auto* updatesText = Gtk::make_managed<Gtk::Label>(
      T_("periodic_product_updates", "Periodic product updates"));
  updatesText->add_css_class("dim-label");
  updatesText->add_css_class("caption");
  updatesText->set_wrap(true);
  updatesText->set_xalign(0);
  updatesText->set_hexpand(true);
  updatesRow->append(*updatesText);
  scaffold.card->append(*updatesRow);

  // the optional referral code, always visible above Create Account
  // (android/apple instant-account parity): the server links the referral on
  // the seedphrase create path too
  instantReferralCode_ = Gtk::make_managed<ReferralCodeBox>(host_);
  instantReferralCode_->on_edit = [this] {
    if (instantError_) instantError_->set_text("");
  };
  scaffold.card->append(*instantReferralCode_);

  instantCreate_ = Gtk::make_managed<Gtk::Button>(T_("create_account_2", "Create Account"));
  instantCreate_->add_css_class("suggested-action");
  instantCreate_->set_sensitive(false);
  instantCreate_->signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::OnInstantSubmit));
  scaffold.card->append(*instantCreate_);

  instantError_ = Gtk::make_managed<Gtk::Label>();
  instantError_->add_css_class("ur-error-text");
  instantError_->set_xalign(0);
  instantError_->set_wrap(true);
  scaffold.card->append(*instantError_);

  stack_.add(*scaffold.page, "instant");
}

void MainWindow::OnInstantSubmit() {
  if (instantClientStep_) {
    FinishInstantSignIn();
    return;
  }
  if (creatingInstant_ || instantHolding_ || !instantTerms_ || !instantTerms_->get_active()) return;
  creatingInstant_ = true;
  ArmInstantSlowNotice();
  // a new account's phrase is unconfirmed from its save (SetSignInSavedHandler,
  // which can run before this create's answer reaches the window) until its
  // sheet is confirmed
  instantPhraseConfirmed_ = false;
  instantCreate_->set_sensitive(false);
  instantTerms_->set_sensitive(false);
  instantReferralCode_->set_sensitive(false);
  if (instantProductUpdates_) instantProductUpdates_->set_sensitive(false);
  instantError_->set_text("");

  const std::string referralCode = instantReferralCode_->CreateCode();
  // the marketing opt-out rides on the create call (absent = opted in)
  host_.SetProductUpdatesOptOut(instantProductUpdates_ && !instantProductUpdates_->get_active());
  host_.CreateInstantAccount(referralCode, [this](SdkHost::InstantAccount account) {
    PostToMain([this, account = std::move(account)]() mutable {
      creatingInstant_ = false;
      instantSlowTimer_.disconnect();
      instantError_->set_text("");  // the still-working notice ends with the answer
      instantCreate_->set_sensitive(instantTerms_->get_active());
      if (!account.ok && signup::Waits(account.apiErrorKind)) {
        // the first copy may have made the account and its phrase: the sdk
        // keeps the sign-up waiting, and Create sends the same request again,
        // which answers with that account and phrase (owner decisions 3 and
        // 7; linux audit LIN-4)
        HoldInstantToWaitingSignUp(account.apiErrorKind, account.retryAfterMillis);
        return;
      }
      if (!instantWaiting_) {
        instantTerms_->set_sensitive(true);
        instantReferralCode_->set_sensitive(true);
        if (instantProductUpdates_) instantProductUpdates_->set_sensitive(true);
      }
      if (!account.ok) {
        // the account's cap of active sessions says where to sign sessions
        // out; a busy server or a sign-in to redo say so
        const ApiLine line = ApiFailureLine(account.apiErrorKind, kInstantAccountFailed,
                                            kInstantAccountFailed);
        instantError_->set_text(SignInFailureText(
            account.sessionLimit, client_limit::Prompt::None, account.refusalText,
            T_(line.key, line.english)));
        return;
      }
      // answered: nothing waits any more
      ReleaseInstantHold(false);
      // the phrase is shown BEFORE the device registers: confirming is the
      // only way out of the sheet, and the only path to a session
      seedphraseSheet_ = std::make_unique<SeedphraseSheet>(*this, account.seedphrase);
      seedphraseSheet_->on_confirm = [this] {
        // the person says the phrase is saved: nothing is unconfirmed now
        instantPhraseConfirmed_ = true;
        prefs::Set(recovery_phrase::kUnconfirmedNetworkKey, std::string());
        host_.ConfirmInstantAccount([this](AuthResult r) {
          PostToMain([this, r] {
            if (!r.ok) {
              // the account exists: only this device's client is missing
              if (r.clientStepPending) {
                ShowInstantClientStepFailure(r);
                return;
              }
              instantError_->set_text(SignInFailureText(
                  r, T_("instant_account_failed",
                        "Could not create the account. Please try again.")));
              return;
            }
            prefs::Set(kOnboardingPendingKey, true);  // an instant account is a new network
            StartTunnelUi("instant account");  // auth handler flips the view
          });
        });
      };
      seedphraseSheet_->present();
      // this frame held the app's copy of the credential; the sheet has its own
      std::fill(account.seedphrase.begin(), account.seedphrase.end(), '\0');
      account.seedphrase.clear();
    });
  });
}

// The instant sign-up and its client step are keyed calls: past about 10 s
// the page says it is still working, and nothing ends them but the sdk's
// deadline (owner decisions 4 and 8).
void MainWindow::ArmInstantSlowNotice() {
  instantSlowTimer_.disconnect();
  instantSlowTimer_ = Glib::signal_timeout().connect(
      [this]() -> bool {
        if (creatingInstant_ && instantError_) {
          instantError_->set_text(T_(kStillWorking.key, kStillWorking.english));
        }
        return false;
      },
      static_cast<unsigned int>(keyed::DefaultSettings().slowNoticeMs));
}

// A recovery-phrase sign-up waits to resume (SdkHost::WaitingInstantSignUp):
// the terms, the product-updates switch and the referral code are held to
// what it was sent with, since a changed one would be a new sign-up, a second
// account with the first one's phrase lost (owner decision 7); Create sends
// it again. `kind` is the create's failure on this page, "" when the page
// opens on one. The form unlocks when the sign-up resolves, or when the sdk's
// window ends: nothing can find a recovery-phrase account without its phrase.
void MainWindow::HoldInstantToWaitingSignUp(const std::string& kind, int64_t retryAfterMillis) {
  const std::optional<SdkHost::PendingInstantSignUp> waiting = host_.WaitingInstantSignUp();
  if (!waiting) {
    ReleaseInstantHold(false);
    if (!kind.empty()) {
      const ApiLine line = ApiFailureLine(kind, kInstantAccountFailed, kCreateInstantUnconfirmed);
      instantError_->set_text(T_(line.key, line.english));
      instantTerms_->set_sensitive(true);
      instantReferralCode_->set_sensitive(true);
      if (instantProductUpdates_) instantProductUpdates_->set_sensitive(true);
    }
    return;
  }
  instantWaiting_ = true;
  instantTerms_->set_active(true);  // a create was sent, so its terms were agreed
  instantTerms_->set_sensitive(false);
  if (instantProductUpdates_) {
    instantProductUpdates_->set_active(!waiting->productUpdatesOptOut);
    instantProductUpdates_->set_sensitive(false);
  }
  instantReferralCode_->Hold(waiting->referralCode);
  instantReferralCode_->set_sensitive(false);
  const ApiLine line = kind.empty()
                           ? kCreateInstantWaiting
                           : ApiFailureLine(kind, kInstantAccountFailed, kCreateInstantUnconfirmed);
  instantError_->set_text(T_(line.key, line.english));
  // Create waits while the first copy may run, or as long as the server asked
  int64_t holdMs = std::max<int64_t>(retryAfterMillis, 0);
  if (kind == api_error::kInProgress) {
    holdMs = std::max(holdMs, signup::DefaultSettings().inProgressHoldMs);
  }
  instantHoldTimer_.disconnect();
  instantHolding_ = 0 < holdMs;
  instantCreate_->set_sensitive(!instantHolding_);
  if (instantHolding_) {
    instantHoldTimer_ = Glib::signal_timeout().connect(
        [this]() -> bool {
          instantHolding_ = false;
          if (!creatingInstant_) instantCreate_->set_sensitive(true);
          return false;
        },
        static_cast<unsigned int>(holdMs));
  }
  // past the window a Create is a new sign-up
  instantWindowTimer_.disconnect();
  instantWindowTimer_ = Glib::signal_timeout().connect(
      [this]() -> bool {
        ReleaseInstantHold(true);
        return false;
      },
      static_cast<unsigned int>(std::max<int64_t>(waiting->remainingMillis, 0)));
}

// Nothing waits any more: the form is the person's again. `windowEnded`: the
// waiting line no longer holds, since a Create now is a new sign-up.
void MainWindow::ReleaseInstantHold(bool windowEnded) {
  instantHoldTimer_.disconnect();
  instantWindowTimer_.disconnect();
  instantHolding_ = false;
  if (!instantWaiting_) return;
  instantWaiting_ = false;
  if (instantReferralCode_) {
    instantReferralCode_->Release();
    instantReferralCode_->set_sensitive(!creatingInstant_);
  }
  if (instantTerms_) instantTerms_->set_sensitive(!creatingInstant_);
  if (instantProductUpdates_) instantProductUpdates_->set_sensitive(!creatingInstant_);
  if (instantCreate_ && instantTerms_) {
    instantCreate_->set_sensitive(!creatingInstant_ && instantTerms_->get_active());
  }
  if (windowEnded && instantError_) instantError_->set_text("");
}

// The instant account's client step failed after its phrase was shown: the
// account exists, so its details lock, Create reads Finish signing in, and the
// line says why by the client step's kind (linux audit LIN-2). The account's
// cap of active sessions and the client limit say what to do about them.
void MainWindow::ShowInstantClientStepFailure(const AuthResult& r) {
  instantClientStep_ = true;
  creatingInstant_ = false;
  instantTerms_->set_sensitive(false);
  instantReferralCode_->set_sensitive(false);
  if (instantProductUpdates_) instantProductUpdates_->set_sensitive(false);
  instantCreate_->set_label(T_(kFinishSigningIn.key, kFinishSigningIn.english));
  instantCreate_->set_sensitive(true);
  const ApiLine line = ClientStepLine(r.apiErrorKind);
  instantError_->set_text(SignInFailureText(r.sessionLimit, r.clientLimitPrompt, std::string(),
                                            T_(line.key, line.english)));
}

// Finish signing in: this device's client alone, with the account's token.
void MainWindow::FinishInstantSignIn() {
  if (creatingInstant_) return;
  creatingInstant_ = true;
  ArmInstantSlowNotice();
  instantCreate_->set_sensitive(false);
  instantError_->set_text("");
  host_.RetryClientStep([this](AuthResult r) {
    PostToMain([this, r] {
      creatingInstant_ = false;
      if (!r.ok) {
        ShowInstantClientStepFailure(r);
        return;
      }
      instantClientStep_ = false;
      prefs::Set(kOnboardingPendingKey, true);  // an instant account is a new network
      StartTunnelUi("instant account");  // auth handler flips the view
    });
  });
}

void MainWindow::BuildHome() {
  // ---- the signed-in nav shell (windows NavigationView home) ---------------
  // Every destination registers as a page; the shell owns the nav, the status
  // strip and the mode-notice chrome.
  shell_ = Gtk::make_managed<HomeShell>();
  // The Windows-parity three-pane Home (docs/parity/connect-page.md).
  connectPage_ = Gtk::make_managed<ConnectPage>(host_);
  // on_connect_action, NOT on_toggle_connect: the press carries the action that
  // wrote the label the user actually clicked. Binding the void toggle here is
  // what left the window re-deriving the action from a stricter reading, and a
  // button reading "Disconnect" starting a tunnel.
  connectPage_->on_connect_action = [this](bool disconnect) { ToggleConnect(disconnect); };
  connectPage_->on_retry_connect = [this] { RetryConnect(); };
  connectPage_->on_open_locations = [this] { OpenLocationChooser(); };
  // the connect options' Advanced row -> the Advanced editor
  connectPage_->on_open_advanced = [this] { OpenAdvanced(); };
  // "Connected to N providers" -> the provider sheet. MainWindow owns it
  // because the GeoClue location override must keep following the window
  // while the sheet is closed.
  connectPage_->on_open_provider_locations = [this] { OpenProviderLocations(); };
  // the easter egg: five taps on the connected dot play the Pro celebration
  connectPage_->on_connected_icon_tap = [this] { LaunchProCelebration(); };
  // the out-of-balance held alert, and the connect action's upgrade: the
  // out-of-data route (Pro first for a free plan, data for a Pro plan; the
  // same guest fork as Account's upgrade), and the notification's
  // disconnect-only path
  connectPage_->on_open_upgrade = [this] { OpenOutOfDataUpsell(UpsellOpening::Tap); };
  // a paying account at its limit: ur.io's data packs, or a data code
  connectPage_->on_buy_data = [this] { OnBuyDataTapped(); };
  connectPage_->on_redeem_data_code = [this] { OpenRedeemDataCode(); };
  // the Pro ending notice: Renew turns a store's renewal back on where it is
  // managed (Account's plan), and buys a gift's, a grant's, a coin's or
  // Gamma's year again (the upgrade sheet, as the crypto year's Renew on
  // Account; parity P9); its close holds for the rest of the UTC day (P10)
  connectPage_->on_pro_ending_renew = [this] {
    if (proEndingRenewBuysAgain_) {
      OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_GET_PRO, "");
    } else if (shell_) {
      shell_->Navigate("account");
    }
  };
  connectPage_->on_pro_ending_dismiss = [this] {
    prefs::Set(plan_alerts::kProEndingClosedDayKey, plan_alerts::UtcDay(WallClockSeconds()));
    ObserveProEnding();
  };
  // the low-data notice: Get Pro is the out-of-data route's offer (D2, the
  // same issue and paywall entry, without its events; parity P1); its close
  // holds for the rest of the UTC day (P10)
  connectPage_->on_data_low_get_pro = [this] { OpenOutOfDataUpsell(UpsellOpening::LowData); };
  connectPage_->on_data_low_dismiss = [this] {
    prefs::Set(plan_alerts::kDataLowClosedDayKey, plan_alerts::UtcDay(WallClockSeconds()));
    ObserveDataLow();
  };
  // the device clock message (DeviceClock.hpp): a tap opens the desktop's date
  // and time settings, and the prominent form's close steps it down to the
  // banner while the clock is still wrong
  connectPage_->on_device_clock_open = [this] { OpenDateTimeSettings(); };
  connectPage_->on_device_clock_close = [this] {
    if (deviceClock_.Close()) PushDeviceClock();
  };
  // and the page shows what the window already holds
  PushDeviceClock();
  connectPage_->on_balance_disconnect = [this] { DisconnectFromBalanceNotice(); };
  connectPage_->on_open_data_info = [this] { OpenDataInfo(); };
  connectPage_->on_cancel_balance_recovery = [this] { ClearBalanceRecovery(); };
  // the client limit notice: Get Pro is every upgrade entry point's path (a
  // guest adds a sign-in first), and Retry dials again at once
  connectPage_->on_client_limit_upgrade = [this] {
    OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_FEATURE_GATE, URNET_PAYWALL_FEATURE_CLIENT_LIMIT);
  };
  connectPage_->on_client_limit_retry = [this] { host_.RetryClientLimit("the notice's Retry"); };
  // and on a Pro plan, the device list, where a removal frees a slot
  connectPage_->on_client_limit_manage_devices = [this] { ShowManageDevicesSheet(false, {}); };
  connectPage_->on_open_manage_devices = [this] { ShowManageDevicesSheet(false, {}); };
  // the Pro features notice under it: Get Pro is the same upgrade path (it
  // leaves the provide mode as it is), Manage devices the same list, and its
  // close the sdk's dismissal (ProFeaturesNotice.hpp)
  connectPage_->on_pro_features_upgrade = [this] {
    OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_FEATURE_GATE, URNET_PAYWALL_FEATURE_PROXY_PROTOCOL);
  };
  connectPage_->on_pro_features_manage_devices = [this] { ShowManageDevicesSheet(false, {}); };
  connectPage_->on_pro_features_dismiss = [this] { DismissProFeaturesNotice(); };
  // The strip's state and provider are the page's own render, as on Windows,
  // so the strip and the Connect page cannot disagree.
  connectPage_->on_status_rendered = [this](const Glib::ustring& text, const std::string& dot) {
    if (shell_) shell_->SetStatusState(text, dot);
  };
  connectPage_->on_location_rendered = [this](const Glib::ustring& text) {
    if (shell_) shell_->SetStatusProvider(text);
  };
  connectPage_->RepublishStatus();
  shell_->SetPage("connect", *connectPage_);
  auto placeholder = [this](const char* tag, const Glib::ustring& title) {
    auto* page = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    page->add_css_class("ur-pane");
    page->append(*kit::MakePaneEmptyLine(title));
    shell_->SetPage(tag, *page);
  };
  // a page that shows or changes the account: its card stands in for it until the
  // app has the account's sign-in
  const auto gate = [this](Gtk::Widget& page, std::function<void()> signOut = {}) {
    auto* made = Gtk::make_managed<AccountSignInGate>(
        page, [this] { OpenAccountSignIn(); }, std::move(signOut));
    accountGates_.push_back(made);
    return made;
  };
  networkPage_ = Gtk::make_managed<NetworkPage>(host_);
  shell_->SetPage("network", *networkPage_);
  earningsPage_ = Gtk::make_managed<EarningsPage>(host_);
  earningsPage_->on_report_name = [this](const std::string& name) {
    OpenName(sidecar::account::ReportNameRoute(urnet::SidecarNameReportPlaceLeaderboard, name));
  };
  earningsPage_->on_snackbar = [this](const Glib::ustring& message, bool error) {
    if (shell_) {
      shell_->snackbar().Show(message, error ? kit::Snackbar::Severity::Error
                                             : kit::Snackbar::Severity::Success);
    }
  };
  earningsPage_->sheet_open = [this] { return sheetOpen_; };
  earningsPage_->on_sheet_open_changed = [this](bool open) { sheetOpen_ = open; };
  // the provide mode is changed on the connect page (its provide row); the
  // earnings row is a shortcut there, and so is the idle line's Change. The
  // picker sits in Simple mode's collapsed "More options" group, so it is
  // opened too.
  earningsPage_->on_open_provide_settings = [this] {
    if (shell_) shell_->Navigate("connect");
    if (connectPage_) connectPage_->RevealProvideControls();
  };
  shell_->SetPage("earnings", *gate(*earningsPage_));
  accountPage_ = Gtk::make_managed<AccountPage>(host_, computeBar_);
  accountPage_->on_snackbar = [this](const Glib::ustring& message, bool error) {
    if (shell_) {
      shell_->snackbar().Show(message, error ? kit::Snackbar::Severity::Error
                                             : kit::Snackbar::Severity::Success);
    }
  };
  // A guest whose payment the server refuses reads "Create an account" on the
  // button: the conversion is all it asks for, so it does not continue to the
  // upgrade.
  accountPage_->on_open_upgrade = [this] {
    if (balance_.SignsInFirst()) {
      OpenGuestConversion();
    } else {
      OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_GET_PRO, "");
    }
  };
  // a guest that can pay still finds the account it can create
  accountPage_->on_create_account = [this] { OpenGuestConversion(); };
  accountPage_->before_sign_out = [this](std::function<void()> signOut) {
    AskBeforeSignOut(std::move(signOut));
  };
  // what someone with Pro can buy: a year only a coin pays, or a monthly card
  // plan's change to yearly (the plans are on_open_upgrade's)
  accountPage_->on_buy_with_crypto = [this] { OpenCryptoPayment(URNET_PAYWALL_ENTRY_POINT_GET_PRO); };
  accountPage_->on_change_to_yearly = [this] { OpenPlanChange(); };
  // a Pro network's plan label replays the Pro celebration
  accountPage_->on_plan_label_tap = [this] { LaunchProCelebration(); };
  // the plan value's Try again after a failed balance read: read it now
  accountPage_->on_retry_plan = [this] { balance_.FetchNow(); };
  // ...and the referral figures' Try again: the referral controller reads again
  accountPage_->on_retry_referral = [this] { balance_.RetryReferral(); };
  // the data-usage group's info button: the sheet reads the balance store
  accountPage_->on_open_data_info = [this] { OpenDataInfo(); };
  // The redeem sheet needs the balance store (it reads the balance once a code
  // is redeemed), which the page deliberately does not hold — so the window
  // opens it, and refreshes the page's redeemed-codes pane after a redeem.
  accountPage_->on_open_redeem = [this] {
    if (!redeemSheet_) {
      redeemSheet_ = std::make_unique<RedeemCodeSheet>(*this, host_, balance_);
      redeemSheet_->on_redeemed = [this] {
        if (accountPage_) accountPage_->LoadBalanceCodes();
      };
    }
    redeemSheet_->Open();
  };
  accountPage_->sheet_open = [this] { return sheetOpen_; };
  accountPage_->on_sheet_open_changed = [this](bool open) { sheetOpen_ = open; };
  // "Payment in progress": the saved crypto invoice, in the upgrade sheet
  accountPage_->on_open_crypto_invoice = [this] { OpenCryptoInvoice(); };
  // the payment failed notice's Pay with crypto: the sheet's crypto payment
  accountPage_->on_pay_with_crypto = [this] {
    OpenCryptoPayment(URNET_PAYWALL_ENTRY_POINT_PAYMENT_FAILED);
  };
  // the other-plan notice, closed: the sdk keeps it closed
  accountPage_->on_close_other_plan = [this] { balance_.CloseOtherPlanNotice(); };
  // "Payment in progress" on screen keeps the invoice's status current, as
  // the sheet's invoice does (apple's account row, android's entry)
  accountPage_->on_crypto_invoice_row_shown = [this](bool shown) {
    cryptoRowShown_ = shown;
    ApplyCryptoRowViewer();
  };
#if GTK_CHECK_VERSION(4, 12, 0)
  // minimized is backgrounded: the row's status stops with it
  cryptoRowSuspendedHandler_ = g_signal_connect(
      gobj(), "notify::suspended", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer data) {
        static_cast<MainWindow*>(data)->ApplyCryptoRowViewer();
      }),
      this);
#endif
  // the invoice's changes reach the row on the GTK loop, and a paid invoice no
  // sheet delivered is delivered once they all have
  cryptoInvoiceSubscription_ = host_.CryptoInvoice().Subscribe([this] {
    ApplyCryptoInvoiceRow();
    ScheduleCryptoPaidFollowUp();
    // the success that held the Pro celebration was closed
    PlayHeldProCelebration();
  });
  shell_->SetPage("account", *gate(*accountPage_, [this] { accountPage_->RequestSignOut(); }));
  // The "Refer and earn" page: a destination without a rail item, reached from
  // Account's Referrals row and left through its own "‹ Account".
  referralsPage_ = Gtk::make_managed<ReferralsPage>(host_, balance_);
  referralsPage_->on_snackbar = [this](const Glib::ustring& message, bool error) {
    if (shell_) {
      shell_->snackbar().Show(message, error ? kit::Snackbar::Severity::Error
                                             : kit::Snackbar::Severity::Success);
    }
  };
  referralsPage_->sheet_open = [this] { return sheetOpen_; };
  referralsPage_->on_sheet_open_changed = [this](bool open) { sheetOpen_ = open; };
  referralsPage_->on_back = [this] {
    if (shell_) shell_->Navigate("account");
  };
  accountPage_->on_open_referrals = [this] {
    if (shell_) shell_->Navigate("referrals");
  };
  shell_->SetPage("referrals", *referralsPage_);
  // Account -> Sessions: a destination without a rail item too, reached from
  // Account's Sessions row and left through its own "‹ Account".
  sessionsPage_ = Gtk::make_managed<SessionsPage>(host_);
  sessionsPage_->on_snackbar = [this](const Glib::ustring& message, bool error) {
    if (shell_) {
      shell_->snackbar().Show(message, error ? kit::Snackbar::Severity::Error
                                             : kit::Snackbar::Severity::Success);
    }
  };
  sessionsPage_->sheet_open = [this] { return sheetOpen_; };
  sessionsPage_->on_sheet_open_changed = [this](bool open) { sheetOpen_ = open; };
  sessionsPage_->on_back = [this] {
    if (shell_) shell_->Navigate("account");
  };
  sessionsPage_->before_own_sign_out = [this](std::function<void()> signOut) {
    AskBeforeSignOut(std::move(signOut));
  };
  // and where the sidecar is, this computer leaves its network with it: the app's own
  // sign-out then, which ends the session too
  sessionsPage_->on_sign_out_here = [this] {
    return AskToSignOut({true, [this] { host_.Logout(); }, {}});
  };
  accountPage_->on_sign_out = [this] {
    return AskToSignOut({false, [this] { host_.Logout(); }, {}});
  };
  accountPage_->on_open_sessions = [this] {
    if (shell_) shell_->Navigate("sessions");
  };
  shell_->SetPage("sessions", *gate(*sessionsPage_));
  // the window may already be presenting: the page's foreground starts there
  sessionsPage_->SetPresentationActive(windowVisible_);
  // Account -> API keys: a destination without a rail item too, reached from
  // Account's API keys row and left through its own "‹ Account".
  apiKeysPage_ = Gtk::make_managed<ApiKeysPage>(host_);
  apiKeysPage_->on_snackbar = [this](const Glib::ustring& message, bool error) {
    if (shell_) {
      shell_->snackbar().Show(message, error ? kit::Snackbar::Severity::Error
                                             : kit::Snackbar::Severity::Success);
    }
  };
  apiKeysPage_->sheet_open = [this] { return sheetOpen_; };
  apiKeysPage_->on_sheet_open_changed = [this](bool open) { sheetOpen_ = open; };
  apiKeysPage_->on_back = [this] {
    if (shell_) shell_->Navigate("account");
  };
  accountPage_->on_open_api_keys = [this] {
    if (shell_) shell_->Navigate("api_keys");
  };
  // Back up first, from the sign-out and account-deletion warnings
  accountPage_->on_back_up_bittensor_key = [this] { OpenEarningsKeyScreen(); };
  accountPage_->team_pages = [this] { return sections_ != nullptr; };
  accountPage_->sections_host = [this]() -> const sidecar::Host* { return sidecar_.get(); };
  accountPage_->on_open_team = [this](const std::string& networkId) {
    if (!sections_) return;
    const auto claims = host_.ParseByJwt();
    const bool here = claims && claims->NetworkId.value_or(std::string()) == networkId;
    sections_->Follow(sidecar::Section::Account,
                      {sidecar::Route{"account"},
                       here ? sidecar::Route{sidecar::account::kTeam}
                            : sidecar::Route{sidecar::account::kTeamNetworks, networkId}});
  };
  accountPage_->on_open_name = [this] {
    OpenName(sidecar::Route{sidecar::account::kName});
  };
  accountPage_->on_take_out = [this] {
    if (!sections_) return;
    sections_->Follow(sidecar::Section::Account,
                      {sidecar::Route{"account"}, sidecar::Route{sidecar::storage::kTakeout}});
  };
  accountPage_->on_open_domains = [this] {
    if (!sections_) return;
    // Back leads to the page it was opened from
    sections_->Follow(sidecar::Section::Account,
                      {sidecar::Route{"account"}, sidecar::Route{sidecar::account::kTeamDomains}});
  };
  shell_->SetPage("api_keys", *gate(*apiKeysPage_));
  supportPage_ = Gtk::make_managed<SupportPage>(host_);
  supportPage_->on_snackbar = [this](const Glib::ustring& message, bool error) {
    if (shell_) {
      shell_->snackbar().Show(message, error ? kit::Snackbar::Severity::Error
                                             : kit::Snackbar::Severity::Success);
    }
  };
  shell_->SetPage("support", *supportPage_);
  developerPage_ = Gtk::make_managed<DeveloperPage>(host_);
  shell_->SetPage("developer", *developerPage_);
  settingsPage_ = Gtk::make_managed<SettingsPage>(host_);
  settingsPage_->on_snackbar = [this](const Glib::ustring& message, bool error) {
    if (shell_) {
      shell_->snackbar().Show(message, error ? kit::Snackbar::Severity::Error
                                             : kit::Snackbar::Severity::Success);
    }
  };
  settingsPage_->on_require_service = [this] {
    return service_->Require(urnet::LinuxServiceNeedConnect);
  };
  settingsPage_->on_slow_internet_notify = [this](bool on) { SetSlowInternetNotify(on); };
  // "Trial reminder" changed (already saved): the sdk's plan for it, now
  settingsPage_->on_trial_reminder = [this](bool) { ApplyTrialReminder(); };
  // "Data and plan alerts" changed (already saved): off takes the
  // notifications away now; on posts the next one due
  settingsPage_->on_data_plan_alerts = [this](bool on) {
    if (on) {
      ObserveDataPlanAlerts();
    } else {
      WithdrawDataPlanNotifications();
    }
  };
  // Connection reminders: the sdk has the switch; the reminders are planned again
  settingsPage_->on_reminders_changed = [this](bool on) { reengage_.RemindersChanged(on); };
  // the blocked locations are the network's, on every device
  settingsPage_->with_account_sign_in = [this](std::function<void()> then) {
    WithAccountSignIn(std::move(then));
  };
  // Settings > Device: the account's device list
  settingsPage_->on_open_manage_devices = [this] { ShowManageDevicesSheet(false, {}); };
  settingsPage_->on_open_survey = [this] { shell_->Navigate("support"); };
  settingsPage_->on_open_sidecar_row = [this](const sidecar::Route& route) {
    if (!sections_) return;
    sections_->Follow(sidecar::Section::Account, {sidecar::Route{"settings"}, route});
  };
  // Settings > Connections: the hosted proxies row of an account that needs Pro
  settingsPage_->on_hosted_proxies_upgrade = [this] {
    OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_FEATURE_GATE, URNET_PAYWALL_FEATURE_PROXY_PROTOCOL);
  };
  settingsPage_->sheet_open = [this] { return sheetOpen_; };
  settingsPage_->on_sheet_open_changed = [this](bool open) { sheetOpen_ = open; };
  shell_->SetPage("settings", *settingsPage_);
  networkPage_->on_open_manage_devices = [this] { ShowManageDevicesSheet(false, {}); };
  networkPage_->on_open_blocked_locations = [this] {
    if (settingsPage_) settingsPage_->ShowBlockedLocationsSheet();
  };
  // the windows tag->load mapping: each destination loads on selection (and
  // again on auth change, through ApplyAuthState)
  shell_->on_clock_open = [this] { OpenDateTimeSettings(); };
  shell_->on_navigate = [this](const std::string& tag) {
    RefreshAccountSignIn();
    ShowClockLine();
    // A destination's load must never take the window down: the SDK surface
    // throws urnet::Error on a no-session read, and the preview harness runs
    // with no session by design.
    try {
    if (tag == "network" && networkPage_) {
      networkPage_->SetSelected(true);
      networkPage_->Load();
    } else if (networkPage_) {
      networkPage_->SetSelected(false);
    }
    if (tag == "support" && supportPage_) supportPage_->Load();
    if (tag == "earnings" && earningsPage_) earningsPage_->Load();
    if (tag == "account" && accountPage_) {
      accountPage_->Load();
      balance_.FetchNow();  // the plan pane is painted from the store's snapshot
      // ...and its referral figures from the referral controller's
      balance_.RefreshReferral();
      // the plan pane shows the trial: the sdk's tracker reads the details again
      balance_.RefreshSubscriptionState();
      // a crypto payment saved on this device shows as "Payment in progress"
      host_.CryptoInvoice().Resume();
    }
    // the page asks the store's referral controller for its figures itself
    if (tag == "referrals" && referralsPage_) referralsPage_->Load();
    if (tag == "sessions" && sessionsPage_) sessionsPage_->Load();
    if (tag == "api_keys" && apiKeysPage_) apiKeysPage_->Load();
    // Settings owns the account-subject sheets too, so it loads for both tags.
    if ((tag == "settings" || tag == "account") && settingsPage_) settingsPage_->Load();
    if (developerPage_) {
      // the developer poll runs only while selected AND presenting AND advanced
      developerPage_->SetSelected(tag == "developer");
      if (tag == "developer") developerPage_->Load();
    }
    } catch (const std::exception& e) {
      g_warning("destination '%s' load failed: %s", tag.c_str(), e.what());
    }
  };
  shell_->Navigate("connect");
  std::string serviceVersion = UR_APP_VERSION;
#ifdef UR_DEVELOPER_SHELL
  if (const char* version = g_getenv(kPreviewServiceVersion)) serviceVersion = version;
#endif
  service_ = std::make_unique<ServiceSetup>(
      *this, serviceVersion,
      ServiceSetup::Window{[this] { ShowUpdate(); },
                           [this] {
                             if (on_quit) on_quit();
                           },
                           [this] { PollDaemonHealth(); }});
  sidecar_ = std::make_unique<sidecar::Host>(host_);
  sidecar_->SetComputeBar(&computeBar_);
  computeBar_.open = [this](Gtk::Widget& bar) { OpenComputeBalance(bar); };
  computeFeed_ = std::make_unique<sidecar::ComputeBarFeed>(*sidecar_, computeBar_);
  clockWatch_ = std::make_unique<sidecar::ClockWatch>(*sidecar_, [this](int64_t ahead) {
    sidecarClockAhead_ = ahead;
    ShowClockLine();
  });
  clockWatch_->SetShown(windowVisible_);
  deletedNetwork_ = std::make_unique<sidecar::account::DeletedNetworkPane>(
      *sidecar_, [this] { ShowDeletedNetwork(); });
  deletedNetwork_->SetShown(windowVisible_);
  stack_.add(deletedNetwork_->page(), "deleted_network");
  leftData_ = std::make_unique<sidecar::account::LeftDataOffer>(*sidecar_);
  loginPanel_->append(leftData_->widget());
  ShowLeftData();
  // in the window's place while this computer is cleared of a network deleted here
  auto* erasing = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  erasing->set_halign(Gtk::Align::CENTER);
  erasing->set_valign(Gtk::Align::CENTER);
  auto* spinner = Gtk::make_managed<Gtk::Spinner>();
  spinner->set_halign(Gtk::Align::CENTER);
  spinner->set_valign(Gtk::Align::CENTER);
  spinner->start();
  erasing->append(*spinner);
  erasing->append(*Gtk::make_managed<Gtk::Label>(T_("deleted_network_erasing", "Erasing…")));
  stack_.add(*erasing, "erasing");
  sidecar_->SetAccountSteps({[this](std::function<void(bool added)> then) {
                               signInAdded_ = false;
                               signInThen_ = std::move(then);
                               OpenGuestConversion();
                             },
                             [this] { balance_.FetchNow(); },
                             [this](sidecar::Host::AccountSignInFor why,
                                    std::function<void(bool kept)> then) {
                               OpenAccountSignIn(why, std::move(then));
                             }});
  TellSidecarAccount();
  sidecar_->signal_state().connect([this] {
    ApplySections();
    ApplySidecarSettings();
  });
  // after what tells it: a sign-out takes away the page that is being drawn
  sidecar_->signal_sign_in().connect([this] { PostToMain([this] { ApplySignInSaid(); }); });
  // after what tells it, which may be a page of the shell
  sidecar_->signal_to_confirm().connect([this] { PostToMain([this] { ApplySidecarSettings(); }); });
  // a press on a screen that either of these takes away: after it
  sidecar_->SetWindow({[this] { PostToMain([this] { ShowManageDevicesSheet(false, {}); }); },
                       [this](const std::string& byJwt, std::function<void()> stayed,
                              std::function<std::vector<sidecar::Route>()> arrive) {
                         PostToMain([this, byJwt, stayed = std::move(stayed),
                                     arrive = std::move(arrive)] {
                           SwitchNetwork(byJwt, stayed, arrive);
                         });
                       },
                       [this] { return service_->Require(urnet::LinuxServiceNeedUnlock); },
                       [this] { return service_->MakeBanner(urnet::LinuxServiceNeedUnlock); },
                       [this](std::function<void(bool)> then) {
                         const auto claims = host_.ParseByJwt();
                         BittensorKeyNeedsBackup(
                             claims ? claims->NetworkId.value_or(std::string()) : std::string(),
                             std::move(then));
                       },
                       [this] { PostToMain([this] { OpenEarningsKeyScreen(); }); },
                       [this](const std::vector<std::string>& ids) {
                         accountPage_->SetDomainsRow(
                             std::find(ids.begin(), ids.end(), urnet::SidecarAccountRowDomains) !=
                             ids.end());
                       },
                       [this](const std::string& name) {
                         accountPage_->ShowNewName(name);
                         host_.RefreshJwt();
                       },
                       [this] {
                         // not within the press, whose page it may close
                         PostToMain([this] {
                           namePage_.reset();
                           if (shell_) shell_->Navigate("account");
                           accountPage_->EditName();
                         });
                       },
                       [this] {
                         // not within the press, whose sheet goes with it
                         PostToMain([this] {
                           if (!sections_) return;
                           const bool out = sidecar_->state().signedOutStorage;
                           sections_->Follow(
                               sidecar::Section::Account,
                               {sidecar::Route{"account"},
                                sidecar::Route{out ? sidecar::storage::kSignedOutStorage : "ST3"}});
                         });
                       }});
  // in the sections their list of Account has the same
  nameBanner_ = Gtk::make_managed<sidecar::account::NameBanner>(
      *sidecar_, [this] { OpenName(sidecar::Route{sidecar::account::kName}); });
  accountPage_->SetNameBanner(*nameBanner_);
  host_.SetNameReturnHandler([this](const std::string& url) {
    PostToMain([this, url] {
      sidecar::account::NameReturn::Held().Give(url);
      present();
      OpenName(sidecar::Route{sidecar::account::kName});
    });
  });
#ifdef UR_DEVELOPER_SHELL
  AddDeveloperShellSwitch();
#endif
  connectPage_->SetServiceBanner(*service_->MakeBanner(urnet::LinuxServiceNeedConnect));
  host_.SetServiceSessionHandler(
      [this](const SdkHost::ServiceSession& session) { service_->NoteSession(session); });
  // 5s: slow enough to cost nothing on a local socket, fast enough that a
  // protective teardown is not sat on. Once now, so the banner doesn't come late.
  PollDaemonHealth();
  Glib::signal_timeout().connect(sigc::mem_fun(*this, &MainWindow::PollDaemonHealth), 5000);

  // The in-app updater. Bind-then-replay, like Advanced Mode below: the
  // handler is bound before Start() so the launch check's outcome cannot be
  // missed, and the current snapshot is replayed so Settings renders the
  // install kind's notice state from the first paint. The checker publishes
  // on the GTK main loop already (PostToMain), so no marshalling here.
  updates_ = std::make_unique<UpdateChecker>();
  developerPage_->SetUpdateChecker(updates_.get());
  settingsPage_->SetUpdateChecker(updates_.get());
  updates_->SetHandler([this](const UpdateChecker::Snapshot& snap) {
    if (settingsPage_) settingsPage_->ApplyUpdate(snap);
    if (developerPage_) developerPage_->ApplyUpdateCheck(snap);
  });
  settingsPage_->ApplyUpdate(updates_->Current());
  updates_->Start();

  // Advanced Mode (D5): bind-then-replay — the handler is bound before the
  // stored value is replayed, so a restored-from-disk true cannot be lost.
  host_.SetAdvancedModeHandler([this](bool on) {
    PostToMain([this, on] {
      if (shell_) shell_->SetAdvancedMode(on);
      sidecar_->SetDeveloperRow(on);
      if (connectPage_) connectPage_->SetAdvancedMode(on);
      if (settingsPage_) settingsPage_->SetAdvancedMode(on);
      if (developerPage_) developerPage_->SetAdvancedMode(on);
    });
  });
  host_.RefreshAdvancedMode();

  // Appearance (owner 2026-12-07), bound then replayed as advanced mode is:
  // the theme host takes the value in force and the Settings row shows it.
  // The host calls on the main loop.
  host_.SetAppearanceHandler([this](theme::Appearance appearance) {
    theme::ApplyAppearance(appearance);
    // both of its controls show it: Settings' and the profile's toggle
    if (settingsPage_) settingsPage_->SetAppearance(appearance);
    if (accountPage_) accountPage_->SetAppearance(appearance);
  });
  host_.RefreshAppearance();

  // The window may be narrower than the layout of the moment (a tile, a restore,
  // larger text): the pages then fold to the width they are given, so the home
  // shell does not hold the window at its own minimum.
  GtkWidget* homeBin = adw_breakpoint_bin_new();
  gtk_widget_set_size_request(homeBin, window_geometry::kMinWidth, 300);
  adw_breakpoint_bin_set_child(ADW_BREAKPOINT_BIN(homeBin), GTK_WIDGET(shell_->gobj()));
  // the bin lets its child go under its own minimum only when it has a
  // breakpoint; the folding itself is the pages', so this one never applies
  adw_breakpoint_bin_add_breakpoint(
      ADW_BREAKPOINT_BIN(homeBin),
      adw_breakpoint_new(adw_breakpoint_condition_new_length(ADW_BREAKPOINT_CONDITION_MAX_WIDTH,
                                                             1, ADW_LENGTH_UNIT_PX)));
  stack_.add(*Glib::wrap(homeBin), "home");
  // a change of the desktop's text size folds the pages as another width does
  if (const auto settings = Gtk::Settings::get_default()) {
    textScaleConnection_ = settings->property_gtk_xft_dpi().signal_changed().connect([this] {
      if (pageWidthDip_ > 0) ApplyPageBreakpoint(pageWidthDip_);
    });
  }
}

// The sign-up / verify / password-reset pages (AuthViews.cpp) as stack
// children; each page reports back through callbacks and MainWindow routes.
void MainWindow::BuildAuthPages() {
  auto wrapInScroller = [](Gtk::Widget& page) {
    GtkWidget* clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 480);
    adw_clamp_set_tightening_threshold(ADW_CLAMP(clamp), 480);
    adw_clamp_set_child(ADW_CLAMP(clamp), GTK_WIDGET(page.gobj()));
    auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
    scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    scroller->set_child(*Glib::wrap(clamp));
    return scroller;
  };

  createPage_ = Gtk::make_managed<CreateNetworkPage>(host_);
  createPage_->on_success = [this] {
    // a network was just created: the onboarding flow follows the sign-in
    // (or the person's Team signed in for the account it was linked to)
    if (!host_.SignedInToTeam()) prefs::Set(kOnboardingPendingKey, true);
    StartTunnelUi("network created");  // auth handler flips the view
  };
  createPage_->on_verify = [this](std::string userAuth, VerifySendNotice notice) {
    NavigateVerify(userAuth);
    // a code that was not sent must not leave the page implying it was
    if (notice.kind != VerifySendNoticeKind::Sent) verifyPage_->ShowSendNotice(notice);
  };
  createPage_->on_back = [this] {
    stack_.set_visible_child(createPageFromHome_ ? "home" : "login");
  };
  // a sign-up past the sdk's window whose discovery found the email's
  // account: its password sign-in, saying the account may already exist
  // (linux audit LIN-4)
  createPage_->on_account_may_exist = [this](std::string userAuth) {
    loginUserAuth_ = userAuth;
    passwordUserAuth_.set_text(loginUserAuth_);
    password_.set_text("");
    passwordError_.set_text(
        T_(kCreateNetworkAccountMayExist.key, kCreateNetworkAccountMayExist.english));
    stack_.set_visible_child("password");
    password_.grab_focus();
  };
  createPage_->SetTeamParts(*MakeTeamPart(TeamSignInPart::Place::Over),
                            *MakeTeamPart(TeamSignInPart::Place::Under));
  stack_.add(*wrapInScroller(*createPage_), "create");

  verifyPage_ = Gtk::make_managed<VerifyPage>(host_);
  verifyPage_->on_success = [this] {
    // a verified sign-up is a new network, unless its Team signed in for it
    if (!accountSignInOpen_ && !host_.SignedInToTeam()) prefs::Set(kOnboardingPendingKey, true);
    StartTunnelUi("sign-up verified");  // auth handler flips the view
    // until the person closes it: their next password sign-in would fail
    // without a word otherwise
    if (verifyPage_->PasswordRetired() && shell_) {
      shell_->snackbar().Show(
          T_("sign_up_password_retired",
             "The password from the sign-up no longer works, because the code was entered on "
             "another network. Set a new one for your next sign-in."),
          kit::Snackbar::Severity::Warning);
    }
  };
  verifyPage_->on_back = [this] { stack_.set_visible_child("login"); };
  stack_.add(*wrapInScroller(*verifyPage_), "verify");

  resetPage_ = Gtk::make_managed<ResetPasswordPage>(host_);
  resetPage_->on_back = [this] {
    // back to the password step when a discovery routed there (Windows parity)
    stack_.set_visible_child(loginUserAuth_.empty() ? "login" : "password");
  };
  stack_.add(*wrapInScroller(*resetPage_), "reset");
}

void MainWindow::NavigateCreate(CreateNetworkPage::Mode mode, const std::string& userAuth,
                                bool fromHome, const std::string& networkName) {
  createPageFromHome_ = fromHome;
  createPage_->Configure(mode, userAuth, networkName);
  stack_.set_visible_child("create");
  // focus the first empty field, not the back chevron (windows EnterCreateStep)
  createPage_->FocusFirstField();
}

void MainWindow::NavigateVerify(const std::string& userAuth) {
  verifyPage_->Configure(userAuth);
  stack_.set_visible_child("verify");
}

// The email-first entry: discover the account for the user auth and route
// (Windows ApplyLoginRouting / mac LoginInitialViewModel.getStarted).
void MainWindow::OnGetStarted() {
  const std::string userAuth = TrimWhitespace(email_.get_text());
  const auto classification = urnet::classifyUserAuth(userAuth);
  if (discoveringLogin_ || !classification || !classification->can_continue) return;
  if (classification->continue_shows_phone_format) {
    // a phone number in a format the login does not send, such as
    // "(555) 123-4567": say how to write it instead of sending it
    SetLoginError(T_("user_auth_phone_format",
                     "Check the phone number format. Use the country code and digits only, "
                     "as in +15551234567."));
    return;
  }
  discoveringLogin_ = true;
  SetLoginBusy(true);
  loginError_.set_text("");
  // beside the person's own next step, which waits for nothing of it
  if (!accountSignInOpen_) host_.teamSignIn().Look(userAuth);
  host_.StartLogin(userAuth, [this](LoginRouting routing) {
    PostToMain([this, routing] {
      discoveringLogin_ = false;
      SetLoginBusy(false);
      switch (routing.route) {
        case LoginRoute::Login:
          StartTunnelUi("sign-in");  // auth handler flips the view
          break;
        case LoginRoute::Password:
          loginUserAuth_ = routing.userAuth;
          passwordUserAuth_.set_text(loginUserAuth_);
          password_.set_text("");
          passwordError_.set_text("");
          stack_.set_visible_child("password");
          password_.grab_focus();
          break;
        case LoginRoute::Create:
          if (accountSignInOpen_) {
            // nobody's yet, so not this device's account
            SetLoginError(T_(account_sign_in::kOtherAccount.key,
                             account_sign_in::kOtherAccount.english));
            break;
          }
          // a new user: continue into sign-up with the user auth prefilled
          NavigateCreate(CreateNetworkPage::Mode::Password, routing.userAuth,
                         /*fromHome=*/false);
          break;
        case LoginRoute::Verify:
          NavigateVerify(routing.userAuth);
          break;
        case LoginRoute::IncorrectAuth:
          // the account exists under another sign-in method
          loginError_.set_text(
              Format(T_("login_error_auth_allowed", "Please login with one of: {}."),
                     routing.authAllowed));
          break;
        case LoginRoute::Error: {
          if (bridge::IsSuperseded(routing.error)) break;
          // too many tries (the api's attempt limit, a 429) and no answer by
          // the sdk's sign-in kind of the call's error, else this step's line
          const ApiLine kindLine = SignInFailureKindLine(routing.signInFailureKind);
          loginError_.set_text(SignInFailureText(
              routing.sessionLimit, routing.clientLimitPrompt, routing.refusalText,
              kindLine.key[0] != '\0' ? T_(kindLine.key, kindLine.english)
                                      : T_("there_was_an_error_logging_in", "There was an error logging in")));
          break;
        }
      }
    });
  });
}

// The password step's sign-in, against the discovered loginUserAuth_.
void MainWindow::OnSignIn() {
  const std::string password(password_.get_text());
  if (signingIn_ || loginUserAuth_.empty() || password.empty()) return;
  signingIn_ = true;
  if (signInBtn_) signInBtn_->set_sensitive(false);
  passwordError_.set_text("");
  host_.LoginWithPassword(loginUserAuth_, password, [this](AuthResult r) {
    PostToMain([this, r] {
      signingIn_ = false;
      if (signInBtn_) signInBtn_->set_sensitive(true);
      if (r.verification_required) {
        // the login asked for a fresh numeric code; route into the verify
        // page and say whether it was sent (windows raises the same
        // informational)
        NavigateVerify(loginUserAuth_);
        if (verifyPage_) verifyPage_->ShowSendNotice(r.sendNotice);
      } else if (!r.ok) {
        passwordError_.set_text(SignInFailureText(r, T_("sign_in_failed", "Sign in failed")));
      } else {
        StartTunnelUi("password sign-in");  // auth handler flips the view
      }
    });
  });
}

void MainWindow::OpenGuestConversion(const std::string& codeUserAuth) {
  if (!guestConversionSheet_) {
    guestConversionSheet_ = std::make_unique<GuestConversionSheet>(*this, host_, balance_);
    guestConversionSheet_->on_done = [this] {
      guestUpgrade_.ConversionDone();
      signInAdded_ = true;
      if (shell_) {
        shell_->snackbar().Show(
            T_("sign_in_method_added_successfully", "Sign-in method added successfully"),
            kit::Snackbar::Severity::Success);
      }
    };
    // closed, done or not (on_done runs first): a purchase that sent the guest
    // here continues once the guest clears, here or on the balance change
    guestConversionSheet_->signal_hide().connect([this] {
      guestUpgrade_.ConversionClosed();
      guestUpgrade_.Poll(balance_.IsGuest());
      if (const auto then = std::exchange(signInThen_, {})) then(signInAdded_);
    });
  }
  guestConversionSheet_->Open(codeUserAuth);
}

// ---- a guest that has paid adds a sign-in (owner, 2026-12-22) ------------------

bool MainWindow::WindowIsCovered() {
  if (sheetOpen_ || proFlightClock_.Active()) return true;
  GListModel* toplevels = gtk_window_get_toplevels();
  bool covered = false;
  for (guint i = 0; !covered && i < g_list_model_get_n_items(toplevels); ++i) {
    auto* window = static_cast<GtkWindow*>(g_list_model_get_item(toplevels, i));
    if (!window) continue;
    covered = window != GTK_WINDOW(gobj()) && gtk_window_get_modal(window) &&
              gtk_widget_get_visible(GTK_WIDGET(window));
    g_object_unref(window);
  }
  return covered;
}

void MainWindow::OfferGuestSignIn() {
  guestSignInRetry_.disconnect();
  if (guestSignInDialog_ || !balance_.AsksGuestSignIn() || !host_.IsLoggedIn()) return;
  // out of sight: the read as the window shows again asks
  if (!windowVisible_) return;
  if (WindowIsCovered()) {
    // the payment's own success page included: again in a moment
    guestSignInRetry_ = Glib::signal_timeout().connect(
        [this]() -> bool {
          OfferGuestSignIn();
          return false;  // once
        },
        1000);
    return;
  }
  ShowGuestSignIn();
}

void MainWindow::ShowGuestSignIn() {
  GtkWidget* dialog = adw_message_dialog_new(
      GTK_WINDOW(gobj()),
      T_(subscription_state::kGuestSignInTitle.key, subscription_state::kGuestSignInTitle.english),
      T_(subscription_state::kGuestSignInBody.key, subscription_state::kGuestSignInBody.english));
  guestSignInDialog_ = dialog;
  g_object_add_weak_pointer(G_OBJECT(dialog), reinterpret_cast<gpointer*>(&guestSignInDialog_));
  adw_message_dialog_add_responses(
      ADW_MESSAGE_DIALOG(dialog), "close",
      T_(subscription_state::kGuestSignInPutOff.key, subscription_state::kGuestSignInPutOff.english),
      "add",
      T_(subscription_state::kGuestSignInTitle.key, subscription_state::kGuestSignInTitle.english),
      nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "add",
                                             ADW_RESPONSE_SUGGESTED);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "add");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "close");
  g_signal_connect(dialog, "response",
                   G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
                     auto* window = static_cast<MainWindow*>(data);
                     // asked for this start, whichever way it closed: the next
                     // start asks again until there is a sign-in
                     window->balance_.PutOffGuestSignIn();
                     if (g_strcmp0(response, "add") == 0) window->OpenGuestSignIn();
                   }),
                   this);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

void MainWindow::AskBeforeSignOut(std::function<void()> signOut) {
  if (!balance_.AsksBeforeSignOut()) {
    signOut();
    return;
  }
  if (guestSignOutDialog_) {
    gtk_window_present(GTK_WINDOW(guestSignOutDialog_));
    return;
  }
  GtkWidget* dialog = adw_message_dialog_new(
      GTK_WINDOW(gobj()),
      T_(subscription_state::kGuestSignOutTitle.key, subscription_state::kGuestSignOutTitle.english),
      T_(subscription_state::kGuestSignOutBody.key, subscription_state::kGuestSignOutBody.english));
  guestSignOutDialog_ = dialog;
  g_object_add_weak_pointer(G_OBJECT(dialog), reinterpret_cast<gpointer*>(&guestSignOutDialog_));
  adw_message_dialog_add_responses(
      ADW_MESSAGE_DIALOG(dialog), "cancel", T_("cancel", "Cancel"), "add",
      T_(subscription_state::kGuestSignInTitle.key, subscription_state::kGuestSignInTitle.english),
      "sign-out",
      T_(subscription_state::kGuestSignOutAnyway.key, subscription_state::kGuestSignOutAnyway.english),
      nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "add",
                                             ADW_RESPONSE_SUGGESTED);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "sign-out",
                                             ADW_RESPONSE_DESTRUCTIVE);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "add");
  // Escape, or closed any other way: still signed in
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "cancel");
  struct Ctx {
    MainWindow* window;
    std::shared_ptr<uint64_t> session;
    uint64_t seen;
    std::function<void()> signOut;
  };
  g_signal_connect_data(
      dialog, "response",
      G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
        auto* ctx = static_cast<Ctx*>(data);
        if (*ctx->session != ctx->seen) return;  // signed out since
        if (g_strcmp0(response, "add") == 0) {
          ctx->window->OpenGuestSignIn();
        } else if (g_strcmp0(response, "sign-out") == 0) {
          ctx->signOut();
        }
      }),
      new Ctx{this, guestSignInSession_, *guestSignInSession_, std::move(signOut)},
      +[](gpointer data, GClosure*) { delete static_cast<Ctx*>(data); }, G_CONNECT_DEFAULT);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

void MainWindow::OpenGuestSignIn() {
  // still a guest: nothing was added yet
  if (balance_.IsGuest()) {
    OpenGuestConversion();
    return;
  }
  // a sign-in was added and its code never entered: the sheet opens on the code
  auto session = guestSignInSession_;
  const uint64_t seen = *session;
  host_.api().getNetworkUser([this, session, seen](std::optional<urnet::GetNetworkUserResult> result,
                                                   std::optional<std::string> err) {
    // a read that failed names no address: the sheet asks for one
    std::optional<urnet::NetworkUser> user;
    if (!err && result && !result->error) user = result->network_user;
    PostToMain([this, session, seen, user = std::move(user)] {
      if (*session != seen) return;  // signed out since
      OpenGuestConversion(balance_.GuestSignInCodeUserAuth(user));
    });
  });
}

void MainWindow::TellSidecarAccount() {
  if (!sidecar_) return;
  sidecar_->SetGuest(balance_.HasFetched() ? std::optional<bool>(balance_.IsGuest())
                                           : std::nullopt);
}

void MainWindow::DivertGuestToConversion(std::function<void()> checkout) {
  guestUpgrade_.Divert(std::move(checkout));
  OpenGuestConversion();
}

// The server refused the onboarding checkout for a guest network the balance
// had not reported yet: the conversion, then the upgrade once it is done.
void MainWindow::OnOnboardingGuestSignInRequired() {
  DivertGuestToConversion([this] { OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_OTHER, ""); });
}

// android presents AuthCodeLoginSheet — a modal with its own field — instead
// of an inline box on the login screen; the desktop equivalent is a dialog.
void MainWindow::OnUseCode() {
  loginError_.set_text("");
  GtkWidget* dialog = adw_message_dialog_new(
      GTK_WINDOW(gobj()), T_("auth_code_login_sheet_header", "Auth code login"), nullptr);
  auto* field = Gtk::make_managed<Gtk::Entry>();
  field->add_css_class("ur-input");
  field->set_placeholder_text(T_("auth_code", "Auth code"));
  adw_message_dialog_set_extra_child(ADW_MESSAGE_DIALOG(dialog), GTK_WIDGET(field->gobj()));
  adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "cancel",
                                   T_("cancel", "Cancel"), "login",
                                   T_("auth_code_login_button_text", "Log in with Auth Code"),
                                   nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "login",
                                             ADW_RESPONSE_SUGGESTED);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "login");
  // Enter in the field submits (the default response does not fire from an
  // extra child's activate on its own).
  field->signal_activate().connect([dialog] {
    adw_message_dialog_response(ADW_MESSAGE_DIALOG(dialog), "login");
  });
  struct Ctx {
    MainWindow* self;
    Gtk::Entry* field;
  };
  g_signal_connect_data(
      dialog, "response",
      G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
        auto* ctx = static_cast<Ctx*>(data);
        if (g_strcmp0(response, "login") != 0) return;
        const std::string code = TrimWhitespace(ctx->field->get_text());
        if (code.empty()) return;
        MainWindow* self = ctx->self;
        self->SetLoginBusy(true);
        self->host_.LoginWithCode(code, [self](AuthResult r) {
          PostToMain([self, r] {
            self->SetLoginBusy(false);
            if (!r.ok && api_error::Unconfirmed(r.apiErrorKind)) {
              // a sign-in whose outcome is unknown may have used a single-use
              // code: a new code, not the same one again (linux audit LIN-12)
              self->loginError_.set_text(SignInFailureText(
                  r, T_(kCodeSignInUnconfirmedLine.key, kCodeSignInUnconfirmedLine.english)));
            } else if (!r.ok) {
              self->loginError_.set_text(
                  SignInFailureText(r, T_("code_sign_in_failed", "Code sign in failed")));
            } else {
              self->StartTunnelUi("code sign-in");
            }
          });
        });
      }),
      new Ctx{this, field},
      +[](gpointer data, GClosure*) { delete static_cast<Ctx*>(data); }, G_CONNECT_DEFAULT);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

// ONE Solana button, as android has: the browser bridge needs the provider
// baked into the deeplink it opens, so ask here — the desktop analogue of
// android's Mobile Wallet Adapter picker.
void MainWindow::OnSolanaChooser() {
  loginError_.set_text("");
  GtkWidget* dialog = adw_message_dialog_new(GTK_WINDOW(gobj()),
                                             T_("solana_sign_in", "Sign in with Solana"),
                                             nullptr);
  // wallet names are product names: never translated (the store marks them so)
  adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "cancel",
                                   T_("cancel", "Cancel"), "phantom", "Phantom", "solflare",
                                   "Solflare", nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "phantom",
                                             ADW_RESPONSE_SUGGESTED);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "phantom");
  g_signal_connect(dialog, "response",
                   G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
                     auto* self = static_cast<MainWindow*>(data);
                     if (g_strcmp0(response, "phantom") == 0) {
                       self->OnSolana(WalletConnect::Provider::Phantom);
                     } else if (g_strcmp0(response, "solflare") == 0) {
                       self->OnSolana(WalletConnect::Provider::Solflare);
                     }
                   }),
                   this);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

void MainWindow::OnSolana(WalletConnect::Provider provider) {
  SetLoginNotice(T_("opening_wallet_in_browser", "Opening your wallet in the browser…"));
  SetLoginBusy(true);
  browserSignIn_.Begin();
  host_.SignInWithSolana(provider, [this](AuthResult r) { OnWalletAuth(r); });
}

// Google / Apple / Microsoft / X (the single sign-on stack): the browser
// carries the provider's own sign-in; the api's callback returns the identity
// token on urnetwork://oauth/<provider> and it lands in OnWalletAuth like the
// wallet flows.
void MainWindow::OnSso(const std::string& provider) {
  loginError_.set_text("");
  SetLoginBusy(true);
  browserSignIn_.Begin();
  host_.SignInWithSso(provider, [this](AuthResult r) { OnWalletAuth(r); });
}

TeamSignInPart* MainWindow::MakeTeamPart(TeamSignInPart::Place place) {
  auto* part = Gtk::make_managed<TeamSignInPart>(place);
  part->onOpen = [this] {
    loginError_.set_text("");
    host_.teamSignIn().Open();
  };
  part->onCancel = [this] { host_.teamSignIn().Cancel(); };
  teamParts_.push_back(part);
  return part;
}

void MainWindow::ShowTeamSignIn() {
  team_sign_in::TeamSignIn& team = host_.teamSignIn();
  const bool here = !host_.IsLoggedIn() && !accountSignInOpen_;
  const std::string before = teamState_;
  teamState_ = team.shown() ? team.shown()->stateId : std::string();
  for (TeamSignInPart* part : teamParts_)
    part->Show(here ? team.shown() : std::optional<team_sign_in::Shown>());
  if (here) {
    // the person's own account is asked for now, in whichever way they have
    if (teamState_ == team_sign_in::kLink && before != teamState_ &&
        before != team_sign_in::kLinking) {
      stack_.set_visible_child("login");
      present();
    }
    if (const std::string url = team.TakeUrl();
        !url.empty() && !ext_launch::OpenSignInPage(url)) {
      team.Cancel();
      SetLoginError(T_("there_was_an_error_logging_in", "There was an error logging in"));
    }
    if (const std::string byJwt = team.TakeByJwt(); !byJwt.empty()) {
      // given once: another try starts with the address again
      team.Close();
      stack_.set_visible_child("login");
      present();
      FinishSignIn(
          [this, byJwt](std::function<void(AuthResult)> done) {
            host_.SignInWith(byJwt, std::move(done));
          },
          {});
    }
  }
  ShowTeamNotice();
}

void MainWindow::ShowTeamNotice() {
  team_sign_in::TeamSignIn& team = host_.teamSignIn();
  if (!team.HasNotice()) {
    if (teamNotice_) gtk_window_destroy(GTK_WINDOW(teamNotice_));
    return;
  }
  if (teamNotice_) return;
  const team_sign_in::Shown& now = *team.shown();
  const bool waits = now.stateId == team_sign_in::kPending;
  const std::string title =
      waits ? std::string(Format(T_("team_sso_waiting_title", "Waiting for an admin of {}"),
                                 sidecar::InSentence(SanitizeExternalDisplayText(now.networkName))))
            : std::string(T_("team_sso_continue", "Continue with your Team’s sign-in"));
  std::string body = waits ? std::string(T_("team_sso_waiting_text",
                                            "An admin has to let you in. Then sign in through "
                                            "your Team again."))
                           : team_sign_in::ErrorWords(now.errorId);
  if (body.empty()) body = T_("there_was_an_error_logging_in", "There was an error logging in");
  present();
  GtkWidget* dialog = adw_message_dialog_new(GTK_WINDOW(gobj()), title.c_str(), body.c_str());
  teamNotice_ = dialog;
  g_object_add_weak_pointer(G_OBJECT(dialog), reinterpret_cast<gpointer*>(&teamNotice_));
  adw_message_dialog_add_response(ADW_MESSAGE_DIALOG(dialog), "close", T_("close", "Close"));
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "close");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "close");
  g_signal_connect(dialog, "response",
                   G_CALLBACK(+[](AdwMessageDialog*, const char*, gpointer data) {
                     // after the dialog, which this may end
                     auto* self = static_cast<MainWindow*>(data);
                     PostToMain([host = &self->host_] { host->teamSignIn().CloseNotice(); });
                   }),
                   this);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

void MainWindow::OpenTeamRepair(urnet::TeamRepairViewController repair) {
  if (!sidecar_) return;
  teamRepair_ = std::make_unique<sidecar::account::TeamRepairWindow>(
      *this, sidecar_->loops(), std::move(repair), [this] {
        PostToMain([this] { teamRepair_.reset(); });
      });
  present();
  teamRepair_->present();
}

// The Bittensor tile asks which wallet first, and every wallet signs on the
// ur.io bridge in the browser: Talisman and TAO.com through their extensions,
// WalletConnect with a QR for Nova, Nightly and other WalletConnect wallets.
// BittensorWalletFlow.hpp.
void MainWindow::OnBittensor() {
  loginError_.set_text("");
  GtkWidget* dialog = NewBittensorWalletChooser(GTK_WINDOW(gobj()));
  g_signal_connect(dialog, "response",
                   G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
                     auto* self = static_cast<MainWindow*>(data);
                     const std::string_view walletId =
                         bittensor::ChosenWallet(response ? response : "");
                     if (!walletId.empty()) self->OnBittensorWallet(std::string(walletId));
                   }),
                   this);
  gtk_window_present(GTK_WINDOW(dialog));
}

void MainWindow::OnBittensorWallet(const std::string& walletId) {
  const bittensor::ContinueText text = bittensor::ContinueTextFor(walletId);
  const std::string key(text.key);
  const std::string english(text.english);
  const char* localized = g_dpgettext2(GETTEXT_PACKAGE, key.c_str(), english.c_str());
  SetLoginNotice(text.takesWalletName
                     ? Format(localized, urnet::bittensorWalletDisplayName(walletId))
                     : std::string(localized));
  SetLoginBusy(true);
  browserSignIn_.Begin();
  host_.SignInWithBittensor(walletId, [this](AuthResult r) { OnWalletAuth(r); });
}

// Shared tail of both wallet sign-ins (the SDK callback thread lands here).
void MainWindow::OnWalletAuth(const AuthResult& result) {
  PostToMain([this, result] {
    browserSignIn_.Settle();
    SetLoginBusy(false);
    if (accountSignInOpen_ && (result.wallet_needs_network || result.sso_needs_network)) {
      // it has no network, so it isn't this device's account
      SetLoginError(T_(account_sign_in::kOtherAccount.key,
                       account_sign_in::kOtherAccount.english));
    } else if (result.wallet_needs_network) {
      // wallet authenticated but has no network: the host kept the signed
      // wallet_auth; finish sign-up on the create page (name + terms)
      loginError_.set_text("");
      NavigateCreate(CreateNetworkPage::Mode::Wallet, "", /*fromHome=*/false);
    } else if (result.sso_needs_network) {
      // an sso identity with no network: the host kept the identity token; the
      // name field starts with the server's suggestion (an X sign-in's handle)
      loginError_.set_text("");
      NavigateCreate(CreateNetworkPage::Mode::Sso, "", /*fromHome=*/false, result.networkName);
    } else if (result.browserFailure != sso::BrowserFailure::None) {
      // the sdk's attempt refused the Microsoft or X return: the server's own
      // words when it sent some (sdk BrowserSignInRefusalText), else this
      // app's; a cancel on the provider's page says nothing
      const std::optional<sso::FailureText> text =
          sso::BrowserFailureTextFor(result.browserProvider, result.browserFailure);
      const std::string line = sso::RefusalLine(
          result.refusalText,
          text ? std::string(g_dpgettext2(GETTEXT_PACKAGE, text->key, text->english))
               : std::string());
      if (line.empty()) {
        loginError_.set_text("");
      } else {
        SetLoginError(line);
      }
    } else if (!result.ok && !result.authAllowed.empty()) {
      // the account exists under other sign-in methods
      SetLoginError(Format(T_("login_error_auth_allowed", "Please login with one of: {}."),
                           result.authAllowed));
    } else if (!result.ok && result.sso) {
      // a refused sso sign-in: the server's own words (sdk SignInRefusalText),
      // and this screen's line only when it sent none
      SetLoginError(SignInFailureText(
          result.sessionLimit, result.clientLimitPrompt, result.refusalText,
          T_("there_was_an_error_logging_in", "There was an error logging in")));
    } else if (!result.ok) {
      SetLoginError(SignInFailureText(result, T_("wallet_sign_in_failed", "Wallet sign-in failed")));
    } else {
      loginError_.set_text("");
      StartTunnelUi("wallet or sso sign-in");  // auth handler flips the view
    }
  });
}

// The post-sign-up onboarding: shown once, only after a network was created
// on this machine (never for an existing account signing in).
void MainWindow::NoteConnected() {
  // connect.first: once per network. The network id keys the memory, so a
  // second account on the same machine gets its own first connect.
  auto byJwt = host_.ParseByJwt();
  const std::string networkId = byJwt && byJwt->NetworkId ? *byJwt->NetworkId : byJwt ? byJwt->NetworkName : "";
  if (networkId.empty()) return;
  const std::string key = "connect_first_" + networkId;
  if (prefs::Get<bool>(key.c_str(), false)) return;
  prefs::Set(key.c_str(), true);
  host_.events().ConnectFirst();
}

void MainWindow::HandleOnboardingLink(const std::string& url) {
  if (!host_.IsLoggedIn() || !shell_) return;
  present();
  std::map<std::string, std::string> query;
  if (const size_t q = url.find('?'); q != std::string::npos) {
    size_t i = q + 1;
    while (i < url.size()) {
      const size_t amp = url.find('&', i);
      const std::string pair = url.substr(i, amp == std::string::npos ? std::string::npos : amp - i);
      if (const size_t eq = pair.find('='); eq != std::string::npos) {
        char* dec = g_uri_unescape_string(pair.substr(eq + 1).c_str(), nullptr);
        query[pair.substr(0, eq)] = dec ? std::string(dec) : pair.substr(eq + 1);
        if (dec) g_free(dec);
      }
      if (amp == std::string::npos) break;
      i = amp + 1;
    }
  }
  switch (ParseOnboardingLink(url)) {
    case OnboardingLink::Connect:
      shell_->Navigate("connect");
      break;
    case OnboardingLink::Widgets:
      // no widgets on the desktop: the Account page is the closest destination
      shell_->Navigate("account");
      break;
    case OnboardingLink::Offer:
      if (balance_.OfferActive()) {
        EnsureOnboarding();
        onboarding_->OpenOffer();
      } else {
        OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_EMAIL_LINK, "");
      }
      break;
    case OnboardingLink::Feedback: {
      shell_->Navigate("support");
      int rating = 0;
      if (auto r = query.find("r"); r != query.end()) rating = std::atoi(r->second.c_str());
      const std::string why = query.count("why") ? query["why"] : "";
      std::string token = query.count("token") ? query["token"] : "";
      if (token.empty() && query.count("t")) token = query["t"];
      if (supportPage_) supportPage_->PrefillFromCampaign(token, rating, why);
      break;
    }
    case OnboardingLink::None:
      break;
  }
}

void MainWindow::HandleTop200Link(const std::string& url) {
  // signed out: dropped, nothing is kept for later
  if (!host_.IsLoggedIn() || !shell_ || !earningsPage_) return;
  const top200::SignLink link = top200::ParseSignLink(url);
  if (!link.matched) return;
  present();
  shell_->Navigate("earnings");
  earningsPage_->OpenTop200SignSheet(link.binding, /*fromLink=*/true);
}

void MainWindow::OpenEarningsKeyScreen() {
  // signed out: dropped, nothing is kept for later
  if (!host_.IsLoggedIn() || !shell_ || !earningsPage_) return;
  present();
  // Earnings reads its key's flow on the way in; the screen opens once it has it
  shell_->Navigate("earnings");
  earningsPage_->OpenBittensorKeyScreen();
}

void MainWindow::OpenTop200Claim() {
  // signed out: dropped, nothing is kept for later
  if (!host_.IsLoggedIn() || !shell_ || !earningsPage_) return;
  present();
  shell_->Navigate("earnings");
  earningsPage_->OpenTop200Screen();
}

void MainWindow::EnsureOnboarding() {
  if (onboarding_) return;
  onboarding_ = std::make_unique<OnboardingWindow>(*this, host_, balance_, computeBar_);
  onboarding_->on_guest_sign_in_required = [this] { OnOnboardingGuestSignInRequired(); };
  const auto keep = [](const OnboardingPending& now) {
    prefs::SetAll({{kOnboardingPendingKey, now.pending}, {kOnboardingClosedOnceKey, now.closedOnce}});
  };
  onboarding_->on_finished = [keep] { keep({}); };
  onboarding_->on_closed = [this, keep] {
    onboardingClosed_ = true;
    keep(OnboardingAfterClose({prefs::Get<bool>(kOnboardingPendingKey, false),
                               prefs::Get<bool>(kOnboardingClosedOnceKey, false)}));
  };
}

void MainWindow::OpenOnboardingIfPending() {
  if (!prefs::Get<bool>(kOnboardingPendingKey, false)) return;
  Glib::signal_timeout().connect_once([this] {
    if (!prefs::Get<bool>(kOnboardingPendingKey, false)) return;
    // A repeated logged-in transition (the session reconnecting, a second auth
    // event) must not restart a flow that is already on screen: Open() resets
    // it to page 1. The persisted pending pref is the gate: cleared at the
    // flow's end (Get connected, Skip), kept once when it is closed before
    // that, which brings it back at the next start and not before.
    if (onboardingClosed_ || (onboarding_ && onboarding_->get_visible())) return;
    EnsureOnboarding();
    onboarding_->Open();
  }, 600);
}

// What the sdk's host says of the sign-in itself: the account asks for its own again, a network
// that was deleted here goes from this computer, or the sign-in is over. A sign-out by the
// server, a deletion and a leaving all come here, and by the host's word alone.
void MainWindow::ApplySignInSaid() {
  const sidecar::Host::SignIn said = sidecar_->signInSaid();
  if (std::exchange(accountSignInNeeded_, said.needsAccount) != said.needsAccount) {
    // the sdk took the account's credential out of the stored sign-in, or a new one is there
    host_.ReadStoredSignInAgain([this] { PostToMain([this] { RefreshAccountSignIn(); }); });
  }
  if (std::exchange(accountNotice_, said.accountNotice) != said.accountNotice && shell_) {
    if (said.accountNotice.empty()) {
      shell_->snackbar().Hide();
    } else {
      std::string words = T_("sessions_sign_in_required", "Sign in again to manage sessions.");
      if (said.accountNotice == urnet::SidecarAccountNoticeRemote)
        words = std::string(T_("sessions_signed_out_remotely",
                               "This session was signed out from another device.")) +
                " " + words;
      // until the person closes it: the sdk keeps it across restarts until then, or the next
      // sign-in or sign-out
      shell_->snackbar().Show(words, kit::Snackbar::Severity::Warning, std::nullopt,
                              [this] {
                                accountNotice_.clear();
                                sidecar_->DismissAccountNotice();
                              });
    }
  }
  if (!said.deletedNetworkId.empty() && deletedNetworkId_ != said.deletedNetworkId) {
    // its one-tap key goes from this computer, with its notes and its reminder: the account it
    // paid is gone
    BittensorKeyForgetNetwork(said.deletedNetworkId, nullptr);
  }
  deletedNetworkId_ = said.deletedNetworkId;
  if (signedIn_ && said.erasing != (stack_.get_visible_child_name() == "erasing")) {
    if (said.erasing && accountPage_) accountPage_->CloseDeletion();
    stack_.set_visible_child(said.erasing ? "erasing" : "home");
  }
  if (said.signOut != 0 && std::exchange(signOutAsked_, said.signOut) != said.signOut) {
    g_message("auth: this sign-in is over (%s); signing out", said.signOutNotice.c_str());
    host_.Logout();
  }
  ShowSignOutNotice();
}

// Why the sign-in page shows, or what stayed here of a network deleted here: said once.
void MainWindow::ShowSignOutNotice() {
  if (signedIn_ || !sidecar_) return;
  const sidecar::Host::SignIn& said = sidecar_->signInSaid();
  const std::string& id = said.signOutNotice;
  if (id.empty()) return;
  Glib::ustring words;
  if (id == urnet::SidecarSignOutNoticeRemote)
    words = T_("sessions_signed_out_remotely", "This session was signed out from another device.");
  else if (id == urnet::SidecarSignOutNoticeDeleted)
    words = T_("deleted_network_either", "Your account or team was deleted");
  else if (id == urnet::SidecarSignOutNoticeEraseFailed)
    words = T_("deleted_network_failed",
               "Something couldn’t be erased. You can’t open it any more.");
  else if (id == urnet::SidecarSignOutNoticeEraseWaits)
    words = T_("deleted_network_waits",
               "Something couldn’t be erased yet. It goes the next time URnetwork starts.");
  else if (id == urnet::SidecarSignOutNoticeLeftTeam)
    words = Format(T_("team_left", "You left {}."), SanitizeExternalDisplayText(said.signOutName));
  sidecar_->SignOutNoticeSeen();
  // the page of the deleted network says what these say, and more
  if (id != urnet::SidecarSignOutNoticeRemote && id != urnet::SidecarSignOutNoticeLeftTeam &&
      deletedNetwork_ && deletedNetwork_->shows())
    return;
  signOutNotice_ = words;
  SetLoginNotice(words);
}

// What earlier sign-ins left here is looked for while the sign-in page shows.
void MainWindow::ShowLeftData() {
  if (leftData_)
    leftData_->SetShown(windowVisible_ && !signedIn_ && stack_.get_visible_child_name() == "login");
}

void MainWindow::ShowDeletedNetwork() {
  const bool shows = deletedNetwork_ && deletedNetwork_->shows();
  const Glib::ustring page = stack_.get_visible_child_name();
  if (!shows) {
    if (page == "deleted_network") stack_.set_visible_child("login");
    return;
  }
  // only in the sign-in page's place, and never in the middle of a step after it
  if (page != "login") return;
  // it says what the notice says, and more
  if (!signOutNotice_.empty() && loginError_.get_text() == signOutNotice_)
    loginError_.set_text("");
  stack_.set_visible_child("deleted_network");
}

void MainWindow::ApplyAuthState(bool loggedIn) {
  // a sign-in or a sign-out ends the one for the account's pages
  CloseAccountSignIn(false);
  // the tray offers its Connect/Disconnect only with a status to act on
  if (signedIn_ != loggedIn) {
    signedIn_ = loggedIn;
    readingApplied_ = false;
  }
  RefreshAccountSignIn();
  // Home's first entrance (windows homeRevealed_): the first time Home shows
  // in this window, a sign-in made in it crossfades the login flow into Home,
  // as the shell crossfades its destinations. Every other swap is instant: a
  // launch already signed in, a hidden window, animations off, a later
  // sign-in, and a sign-out (exits stay quiet).
  const bool firstEntrance = loggedIn && !homeRevealed_ && windowVisible_ &&
                             motion::ShouldAnimate() &&
                             stack_.get_visible_child_name() != "home";
  if (loggedIn) homeRevealed_ = true;
  // The device list's account is gone: the sign-in it was opened for went
  // through, or the account it lists signed out.
  if (manageDevicesSheet_ && manageDevicesSheet_->IsOpen() &&
      manageDevicesSheet_->ForSignIn() == loggedIn) {
    manageDevicesSheet_->Dismiss();
  }
  // the login control reads the stored region again (Custom DNS or a network
  // switch may have changed it); a prompt from the login screen ends with it
  if (loggedIn) cantReach_.Dismiss();
  if (loggedIn && cantReachBtn_) cantReachBtn_->set_visible(false);
  // signed out, the device clock message goes with the session it was about
  if (!loggedIn) ApplyDeviceClock(false);
  if (!loggedIn) RefreshConnectionRegionControl();
  if (!loggedIn) RefreshFinishSigningIn();
  // nothing of a Team's sign-in is left once somebody is signed in, and signed out the one
  // that waits for the browser goes on
  if (loggedIn) teamRepair_.reset();
  if (loggedIn) host_.teamSignIn().Close();
  if (!loggedIn) host_.teamSignIn().Resume();
  stack_.set_visible_child(loggedIn ? "home" : "login",
                           firstEntrance ? Gtk::StackTransitionType::CROSSFADE
                                         : Gtk::StackTransitionType::NONE);
  // (a known out-of-balance state belongs to the sign-in that observed it: the
  // sdk's start gate starts over with the space's next sign-in)
  ForgetDaemonStatus();
  if (loggedIn) {
    // the out-of-data upsell and the data and plan alerts start over
    ResetDataPlanAlerts();
    // (with commands outstanding their settle brings the reading)
    if (!host_.CommandsBusy()) ApplyConnectReading(host_.CurrentConnectReading());
    // (re)seed the balance/plan store from the (possibly new) jwt: login and
    // app start land here
    balance_.SetWindowVisible(windowVisible_);
    balance_.Start();
    // the network's crypto invoice controller, with the payment this device
    // saved before a quit (Account's "Payment in progress")
    host_.CryptoInvoice().SignIn();
    // the Pro features controller of this sign-in, on the Api this process
    // holds, so it reads the proxies whether or not the tunnel is up
    OpenProFeatures();
    // the re-engagement rules of this sign-in's space: the device's region,
    // the reminder plan, the welcome back once the window shows
    reengage_.SignedIn();
    // the trial reminder's plan, once the timer it is kept by is signed in (the
    // new tracker's plan leaves it as it is until the trial is known)
    ApplyTrialReminder();
    // A new session invalidates every destination's cache; the one currently
    // on screen reloads now, the rest reload when they are next navigated to.
    if (accountPage_) accountPage_->Load();
    // A login while the window is ALREADY visible fires no presentation change,
    // so panes B/C would otherwise wait for the next DeviceLifecycle event.
    if (connectPage_) connectPage_->Resync();
    if (shell_ && shell_->on_navigate) shell_->on_navigate(shell_->CurrentTag());
    OpenOnboardingIfPending();
    // the network's Top 200 claim runs from here to the sign-out
    if (earningsPage_) earningsPage_->SignedIn();
  } else {
    // The leaving account's reminders, pending and posted, and its sheets go
    // first, so the readings below record nothing for it (ReengageHost).
    reengage_.SignedOut();
    // ...and what the shell still said to it, such as that the password from
    // its sign-up ended
    if (shell_) shell_->snackbar().Hide();
    // ...and its low-data and Pro ending notifications and alerts, and an
    // offer issue in flight
    ResetDataPlanAlerts();
    // A signed-out window has no session at all: the DEFAULT reading, not a
    // bool poked into a copy of the last one. The leaving account's pending
    // tap goes with it (apple 63a7fe53).
    NoteTap(connect_tap::Pending::None);
    ApplyConnectReading(host_.SignedOutReading());
    // the departed account's client limit hold and its notification go with it,
    // and the next account's first hold alerts again (ClientLimitNoticeTracker
    // reset); so does the plan an upgrade is read against
    // (the serial stays: a publish marshaled before the sign-out is still older)
    clientLimitReading_.available = false;
    clientLimitReading_.status = client_limit::Status{};
    ApplyClientLimitNotification(clientLimitNotice_.reset());
    ObserveClientLimit();
    clientLimitPlanLoaded_ = false;
    clientLimitPlanPro_ = false;
    // ...and its Pro features controller with its notice: the next sign-in's
    // controller alerts again (ProFeaturesNotice.hpp)
    CloseProFeatures();
    ApplyProFeatures();
    // a connect waiting on a balance read belonged to that session, and so
    // does one waiting on the balance itself
    CancelBalanceCheck();
    ClearBalanceRecovery();
    balance_.Stop();
    // the departed network's trial reminder goes with it, kept or showing
    // (each network starts fresh)
    DropTrialReminder();
    // the invoice controller ends with the session. A sign-out has already
    // cleared what it saved (SdkHost::Logout); a switch to a server this
    // device is not signed in to keeps the other server's saved invoice.
    // A Pro celebration held for its refund code goes too, unplayed.
    proCelebrationHold_.Drop();
    host_.CryptoInvoice().Close();
    // a conversion, and the purchase waiting on it, belong to the session
    // that started it
    guestUpgrade_.Clear();
    if (guestConversionSheet_) guestConversionSheet_->set_visible(false);
    // ...and so do a change of its plan and the request to add a sign-in to it
    if (planChangeSheet_) planChangeSheet_->set_visible(false);
    guestSignInRetry_.disconnect();
    ++*guestSignInSession_;
    if (guestSignInDialog_) gtk_window_destroy(GTK_WINDOW(guestSignInDialog_));
    if (guestSignOutDialog_) gtk_window_destroy(GTK_WINDOW(guestSignOutDialog_));
    // Earnings forgets the departed network's own row, emoji and public
    // switches, then its reload settles every panel on empty
    if (earningsPage_) earningsPage_->ResetForSignOut();
    if (settingsPage_) settingsPage_->Load();
    // Account carries account-SUBJECT state (name, login methods, referral
    // code, the departed plan): a sign-out must wipe it, not merely reload it.
    if (accountPage_) accountPage_->ResetForSignOut();
    if (referralsPage_) referralsPage_->ResetForSignOut();
    // the departed account's sessions and their controller
    if (sessionsPage_) sessionsPage_->ResetForSignOut();
    // the departed account's API keys, and a key the create sheet still shows
    if (apiKeysPage_) apiKeysPage_->ResetForSignOut();
    // Home's activity view starts fresh too: its filters, search and selection
    if (connectPage_) connectPage_->ResetForSignOut();
    // The post-sign-up onboarding belongs to the network just created here: a
    // sign-out before it finished must not show it to the next account signed
    // in (each network starts fresh).
    prefs::Set(kOnboardingPendingKey, false);
    prefs::Set(kOnboardingClosedOnceKey, false);
    onboardingClosed_ = false;
    // and what the departed account had typed into a dialog
    ForgetDrafts();
    // sign-out lands back on the initial step with a clean login flow
    loginUserAuth_.clear();
    password_.set_text("");
    passwordError_.set_text("");
    loginError_.set_text("");
    // ...saying why, once, where the person didn't ask for it; the line goes with the next
    // gesture
    signOutNotice_.clear();
    ShowSignOutNotice();
  }
  // one that shows at once finds the notice there
  if (!loggedIn) {
    arrival_.clear();
    sidecar::account::JoinedInvite::Held().Drop();
  }
  if (deletedNetwork_) deletedNetwork_->SetSignedOut(!loggedIn);
  ShowLeftData();
}

// The tray has no button in front of the user, so it must ask the page — the
// same reading that writes the on-screen label, never a second opinion. With no
// page yet (the login view), connected_ is the only answer there is.
void MainWindow::ToggleConnect() {
  // THE TRAY'S ENTRY POINT, and it must decide from what the TRAY IS SHOWING.
  // The tray's label is set from on_tray_state, i.e. from connected_
  // alone (main.cpp). ConnectPage's button uses a wider predicate — connected
  // OR connecting — so routing the tray through the page's predicate made the
  // two disagree for the whole connecting window: the menu said "Connect"
  // while pressing it disconnected. The page still gets its richer behaviour;
  // it passes its own intent explicitly through ToggleConnect(bool).
  // Signed out there is no status, and the tray offers no item; a click on a
  // menu fetched before it was withdrawn does nothing.
  if (!signedIn_) return;
  ToggleConnect(connected_);
}

void MainWindow::ToggleConnect(bool disconnect) {
  g_message("connect: toggle pressed (action=%s, connected=%s, hasDevice=%s)",
            disconnect ? "disconnect" : "connect", connected_ ? "yes" : "no",
            host_.hasDevice() ? "yes" : "no");
  if (disconnect) {
    // NOT gated on connected_. That gate is the defect: connected_ is
    // SdkHost::Connected() = sdkConnected && the DeviceRemote still bound to the
    // current control session, while the button says "Disconnect" whenever the
    // page reads connected OR connecting. Whenever those disagreed — the entire
    // connecting phase, and every moment after the daemon dropped the tunnel
    // while the SDK still reported provider sessions — the press fell through to
    // the start path below, and the status line the user got back was
    // "Connecting to providers".
    //
    // Disconnect is safe to run unconditionally: SdkHost::Disconnect asks the
    // view controller to disconnect and then stops the daemon's tunnel, both
    // best-effort, both no-ops when there is nothing to stop.
    // A connect still waiting on a balance read is withdrawn with it, and a
    // connect waiting on the balance is not run by itself after it.
    CancelBalanceCheck();
    ClearBalanceRecovery();
    // The user's Disconnect ends a hold the service keeps (it lifts the floor):
    // nothing reconnects it after this press.
    heldByService_ = false;
    heldReconnect_.Reset();
    // The disconnect is queued behind any command still running, and shows at
    // once: the page, the tray and the status strip read "Disconnecting…"
    // until the queue settles, and the device's reading then takes over.
    NoteTap(connect_tap::Pending::Disconnect);
    host_.Disconnect();
    ForgetDaemonStatus();
    return;
  }
  // A connect press retires any disconnect the user is no longer waiting on, so
  // the page cannot hold "Disconnecting…" over a connection it has just started.
  // The page's own presses already do this; a TRAY press arrives here without
  // passing through ConnectPage::RelayConnectPress, so it has to be said again.
  if (connectPage_) connectPage_->ClearDisconnectIntent();
  // ALWAYS run the start path and let SdkHost decide whether the existing
  // session can be reused. This used to be gated on !hasDevice(), which meant a
  // stale handle — one bound over a control connection the daemon has since
  // closed, e.g. after a service upgrade — skipped the start entirely and sent
  // the press into a device with nothing behind it. StartTunnel is cheap when
  // the session is genuinely live (one status read) and self-heals when it is
  // not; the caller is not the right place to guess.
  // The press goes where the provider row says: the selected location, or the
  // best available with none. Out of balance, nothing starts
  // (ConnectBlockedByBalance) and this press opens the upgrade path instead.
  // It is immediate, and supersedes a location row click still settling.
  host_.CancelRowConnect("connect press");
  SdkHost::ConnectTarget selection;
  selection.prompt = ctl::Prompt::Press;
  StartTunnelUi("connect press", urnet::ConnectGestureConnectButton, selection);
  // the connect-reading feed reflects the real state as it changes
}

// Retry, the Failed state's one action, as Windows has it: stop the failed
// session and connect to the same selection again, the manual sequence that
// recovers a window the SDK has given up on. The selection is read before the
// disconnect, which clears the device's.
void MainWindow::RetryConnect() {
  g_message("connect: retry pressed");
  // Queued in order: the restart, then the start, which reads the selection
  // when it runs. The connect view controller keeps its selection across it
  // (SdkHost::SelectedLocation), so it is the same one.
  //
  // A RESTART THAT HOLDS, NOT A DISCONNECT (owner rule 2026-12-16;
  // connect/CODESTYLE.md "Connected apps hold traffic until a provider is
  // available"). Retry is not the user's Disconnect, so the session is replaced
  // with the user's traffic held behind the service's floor until the new one
  // is up (SdkHost::RestartHeld). This used to be a Disconnect, which lifted the
  // floor and, with the kill switch off, let the traffic out between the two.
  host_.RestartHeld();
  ForgetDaemonStatus();
  SdkHost::ConnectTarget selection;
  selection.prompt = ctl::Prompt::Press;
  StartTunnelUi("retry", urnet::ConnectGestureRetry, selection);
}

// THE DAEMON'S OWN VERDICT, WRITTEN INTO THE READING. The status poll has just
// learned that urnetworkd is not running our tunnel any more; `tunnelBound` is
// precisely that fact, so it is set here rather than answered with a separate
// boolean beside the reading. (The SDK's next push re-reads it, exactly as the
// old SetConnected(false) was overwritten by the next status push.)
ConnectReading MainWindow::DaemonTunnelGoneReading() {
  // The verdict is recorded IN THE PRODUCER, not stamped onto a copy here.
  // Setting tunnelBound=false on a local copy lasted exactly until the next
  // SDK push (~10/s during a ramp) re-derived it from getters that cannot see
  // the daemon — so the hero flipped back to green over a stopped tunnel. The
  // latch clears on the next start_tunnel and nowhere else.
  host_.NoteDaemonTunnelGone();
  return host_.CurrentConnectReading();
}

// ONE READING IN, EVERY WINDOW SURFACE OUT — and the page gets the SAME value,
// not a boolean summary of it. Nothing below re-derives anything from the SDK:
// one health::Render() call answers the label, the strip and the tray together.
void MainWindow::ApplyConnectReading(const ConnectReading& reading) {
  // Readings arrive in the order they finished: one that began before the
  // reading held here is older, and is not drawn (ReadingOrder.hpp). A render
  // that was asked for with it draws the held one.
  if (!reading_order::Admit(reading_, reading)) {
    if (!readingApplied_) ApplyConnectReading(reading_);
    return;
  }
  // The feed fires on every grid step during a connect ramp (~10/s). An
  // unchanged reading must not re-emit the tray's NewIcon/LayoutUpdated DBus
  // pair or rebuild the page's panes underneath the user.
  if (reading == reading_ && readingApplied_) return;
  // The strip's session fields move with the session, not with each grid
  // step. A Disconnect keeps the DeviceRemote, so tunnelBound outlives it.
  const auto sessionUp = [](const ConnectReading& r) {
    return health::SessionUp(r.ToSignals(/*disconnectRequested=*/false));
  };
  const bool sessionChanged = !readingApplied_ || sessionUp(reading) != sessionUp(reading_);
  // Can't reach URnetwork while signed in: the SDK's rule says whether the
  // window's diagnosis has just turned to the platform being unreachable,
  // once per turn (reading_ is the reading before this one).
  const bool platformTurnedUnreachable =
      urnet::cantReachOnStall(reading_.stallReason, reading.stallReason);
  // ... and whether it has just turned to the device clock being wrong, by
  // the same rule (sdk cant_reach.go DeviceClockWrongOnStall): the clock
  // message in the prompt's place, and never the connection region picker,
  // which no region helps (cantReachOnStall stays false for it)
  const bool clockTurnedWrong =
      urnet::deviceClockWrongOnStall(reading_.stallReason, reading.stallReason);
  readingApplied_ = true;
  const bool wasConnected = connected_;
  reading_ = reading;
  ObserveDataLimit();
  // a tap waiting on the command queue shows its own state (ConnectTap.hpp)
  const health::Signals folded =
      connect_tap::Fold(reading.ToSignals(/*disconnectRequested=*/false), pendingTap_);
  // the processing line is the sdk's notice (owner, 2026-12-08)
  const health::Signals signals = health::WithPlan(
      folded, balance_.IsPro(), dataLimit_,
      urnet::connectStatusNoticeFor(balance_.IsPolling()) == urnet::ConnectStatusNoticeProcessing);
  const health::Reading view = health::Render(signals);
  // "There is a session to disconnect from." Exactly what SdkHost::Connected()
  // used to be asked for, now asked once: the tray's label, the tray's action
  // and this window's press logging all read this one bit, so the menu can no
  // longer say "Connect" over a press that disconnects. It is the session the
  // page's main control asks the sdk's rule about.
  connected_ = health::PressStops(signals);
  // A session this window held has ended: the next disconnected poll reads why.
  if (connected_ != wasConnected) stopExplanationOwed_ = wasConnected;
  if (view.state == health::State::Connected) NoteConnected();
  // The page renders the status strip's state field with its own status row
  // (on_status_rendered).
  if (connectPage_) connectPage_->ApplyConnectReading(reading);
  if (sessionChanged) ApplyStatusStripDetails();
  UpdateBalanceNotice();
  // The tray: its item follows the session, its connected icon means proven
  // (a session still building, held or degraded is not), and its tooltip
  // names the state, all from this one reading. A session the window has not
  // seen a status for keeps its own claim (health::TrayReading).
  const health::Reading tray = health::TrayReading(
      view, signals, connect_tap::StatusObserved(reading.statusObserved, pendingTap_));
  const bool proven = health::Proven(tray);
  // The SDK's no-post-quantum-exits notice in place of the state's words, by
  // the status row's rule (ConnectPage::ApplyConnectStatus): never over a
  // connection. Its location's name is external text, filtered as the row's is.
  const std::string status =
      reading.postQuantumUnavailable && tray.state != health::State::Connected &&
              tray.state != health::State::Processing
          ? Format(T_("post_quantum_no_exits", "No post-quantum exits in {} right now"),
                   SanitizeExternalDisplayText(reading.postQuantumUnavailableLocation))
          : std::string(T_(tray.textKey, tray.textEnglish));
  if (on_tray_state && (connected_ != wasConnected || proven != trayProven_ ||
                        status != trayStatus_ || signedIn_ != trayHasStatus_ ||
                        !trayStatePushed_)) {
    trayStatePushed_ = true;
    trayProven_ = proven;
    trayStatus_ = status;
    trayHasStatus_ = signedIn_;
    on_tray_state(connected_, proven, status, signedIn_);
  }
  // The re-engagement rules record a connection as the tray shows it (a
  // session started while the window was hidden counts), and hold the
  // welcome back and the reminder while a session is up or on its way
  // (ReengageHost; ignored while signed out).
  reengage_.ObserveSession(proven, connected_);
  // the slow-internet indicator shows only over a session that is up
  ApplySlowInternet();
  // and the client limit notice only while a connection is requested
  ObserveClientLimit();
  // signed in, a connect that just found the platform unreachable offers the
  // connection region picker
  if (platformTurnedUnreachable && signedIn_) OnPlatformUnreachable();
  // the device clock message, from this reading (DeviceClock.hpp)
  ApplyDeviceClock(clockTurnedWrong);
}

void MainWindow::NoteTap(connect_tap::Pending pending) {
  if (pendingTap_ == pending) return;
  pendingTap_ = pending;
  if (connectPage_) connectPage_->SetTapPending(pending);
  // re-render every surface from the reading the window holds, with the tap
  readingApplied_ = false;
  ApplyConnectReading(reading_);
}

void MainWindow::OnTapSettled(const ConnectReading& reading) {
  // a start still waiting on its balance keeps showing connecting, and so does
  // a session the service holds until it reconnects
  if (!balanceCheckPending_ && !heldByService_) NoteTap(connect_tap::Pending::None);
  readingApplied_ = false;
  ApplyConnectReading(reading);
}

void MainWindow::OnCommandsSettled(const ConnectReading& reading) {
  readingApplied_ = false;
  ApplyConnectReading(reading);
  // the reads the GTK thread held back while commands were outstanding
  if (connectPage_) connectPage_->OnCommandsSettled();
  if (earningsPage_) earningsPage_->OnCommandsSettled();
  // ...the Hotspot proxy sheet's among them, which skips its read then. What
  // opened while the queue was busy drew the main loop's last readings, and no
  // event is owed for those: each reads again, and draws only a difference.
  if (windowVisible_ && settingsPage_) {
    settingsPage_->OnHotspotProxyEvent();
    settingsPage_->OnProviderIdentitiesEvent();
  }
  if (windowVisible_ && networkPage_) networkPage_->OnPeersEvent();
  if (windowVisible_ && providerLocationsSheet_ && providerLocationsSheet_->get_visible()) {
    providerLocationsSheet_->Refresh();
  }
  if (drawerEventsOwed_) {
    drawerEventsOwed_ = false;
    if (windowVisible_ && connectPage_) connectPage_->OnHostEvent(DrawerEvent::DeviceLifecycle);
    if (windowVisible_ && earningsPage_) earningsPage_->OnHostEvent(DrawerEvent::DeviceLifecycle);
    if (windowVisible_ && locationsSheet_ && locationsSheet_->is_visible()) {
      locationsSheet_->Refresh();
    }
    // a search's answer while a connect runs is told once
    if (windowVisible_ && networkPage_) networkPage_->OnLocationsEvent();
    if (windowVisible_ && settingsPage_) settingsPage_->OnRouteLocalEvent();
    // the Advanced editor's read, held back with the rest
    if (advancedSheet_ && advancedSheet_->get_visible()) advancedSheet_->Refresh();
    SyncLocationOverrideTarget();
  }
}

// One fixed notification id, so a post replaces and a withdraw always finds it.
constexpr const char* kBalanceNoticeId = "insufficient-balance";

namespace {
// The application the desktop notifications go through. Never the window's
// get_application(): gtkmm's Gtk::Window removes itself from its application
// when it is hidden (its constructor connects the hide signal to
// Application::remove_window) and is in it again only once it shows
// (WindowApplication.hpp), so while the window sits in the tray every post and
// withdraw through it would go nowhere.
Glib::RefPtr<Gio::Application> NotifyingApp() { return Gio::Application::get_default(); }
}  // namespace

constexpr const char* kHideNoticeId = "hidden-to-tray";

// The default size follows the window's size while it is not maximized, so a
// maximized window keeps the size it returns to.
void MainWindow::SaveGeometry() {
  if (g_getenv("URNETWORK_PREVIEW_UI")) return;  // a review's size is not the user's
  // never shown this run (an autostart quit from the tray): nothing was sized,
  // and a maximize asked for at startup is not yet the window's state
  if (!get_realized()) return;
  int width = 0;
  int height = 0;
  get_default_size(width, height);
  nlohmann::json values = {{window_geometry::kMaximizedKey, is_maximized()}};
  if (window_geometry::Plausible(width, height)) {
    values[window_geometry::kWidthKey] = width;
    values[window_geometry::kHeightKey] = height;
  }
  prefs::SetAll(values);
}

// With no default action, a click on the notice activates the app, which
// shows the window.
void MainWindow::NoteHiddenToTray() {
  if (prefs::Get<bool>(tray_policy::kHideNoticeSeenKey, false)) return;
  auto app = NotifyingApp();
  if (!app) return;
  prefs::Set(tray_policy::kHideNoticeSeenKey, true);  // before the send: once ever
  // the product name, never translated, as the tray's own title
  auto notification = Gio::Notification::create("URnetwork");
  notification->set_body(T_("onb_tray_balloon_hide",
                            "Still running — URnetwork closed to the tray. Click its icon there "
                            "to open it again."));
  app->send_notification(kHideNoticeId, notification);
}

// Out of balance with a connection requested, the tunnel holds traffic with no
// provider behind it. Tell the user once per episode, with a Disconnect button;
// the tracker and the sdk's quiet time decide, this only talks to GApplication.
// It never disconnects.
void MainWindow::UpdateBalanceNotice() {
  struct Sink {
    urnet::InsufficientBalanceNoticeQuietTime& quietTime;
    bool QuietTimeAlerts() { return quietTime.post(); }
    void Post(const balance_notice::Text& title, const balance_notice::Text& body, bool alerts) {
      auto app = NotifyingApp();
      if (!app) return;
      auto notification = Gio::Notification::create(T_(title.key, title.english));
      notification->set_body(T_(body.key, body.english));
      notification->add_button(T_("disconnect", "Disconnect"),
                               std::string("app.") + kBalanceNoticeDisconnectAction);
      // a correction goes in place, without alerting again, and so does a
      // notification back soon after the last one went away
      if (!alerts) notification->set_priority(Gio::Notification::Priority::LOW);
      app->send_notification(kBalanceNoticeId, notification);
    }
    void Withdraw() {
      quietTime.remove();
      if (auto app = NotifyingApp()) app->withdraw_notification(kBalanceNoticeId);
    }
  };
  // a balance push that moves the plan's say re-renders the tray and the status
  // row from the reading the window holds
  const bool saidBefore = planSaysRefusal_;
  const bool dataLimitBefore = dataLimit_;
  const bool confirmingBefore = planConfirming_;
  ObserveDataLimit();
  planSaysRefusal_ = reading_.insufficientBalance && balance_.IsPro();
  planConfirming_ = balance_.IsPolling();
  if ((dataLimit_ != dataLimitBefore || planSaysRefusal_ != saidBefore ||
       planConfirming_ != confirmingBefore) &&
      readingApplied_) {
    readingApplied_ = false;
    ApplyConnectReading(reading_);
    return;  // which came back through here with the new say
  }
  const balance_notice::Signals signals = BalanceSignals();
  if (connectPage_) connectPage_->ApplyBalanceNotice(signals);
  Sink sink{balanceNoticeQuietTime_};
  balanceNotice_.Observe(signals, sink);
  // the out-of-data upsell's episode: its shown event, and the welcome offer
  // issued at that moment for a network that never had one (D2)
  ObserveOutOfDataAlert(signals);

  // the sdk's start gate latches out of balance past the user's Disconnect
  FeedStartGate();

  ObserveBalanceRecovery();
}


void MainWindow::DisconnectFromBalanceNotice() {
  // the user's own Disconnect path, disconnect only
  ToggleConnect(/*disconnect=*/true);
}

// ---- the client limit hold (ClientLimitNotice.hpp) ----------------------------

// One fixed id, so a post replaces the notice and a withdraw always finds it.
constexpr const char* kClientLimitNoticeId = "client-limit";

namespace {
// The device's hold, back in the sdk's type for its ClientLimitNoticeTracker,
// which reads the status and the prompt.
urnet::ClientLimitStatus ToSdkClientLimitStatus(const client_limit::Status& status) {
  urnet::ClientLimitStatus out;
  out.Status = status.exceeded ? urnet::ClientLimitStatusExceeded : urnet::ClientLimitStatusNone;
  out.RetryTime = status.retryTimeMillis;
  switch (status.prompt) {
    case client_limit::Prompt::Upgrade:
      out.Prompt = urnet::ClientLimitPromptUpgrade;
      break;
    case client_limit::Prompt::RemoveClient:
      out.Prompt = urnet::ClientLimitPromptRemoveClient;
      break;
    case client_limit::Prompt::None:
      out.Prompt = urnet::ClientLimitPromptNone;
      break;
  }
  return out;
}

// The tracker's answer, by the sdk's exported values.
client_limit::TrackerAction ToTrackerAction(const std::string& action) {
  if (action == urnet::ClientLimitNoticePost) return client_limit::TrackerAction::Post;
  if (action == urnet::ClientLimitNoticeUpdate) return client_limit::TrackerAction::Update;
  if (action == urnet::ClientLimitNoticeRemove) return client_limit::TrackerAction::Remove;
  return client_limit::TrackerAction::None;
}
}  // namespace

void MainWindow::ApplyClientLimit(const client_limit::Reading& reading) {
  // SdkHost's order: a reading marshaled late behind a newer one changes nothing
  if (reading.serial <= clientLimitReading_.serial) return;
  clientLimitReading_ = reading;
  ObserveClientLimit();
}

// While the platform holds the device off and a connection is requested, the
// user's traffic stays in the tunnel with nowhere to go: the Connect page says
// what to do, and the sdk's tracker decides the notification. Nothing here
// disconnects; Disconnect stays where it is.
void MainWindow::ObserveClientLimit() {
  const bool connectRequested = signedIn_ && reading_.destinationSelected;
  if (connectPage_) {
    connectPage_->ApplyClientLimitNotice(
        client_limit::NoticeFor(clientLimitReading_, connectRequested));
  }
  std::optional<urnet::ClientLimitStatus> status;
  if (clientLimitReading_.available) status = ToSdkClientLimitStatus(clientLimitReading_.status);
  ApplyClientLimitNotification(clientLimitNotice_.update(status, connectRequested));
}

// With no default action a click activates the app, which shows the window and
// its notice.
void MainWindow::ApplyClientLimitNotification(const std::string& trackerAction) {
  // out of the user's sight: hidden to the tray, or another app in front
  const bool background = !windowVisible_ || !appFocused_;
  const client_limit::NotificationStep step =
      client_limit::NotificationStepFor(ToTrackerAction(trackerAction), background);
  switch (step) {
    case client_limit::NotificationStep::Send:
    case client_limit::NotificationStep::SendQuietly: {
      auto app = NotifyingApp();
      if (!app) return;
      const client_limit::Text& body = client_limit::BodyFor(clientLimitReading_.status.prompt);
      auto notification =
          Gio::Notification::create(T_(client_limit::kTitle.key, client_limit::kTitle.english));
      notification->set_body(client_limit::BodyText(body));
      // shown again for the same connection, or corrected: in place, without
      // alerting again
      if (step == client_limit::NotificationStep::SendQuietly) {
        notification->set_priority(Gio::Notification::Priority::LOW);
      }
      app->send_notification(kClientLimitNoticeId, notification);
      g_message("client limit: the notification was %s",
                step == client_limit::NotificationStep::Send ? "posted" : "replaced quietly");
      return;
    }
    case client_limit::NotificationStep::Withdraw:
      if (auto app = NotifyingApp()) app->withdraw_notification(kClientLimitNoticeId);
      return;
    case client_limit::NotificationStep::None:
      return;
  }
}

// ---- the low-data warning (sdk LowDataWarningForBalance) -------------------------

// One fixed notification id, so a later warning replaces an earlier one.
constexpr const char* kLowDataWarningNoticeId = "low-data-warning";

// With no default action a click on the notification activates the app, which
// shows the window.
void MainWindow::OnLowDataWarning(const urnet::LowDataWarning& warning) {
  // A free plan's low data is the data and plan alerts' (owner 2026-12-15:
  // a fifth of the day's free data left, with Get Pro, once a local day;
  // ObserveDataLow). The sdk's warning stays a paying plan's.
  if (!balance_.IsPro()) return;
  // the amount as the usage bar and the data sheet print it
  const std::string amount = FormatByteCountCompact(warning.AvailableByteCount);
  const std::string message =
      warning.Kind == urnet::LowDataWarningKindPercent
          ? Format(T_("low_data_warning_percent", "Only {0}% of your data is left ({1})."),
                   warning.AvailablePercent, amount)
          : Format(T_("low_data_warning_byte_count", "Only {} of data is left."), amount);
  const char* title = T_("low_data_warning_title", "Running low on data");
  g_message("low data warning: the %s threshold", warning.Kind.c_str());
  // out of the user's sight: hidden to the tray, or another app in front
  if (!windowVisible_ || !appFocused_) {
    if (auto app = NotifyingApp()) {
      auto notification = Gio::Notification::create(title);
      notification->set_body(message);
      app->send_notification(kLowDataWarningNoticeId, notification);
      lowDataNoticePosted_ = true;
    }
  }
  if (!windowVisible_) return;
  // a later warning replaces an alert still open
  CloseLowDataDialog();
  GtkWidget* dialog = adw_message_dialog_new(GTK_WINDOW(gobj()), title, message.c_str());
  lowDataDialog_ = dialog;
  g_object_add_weak_pointer(G_OBJECT(dialog), reinterpret_cast<gpointer*>(&lowDataDialog_));
  // a Pro plan: nothing to sell, Got it alone
  adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "close", T_("got_it", "Got it"),
                                   nullptr);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "close");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "close");
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

void MainWindow::OnLowDataWarningEnded() {
  // new data arrived: the warning is over, as a notification and as an alert
  if (lowDataNoticePosted_) {
    lowDataNoticePosted_ = false;
    if (auto app = NotifyingApp()) app->withdraw_notification(kLowDataWarningNoticeId);
  }
  CloseLowDataDialog();
}

void MainWindow::CloseLowDataDialog() {
  if (!lowDataDialog_) return;
  // its "close" response, as the user's Got it would: nothing else happens
  adw_message_dialog_response(ADW_MESSAGE_DIALOG(lowDataDialog_), "close");
}

// ---- the out-of-data upsell (DataPlanAlerts.hpp, the monetize spec's D2/D3) ---------

void MainWindow::OpenOutOfDataUpsell(UpsellOpening opening, bool freeRefresh) {
  // A guest whose payment the server refuses (OpenUpgrade): the conversion
  // first, then this route once a sign-in is added
  if (balance_.SignsInFirst()) {
    DivertGuestToConversion(
        [this, opening, freeRefresh] { OpenOutOfDataUpsell(opening, freeRefresh); });
    return;
  }
  // a paying account is offered data, never Pro (D3)
  if (balance_.IsPro()) {
    if (opening == UpsellOpening::LowData) return;  // low data is a free plan's
    if (upsellEpisode_.Show()) SendUpsellEvent(plan_alerts::kEventUpsellShown, true);
    ShowOutOfDataProDialog();
    return;
  }
  // a free account: Pro first, with the welcome offer (D2). A network that
  // never had the offer is asked for it now, and the plans open at once: buying
  // never waits for the server's answer (mmm DESIGNSTYLE "Paying is always
  // easy"), and an offer that lands goes on the plans already showing
  // (OnOutOfDataOfferIssued).
  if (OutOfDataRouteNow() == plan_alerts::UpsellRoute::IssueOffer) IssueOutOfDataOffer();
  FinishOutOfDataUpsell(opening, freeRefresh);
}

void MainWindow::FinishOutOfDataUpsell(UpsellOpening opening, bool freeRefresh) {
  // the events say what opens: the welcome offer, or the trial
  if (opening != UpsellOpening::LowData) {
    if (upsellEpisode_.Show()) SendUpsellEvent(plan_alerts::kEventUpsellShown, false);
    if (opening == UpsellOpening::Tap) SendUpsellEvent(plan_alerts::kEventUpsellTapped, false);
  }
  if (OutOfDataOfferEligible()) {
    OpenOutOfDataOffer();
  } else {
    // expired, redeemed, refused, held out, or not answered yet: the plans
    // with the regular trial
    OpenOutOfDataTrial(freeRefresh);
  }
}

void MainWindow::OpenOutOfDataOffer() {
  EnsureOnboarding();
  // the offer page on its own, as the email's offer link opens it: no intro
  // step, no issue of its own, its impressions from out_of_data
  onboarding_->OpenOffer(URNET_PAYWALL_ENTRY_POINT_OUT_OF_DATA, plan_alerts::kOfferSurfaceOutOfData);
}

void MainWindow::OpenOutOfDataTrial(bool freeRefresh) {
  nextUpgradeFreeRefresh_ = freeRefresh;
  OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_OUT_OF_DATA, "");
  nextUpgradeFreeRefresh_ = false;
}

void MainWindow::ShowOutOfDataProDialog() {
  // a later one replaces an alert still open
  CloseOutOfDataProDialog();
  present();
  // the held alert's words for a data limit
  balance_notice::Signals dataLimit;
  dataLimit.dataLimit = true;
  const balance_notice::Text title = balance_notice::AlertTitle(dataLimit);
  const balance_notice::Text body = balance_notice::AlertBody(dataLimit);
  GtkWidget* dialog =
      adw_message_dialog_new(GTK_WINDOW(gobj()), T_(title.key, title.english), T_(body.key, body.english));
  outOfDataProDialog_ = dialog;
  g_object_add_weak_pointer(G_OBJECT(dialog), reinterpret_cast<gpointer*>(&outOfDataProDialog_));
  adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "close", T_("not_now", "Not now"),
                                   "redeem", T_("redeem_balance_code", "Redeem Balance Code"),
                                   "buy", T_("out_of_data_buy_data", "Buy data"), nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "buy", ADW_RESPONSE_SUGGESTED);
  // Enter never opens the browser by itself
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "close");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "close");
  g_signal_connect(dialog, "response",
                   G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
                     auto* window = static_cast<MainWindow*>(data);
                     if (g_strcmp0(response, "buy") == 0) {
                       window->OnBuyDataTapped();
                     } else if (g_strcmp0(response, "redeem") == 0) {
                       window->OpenRedeemDataCode();
                     }
                   }),
                   this);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

void MainWindow::CloseOutOfDataProDialog() {
  if (!outOfDataProDialog_) return;
  adw_message_dialog_response(ADW_MESSAGE_DIALOG(outOfDataProDialog_), "close");
}

void MainWindow::OnBuyDataTapped() {
  SendUpsellEvent(plan_alerts::kEventUpsellTapped, true);
  // a later tap starts over
  buyDataWait_.disconnect();
  if (plan_alerts::BuyDataRouteFor(BuyDataTunnelUp()) == plan_alerts::BuyDataRoute::Open) {
    LaunchBuyData();
    return;
  }
  // the held tunnel would hold the page too: say so, disconnect (the user's
  // own Disconnect path), and open the page once it settled, or at the cap
  ShowToast(stack_, T_("out_of_data_buy_data_disconnect_note",
                       "You'll be disconnected so the page can load."));
  DisconnectFromBalanceNotice();
  const int64_t startedMillis = g_get_monotonic_time() / 1000;
  buyDataWait_ = Glib::signal_timeout().connect(
      [this, startedMillis]() -> bool {
        const int64_t waited = g_get_monotonic_time() / 1000 - startedMillis;
        if (!plan_alerts::BuyDataOpensNow(BuyDataTunnelUp(), waited)) return true;
        if (BuyDataTunnelUp()) {
          g_message("upsell: the disconnect had not settled in %lld ms; opening the page anyway",
                    static_cast<long long>(waited));
        }
        buyDataWait_ = sigc::connection();
        LaunchBuyData();
        return false;
      },
      plan_alerts::kBuyDataDisconnectPollMillis);
}

bool MainWindow::BuyDataTunnelUp() const {
  return connectPage_ && connectPage_->ConnectOffersDisconnect();
}

void MainWindow::LaunchBuyData() {
  // ur.io's data packs, in the browser (this app is sold outside any store:
  // D1), started outside the app's own scope (ExternalLaunch.hpp)
  if (!ext_launch::OpenUri(plan_alerts::kBuyDataUrl)) {
    ShowToast(stack_, T_("something_went_wrong", "Something went wrong."));
  }
}

void MainWindow::OpenRedeemDataCode() {
  // the sheet Account's Redeem row opens, which refreshes Account's codes
  if (accountPage_ && accountPage_->on_open_redeem) accountPage_->on_open_redeem();
}

void MainWindow::IssueOutOfDataOffer() {
  if (outOfDataIssue_ == OfferIssue::InFlight) return;
  if (outOfDataIssue_ == OfferIssue::Answered || !host_.IsLoggedIn()) {
    OnOutOfDataOfferIssued();
    return;
  }
  outOfDataIssue_ = OfferIssue::InFlight;
  const uint64_t epoch = outOfDataIssueEpoch_;
  urnet::OnboardingOfferIssueArgs args;
  // the sdk has no constant for this surface yet (plan_alerts::kOfferSurfaceOutOfData)
  args.surface = plan_alerts::kOfferSurfaceOutOfData;
  host_.api().onboardingOfferIssue(
      args, [this, epoch](std::optional<urnet::OnboardingOfferIssueResult> result,
                          std::optional<std::string> err) {
        PostToMain([this, epoch, result = std::move(result), err = std::move(err)] {
          if (epoch != outOfDataIssueEpoch_) return;  // a sign-in or sign-out since
          if (err || !result) {
            // no answer (a held tunnel, no network): asked again at the next
            // out-of-data surface; the plans show the regular trial
            if (err) g_warning("upsell: the welcome offer issue failed: %s", err->c_str());
            outOfDataIssue_ = OfferIssue::None;
          } else {
            // answered: issued, or refused (held out, issued before, an older
            // server's "Unknown surface."), and never asked again this session
            outOfDataIssue_ = OfferIssue::Answered;
            if (result->offer) {
              balance_.SetOffer(*result->offer);
            } else if (result->error) {
              g_message("upsell: no welcome offer issued: %s", result->error->message.c_str());
            }
          }
          OnOutOfDataOfferIssued();
        });
      });
}

void MainWindow::OnOutOfDataOfferIssued() {
  // the held alert's shown event says what it offers, now that it is known
  if (upsellShownAwaitsIssue_) {
    upsellShownAwaitsIssue_ = false;
    SendUpsellEvent(plan_alerts::kEventUpsellShown, false);
  }
  // the plans opened before the answer: the offer's price goes on them
  if (upgradeSheet_) upgradeSheet_->OnBalanceChanged();
}

bool MainWindow::OutOfDataOfferEligible() const {
  return plan_alerts::OfferEligible(balance_.OfferActive(), UnixSecondsOf(balance_.Offer().expiresAt),
                                    WallClockSeconds());
}

plan_alerts::UpsellRoute MainWindow::OutOfDataRouteNow() const {
  return plan_alerts::OutOfDataRoute(balance_.OfferIssued(), OutOfDataOfferEligible(),
                                     outOfDataIssue_ == OfferIssue::Answered);
}

void MainWindow::ObserveOutOfDataAlert(const balance_notice::Signals& signals) {
  // data is back: the next out-of-data surface is a new episode
  if (plan_alerts::DataBack(balance_.HasFetched(), balance_.AvailableByteCount(),
                            signals.insufficientBalance, signals.dataLimit)) {
    upsellEpisode_.End();
  }
  if (!balance_notice::ShowsAlert(signals) || !upsellEpisode_.Show()) return;
  if (signals.dataLimit) {
    SendUpsellEvent(plan_alerts::kEventUpsellShown, true);
    return;
  }
  // a free network that never had the welcome offer gets it at this moment
  // (D2), and the event says what the alert offers once the server answered
  if (!balance_.SignsInFirst() && OutOfDataRouteNow() == plan_alerts::UpsellRoute::IssueOffer) {
    upsellShownAwaitsIssue_ = true;
    IssueOutOfDataOffer();
    return;
  }
  SendUpsellEvent(plan_alerts::kEventUpsellShown, false);
}

void MainWindow::SendUpsellEvent(const char* name, bool pro) {
  const char* offer =
      pro ? plan_alerts::kOfferData : plan_alerts::FreeOfferProp(OutOfDataOfferEligible());
  host_.events().AddNamed(name, {{"plan", pro ? plan_alerts::kPlanPro : plan_alerts::kPlanFree},
                                 {"offer", offer}});
}

// ---- the data and plan alerts (DataPlanAlerts.hpp, the monetize spec's D4) ----------

// One fixed id each, so a later post replaces an earlier one.
constexpr const char* kDataLowNoticeId = "data-low";
constexpr const char* kProEndingNoticeId = "pro-ending";

void MainWindow::ObserveDataPlanAlerts() {
  ObserveDataLow();
  ObserveProEnding();
}

void MainWindow::ObserveDataLow() {
  const bool low = plan_alerts::DataLow(balance_.HasFetched(), balance_.IsPro(),
                                        balance_.StartBalanceByteCount(),
                                        balance_.AvailableByteCount());
  if (!low) {
    // refreshed, bought, or used up (the out-of-data alert's): the banner and
    // the notification go (one posted before a restart too, once a balance
    // says so)
    if (dataLowNoticePosted_ && balance_.HasFetched()) {
      dataLowNoticePosted_ = false;
      if (auto app = NotifyingApp()) app->withdraw_notification(kDataLowNoticeId);
    }
    if (connectPage_) connectPage_->ApplyDataLowNotice(false, std::string());
    return;
  }
  const int64_t today = plan_alerts::UtcDay(WallClockSeconds());
  // the amount as the usage bar prints it, and the countdown the out-of-data
  // alert's refresh line prints
  const std::string body =
      Format(T_("data_low_body", "{0} left. Free data refreshes in {1}. UR Pro adds 10 TiB a month."),
             FormatByteCountCompact(balance_.AvailableByteCount()), FreeRefreshCountdownText());
  // the Connect page's banner, until its close for the rest of the UTC day
  const bool shows =
      plan_alerts::BannerShows(low, PrefInt64(plan_alerts::kDataLowClosedDayKey), today);
  if (connectPage_) connectPage_->ApplyDataLowNotice(shows, body);
  // its event: once a UTC day, for the banner in a window on screen (P14)
  if (plan_alerts::BannerEventDue(shows, windowVisible_, today,
                                  PrefInt64(plan_alerts::kDataLowEventDayKey))) {
    prefs::Set(plan_alerts::kDataLowEventDayKey, today);
    host_.events().AddNamed(plan_alerts::kEventDataLowShown, {});
  }
  // out of the user's sight: hidden to the tray, or another app in front.
  // With no default action a click activates the app, which shows the window.
  auto app = NotifyingApp();
  if (plan_alerts::DataLowNotifies(
          low, prefs::Get<bool>(plan_alerts::kAlertsPrefKey, plan_alerts::kAlertsByDefault),
          static_cast<bool>(app), !windowVisible_ || !appFocused_, today,
          PrefInt64(plan_alerts::kDataLowNotifiedDayKey))) {
    auto notification =
        Gio::Notification::create(T_("data_low_title", "Most of today's free data is used"));
    // the same amount and refresh, with no Pro line: Get Pro is the banner's,
    // which a click opens (owner decision 12, 2026-12-16)
    notification->set_body(
        Format(T_("data_low_notification_body", "{0} left. Free data refreshes in {1}."),
               FormatByteCountCompact(balance_.AvailableByteCount()), FreeRefreshCountdownText()));
    app->send_notification(kDataLowNoticeId, notification);
    dataLowNoticePosted_ = true;
    prefs::Set(plan_alerts::kDataLowNotifiedDayKey, today);
  }
}

void MainWindow::ObserveProEnding() {
  // the plan's windows once read this session (nothing before: no Pro ending
  // on a guess), and the balance's crypto term for a crypto year's floor
  const std::optional<std::vector<plan_alerts::ProWindow>>& windows = balance_.ProWindows();
  const int64_t now = WallClockSeconds();
  const int64_t today = plan_alerts::UtcDay(now);
  const std::optional<plan_alerts::ProEnd> proEnd =
      windows ? plan_alerts::NonRenewingProEnd(*windows, now) : std::nullopt;
  std::optional<plan_alerts::CryptoTermEnds> term;
  {
    const std::optional<int64_t> termEnd = UnixSecondsOf(balance_.CryptoTermEnd());
    const std::optional<int64_t> graceEnd = UnixSecondsOf(balance_.CryptoTermGraceEnd());
    if (termEnd && graceEnd) term = plan_alerts::CryptoTermEnds{*termEnd, *graceEnd};
  }
  const std::optional<int64_t> end =
      proEnd ? std::optional<int64_t>(proEnd->endUnix) : std::nullopt;
  const std::optional<int64_t> promptFrom =
      proEnd ? plan_alerts::ProEndingPromptFrom(*proEnd, term) : std::nullopt;
  const bool due = plan_alerts::ProEndingDue(balance_.IsPro(), balance_.SignsInFirst(), end, promptFrom, now);
  proEndingRenewBuysAgain_ = !windows || plan_alerts::RenewBuysAgain(*windows);
  // the Connect page's banner, until its close for the rest of the UTC day;
  // the crypto term's own notice is on Account only, so it does not hide it
  // (one renewal notice per screen, P15)
  const bool shows =
      plan_alerts::BannerShows(due, PrefInt64(plan_alerts::kProEndingClosedDayKey), today);
  if (connectPage_) {
    connectPage_->ApplyProEndingNotice(shows, shows ? LocalMediumDate(*end) : std::string());
  }
  // its event: once a UTC day, for the banner in a window on screen (P14)
  if (plan_alerts::BannerEventDue(shows, windowVisible_, today,
                                  PrefInt64(plan_alerts::kProEndingEventDayKey))) {
    prefs::Set(plan_alerts::kProEndingEventDayKey, today);
    host_.events().AddNamed(plan_alerts::kEventProEndingShown, {});
  }
  if (!due) {
    // renewed, ended, or no longer Pro: its notification goes (one posted
    // before a restart too, once the windows or a free plan say so; P12)
    const bool known = windows.has_value() || (balance_.HasFetched() && !balance_.IsPro());
    if (proEndingNoticePosted_ && known) {
      proEndingNoticePosted_ = false;
      if (auto app = NotifyingApp()) app->withdraw_notification(kProEndingNoticeId);
    }
    return;
  }
  // its notification, once per end, for a gift, a grant or a store's window
  // only (never a coin's year or x402: the server mails their ending; P7).
  // With no default action a click activates the app, which shows the window.
  auto app = NotifyingApp();
  const bool alertsOn = prefs::Get<bool>(plan_alerts::kAlertsPrefKey, plan_alerts::kAlertsByDefault);
  if (plan_alerts::ProEndingNotifies(due, proEnd->posts, alertsOn, static_cast<bool>(app), *end,
                                     PrefInt64(plan_alerts::kProEndingNotifiedEndKey))) {
    auto notification = Gio::Notification::create(
        Format(T_("pro_ending_title", "Your year of Pro ends {}"), LocalMediumDate(*end)));
    notification->set_body(T_("pro_ending_body", "It doesn't renew on its own. Renew to keep Pro."));
    app->send_notification(kProEndingNoticeId, notification);
    proEndingNoticePosted_ = true;
    prefs::Set(plan_alerts::kProEndingNotifiedEndKey, *end);
  }
}

void MainWindow::WithdrawDataPlanNotifications() {
  // both, whether this run posted them or an earlier one did (P13): a
  // withdrawal of one not shown is nothing
  dataLowNoticePosted_ = false;
  proEndingNoticePosted_ = false;
  if (auto app = NotifyingApp()) {
    app->withdraw_notification(kDataLowNoticeId);
    app->withdraw_notification(kProEndingNoticeId);
  }
}

void MainWindow::ResetDataPlanAlerts() {
  WithdrawDataPlanNotifications();
  CloseOutOfDataProDialog();
  // the upsell: a new episode, the offer issue asked again
  upsellEpisode_.End();
  outOfDataIssue_ = OfferIssue::None;
  ++outOfDataIssueEpoch_;
  upsellShownAwaitsIssue_ = false;
  // the banners go with the session; Settings' switch stays as it was set
  // (P13)
  proEndingRenewBuysAgain_ = true;
  if (connectPage_) {
    connectPage_->ApplyProEndingNotice(false, std::string());
    connectPage_->ApplyDataLowNotice(false, std::string());
  }
}

// ---- the hotspot proxy's join notification (sdk PROXY-DEVICES.md) ------------

// Whether the window is in front or not: a phone's hotspot says a device
// joined either way, and only the Hotspot proxy sheet lists them. The desktop
// asks no permission; its notification settings apply, and the sheet says
// when they block it. A click opens the event's link (OpenHotspotProxyLink).
void MainWindow::OnHotspotProxyDeviceEvent(const hotspot_proxy::DeviceEvent& event) {
  const std::optional<hotspot_proxy::JoinNotice> notice = hotspotProxyJoins_.Take(event);
  if (!notice) return;
  auto app = NotifyingApp();
  if (!app) return;
  auto notification = Gio::Notification::create(
      T_("hotspot_proxy_device_joined_title", "Device joined your proxy"));
  notification->set_body(
      Format(T_("hotspot_proxy_device_joined_body", "{} is using your hotspot proxy."),
             notice->name));
  // the floating target is the notification's
  if (!notice->link.empty()) {
    g_notification_set_default_action_and_target_value(
        notification->gobj(), (std::string("app.") + kHotspotProxyLinkAction).c_str(),
        g_variant_new_string(notice->link.c_str()));
  }
  app->send_notification(notice->notificationId, notification);
  // never the device: an address on the hotspot is not logged
  g_message("hotspot proxy: a device joined, notified");
}

// ---- the trial reminder (TrialReminder.hpp) ----------------------------------------

// TrialReminder.hpp reads the sdk's actions by their text, and
// SubscriptionState.hpp has the words of every reminder key the sdk names
static_assert(std::string_view(urnet::TrialReminderActionNone) == trial_reminder::kActionNone);
static_assert(std::string_view(urnet::TrialReminderActionSchedule) ==
              trial_reminder::kActionSchedule);
static_assert(std::string_view(urnet::TrialReminderActionCancel) == trial_reminder::kActionCancel);
static_assert(std::string_view(urnet::TrialReminderTitle) == subscription_state::kReminderTitle.key);
static_assert(std::string_view(subscription_state::ReminderBodyCopyFor(
                  urnet::TrialReminderBodyYearly).key) == urnet::TrialReminderBodyYearly);
static_assert(std::string_view(subscription_state::ReminderBodyCopyFor(
                  urnet::TrialReminderBodyMonthly).key) == urnet::TrialReminderBodyMonthly);
static_assert(std::string_view(subscription_state::ReminderBodyCopyFor(
                  urnet::TrialReminderBody).key) == urnet::TrialReminderBody);

void MainWindow::OpenTrialReminder() {
  present();
  if (!host_.IsLoggedIn() || !shell_) return;
  shell_->Navigate("account");
}

void MainWindow::OpenSidecarNotice(const Glib::VariantBase& target) {
  const auto place = sidecar::PlaceOf(const_cast<GVariant*>(target.gobj()));
  if (!place) return;
  present();
  if (sections_ && sections_->HasScreen(place->route)) {
    sections_->Follow(place->section, {place->route});
  }
}

// The app's actions are on the session bus, so any process can ask this with
// any text: only the devices screen's link, and it only opens the screen and
// names a device; it never acts on one.
void MainWindow::OpenHotspotProxyLink(const Glib::VariantBase& target) {
  GVariant* value = const_cast<GVariant*>(target.gobj());
  if (!value || !g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)) return;
  const std::string link = g_variant_get_string(value, nullptr);
  if (!SdkHost::IsHotspotProxyDevicesLink(link)) return;
  present();
  if (!host_.IsLoggedIn() || !shell_ || !settingsPage_) return;
  shell_->Navigate("settings");
  settingsPage_->OpenHotspotProxySheet();
  // after the controller's open the sheet's show queued
  host_.OpenHotspotProxyLink(link);
}

namespace {

// The plan as the trial family's local notifications (the sdk's
// TrialReminderNotificationPlan: its own kind and key); nullopt for none.
std::optional<urnet::LocalNotificationPlan> TrialReminderNotifications(
    const urnet::TrialReminderPlan& plan) {
  try {
    return urnet::trialReminderNotificationPlan(plan);
  } catch (const std::exception& e) {
    g_warning("trial reminder: the notification plan could not be read: %s", e.what());
    return std::nullopt;
  }
}

}  // namespace

// Linux has no scheduled notification: the reminder the sdk plans is kept
// pending by the connection reminders' timer while the app runs, the tray
// included, and shown when it hands it back; one that never showed is planned
// again at the next run. TrialReminder.hpp has the rules and the limits.
void MainWindow::ApplyTrialReminder() {
  if (!host_.IsLoggedIn()) return;
  const bool enabled =
      prefs::Get<bool>(trial_reminder::kEnabledPrefKey, trial_reminder::kEnabledByDefault);
  const std::optional<urnet::TrialReminderPlan> plan =
      balance_.ReminderPlan(enabled, trialReminder_.scheduledId);
  if (!plan) return;
  // The plan as the family's local notifications, kept by the connection
  // reminders' timer under the family's own key (ReengageHost): a schedule
  // replaces what is pending there, a cancel withdraws it, none leaves it.
  reengage_.ApplyPlan(TrialReminderNotifications(*plan));
  const bool trialKnown = balance_.TrialKnown();
  if (plan->Action != trial_reminder::kActionNone) {
    trial_reminder::Plan step;
    step.action = plan->Action;
    step.cancelId = plan->CancelId;
    std::string title;
    std::string body;
    if (plan->Reminder) {
      const urnet::TrialReminder& reminder = *plan->Reminder;
      step.reminderId = reminder.Id;
      step.fireTimeMillis = reminder.FireTimeMillis;
      // the words now, by the sdk's keys: the title with the day the trial
      // ends, the body with the price the store charges then
      const urnet::TrialStatus trial = reminder.Trial.value_or(urnet::TrialStatus{});
      const subscription_state::Copy& titleCopy = subscription_state::kReminderTitle;
      const subscription_state::Copy& bodyCopy =
          subscription_state::ReminderBodyCopyFor(reminder.BodyKey);
      title = Format(T_(titleCopy.key, titleCopy.english), LocalDate(trial.EndTimeMillis / 1000));
      body = Format(T_(bodyCopy.key, bodyCopy.english),
                    subscription_state::PriceText(trial.HasPrice, trial.PriceAmountMicros,
                                                  trial.PriceCurrency));
    }
    const trial_reminder::Step applied = trial_reminder::Apply(trialReminder_, step, title, body);
    if (!applied.withdrawId.empty()) {
      if (auto app = NotifyingApp()) app->withdraw_notification(applied.withdrawId);
    }
    KeepTrialReminder(applied.kept);
    g_message("trial reminder: %s", plan->Action.c_str());
  } else if (trial_reminder::ShowsNow(trialReminder_, plan->Action, trialKnown)) {
    // its time has come and the sdk, knowing the trial, still plans it: once
    if (PostTrialReminder(*trialReminder_.pending)) {
      KeepTrialReminder(trial_reminder::AfterShown(trialReminder_));
    }
  } else if (trial_reminder::Due(trialReminder_) && !trialKnown) {
    // Due before the tracker knows the trial: the window may sit in the tray,
    // where the store reads balances only for a connect. One read lets the
    // tracker learn it, and its state comes back here.
    balance_.FetchNow();
  }
}

void MainWindow::OnTrialReminderDue() {
  const trial_reminder::Kept kept = trial_reminder::AtItsTime(trialReminder_);
  if (!kept.due) return;  // canceled since, or shown
  trialReminder_ = kept;
  ApplyTrialReminder();
}

// With the default action, a click opens Account (app.trial-reminder,
// OpenTrialReminder).
bool MainWindow::PostTrialReminder(const trial_reminder::Pending& pending) {
  auto app = NotifyingApp();
  if (!app) return false;
  auto notification = Gio::Notification::create(pending.title);
  notification->set_body(pending.body);
  notification->set_default_action(std::string("app.") + kTrialReminderAction);
  app->send_notification(pending.id, notification);
  g_message("trial reminder: shown");
  return true;
}

void MainWindow::KeepTrialReminder(const trial_reminder::Kept& kept) {
  const std::string before = trial_reminder::IdAcrossRuns(trialReminder_);
  trialReminder_ = kept;
  const std::string after = trial_reminder::IdAcrossRuns(trialReminder_);
  if (after != before) prefs::Set(trial_reminder::kShownIdPrefKey, after);
}

void MainWindow::DropTrialReminder() {
  // the pending one went with the connection reminders' (ReengageHost's
  // sign-out drops both families); the one on screen goes here
  if (auto app = NotifyingApp()) {
    if (!trialReminder_.scheduledId.empty()) {
      app->withdraw_notification(trialReminder_.scheduledId);
    }
  }
  KeepTrialReminder(trial_reminder::Kept{});
}

// ---- the device list (ManageDevicesSheet) ---------------------------------------

void MainWindow::ShowManageDevicesSheet(bool forSignIn, const Glib::ustring& message) {
  if (!forSignIn && signedIn_ && !host_.HasAccountSignIn()) {
    WithAccountSignIn([this] { ShowManageDevicesSheet(false, {}); });
    return;
  }
  if (!manageDevicesSheet_) {
    manageDevicesSheet_ = std::make_unique<ManageDevicesSheet>(*this, host_);
    // the Pro features notice above the list: its Get Pro is every Get Pro's
    // path, and the list closing reads the network's proxies again (a removal
    // may have taken a SOCKS or WireGuard proxy with it)
    manageDevicesSheet_->on_get_pro = [this] {
      OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_FEATURE_GATE, URNET_PAYWALL_FEATURE_PROXY_PROTOCOL);
    };
    manageDevicesSheet_->on_closed = [this] { RefreshProFeatures("the device list closed"); };
  }
  manageDevicesSheet_->Open(forSignIn, message);
}

void MainWindow::OfferSignInManageDevices(client_limit::Prompt prompt) {
  const client_limit::Text* body = client_limit::SignInRefusalBody(prompt);
  if (!body) return;
  if (manageDevicesSheet_ && manageDevicesSheet_->IsOpen() && manageDevicesSheet_->ForSignIn()) {
    // a retry of the refused sign-in answered: what it said, above the list
    manageDevicesSheet_->SetMessage(client_limit::BodyText(*body));
    return;
  }
  // The network's client limit refused the sign-in: its device list, where a
  // removal frees a slot and runs the sign-in again (SdkHost keeps it). No Get
  // Pro here: a purchase needs a signed-in account, and the server signs the
  // apps in and holds a free plan at connect, where the notice offers it.
  if (host_.HasRefusedSignIn()) ShowManageDevicesSheet(true, client_limit::BodyText(*body));
}

void MainWindow::OnRefusedSignInRetry(const AuthResult& result) {
  if (result.ok) {
    // Signed in: the auth handler has flipped the view and taken the sheet
    // down. The rest is every sign-in screen's success: the connect.
    StartTunnelUi("sign-in after the device list freed a slot");
    return;
  }
  // refused again: OfferSignInManageDevices has said so already
  if (result.clientLimitPrompt != client_limit::Prompt::None) return;
  if (manageDevicesSheet_ && manageDevicesSheet_->IsOpen() && manageDevicesSheet_->ForSignIn()) {
    manageDevicesSheet_->SetMessage(SignInFailureText(
        result, T_("there_was_an_error_logging_in", "There was an error logging in")));
  }
}

// ---- the Pro features in use (ProFeaturesNotice.hpp) ----------------------------

namespace {
// The network the stored jwt names, "" when it names none or cannot be read.
std::string SignedInNetworkId(SdkHost& host) {
  const std::optional<urnet::ByJwt> byJwt = host.ParseByJwt();
  if (byJwt && byJwt->NetworkId) return *byJwt->NetworkId;
  return std::string();
}
}  // namespace

void MainWindow::OpenProFeatures() {
  if (!host_.IsLoggedIn()) return;
  // The same Api and network again (another sign-in event for this session)
  // keep the controller, and with it the user's close of its notice, and read
  // the list again. Another Api (a network server switch) or another network
  // is another sign-in, whose notice starts over. The jwt is read without
  // waiting on a command, so an unknown network ("") keeps the controller.
  const std::string networkId = SignedInNetworkId(host_);
  const uint64_t api = host_.api().handle();
  if (proFeaturesVc_ && api == proFeaturesApi_ &&
      (networkId.empty() || networkId == proFeaturesNetworkId_)) {
    if (proFeaturesNetworkId_.empty()) proFeaturesNetworkId_ = networkId;
    RefreshProFeatures("a sign-in again");
    return;
  }
  CloseProFeatures();
  proFeaturesApi_ = api;
  proFeaturesNetworkId_ = networkId;
  try {
    urnet::ProFeaturesViewController controller = host_.api().openProFeaturesViewController();
    if (controller) {
      proFeaturesVc_ = std::move(controller);
      auto epoch = proFeaturesEpoch_;
      const uint64_t issued = *epoch;
      // Called on a goroutine of the controller's, and from inside start,
      // refresh and dismissMainNotice on this thread: marshal only. The main
      // loop reads the controller's latest snapshot, so posts that land out of
      // order still show the newest.
      proFeaturesSub_ = proFeaturesVc_->addProFeaturesListener(
          [this, epoch, issued](std::optional<urnet::ProFeaturesSnapshot>) {
            PostToMain([this, epoch, issued] {
              if (*epoch != issued) return;  // closed since: a sign-out, the window's end
              ApplyProFeatures();
            });
          });
      // loads the list, then again every hour until the close
      proFeaturesVc_->start();
      g_message("pro features: the controller is open for this sign-in");
    } else {
      g_warning("pro features: the api opened no controller");
    }
  } catch (const std::exception& e) {
    g_warning("pro features: the controller could not be opened: %s", e.what());
    proFeaturesSub_.reset();
    proFeaturesVc_.reset();
  }
  // the last sign-in's notice goes; the new controller's first snapshot says
  // what shows
  ApplyProFeatures();
}

void MainWindow::CloseProFeatures() {
  // whatever the listener posted before this lands nowhere
  ++*proFeaturesEpoch_;
  proFeaturesSub_.reset();
  if (proFeaturesVc_) {
    try {
      proFeaturesVc_->close();
    } catch (const std::exception& e) {
      g_warning("pro features: close failed: %s", e.what());
    }
    proFeaturesVc_.reset();
  }
  proFeaturesApi_ = 0;
  proFeaturesNetworkId_.clear();
}

void MainWindow::RefreshProFeatures(const char* reason) {
  // nothing while signed out, or with no controller (its open failed: the
  // next sign-in opens one)
  if (!signedIn_ || !proFeaturesVc_) return;
  g_message("pro features: reading the network's proxies again (%s)", reason);
  try {
    proFeaturesVc_->refresh();
  } catch (const std::exception& e) {
    g_warning("pro features: refresh failed: %s", e.what());
  }
}

void MainWindow::ApplyProFeatures() {
  pro_features::Prompt prompt = pro_features::Prompt::None;
  std::string mainPrompt;
  int64_t endTimeMillis = 0;
  pro_features::HostedProxies hosted;
  if (signedIn_ && proFeaturesVc_) {
    try {
      if (const std::optional<urnet::ProFeaturesSnapshot> snapshot = proFeaturesVc_->getSnapshot()) {
        mainPrompt = snapshot->MainPrompt;
        prompt = pro_features::PromptOf(snapshot->MainPrompt);
        if (snapshot->Status && snapshot->Status->HostedProxies) {
          endTimeMillis = snapshot->Status->HostedProxies->EndTime;
          hosted = pro_features::HostedProxiesOf(*snapshot->Status->HostedProxies);
        }
      }
    } catch (const std::exception& e) {
      // the page keeps what it shows; the next change reads again
      g_warning("pro features: reading the snapshot failed: %s", e.what());
      return;
    }
  }
  if (prompt != proFeaturesShown_) {
    proFeaturesShown_ = prompt;
    if (prompt == pro_features::Prompt::None) {
      g_message("pro features: the Connect page's notice is gone");
    } else {
      g_message("pro features: the Connect page shows the notice (\"%s\")", mainPrompt.c_str());
    }
  }
  if (connectPage_) connectPage_->ApplyProFeaturesNotice(pro_features::NoticeFor(prompt), endTimeMillis);
  // the Settings row that leads to hosted proxies, and the Get Pro sheets
  host_.SetHostedProxies(hosted);
  if (settingsPage_) settingsPage_->SetHostedProxiesEntry(hosted.entry);
}

void MainWindow::DismissProFeaturesNotice() {
  if (!proFeaturesVc_) return;
  g_message("pro features: the user closed the Connect page's notice");
  try {
    // withdrawn while its prompt stays the same; the listener brings the
    // snapshot without it
    proFeaturesVc_->dismissMainNotice();
  } catch (const std::exception& e) {
    g_warning("pro features: dismiss failed: %s", e.what());
  }
}

void MainWindow::ObserveProFeaturesFront() {
  // in front of the user: shown, and a toplevel of the app active (what the
  // client limit notification reads as not in the background)
  const bool inFront = windowVisible_ && appFocused_;
  if (inFront == proFeaturesInFront_) return;
  proFeaturesInFront_ = inFront;
  if (inFront) RefreshProFeatures("the window came to the front");
}

void MainWindow::ObserveSettingsFront() {
  // in front of the user as ObserveProFeaturesFront reads it
  const bool inFront = windowVisible_ && appFocused_;
  if (inFront == settingsInFront_) return;
  settingsInFront_ = inFront;
  // an address is confirmed from the mail, outside the app: Settings back in
  // front shows it
  if (inFront && settingsPage_ && shell_ && stack_.get_visible_child_name() == "home" &&
      shell_->CurrentTag() == "settings") {
    settingsPage_->RefreshPreferences();
  }
}

// ---- the slow-internet indicator (SlowInternet.hpp) ---------------------------

// One fixed id, so a post replaces the episode's notification and a withdraw
// always finds it.
constexpr const char* kSlowNoticeId = "slow-internet";

namespace {
// The slow-internet notification's GApplication half; the tracker decides.
// With no default action a click activates the app, which shows the window
// and its pill.
struct SlowNoticeSink {
  void Post(const slow_internet::Notice& notice, bool alerts) {
    auto app = NotifyingApp();
    if (!app) return;
    const slow_internet::NoticeText text =
        slow_internet::ComposeNotice(notice, [](const slow_internet::Copy& copy) {
          return std::string(T_(copy.key, copy.english));
        });
    auto notification = Gio::Notification::create(text.title);
    notification->set_body(text.body);
    // the same episode: in place, without alerting again
    if (!alerts) notification->set_priority(Gio::Notification::Priority::LOW);
    app->send_notification(kSlowNoticeId, notification);
  }
  void Withdraw() {
    if (auto app = NotifyingApp()) app->withdraw_notification(kSlowNoticeId);
  }
};
}  // namespace

slow_internet::Reading MainWindow::SlowShown() const {
  slow_internet::Reading shown = slowReading_;
  // A level the session that measured it no longer stands behind is never
  // shown: signed in, a destination selected and the tunnel bound to the
  // current daemon session, as every other session surface reads it.
  shown.available = slowReading_.available && signedIn_ &&
                    health::SessionUp(reading_.ToSignals(/*disconnectRequested=*/false));
  if (!shown.available) shown.delay = slow_internet::Delay{};
  return shown;
}

void MainWindow::ApplyTransportDelay(const slow_internet::Reading& reading) {
  // SdkHost's order: a reading marshaled late behind a newer one changes nothing
  if (reading.serial <= slowReading_.serial) return;
  slowReading_ = reading;
  ApplySlowInternet();
}

void MainWindow::ApplySlowInternet() {
  const slow_internet::Reading shown = SlowShown();
  // the pill keeps its state while the window is hidden, and moves only on screen
  if (connectPage_) connectPage_->ApplySlowInternet(shown);
  ObserveSlowNotice();
  ScheduleSlowRefresh();
}

void MainWindow::ObserveSlowNotice() {
  slowNoticeTimer_.disconnect();
  const int64_t nowMillis = BootMillis();
  // first the sleep since the last time, which was not slow time
  const int64_t sleptMillis = slowSleep_.Take(SuspendedMillis());
  slowNotice_.Slept(sleptMillis, nowMillis);
  traySlow_.Slept(sleptMillis, nowMillis);
  const slow_internet::Reading shown = SlowShown();
  SlowNoticeSink sink;
  slowNotice_.Observe(shown, slowNotifyEnabled_, nowMillis, sink);
  // the tray is outside the app too: the same dwell, whatever the setting
  traySlow_.Observe(shown, nowMillis);
  PushTraySlow();
  // the dwell moves with time too: observe again at the earlier deadline
  int64_t deadline = slowNotice_.NextDeadlineMillis();
  const int64_t trayDeadline = traySlow_.NextDeadlineMillis();
  if (deadline < 0 || (0 <= trayDeadline && trayDeadline < deadline)) deadline = trayDeadline;
  if (deadline < 0) return;
  const int64_t wait = std::max<int64_t>(0, deadline - nowMillis) + 1;
  slowNoticeTimer_ = Glib::signal_timeout().connect(
      [this]() -> bool {
        // a one-shot that removes itself by returning false: its handle is
        // dropped, never disconnected from inside its own slot
        slowNoticeTimer_ = sigc::connection();
        ObserveSlowNotice();
        return false;
      },
      static_cast<unsigned>(wait));
}

void MainWindow::ScheduleSlowRefresh() {
  if (slow_internet::Level(SlowShown()) <= 0) {
    slowRefreshTimer_.disconnect();
    return;
  }
  // While slow the pill shows the numbers (it follows the level): with the
  // window up they are read sooner; behind it, for the notification.
  const unsigned seconds =
      windowVisible_ ? slow_internet::kPillRefreshSeconds : slow_internet::kRefreshSeconds;
  if (slowRefreshTimer_.connected() && seconds == slowRefreshSeconds_) return;
  slowRefreshTimer_.disconnect();
  slowRefreshSeconds_ = seconds;
  slowRefreshTimer_ = Glib::signal_timeout().connect_seconds(
      [this]() -> bool {
        // a one-shot that removes itself by returning false: its handle is
        // dropped, never disconnected from inside its own slot. A changed
        // reading comes back through the handler on a later turn.
        slowRefreshTimer_ = sigc::connection();
        host_.RefreshTransportDelay();
        ScheduleSlowRefresh();
        return false;
      },
      seconds);
}

void MainWindow::PushTraySlow() {
  const slow_internet::TraySlowTracker::View& view = traySlow_.view();
  const int level = view.level;
  std::string text;
  if (view.line) text = T_(view.line->key, view.line->english);
  if (on_tray_slow &&
      (!traySlowPushed_ || level != traySlowLevel_ || text != traySlowText_)) {
    traySlowPushed_ = true;
    traySlowLevel_ = level;
    traySlowText_ = text;
    on_tray_slow(level, text);
  }
}

void MainWindow::SetSlowInternetNotify(bool on) {
  slowNotifyEnabled_ = on;
  ObserveSlowNotice();
}

void MainWindow::WithdrawSlowInternetNotice() {
  // the app is ending: nothing posts from here on
  slowNotifyEnabled_ = false;
  ObserveSlowNotice();
}

// ---- in-app re-engagement (ReengageHost) ----------------------------------------

void MainWindow::OnAutostartLaunch() { reengage_.AutostartLaunched(); }

void MainWindow::OpenFromReengageReminder(const Glib::VariantBase& target) {
  reengage_.ReminderOpened(target);
  // the reminder says one tap connects: the window opens where that tap is
  if (signedIn_ && shell_) shell_->Navigate("connect");
  present();
}

void MainWindow::NoteAppEnding() {
  reengage_.Ending();
  crashReportPrompt_.Ending();
}

namespace {
// The clock the balance store stamps its fetches with. It runs through a
// suspend: a balance read before one is old after it.
int64_t BalanceClockMillis() { return BootMillis(); }
}  // namespace

bool MainWindow::ConnectBlockedByBalance(const char* gesture, std::function<void()> retry) {
  // the balance recovery runs a refused press again, and a press the gate
  // admitted after its balance read runs: neither is a new press
  if (retryingRefusedConnect_) return false;
  const std::shared_ptr<urnet::ConnectStartGate> gate = host_.StartGate();
  // no network space yet: nothing to gate
  if (!gate) return false;
  // the gate answers at once, or reads a stale balance and answers on the
  // sdk's thread; a newer press, a disconnect or a sign-out ends this one
  const uint64_t check = ++balanceCheck_;
  std::string admission;
  try {
    admission = gate->admitConnect(gesture, [this, check](std::string answer) {
      PostToMain([this, check, answer] { OnStartGateAnswered(check, answer); });
    });
  } catch (const std::exception& e) {
    g_warning("connect: the start gate did not answer (%s); starting", e.what());
    return false;
  }
  if (admission == urnet::ConnectAdmissionAdmitted) {
    // this press replaces one still waiting on the balance
    ClearBalanceRecovery();
    return false;
  }
  if (admission == urnet::ConnectAdmissionWaiting) {
    // nothing starts until the sdk has read the balance, and the tap shows
    // connecting meanwhile, so the next press ends the wait
    g_message("connect: reading the balance before starting");
    pendingConnect_ = std::move(retry);
    balanceCheckPending_ = true;
    NoteTap(connect_tap::Pending::Connect);
    // CAPTURE STARTS AT CONNECT (owner rule 2026-12-16; connect/CODESTYLE.md):
    // the user's traffic is held from this press on, while the balance is read
    // (up to 5 s) and the start runs after it. The service installs the
    // floor the start installs anyway, before the wait; the start queued on
    // ADMITTED takes it over, and BLOCKED or an unanswered end releases it.
    host_.HoldForStartGate();
    return true;
  }
  ShowStartBlocked(std::move(retry));
  // a press before this one may have waited, and its hold is this press's now
  host_.ReleaseStartGateHold();
  return true;
}

void MainWindow::OnStartGateAnswered(uint64_t check, const std::string& admission) {
  // a newer press, a disconnect or a sign-out replaced this one
  if (!balanceCheckPending_ || check != balanceCheck_) return;
  balanceCheckPending_ = false;
  std::function<void()> retry = std::move(pendingConnect_);
  pendingConnect_ = nullptr;
  if (admission == urnet::ConnectAdmissionAdmitted) {
    // this press replaces one still waiting on the balance, and starts past
    // the gate, which has answered it
    ClearBalanceRecovery();
    retryingRefusedConnect_ = true;
    if (retry) retry();
    retryingRefusedConnect_ = false;
    return;
  }
  if (admission == urnet::ConnectAdmissionBlocked) {
    ShowStartBlocked(std::move(retry));
    // Out of balance, nothing starts: the hold the wait had (HoldForStartGate)
    // is lifted, and the machine is back as it was before the press. Not the
    // user's Disconnect: the kill switch arms nothing here. After
    // ShowStartBlocked, so the tap leaves Connecting before the upgrade opens.
    host_.ReleaseStartGateHold();
    return;
  }
  // ended unanswered: the tap shows the reading again
  if (pendingTap_ == connect_tap::Pending::Connect && !host_.CommandsBusy()) {
    NoteTap(connect_tap::Pending::None);
  }
  // and nothing starts, so nothing stays held for it
  host_.ReleaseStartGateHold();
}

void MainWindow::ShowStartBlocked(std::function<void()> retry) {
  // nothing is started; the press opens the way to add balance instead, in
  // front of the user even when it came from the tray with the window hidden
  g_message("connect: not started, the account is out of balance; opening the upgrade path");
  // a start that waited on its balance goes back to the reading first, so the
  // upgrade path never opens over "Connecting"
  if (pendingTap_ == connect_tap::Pending::Connect && !host_.CommandsBusy()) {
    NoteTap(connect_tap::Pending::None);
  }
  // the refused press waits on the balance and runs again by itself once it is back
  balanceRecovery_.StartRefused(retry, BalanceClockMillis());
  ApplyBalanceRecoveryLines();
  present();
  // the out-of-data route; this opening, and only this one, says when the
  // free data refreshes
  OpenOutOfDataUpsell(UpsellOpening::BlockedPress,
                      data_info::UpgradeShowsFreeRefresh(true, balance_.IsPro()));
}

void MainWindow::CancelBalanceCheck() {
  balanceCheckPending_ = false;
  ++balanceCheck_;
  pendingConnect_ = nullptr;
  // the sdk's read goes on for the balance, and starts nothing
  if (const std::shared_ptr<urnet::ConnectStartGate> gate = host_.StartGate()) {
    try {
      gate->cancelStartWait();
    } catch (const std::exception& e) {
      g_warning("connect: the start gate could not end the wait: %s", e.what());
    }
  }
  // the start that waited on it shows connecting no more
  if (pendingTap_ == connect_tap::Pending::Connect && !host_.CommandsBusy()) {
    NoteTap(connect_tap::Pending::None);
  }
}
void MainWindow::FeedStartGate() {
  const std::shared_ptr<urnet::ConnectStartGate> gate = host_.StartGate();
  if (!gate) {
    if (connectPage_) connectPage_->SetStartGateUpgrade(false);
    return;
  }
  try {
    gate->setContractInsufficientBalance(reading_.insufficientBalance);
    gate->setAccountPro(balance_.IsPro());
    gate->setConfirmingPurchase(balance_.IsPolling());
    if (balance_.HasFetched()) {
      // the read as the store last made it, with its age on the store's clock
      gate->setAccountBalance(balance_.AvailableByteCount(), balance_.PendingByteCount(),
                              balance_.IsPro(),
                              std::max<int64_t>(0, BalanceClockMillis() - balance_.FetchedAtMillis()));
    }
    // with nothing connected, the main control is the upgrade on what the
    // gate holds now (urnet::connectMainControlFor)
    if (connectPage_) {
      connectPage_->SetStartGateUpgrade(gate->getOutOfBalance() || gate->getBalanceExhausted());
    }
  } catch (const std::exception& e) {
    g_warning("connect: the start gate could not be told the balance: %s", e.what());
  }
}

void MainWindow::ClearBalanceRecovery() {
  balanceRecovery_.Clear();
  ApplyBalanceRecoveryLines();
}

void MainWindow::ObserveDataLimit() {
  dataLimit_ = dataLimitGate_.Observe(reading_.insufficientBalance, balance_.HasFetched(),
                                      balance_.IsPro(), balance_.IsPolling());
  if (connectPage_) {
    connectPage_->SetBalancePlan(balance_.IsPro(), dataLimit_, balance_.IsPolling());
  }
}

balance_notice::Signals MainWindow::BalanceSignals() const {
  balance_notice::Signals signals;
  signals.insufficientBalance = reading_.insufficientBalance;
  signals.pro = balance_.IsPro();
  signals.polling = balance_.IsPolling();
  signals.connectRequested = reading_.destinationSelected;
  signals.dataLimit = dataLimit_;
  std::optional<balance_notice::DaemonCapture> daemon;
  if (daemonStatus_) {
    daemon = balance_notice::DaemonCapture{daemonStatus_->tunnel_state == ctl::TunnelState::Up,
                                           daemonStatus_->routes_installed};
    signals.floorInForce = daemonStatus_->kill_switch == ctl::KillSwitchState::Armed ||
                           daemonStatus_->kill_switch == ctl::KillSwitchState::Connected;
  }
  signals.captured = balance_notice::Captured(reading_.tunnelBound, daemon);
  return signals;
}

balance_notice::AccountBalance MainWindow::CurrentAccountBalance() const {
  balance_notice::AccountBalance balance;
  balance.known = balance_.HasFetched();
  balance.pro = balance_.IsPro();
  balance.availableBytes = balance_.AvailableByteCount();
  balance.openTransferBytes = balance_.PendingByteCount();
  balance.fetchedAtMillis = balance_.FetchedAtMillis();
  return balance;
}

void MainWindow::ApplyBalanceRecoveryLines() {
  if (!connectPage_) return;
  connectPage_->ApplyBalanceRecovery(
      balance_notice::RecoveryLinesFor(BalanceSignals(),
                                       balance_notice::OutOfBalanceKindFor(CurrentAccountBalance()),
                                       balanceRecovery_.State()),
      balance_.PendingByteCount());
}

void MainWindow::ObserveBalanceRecovery() {
  const balance_notice::Signals signals = BalanceSignals();
  auto step = balanceRecovery_.Observe(balance_notice::Gate(signals), signals.connectRequested,
                                       CurrentAccountBalance(), BalanceClockMillis());
  ApplyBalanceRecoveryLines();
  if (step.kind == balance_notice::RecoveryStepKind::None) return;
  g_message("connect: the balance is back; retrying the connect it blocked");
  ShowToast(stack_, T_("insufficient_balance_reconnecting", "Data is available again. Reconnecting…"));
  // past the gate, and not as a new press (which would end the wait and
  // refill the retries): the recovery decided on a fresh balance already
  retryingRefusedConnect_ = true;
  if (step.kind == balance_notice::RecoveryStepKind::Start) {
    if (step.target) step.target();
  } else if (const auto location = host_.SelectedLocation()) {
    host_.Connect(location);
  } else {
    host_.ConnectBestAvailable();
  }
  retryingRefusedConnect_ = false;
}

void MainWindow::OpenDataInfo() {
  if (!dataInfoSheet_) dataInfoSheet_ = std::make_unique<DataInfoSheet>(*this, balance_);
  dataInfoSheet_->Open();
}

void MainWindow::OpenUpgrade(std::string entryPoint, std::string feature) {
  // A guest pays first and adds a sign-in after (OfferGuestSignIn), once its
  // server takes the payment. Until then it adds the sign-in first (every
  // upgrade entry point lands here): the gate lifts once the server's `guest`
  // turns false, and the conversion then continues here to the upgrade it was
  // opening.
  if (balance_.SignsInFirst()) {
    DivertGuestToConversion([this, entryPoint, feature] { OpenUpgrade(entryPoint, feature); });
    return;
  }
  if (!upgradeSheet_) {
    upgradeSheet_ = std::make_unique<UpgradeSheet>(*this, host_, balance_);
    // the server refused the checkout for a guest network the balance had not
    // reported yet: the conversion, then the upgrade once it is done
    upgradeSheet_->on_guest_sign_in_required = [this] {
      DivertGuestToConversion([this] { OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_OTHER, ""); });
    };
  }
  // the paywall impression, once for this opening
  host_.events().PaywallShown(entryPoint, feature, balance_.OfferActive());
  upgradeSheet_->Open(nextUpgradeFreeRefresh_);
}

void MainWindow::OpenCryptoInvoice() {
  // A guest whose payment the server refuses, as in OpenUpgrade: with no invoice
  // in progress the sheet opens on the card and coin options
  // (UpgradeSheet::OpenInvoice). The conversion first, then the invoice once
  // a sign-in is added (windows MainWindow::ShowCryptoInvoice parity).
  if (balance_.SignsInFirst()) {
    DivertGuestToConversion([this] { OpenCryptoInvoice(); });
    return;
  }
  if (!upgradeSheet_) {
    upgradeSheet_ = std::make_unique<UpgradeSheet>(*this, host_, balance_);
    upgradeSheet_->on_guest_sign_in_required = [this] {
      DivertGuestToConversion([this] { OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_OTHER, ""); });
    };
  }
  upgradeSheet_->OpenInvoice();
}

void MainWindow::OpenPlanChange() {
  if (!planChangeSheet_) {
    planChangeSheet_ = std::make_unique<PlanChangeSheet>(*this, host_);
    planChangeSheet_->on_closed = [this](plan_change::Leave left) {
      if (!host_.IsLoggedIn()) return;
      // yearly now, or a payment that was sent and not answered, or one that
      // failed: the pane and its notices say which
      balance_.FetchNow();
      balance_.RefreshSubscriptionState();
      // no monthly card plan to change any more: the plans, as Get Pro opens
      // them
      if (left == plan_change::Leave::OpenPlans) OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_GET_PRO, "");
    };
  }
  planChangeSheet_->Open();
}

void MainWindow::OpenCryptoPayment(std::string entryPoint) {
  // a guest whose payment the server refuses, as in OpenUpgrade: the conversion
  // first, then the crypto payment once a sign-in is added
  if (balance_.SignsInFirst()) {
    DivertGuestToConversion([this, entryPoint] { OpenCryptoPayment(entryPoint); });
    return;
  }
  if (!upgradeSheet_) {
    upgradeSheet_ = std::make_unique<UpgradeSheet>(*this, host_, balance_);
    upgradeSheet_->on_guest_sign_in_required = [this] {
      DivertGuestToConversion([this] { OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_OTHER, ""); });
    };
  }
  // the paywall impression, once for this opening: the payment failed notice's
  // Pay with crypto sends payment_failed, as android and apple tag it, and the
  // Account button's year a get_pro. A payment already going on
  // opens on its invoice, not the plans: no impression, as Account's Payment
  // in progress makes none.
  if (!crypto_pay::InvoiceInProgress(host_.CryptoInvoice().State())) {
    host_.events().PaywallShown(entryPoint, "", balance_.OfferActive());
  }
  upgradeSheet_->OpenCrypto();
}

void MainWindow::ApplyCryptoInvoiceRow() {
  if (!accountPage_) return;
  const crypto_pay::InvoiceView& invoice = host_.CryptoInvoice().State();
  // the coin's network line, the SDK's, looked up as its labels are
  const crypto_pay::CoinLine& network = invoice.lines.networkLine;
  accountPage_->ApplyCryptoInvoice(crypto_pay::InvoiceInProgress(invoice),
                                   LabelText(network.key, network.english));
}

void MainWindow::ApplyCryptoRowViewer() {
  const bool viewer = cryptoRowShown_ && !WindowSuspended();
  if (viewer == cryptoRowViewer_) return;
  cryptoRowViewer_ = viewer;
  if (viewer) {
    host_.CryptoInvoice().AddVisibleViewer();
  } else {
    host_.CryptoInvoice().RemoveVisibleViewer();
  }
}

bool MainWindow::WindowSuspended() {
#if GTK_CHECK_VERSION(4, 12, 0)
  return gtk_window_is_suspended(GTK_WINDOW(gobj()));
#else
  return false;
#endif
}

void MainWindow::ScheduleCryptoPaidFollowUp() {
  if (crypto_pay::StageOf(host_.CryptoInvoice().State()) != crypto_pay::InvoiceStage::Paid) return;
  if (cryptoPaidFollowUp_.connected()) return;
  // after every subscriber has had this change: the sheet showing the invoice
  // claims it first (its subscription is younger than this window's)
  cryptoPaidFollowUp_ = Glib::signal_idle().connect([this] {
    DeliverPaidCryptoInvoice();
    return false;
  });
}

void MainWindow::DeliverPaidCryptoInvoice() {
  CryptoInvoiceHost& invoices = host_.CryptoInvoice();
  const crypto_pay::InvoiceView& invoice = invoices.State();
  // only a paid invoice with a refund code that no sheet delivered: one
  // without a code opens nothing, as before
  if (!crypto_pay::PaidFollowUpDue(invoice, invoices.PaidClaimed(invoice.intentId))) return;
  if (!upgradeSheet_) {
    upgradeSheet_ = std::make_unique<UpgradeSheet>(*this, host_, balance_);
    upgradeSheet_->on_guest_sign_in_required = [this] {
      DivertGuestToConversion([this] { OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_OTHER, ""); });
    };
  }
  // the success, not the plans: no paywall impression. The sheet claims the
  // invoice and reports it completed (UpgradeSheet::OpenPaidSuccess)
  if (upgradeSheet_->OpenPaidSuccess()) return;
  // a card purchase on screen in the sheet is not interrupted: the success
  // follows once the sheet is closed
  cryptoPaidRetry_.disconnect();
  cryptoPaidRetry_ = upgradeSheet_->signal_hide().connect([this] {
    cryptoPaidRetry_.disconnect();
    ScheduleCryptoPaidFollowUp();
  });
}

LocationsSheet& MainWindow::Locations() {
  if (!locationsSheet_) {
    locationsSheet_ = std::make_unique<LocationsSheet>(*this, host_);
    locationsSheet_->on_open_manage_devices = [this] { ShowManageDevicesSheet(false, {}); };
  }
  return *locationsSheet_;
}

void MainWindow::OpenLocationChooser() {
  Locations().Open();
}

void MainWindow::OpenAdvanced() {
  if (!advancedSheet_) {
    advancedSheet_ = std::make_unique<AdvancedSheet>(*this, host_);
    advancedSheet_->is_pro = [this] { return balance_.IsPro(); };
    // the exit type is Pro: the paywall as any feature gate opens it, about
    // unique_exit for Unique IP; Residential exits only has no schema feature
    // (android and windows send the gate without one)
    advancedSheet_->on_upgrade = [this](bool uniqueExit) {
      OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_FEATURE_GATE,
                  uniqueExit ? URNET_PAYWALL_FEATURE_UNIQUE_EXIT : "");
    };
    // Settings' list, over the editor, as the backup chooser opens
    advancedSheet_->on_open_excluded_locations = [this] {
      if (settingsPage_) settingsPage_->ShowExcludedExitLocationsSheet(advancedSheet_.get());
    };
    advancedSheet_->on_pick_backup = [this] {
      // the backup the editor's snapshot holds, and the pick to its controller
      Locations().OpenToPickBackup(
          *advancedSheet_, advancedSheet_->FixedIpBackup(),
          [this](const std::optional<urnet::ConnectLocation>& location) {
            if (advancedSheet_) advancedSheet_->SetFixedIpBackup(location);
          });
    };
  }
  advancedSheet_->Open();
}

void MainWindow::OpenProviderLocations() {
  if (!providerLocationsSheet_) {
    providerLocationsSheet_ =
        std::make_unique<ProviderLocationsSheet>(*this, host_, locationOverride_.get());
  }
  providerLocationsSheet_->Open();
}

void MainWindow::SyncLocationOverrideTarget() {
  if (!locationOverride_) return;
  auto list = host_.ConnectedProviderLocations();
  if (!list) {
    // tunnel down: never report a city we are not exiting through
    locationOverride_->SetTarget(false, nullptr);
    return;
  }
  const std::vector<ProviderLocationRow> rows = MapConnectedProviderLocations(*list);
  const int index = OldestPlottableIndex(rows);
  if (index < 0) {
    locationOverride_->SetTarget(true, nullptr);
    return;
  }
  const ProviderLocationRow& row = rows[static_cast<size_t>(index)];
  LocationOverrideTarget target;
  target.clientId = row.clientId;
  target.label = PlaceLabel(row);
  target.lat = row.lat;
  target.lon = row.lon;
  locationOverride_->SetTarget(true, &target);
}

void MainWindow::ApplyStats(const LiveStats& stats) {
  auto rate = [](int64_t bps) -> std::string {
    double v = static_cast<double>(bps);
    const char* u = "bps";
    if (v >= 1e9) { v /= 1e9; u = "Gbps"; }
    else if (v >= 1e6) { v /= 1e6; u = "Mbps"; }
    else if (v >= 1e3) { v /= 1e3; u = "Kbps"; }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f %s", v, u);
    return buf;
  };
  if (connectPage_) connectPage_->ApplyStats(stats);
  if (earningsPage_) earningsPage_->ApplyProvideState(stats);  // the provide row + gate
  // the status strip: traffic (+ the Advanced raw field); the provider is the
  // Connect page's row (on_location_rendered)
  if (shell_) {
    if (stats.connected) {
      shell_->SetStatusTraffic("↓ " + rate(stats.downBitsPerSecond) +
                               "  ↑ " + rate(stats.upBitsPerSecond));
    } else {
      shell_->SetStatusTraffic(T_("site_app_no_traffic", "No traffic yet"));
    }
    shell_->SetStatusRaw(stats.connectionStatus.empty() ? Glib::ustring(T_("adv_none", "none"))
                                                        : Glib::ustring(stats.connectionStatus));
  }
}

void MainWindow::ApplyStatusStripDetails() {
  if (!shell_) return;
  // signed out there is no jwt to read, and the read would say so on stderr
  auto byJwt = host_.IsLoggedIn() ? host_.ParseByJwt() : std::nullopt;
  // the jwt's network name is filtered for display (DisplayText.hpp)
  const std::string networkName =
      byJwt ? SanitizeExternalDisplayText(byJwt->NetworkName) : std::string();
  shell_->SetStatusNetwork(balance_.IsGuest() || networkName.empty()
                               ? Glib::ustring(T_("guest", "Guest"))
                               : Glib::ustring(networkName));
  // a session to disconnect from: a DeviceRemote still bound over the current
  // control session outlives a Disconnect, and is not one
  const bool haveSession = health::SessionUp(reading_.ToSignals(/*disconnectRequested=*/false));
  switch (status_strip::SessionWordFor(haveSession)) {
    case status_strip::SessionWord::Tunnel:
      shell_->SetStatusSession(T_("adv_mode_tunnel", "tunnel"));
      break;
    case status_strip::SessionWord::None:
      shell_->SetStatusSession(T_("adv_none", "none"));
      break;
  }
  std::optional<status_strip::RouteFacts> facts;
  if (daemonStatus_) {
    facts = status_strip::RouteFacts{daemonStatus_->routes_installed, daemonStatus_->dns_applied,
                                     daemonStatus_->kill_switch == ctl::KillSwitchState::Armed,
                                     daemonStatus_->connecting};
  }
  switch (status_strip::RoutesWordFor(haveSession, facts)) {
    case status_strip::RoutesWord::Unknown:
      shell_->SetStatusRoutes(T_("adv_none", "none"));
      break;
    case status_strip::RoutesWord::Off:
      shell_->SetStatusRoutes(T_("off", "Off"));
      break;
    case status_strip::RoutesWord::KillSwitchArmed:
      shell_->SetStatusRoutes(T_("adv_routes_kill_switch_armed", "off, kill switch armed"));
      break;
    case status_strip::RoutesWord::DnsNotApplied:
      shell_->SetStatusRoutes(T_("adv_routes_dns_degraded", "on, dns not applied"));
      break;
    case status_strip::RoutesWord::On:
      shell_->SetStatusRoutes(T_("on", "On"));
      break;
    case status_strip::RoutesWord::Connecting:
      // the block of a connect in flight, in the words the Connect page uses
      // for it (owner decision 2026-12-18)
      shell_->SetStatusRoutes(T_("connecting_status_indicator", "Connecting to providers"));
      break;
  }
  const std::string rpc = status_strip::RpcText(haveSession, host_.RpcHostPort());
  shell_->SetStatusRpc(rpc.empty() ? Glib::ustring(T_("adv_none", "none")) : Glib::ustring(rpc));
}

// ---- the Pro celebration ----------------------------------------------------
// One flight at a time; the overlay itself declines to start while a flight
// is in the air or when animations are off, so the callers stay simple.
void MainWindow::LaunchProCelebration() {
  if (proCelebration_) proCelebration_->Launch();
}

// The upgrade's celebration held while the buyer had a paid coin invoice's
// refund code in front of them plays once nothing holds it: the success view
// that showed the code was closed.
void MainWindow::PlayHeldProCelebration() {
  // a sign-out (or another account) since it was held drops it, unplayed
  if (proCelebrationHold_.Play(host_.CryptoInvoice().CelebrationHeld(),
                               host_.CryptoInvoice().Session())) {
    LaunchProCelebration();
  }
}

}  // namespace urnw
