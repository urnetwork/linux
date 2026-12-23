// Subscription balance store — an almost-literal port of the apple
// SubscriptionBalanceViewModel (apple/app/network/Shared/ViewModels/
// SubscriptionBalanceViewModel.swift):
//
//   * Api::subscriptionBalance -> used / pending / available / start bytes and
//     current_subscription -> isPro. There is no SDK view controller for the
//     subscription balance (AccountViewController only wraps
//     walletValidateAddress), so this store calls the Api directly, exactly
//     like the mac view model it ports.
//   * a 30s background poll while the network is not Pro (it drives the usage
//     bar), gated on window visibility so a hidden tray window doesn't churn;
//   * one read in flight at a time, with a 20 s deadline (BalanceReadGate): a
//     read with no answer by then counts as failed, so the plan and the
//     figures show the failure with Try again and the next read may start. A
//     lost answer used to keep every later read out for the session, and the
//     figures on "Loading..." (monitor alert 213);
//   * a 5s confirmation poll with a 2-MINUTE DEADLINE for right after a
//     checkout or a redeemed balance code: the purchase reaches the server
//     asynchronously (Stripe webhook), so we poll to bridge the gap — and give
//     up loudly instead of spinning forever when a webhook is lost. The
//     deadline is a budget of ACTIVE polling time, not wall clock
//     (ConfirmationPollGate): the confirmation poll and its budget pause
//     while the window is hidden OR the app has lost focus (a hosted
//     checkout keeps the window visible behind the browser for well over
//     2 minutes) and resume — with an immediate poll — when both are back.
//     A Pro confirmation that lands after a give-up still clears the
//     timed-out state.
//   * Pro is the sdk's decision (urnet::SubscriptionProTracker): the stored
//     jwt's Pro claim before the first fetch, the server's answer from then
//     on. When the two disagree (an upgrade AND a lapse both go stale in the
//     jwt) the jwt is refreshed (Device::refreshToken) once per stored jwt.
//     That refresh renews the client token, not the stored network jwt, so
//     asking on every read and re-deriving Pro from the unchanged claim on
//     the refresh ping-ponged Pro and re-read the balance as fast as the api
//     answered (support inbox 8211).
//   * the referral program is the sdk's (urnet::ReferralCodeViewController,
//     owner 2026-12-08: "Fix now, through the SDK"): one controller per
//     signed-in session, opened on the Api (this app has no device while it
//     is disconnected) by Start and closed by Stop. It polls the code, its
//     counts and the terms while the window is visible, decides their load
//     state, looks up the referral network and links or unlinks it; this
//     store republishes its snapshot on the main loop and keeps only the
//     celebrations' per-network baseline.
//   * the subscription state is the sdk's (urnet::SubscriptionStateTracker,
//     owner 2026-11-30): one tracker per session, made by Start and closed by
//     Stop, fed every balance this store reads. It decides the payment failed
//     notice from the balance, reads GET /subscription/details itself for a
//     free trial, and plans the trial reminder. Its listener fires on any
//     thread; its state is read again on the main loop.
//
// All state lives on the GTK main loop: SDK callbacks marshal through
// PostToMain, the timers are Glib main-loop timeouts, and the UI reads the
// accessors directly. SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <glibmm/main.h>

#include "BalanceReadGate.hpp"
#include "ConfirmationPollGate.hpp"
#include "CryptoPay.hpp"
#include "DataPlanAlerts.hpp"
#include "GuestConversion.hpp"
#include "PricePresentation.hpp"
#include "SdkHost.hpp"

namespace urnw {

// A batch of newly observed referrals for the local network. `isFirst` marks
// the crowning: the count went from zero to earned, which gets the full-screen
// celebration; later batches get the gold snackbar.
struct ReferralCelebration {
  int64_t joined = 0;
  bool isFirst = false;
};

class SubscriptionBalanceStore {
 public:
  // Fired on the GTK main loop after any state change.
  using ChangedHandler = std::function<void()>;
  // Fired on the GTK main loop when the tracker's subscription state changed.
  using SubscriptionStateHandler = std::function<void()>;
  using ReferralCelebrationHandler = std::function<void(const ReferralCelebration&)>;
  // A link's or an unlink's outcome (urnet::ReferralNetworkUpdateOutcome*), on
  // the GTK main loop.
  using ReferralNetworkUpdateHandler = std::function<void(const std::string& outcome)>;
  using LowDataWarningHandler = std::function<void(const urnet::LowDataWarning&)>;
  using LowDataWarningEndedHandler = std::function<void()>;

  explicit SubscriptionBalanceStore(SdkHost& host);
  ~SubscriptionBalanceStore();

  // Login: seed Pro/Guest from the stored jwt (offline read), fetch once, and
  // start the 30s background poll when not Pro (mac parity: a Pro network with
  // balance does not poll). Opens the session's referral controller.
  void Start();
  // Logout: stop the timers, invalidate in-flight fetches, clear the state,
  // and close the referral controller.
  void Stop();

  // The tray-app visibility gate (MainWindow::windowVisible_): the background
  // timers and the referral controller's poll are stopped while the window is
  // hidden and resync on show.
  void SetWindowVisible(bool visible);
  // Whether any of the app's windows is active (MainWindow tracks the
  // toplevels). Only the confirmation poll follows focus; the background poll
  // and the referral controller keep the visibility gate.
  void SetAppFocused(bool focused);

  void FetchNow();
  // Reads the Stripe prices' trial again (FetchStripeTrial): a payment came in,
  // or a card payment was refused, after which the account may have had its one
  // trial.
  void ReadTrialAgain();
  // Fetch the balance now and call done(true) when a fresh result landed, or
  // done(false) when the read failed. A read already in flight is shared. Not
  // called after Stop(), and never without a session (done(false) at once).
  void FetchBalanceThen(std::function<void(bool ok)> done);

  // Hand the stored jwt to the Pro decision after a jwt refresh (the sdk's
  // jwt-refresh listener). Its claim counts only before the first fetch: once
  // the server answered, Pro stays the server's until the next fetch, and the
  // refresh's unchanged claim never flips it back. Must be called on the GTK
  // main thread.
  void OnJwtRefreshed();

  // The upgrade/redeem confirmation poll: 5s interval, 2 minutes of active
  // (visible and focused) polling before it gives up. `alreadyPro`: the network
  // was Pro before this payment, so Pro ends neither the poll nor its give-up;
  // the caller, who hears of the credit, stops it (StopConfirmationPolling).
  void StartConfirmationPolling(bool alreadyPro = false);
  void ClearPurchaseConfirmationTimeout();
  // The purchase being confirmed was refused (the upgrade sheet's card
  // payment report, CardPaymentReport.hpp): nothing will land, so the
  // confirmation ends now. Unlike a give-up it raises no timed-out flag (and
  // clears one a give-up raised), since nothing is on its way; the
  // background poll takes over again. Emits when it changed anything.
  void StopConfirmationPolling();

  bool IsPro() const { return isPro_; }
  // The sdk's decision of what the plan value shows
  // (urnet::SubscriptionProTracker getShownPlan): "pro" or "free" as the
  // server answered (Pro also by a Pro claim before it does), else "unknown",
  // while the first read is on its way and after it failed, never Free
  // (account_plan::PlanViewFor; support inbox 4074).
  std::string ShownPlan() const { return proTracker_.getShownPlan(); }
  // the last read failed, and none has loaded since (getLastReadFailed)
  bool PlanReadFailed() const { return proTracker_.getLastReadFailed(); }
  bool IsGuest() const { return isGuest_; }
  // A guest whose payment the server refuses adds a sign-in before it pays; one
  // whose server takes the payment (guest_can_pay) pays first, and is asked
  // after (AsksGuestSignIn). The sheets that sell gate on this one.
  bool SignsInFirst() const { return GuestSignsInFirst(isGuest_, guestCanPay_); }
  // the current subscription's store family (urnet::classifySubscriptionStore:
  // "stripe", "apple", "google", "crypto" for a one-time USDC, Zcash or
  // Monero year, which never renews, "gift" for a gift code's year of Pro,
  // which never renews either, or "other"), "" without a subscription. A gift
  // gives way to another store that is still active (PlanStoreFamily).
  const std::string& SubscriptionStoreFamily() const { return subscriptionStoreFamily_; }
  // Set once when a free -> paid upgrade is first detected (mac
  // didDetectUpgradeToPro), so the app can reset provide mode to never at the
  // upgrade (the user can opt back in after). Stays up for the session; the
  // observer applies the side effect once.
  bool DidDetectUpgradeToPro() const { return didDetectUpgradeToPro_; }
  bool IsPolling() const { return gate_.Confirming(); }
  bool PurchaseConfirmationTimedOut() const { return purchaseConfirmationTimedOut_; }
  bool HasFetched() const { return hasFetched_; }
  int64_t UsedByteCount() const { return usedByteCount_; }
  int64_t PendingByteCount() const { return pendingByteCount_; }
  int64_t AvailableByteCount() const { return availableByteCount_; }
  int64_t StartBalanceByteCount() const { return startBalanceByteCount_; }
  // When the balance above was fetched, on BootMillis (0 before the first
  // fetch).
  int64_t FetchedAtMillis() const { return fetchedAtMillis_; }

  // ---- the referral program (the session's urnet::ReferralCodeViewController) ----
  // The controller's snapshot as last read on the main loop: the code, its
  // counts and the terms with their load state (load_state,
  // urnet::ReferralLoad*), and the referral network (referral_network_state,
  // urnet::ReferralNetworkState*). Every screen draws it as it is. Empty
  // without a session.
  const urnet::ReferralSnapshot& Referral() const { return referral_; }
  // Try again for the code and its counts (a failed read goes back to loading
  // while the read is out).
  void RetryReferral();
  // A screen that shows the code or its counts opened: read them now, while
  // the window shows (the controller's Start while it polls).
  void RefreshReferral();
  // A screen that shows the referral network opened, or its Try again: look
  // it up.
  void RefreshReferralNetwork();
  // Link the referral network whose code the update sheet holds, or unlink
  // it. The controller normalizes the code and refuses (false, and `done`
  // never runs) an incomplete code, an unlink of a network that is not
  // linked, or a second change while one is in flight; `done` gets the
  // outcome on the main loop, never after a sign-out.
  bool UpdateReferralNetwork(const std::string& code, ReferralNetworkUpdateHandler done);
  bool UnlinkReferralNetwork(ReferralNetworkUpdateHandler done);

  // The plan response's price tier (standard/regional, from the storefront
  // country the server resolved), the network's welcome offer and the
  // experiment assignments (mmm/onboarding/PLAN.md). Defaults until fetched.
  // The tier's yearly trial is the Stripe prices' instead (FetchStripeTrial):
  // 0 until they answer.
  const PriceTierView& Tier() const { return tier_; }
  // Whether a page has the button that pays the yearly plan at once, without
  // its trial, for the plan and method chosen on it (SkipTrialButton.hpp; the
  // sdk's urnet::StripeSkipTrialButton*, from those Stripe prices).
  std::string SkipTrialButtonFor(bool yearly, bool card) const;
  const OfferView& Offer() const { return offer_; }
  bool OfferActive() const { return offer_.active; }
  // the variant for an experiment surface ("" when unassigned)
  std::string ExperimentVariant(const std::string& surface) const;
  std::string ExperimentId(const std::string& surface) const;
  // A freshly issued offer (POST /onboarding/offer/issue) lands here so every
  // plan surface prints it before the next poll.
  void SetOffer(const urnet::OnboardingOffer& offer);
  // The network has a welcome offer, in any state: the plan response carried
  // one, or an issue answered with one (plan_alerts::OutOfDataRoute). False
  // for a network never issued the offer, and before the first read.
  bool OfferIssued() const { return offerIssued_; }

  // The coin selector a plan surface offers beside Card (mmm/ZCASH-CONTRACT.md
  // §6.1, mmm/BTCPAY.md §17.6): the SDK's urnet::cryptoPaymentTabs over the
  // balance result's two lists, crypto_assets (the coins it sells now) and
  // crypto_unavailable_assets (the coins that are on but cannot be quoted
  // now, shown greyed instead of left out), for the one plan a coin would buy
  // there (crypto_pay::CoinPlan); each coin with the SDK's network line. The
  // SDK decides whether there is a selector: empty, which leaves Card alone,
  // before the first fetch, from a server that lists no coin, and on an SDK
  // error.
  std::vector<crypto_pay::PaymentTabView> PaymentTabs(const std::string& plan) const;
  // The renewal notice of a one-time crypto year is due now
  // (urnet::cryptoTermNoticeDue over the balance result's crypto_term:
  // term_end_time <= now < grace_end_time), and the grace's end it names
  // (RFC 3339, "" without a term).
  bool CryptoTermNoticeDue() const;
  std::string CryptoTermGraceEnd() const;
  // The crypto term's paid end (RFC 3339, "" without a term): a crypto year's
  // renewal is never asked for before it (plan_alerts::ProEndingPromptFrom).
  std::string CryptoTermEnd() const;
  // ---- the Pro plan's windows (GET /subscription/details) ----
  // Each store's window of Pro with its renewal, for the Pro ending notice
  // (plan_alerts::NonRenewingProEnd): read once a session while the plan is
  // Pro and not a guest's, then again at most every 12 hours with a balance
  // read (plan_alerts::DetailsDue; 10 minutes after a read that failed).
  // nullopt until a read answered this session, and after a sign-out.
  const std::optional<std::vector<plan_alerts::ProWindow>>& ProWindows() const {
    return proWindows_;
  }
  // ---- the subscription state (the session's urnet::SubscriptionStateTracker) ----
  // The payment failed notice: a free trial's first charge or a renewal its
  // store is still retrying. nullopt for none, and before the tracker's first
  // state.
  const std::optional<urnet::PaymentFailedNotice>& PaymentFailed() const {
    return subscriptionState_.PaymentFailed;
  }
  // The other-plan notice: a crypto payment was credited beside another plan,
  // whose renewal we turned off or the user has to cancel. nullopt for none,
  // and once the user closed it.
  const std::optional<urnet::OtherPlanNotice>& OtherPlan() const {
    return subscriptionState_.OtherPlan;
  }
  // The button that sells Pro for the plan shown (urnet::BuyProOffer): someone
  // with Pro can add a year or change a monthly card plan to yearly. nullopt
  // for none, and without a session.
  std::optional<urnet::BuyProOffer> BuyPro() const;
  // The key of the line under the button that buys a plan, "" for none: it
  // starts when the time already paid for ends (urnet::BuyProPlanNoteFor).
  std::string PlanNote(bool yearly, bool card) const;
  // A sign-out would lose what a guest paid for, so the app asks first (the
  // tracker's AsksBeforeSignOut), also once the request below was put off.
  bool AsksBeforeSignOut() const;
  // A guest that has paid is asked to add a sign-in now: right after the
  // payment, and at every start until there is one or the user puts it off.
  bool AsksGuestSignIn() const;
  // Put off for this start: the next start asks again.
  void PutOffGuestSignIn();
  // The email or phone `user` added whose code was never entered, "" for none:
  // the request goes on with that code instead of asking for a sign-in again.
  std::string GuestSignInCodeUserAuth(const std::optional<urnet::NetworkUser>& user) const;
  // The user closed the other-plan notice: it stays closed on this device.
  void CloseOtherPlanNotice();
  // The free trial's status, nullopt outside a trial and before the tracker's
  // first state.
  const std::optional<urnet::TrialStatus>& Trial() const { return subscriptionState_.Trial; }
  // The trial is known (SubscriptionState.TrialKnown): the tracker read a
  // balance that shows no plan, or the details too. Until then no Trial says
  // nothing, and the reminder plan leaves the reminder as it is.
  bool TrialKnown() const { return subscriptionState_.TrialKnown; }
  // What the app does with its trial reminder now (the tracker's
  // TrialReminderPlan): `enabled` is Settings' switch, `scheduledReminderId`
  // the id scheduled last ("" for none). nullopt without a session.
  std::optional<urnet::TrialReminderPlan> ReminderPlan(bool enabled,
                                                       const std::string& scheduledReminderId) const;
  // A screen that shows the plan opened (Account): the tracker reads the
  // details again.
  void RefreshSubscriptionState();

  void SetChangedHandler(ChangedHandler h) { onChanged_ = std::move(h); }
  // Fired after the changed handler of the same change.
  void SetSubscriptionStateHandler(SubscriptionStateHandler h) {
    onSubscriptionState_ = std::move(h);
  }
  // Fired on the GTK main loop when a loaded referral snapshot shows new
  // referrals over the persisted per-network baseline (the first observation
  // only records the baseline, so pre-existing referrals never celebrate).
  void SetReferralCelebrationHandler(ReferralCelebrationHandler h) {
    onReferralCelebration_ = std::move(h);
  }
  // Fired on the GTK main loop, after the changed handler of the same balance,
  // when the sdk says to warn about it: little data is left (once per threshold
  // per balance period). The sdk decides off the main loop
  // (SdkHost::DecideLowDataWarning), so it lands a moment after that balance's
  // changed handler, and never after a sign-out or a new session.
  void SetLowDataWarningHandler(LowDataWarningHandler h) { onLowDataWarning_ = std::move(h); }
  // Fired the same way with each balance that has new data since the last
  // warning showed: the warning is over (SdkHost::DecideLowDataWarning).
  void SetLowDataWarningEndedHandler(LowDataWarningEndedHandler h) {
    onLowDataWarningEnded_ = std::move(h);
  }

 private:
  void MaybeCelebrateReferrals(int64_t count);
  // A new referral controller for the session on the host's Api, after
  // closing the last; polling while the window shows.
  void OpenReferral();
  // Closes the controller (its listener first, so nothing more is posted for
  // it) and shows the default snapshot in place of its own.
  void CloseReferral();
  // Reads the controller's snapshot on the main loop; a loaded one feeds the
  // celebrations and the terms the royal sheets print.
  void ReadReferral();
  // no controller: the sdk's default snapshot, and its terms
  void ShowDefaultReferral();
  // Wraps `done` for the controller: marshals the outcome to the main loop,
  // dropped after a sign-out or a new session.
  urnet::ReferralNetworkUpdateCallback ReferralOutcomeTo(ReferralNetworkUpdateHandler done);
  void FetchSubscriptionBalance();
  // Read `read`'s deadline passed: when it is still the read in flight it is
  // given up as failed (BalanceReadGate::Expire), as an error answer is.
  void ExpireRead(uint64_t read);
  // A read failed (an error, no result, or its deadline): the sdk's decision
  // turns the plan and the figures failed until a balance loads.
  void NoteReadFailed();
  // After a read's answer or its deadline: the confirmation poll's checks, the
  // changed handler, and the FetchBalanceThen callers, with `ok`.
  void FinishRead(bool ok);
  // The yearly plan's free trial from the server's Stripe prices
  // (Api::stripePrices, read by urnet::stripeYearlyTrialDays) into
  // tier_.yearlyTrialDays: asked with each balance read until the server
  // answers once per session (a failed call is asked again), then emitted, with
  // the line about that trial (urnet::stripeTrialNoteKey, tier_.trialNoteKey) and
  // the answer itself for SkipTrialButtonFor. The app keeps no trial number of its own.
  void FetchStripeTrial();
  // Reads those prices again once the balance's paid_time_end changed: the
  // server gives a card year no trial while time already paid for runs, so a
  // payment changes its answer. The app never works the trial out itself.
  void ReadTrialAgainAfterAPayment(const std::optional<std::string>& paidTimeEnd);
  void UpdateIsPro(bool isPro);  // mac updateIsPro: flips the polling mode
  // GET /subscription/details while plan_alerts::DetailsDue says so, into
  // proWindows_ (emits when it answered)
  void ReadProDetailsIfDue();
  // the 30s background poll; `fetchNow` reads at once too (not when Pro just
  // changed on a read: that read is the fresh one)
  void StartBackgroundPolling(bool fetchNow = true);
  // hands the stored jwt to proTracker_ (an empty read changes nothing)
  void TrackStoredJwt();
  void ResumeConfirmationPolling();
  // deadline spent: stop, flag timed-out, fall back to the background poll
  void GiveUpConfirmationPolling();
  void StopPolling();  // both timers + the confirmation (mac stopPolling)
  bool IsSupporterWithBalance() const { return isPro_ && availableByteCount_ > 0; }
  void Emit();
  // A new tracker for the session on the host's Api, after closing the last.
  void OpenSubscriptionState();
  // Closes the tracker (no read starts after, an answer in flight is dropped)
  // and forgets its state.
  void CloseSubscriptionState();
  // Reads the tracker's state on the main loop, after its listener fired.
  void ReadSubscriptionState();

  SdkHost& host_;
  ChangedHandler onChanged_;
  SubscriptionStateHandler onSubscriptionState_;
  ReferralCelebrationHandler onReferralCelebration_;
  LowDataWarningHandler onLowDataWarning_;
  LowDataWarningEndedHandler onLowDataWarningEnded_;

  // Invalidates in-flight fetch callbacks across Stop()/Start() (logout must
  // not let a stale result repopulate the next session's state).
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);

  bool started_ = false;
  bool windowVisible_ = false;
  // the balance read in flight and its deadline's timer
  BalanceReadGate readGate_;
  sigc::connection readDeadline_;
  bool trialLoading_ = false;  // FetchStripeTrial in flight
  bool trialRead_ = false;     // the server answered this session's FetchStripeTrial
  std::optional<urnet::StripePricesResult> stripePrices_;  // its answer; nullopt before it
  uint64_t trialSerial_ = 0;   // moves on with each read, and past one a payment made old
  // the last balance's paid_time_end, "" for none; nullopt before this
  // session's first balance
  std::optional<std::string> paidTimeEnd_;
  bool errorFetching_ = false;
  bool hasFetched_ = false;

  // the sdk's Pro and jwt refresh decision; isPro_ is its GetIsPro, and
  // ShownPlan its GetShownPlan, which a failed read (BalanceFailed) moves
  // from loading to failed before the server's first answer
  urnet::SubscriptionProTracker proTracker_ = urnet::newSubscriptionProTracker();
  bool isPro_ = false;
  // IsGuestNetwork(jwtGuest_, serverGuest_): the jwt's GuestMode claim (a
  // refresh clears it) or the server's `guest` (no login method, read live)
  bool isGuest_ = false;
  bool jwtGuest_ = false;
  bool serverGuest_ = false;
  bool guestCanPay_ = false;  // the server takes a guest's payment (guest_can_pay)
  std::string subscriptionStoreFamily_;
  bool didDetectUpgradeToPro_ = false;

  int64_t usedByteCount_ = 0;
  int64_t pendingByteCount_ = 0;
  int64_t availableByteCount_ = 0;
  int64_t startBalanceByteCount_ = 0;
  int64_t fetchedAtMillis_ = 0;
  // FetchBalanceThen callers waiting on the read in flight
  std::vector<std::function<void(bool)>> fetchWaiters_;

  // the session's referral controller and its listener; none without a
  // session. Unlike the balance poll its poll never stops for Pro (referrals
  // keep landing either way): only the window's visibility stops it.
  std::optional<urnet::ReferralCodeViewController> referralVc_;
  std::optional<urnet::Sub> referralSub_;
  // its snapshot as last read on the main loop; the sdk's default snapshot
  // (the display default terms) without a session
  urnet::ReferralSnapshot referral_;

  PriceTierView tier_;
  OfferView offer_;
  bool offerIssued_ = false;  // OfferIssued
  // the Pro plan's windows (ProWindows), when the next read is due (monotonic
  // ms, nullopt: at the next balance read while Pro) and a read in flight
  std::optional<std::vector<plan_alerts::ProWindow>> proWindows_;
  std::optional<int64_t> detailsNextReadAtMillis_;
  bool detailsLoading_ = false;
  std::vector<urnet::ExperimentAssignment> experiments_;
  // the balance result's crypto payment fields, as the server sent them (the
  // term's asset among them, which nothing here reads: no surface names the
  // coin a year was paid with)
  std::optional<urnet::CryptoPaymentAssetList> cryptoAssets_;
  std::optional<urnet::CryptoPaymentAssetList> cryptoUnavailableAssets_;
  std::optional<urnet::CryptoTerm> cryptoTerm_;

  // the session's tracker and its listener; none without a session
  std::optional<urnet::SubscriptionStateTracker> stateTracker_;
  std::optional<urnet::Sub> stateTrackerSub_;
  // its state as last read on the main loop; empty without a session
  urnet::SubscriptionState subscriptionState_;

  // polling (mac: backgroundPollingTimer / pollingTimer / pollingDeadline).
  // The gate holds whether a confirmation runs and its budget, which only
  // elapses while the poll timer runs (visible and focused).
  sigc::connection backgroundTimer_;
  sigc::connection pollingTimer_;
  ConfirmationPollGate gate_{kConfirmationBudgetMillis};
  bool purchaseConfirmationTimedOut_ = false;
  bool confirmingAlreadyPro_ = false;  // StartConfirmationPolling's alreadyPro
};

}  // namespace urnw
