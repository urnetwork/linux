// SPDX-License-Identifier: MPL-2.0
#include "SubscriptionBalance.hpp"

#include "ReferralRoyalty.hpp"

#include "GuestConversion.hpp"

#include "AccountPlanRows.hpp"
#include "AppPrefs.hpp"
#include "CryptoPay.hpp"
#include "ManageSubscription.hpp"
#include "SuspendClock.hpp"
#include "UsageBarReferralRow.hpp"

#include <algorithm>
#include <cstdio>
#include <string_view>
#include <utility>

#include <glib.h>
#include <glibmm/datetime.h>

#include "Ui.hpp"  // PostToMain

namespace urnw {

// AccountPlanRows.hpp reads the sdk's plan values by their text
static_assert(std::string_view(urnet::ShownPlanPro) == account_plan::kShownPlanPro);
static_assert(std::string_view(urnet::ShownPlanFree) == account_plan::kShownPlanFree);
static_assert(std::string_view(urnet::ShownPlanUnknown) == account_plan::kShownPlanUnknown);
// ...and ManageSubscription.hpp a gift year's store family
static_assert(std::string_view(urnet::SubscriptionStoreGift) == kStoreFamilyGift);
// ...and UsageBarReferralRow.hpp the referral controller's load states
static_assert(std::string_view(urnet::ReferralLoadLoaded) == kReferralLoadLoaded);
static_assert(std::string_view(urnet::ReferralLoadFailed) == kReferralLoadFailed);

namespace {
constexpr unsigned kBackgroundPollingSeconds = 30;   // mac backgroundPollingInterval
// mac pollingInterval. The give-up budget (kConfirmationBudgetMillis, mac
// maxPollingDuration) is ACTIVE polling time: it pauses with this poll while
// the window is hidden or the app is unfocused (ConfirmationPollGate).
constexpr unsigned kConfirmationPollingSeconds = 5;

// This app sells crypto for Pro in every build (the upgrade sheet's coins,
// CryptoPay.hpp), so the payment failed notice may offer it: the sdk says when.
constexpr bool kCryptoPaySupported = true;

// monotonic milliseconds for the gate (never jumps with the wall clock, and
// stops in a suspend: the budget only counts while the poll runs)
int64_t NowMillis() { return g_get_monotonic_time() / 1000; }

// An RFC 3339 time as unix seconds, nullopt when it does not parse.
std::optional<int64_t> UnixSeconds(const std::string& rfc3339) {
  if (rfc3339.empty()) return std::nullopt;
  const Glib::DateTime when = Glib::DateTime::create_from_iso8601(rfc3339);
  if (!when) return std::nullopt;
  return static_cast<int64_t>(when.to_unix());
}

// A window of the sdk's gift family (the Pro ending notification's, parity P7).
bool GiftStore(const std::string& store) {
  try {
    return urnet::classifySubscriptionStore(store) == urnet::SubscriptionStoreGift;
  } catch (const std::exception& e) {
    g_warning("balance: the store %s could not be classified: %s", store.c_str(), e.what());
    return false;
  }
}
}  // namespace

// The referral snapshot a screen draws with no controller (signed out, or a
// preview): the sdk's default, loading with the display default terms, never
// a zero value ("0 GiB/day", "0 / 0").
static urnet::ReferralSnapshot DefaultReferral() {
  try {
    if (auto snapshot = urnet::defaultReferralSnapshot()) return *snapshot;
  } catch (const std::exception& e) {
    g_warning("balance: the default referral snapshot could not be read: %s", e.what());
  }
  return urnet::ReferralSnapshot{};
}

SubscriptionBalanceStore::SubscriptionBalanceStore(SdkHost& host) : host_(host) {
  ShowDefaultReferral();
}

// No controller: the default snapshot, and its terms for the royal sheets.
void SubscriptionBalanceStore::ShowDefaultReferral() {
  referral_ = DefaultReferral();
  SetCurrentReferralTerms(ReferralTerms{referral_.max_referrals, referral_.bonus_gib_per_day,
                                        referral_.referred_bonus_gib_per_day});
}

SubscriptionBalanceStore::~SubscriptionBalanceStore() {
  // a read or a state change posted before this lands nowhere
  ++*epoch_;
  CloseSubscriptionState();
  CloseReferral();
  backgroundTimer_.disconnect();
  pollingTimer_.disconnect();
  readDeadline_.disconnect();
}

void SubscriptionBalanceStore::Emit() {
  if (onChanged_) onChanged_();
}

void SubscriptionBalanceStore::Start() {
  ++*epoch_;
  started_ = true;
  hasFetched_ = false;
  errorFetching_ = false;
  purchaseConfirmationTimedOut_ = false;
  confirmingAlreadyPro_ = false;
  didDetectUpgradeToPro_ = false;
  subscriptionStoreFamily_.clear();
  usedByteCount_ = pendingByteCount_ = availableByteCount_ = startBalanceByteCount_ = 0;
  fetchedAtMillis_ = 0;
  // the epoch bump orphans a read in flight; a FetchBalanceThen waiter is
  // served by this session's first read instead
  readGate_.Reset();
  readDeadline_.disconnect();
  trialLoading_ = false;
  trialRead_ = false;
  stripePrices_.reset();
  paidTimeEnd_.reset();
  // the coins and the crypto term belong to the network the fetch answers
  // for, and so do the subscription state and the referral program: a
  // tracker and a controller of this session's, after the epoch bump, so the
  // last ones' posts land nowhere
  cryptoAssets_.reset();
  cryptoUnavailableAssets_.reset();
  cryptoTerm_.reset();
  // the welcome offer and the Pro plan's windows are the network's too: the
  // details are read again once this session's plan is Pro
  offerIssued_ = false;
  proWindows_.reset();
  detailsNextReadAtMillis_.reset();
  detailsLoading_ = false;
  OpenSubscriptionState();
  OpenReferral();

  // Offline Pro: the jwt's Pro (and GuestMode) claims are readable without a
  // network call. The sdk's decision reads a Pro claim until the first fetch
  // lands; a claim of Free is not shown as Free until then (ShownPlan).
  serverGuest_ = false;
  guestCanPay_ = false;
  proTracker_.reset();
  TrackStoredJwt();
  isPro_ = proTracker_.getIsPro();
  if (auto byJwt = host_.ParseByJwt()) {
    jwtGuest_ = byJwt->GuestMode;
  } else {
    jwtGuest_ = false;
  }
  isGuest_ = IsGuestNetwork(jwtGuest_, serverGuest_);

  if (windowVisible_) {
    if (!isPro_) {
      StartBackgroundPolling();  // fetches immediately, then every 30s
    } else {
      FetchNow();  // Pro networks don't poll (mac parity), but the bar needs data once
    }
  }
  // a connect waiting on a read (FetchBalanceThen) gets one with the window hidden too
  if (!fetchWaiters_.empty()) FetchSubscriptionBalance();
  Emit();
}

void SubscriptionBalanceStore::Stop() {
  ++*epoch_;  // drop in-flight results
  started_ = false;
  StopPolling();
  readGate_.Reset();
  readDeadline_.disconnect();
  trialLoading_ = false;
  trialRead_ = false;
  stripePrices_.reset();
  paidTimeEnd_.reset();
  hasFetched_ = false;
  proTracker_.reset();
  isPro_ = false;
  isGuest_ = false;
  jwtGuest_ = false;
  serverGuest_ = false;
  guestCanPay_ = false;
  subscriptionStoreFamily_.clear();
  didDetectUpgradeToPro_ = false;
  usedByteCount_ = pendingByteCount_ = availableByteCount_ = startBalanceByteCount_ = 0;
  fetchedAtMillis_ = 0;
  fetchWaiters_.clear();
  cryptoAssets_.reset();
  cryptoUnavailableAssets_.reset();
  cryptoTerm_.reset();
  offerIssued_ = false;
  proWindows_.reset();
  detailsNextReadAtMillis_.reset();
  detailsLoading_ = false;
  // the session's tracker and referral controller close with it (one each
  // per signed-in session)
  CloseSubscriptionState();
  CloseReferral();
  purchaseConfirmationTimedOut_ = false;
  Emit();
}

void SubscriptionBalanceStore::SetWindowVisible(bool visible) {
  const bool wasVisible = windowVisible_;
  windowVisible_ = visible;
  // the gate banks the confirmation budget on hide and re-arms it on show
  const bool resume = gate_.SetVisible(visible, NowMillis());
  if (!visible) {
    // Do not keep periodic main-loop wakeups merely to discover that the
    // window is still hidden. The referral controller stops its poll; a read
    // in flight still lands.
    backgroundTimer_.disconnect();
    pollingTimer_.disconnect();
    if (referralVc_) {
      try {
        referralVc_->stop();
      } catch (const std::exception& e) {
        g_warning("balance: the referral poll could not be stopped: %s", e.what());
      }
    }
    return;
  }
  if (!started_ || wasVisible) return;
  // the referral code and counts are read now, then every 30 s while shown
  // (Pro networks too: referrals keep landing either way)
  if (referralVc_) {
    try {
      referralVc_->start();
    } catch (const std::exception& e) {
      g_warning("balance: the referral poll could not be started: %s", e.what());
    }
  }
  if (gate_.Confirming()) {
    // immediate poll with the banked budget, unless the app is still unfocused
    if (resume) ResumeConfirmationPolling();
    return;
  }
  if (!isPro_) {
    StartBackgroundPolling();  // fetches immediately, then every 30s
  } else {
    // A Pro network — including supporter-with-balance, whose periodic polls
    // the stop rule below silences — still refreshes ONCE per window
    // show/focus, so an upgrade or a lapse is picked up when the user comes
    // back to a tray-resident app.
    FetchNow();
  }
}

void SubscriptionBalanceStore::SetAppFocused(bool focused) {
  const bool resume = gate_.SetFocused(focused, NowMillis());
  if (!gate_.Running()) {
    // focus loss (paying in the browser looks exactly like this): the
    // confirmation poll and its budget pause; the background poll is not
    // confirming and keeps its visibility gate
    pollingTimer_.disconnect();
    return;
  }
  if (resume && started_) ResumeConfirmationPolling();
}

void SubscriptionBalanceStore::FetchNow() {
  if (!started_) return;
  FetchSubscriptionBalance();
}

void SubscriptionBalanceStore::FetchBalanceThen(std::function<void(bool ok)> done) {
  // a connect right after sign-in (or on launch) can come before Start()
  if (!started_ && !host_.IsLoggedIn()) {
    done(false);
    return;
  }
  fetchWaiters_.push_back(std::move(done));
  FetchSubscriptionBalance();
}

void SubscriptionBalanceStore::OnJwtRefreshed() {
  if (!started_) return;
  auto byJwt = host_.ParseByJwt();
  if (!byJwt) return;
  const bool before = isPro_;
  const bool guestBefore = isGuest_;
  const std::string shownPlanBefore = proTracker_.getShownPlan();
  // The refresh renewed the client token; the stored jwt is usually the one
  // read before, and the sdk's decision keeps Pro the server's once a fetch
  // answered. Re-deriving Pro from its claim here flipped Pro back, and the
  // poll that switched on read the balance again at once (support inbox 8211).
  TrackStoredJwt();
  UpdateIsPro(proTracker_.getIsPro());  // only before the first fetch
  // a refresh signs the jwt without GuestMode; the server's guest still holds
  jwtGuest_ = byJwt->GuestMode;
  isGuest_ = IsGuestNetwork(jwtGuest_, serverGuest_);
  // the plan can change without Pro (another network's jwt starts over)
  if (isPro_ != before || isGuest_ != guestBefore ||
      proTracker_.getShownPlan() != shownPlanBefore) {
    Emit();
  }
}

void SubscriptionBalanceStore::TrackStoredJwt() {
  if (const std::string byJwt = host_.StoredClaimsJwt(); !byJwt.empty()) {
    proTracker_.setJwt(byJwt);
  }
}

// mac updateIsPro: Pro stops all polling; a lapse back to free restarts the
// background poll. Not with a read at once: Pro changes on a read (or, before
// the first one, with the stored jwt), so the balance is fresh.
void SubscriptionBalanceStore::UpdateIsPro(bool isPro) {
  if (isPro == isPro_) return;
  isPro_ = isPro;
  StopPolling();
  if (!isPro) StartBackgroundPolling(/*fetchNow=*/false);
}

void SubscriptionBalanceStore::FetchStripeTrial() {
  if (trialRead_ || trialLoading_) return;
  trialLoading_ = true;
  const uint64_t read = ++trialSerial_;
  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  // no storefront on the desktop: Stripe prices from the server's own reading
  host_.api().stripePrices(
      "", [this, epoch, issued, read](std::optional<urnet::StripePricesResult> result,
                                      std::optional<std::string> err) {
        PostToMain([this, epoch, issued, read, result = std::move(result), err = std::move(err)]() mutable {
          // logged out (or re-logged-in) since, or a payment came after it
          if (*epoch != issued || read != trialSerial_) return;
          trialLoading_ = false;
          if (err || !result) {
            if (err) std::fprintf(stderr, "[balance] stripe prices failed: %s\n", err->c_str());
            return;  // asked again with the next read
          }
          trialRead_ = true;
          // the sdk's reading: 0 (no trial words) for refused prices or none
          tier_.yearlyTrialDays = urnet::stripeYearlyTrialDays(result);
          tier_.trialNoteKey = urnet::stripeTrialNoteKey(result);
          stripePrices_ = std::move(result);
          Emit();
        });
      });
}

std::string SubscriptionBalanceStore::SkipTrialButtonFor(bool yearly, bool card) const {
  return urnet::stripeSkipTrialButton(stripePrices_, PlanName(yearly), card);
}

void SubscriptionBalanceStore::ReadTrialAgainAfterAPayment(const std::optional<std::string>& paidTimeEnd) {
  const std::string end = paidTimeEnd.value_or(std::string());
  // the first balance is as old as the first prices
  const bool changed = paidTimeEnd_ && *paidTimeEnd_ != end;
  paidTimeEnd_ = end;
  if (changed) ReadTrialAgain();
}

void SubscriptionBalanceStore::ReadTrialAgain() {
  ++trialSerial_;  // an answer from before is dropped
  trialLoading_ = false;
  trialRead_ = false;
  FetchStripeTrial();
}

void SubscriptionBalanceStore::FetchSubscriptionBalance() {
  // one read in flight: its answer, or its deadline, serves a caller meanwhile
  const uint64_t read = readGate_.Begin();
  if (read == 0) return;
  // the plan cards' trial, until the server has stated it this session
  FetchStripeTrial();
  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  // CONTRACT rule 3: 20 s and then a verdict. An answer that never comes back
  // fails the read here, and the next poll or Try again starts another.
  readDeadline_.disconnect();
  readDeadline_ = Glib::signal_timeout().connect(
      [this, epoch, issued, read] {
        if (*epoch == issued) ExpireRead(read);
        return false;  // once
      },
      static_cast<unsigned int>(kBalanceReadDeadlineMillis));
  // the storefront variant of the balance call: the same balance plus the
  // price tier, the welcome offer and the experiment assignments. There is no
  // storefront on the desktop, so the server resolves the tier from billing
  // or the request's country (an estimate until the card's country is known).
  host_.api().subscriptionBalanceForStorefront(
      "", [this, epoch, issued, read](std::optional<urnet::SubscriptionBalanceResult> result,
                                      std::optional<std::string> err) {
        PostToMain([this, epoch, issued, read, result = std::move(result),
                    err = std::move(err)] {
          if (*epoch != issued) return;  // logged out (or re-logged-in) since
          const bool ok = !err && result;
          if (err) std::fprintf(stderr, "[balance] fetch failed: %s\n", err->c_str());
          const BalanceReadGate::Answer answer = readGate_.Answered(read, ok);
          // the deadline is the read in flight's: it goes once that one answered
          if (!readGate_.InFlight()) readDeadline_.disconnect();
          // a failure its deadline reported already, or a balance older than
          // the one shown
          if (answer == BalanceReadGate::Answer::Drop) return;
          if (!ok) {
            NoteReadFailed();
          } else {
            errorFetching_ = false;
            hasFetched_ = true;
            fetchedAtMillis_ = BootMillis();
            availableByteCount_ = result->balance_byte_count;
            pendingByteCount_ = result->open_transfer_byte_count;
            // the SDK's rule: never below 0 (the three counts are sampled on
            // their own, and the raw difference can go negative)
            usedByteCount_ = urnet::usedBalanceByteCount(result);
            startBalanceByteCount_ = result->start_balance_byte_count;
            if (result->price_tier) {
              tier_.name = result->price_tier->name.empty() ? kPriceTierStandard
                                                            : result->price_tier->name;
              if (0 < result->price_tier->yearly_usd) tier_.yearly = result->price_tier->yearly_usd;
              if (0 < result->price_tier->monthly_usd) tier_.monthly = result->price_tier->monthly_usd;
              if (!result->price_tier->currency.empty()) tier_.currency = result->price_tier->currency;
            }
            ReadTrialAgainAfterAPayment(result->paid_time_end);
            if (result->onboarding_offer) {
              SetOffer(*result->onboarding_offer);
            } else {
              // never issued: the out-of-data upsell issues it (DataPlanAlerts.hpp)
              offer_.active = false;
              offerIssued_ = false;
            }
            experiments_.clear();
            if (result->experiments) {
              for (const auto& a : *result->experiments) experiments_.push_back(a);
            }
            // the enabled coins (omitted when none, and by an older server, so
            // no crypto method is offered then), the ones that are on but
            // cannot be quoted now (greyed in the selector), and a one-time
            // crypto year whose grace has not ended
            cryptoAssets_ = result->crypto_assets;
            cryptoUnavailableAssets_ = result->crypto_unavailable_assets;
            cryptoTerm_ = result->crypto_term;
            // Every balance read, the background poll's included, goes to the
            // session's tracker: the payment failed notice is its reading of
            // payment_past_due, and it reads the details for a trial when due.
            // A change of its state comes back through its listener.
            if (stateTracker_) {
              try {
                stateTracker_->updateBalance(result);
              } catch (const std::exception& e) {
                g_warning("balance: the subscription state could not take the balance: %s",
                          e.what());
              }
            }
            // every plan response goes to the in-app re-engagement rules: the
            // reminder test's arm and the dated "what changed" items
            if (const auto reengage = host_.Reengage()) {
              try {
                reengage->setPlan(result);
              } catch (const std::exception& e) {
                std::fprintf(stderr, "[balance] re-engagement plan failed: %s\n", e.what());
              }
            }

            // The server is the source of truth for Pro: `current_subscription`
            // is non-nil exactly when the network is Pro. The jwt's Pro claim
            // is baked in at issue time, so it goes stale on BOTH an upgrade
            // and a lapse; the sdk decides when to refresh it (below).
            const bool serverIsPro = result->current_subscription.has_value();
            // no login method on the network (a legacy guest), read live by
            // the server: right even after a refresh cleared the jwt claim
            serverGuest_ = result->guest.value_or(false);
            isGuest_ = IsGuestNetwork(jwtGuest_, serverGuest_);
            // only a server that takes a guest's payment says so
            guestCanPay_ = result->guest_can_pay.value_or(false);
            // A gift year is the plan's store only while no other store is
            // active: a subscriber who pays and redeems a gift keeps that
            // store's controls (ManageSubscription.hpp PlanStoreFamily).
            std::vector<std::string> activeFamilies;
            if (result->subscriptions) {
              for (const auto& subscription : *result->subscriptions) {
                activeFamilies.push_back(urnet::classifySubscriptionStore(subscription.store));
              }
            }
            subscriptionStoreFamily_ = PlanStoreFamily(
                serverIsPro ? urnet::classifySubscriptionStore(result->current_subscription->store)
                            : std::string(),
                activeFamilies);
            if (serverIsPro && !confirmingAlreadyPro_) {
              // A Pro confirmation resolves an earlier confirmation give-up,
              // even when it lands late (background poll, next window focus):
              // the upgrade sheet recovers TimedOut -> Success off this flip.
              purchaseConfirmationTimedOut_ = false;
            }
            if (serverIsPro && !isPro_) {
              // free -> paid: signal the upgrade so provide mode resets to
              // never once (mac didDetectUpgradeToPro; MainWindow applies it)
              didDetectUpgradeToPro_ = true;
            }
            // The sdk's decision (urnet::SubscriptionProTracker): Pro is the
            // server's from here on, and a claim that disagrees asks for one
            // refresh per stored jwt. The refresh renews the client token and
            // leaves the stored jwt as it was, so asking on every read was
            // the ping-pong of support inbox 8211. A stored jwt renewed since
            // (it renews on its own schedule) is read again here.
            TrackStoredJwt();
            const bool refreshJwt = proTracker_.balanceLoaded(serverIsPro);
            UpdateIsPro(proTracker_.getIsPro());
            if (refreshJwt) host_.RefreshJwt();
            // a Pro plan's windows, for whether it renews (the Pro ending
            // notice): once a session, then at most every 12 hours
            ReadProDetailsIfDue();
            // little data left: the sdk says when, once per threshold per
            // balance period, and remembers it in the LocalState. It only
            // informs; nothing disconnects. And the warning that showed is
            // over once new data arrived. The sdk decides under the
            // LocalState's auth lock, which a write of the stored sign-in holds
            // through its sync to disk, so the decision is made off the main
            // loop (SdkHost::DecideLowDataWarning) and lands here after this
            // balance's publish below; a sign-out or a new session since drops
            // it, as it drops a fetch.
            host_.DecideLowDataWarning(
                *result, [this, epoch, issued](std::optional<urnet::LowDataWarning> lowDataWarning,
                                               bool lowDataWarningEnded) {
                  if (*epoch != issued) return;
                  if (lowDataWarning) {
                    if (onLowDataWarning_) onLowDataWarning_(*lowDataWarning);
                  } else if (lowDataWarningEnded && onLowDataWarningEnded_) {
                    onLowDataWarningEnded_();
                  }
                });
          }
          FinishRead(ok);
        });
      });
}

void SubscriptionBalanceStore::ExpireRead(uint64_t read) {
  if (!readGate_.Expire(read)) return;
  std::fprintf(stderr, "[balance] fetch failed: no answer after %llds\n",
               static_cast<long long>(kBalanceReadDeadlineMillis / 1000));
  NoteReadFailed();
  FinishRead(false);
}

void SubscriptionBalanceStore::NoteReadFailed() {
  errorFetching_ = true;
  // before the server's first answer the plan turns failed, with Try again,
  // never Free, and the figures turn failed with it; FinishRead's Emit
  // repaints them
  proTracker_.balanceFailed();
}

void SubscriptionBalanceStore::FinishRead(bool ok) {
  // confirmation poll bookkeeping. mac runs these checks after EVERY
  // awaited fetch — errors included, or an unreachable server would
  // keep the confirmation poll spinning past its deadline forever.
  if (gate_.Confirming()) {
    if (IsSupporterWithBalance() && !confirmingAlreadyPro_) {
      StopPolling();
    } else if (gate_.ExpiredAt(NowMillis())) {
      // the server never confirmed within the (active-time) window —
      // stop hammering the api and tell the user, rather than
      // spinning for the session
      GiveUpConfirmationPolling();
    }
  } else if (IsSupporterWithBalance()) {
    StopPolling();  // background poll stops once supporter-with-balance
  }
  Emit();
  std::vector<std::function<void(bool)>> waiters;
  waiters.swap(fetchWaiters_);
  for (auto& waiter : waiters) waiter(ok);
}

void SubscriptionBalanceStore::SetOffer(const urnet::OnboardingOffer& offer) {
  offerIssued_ = true;
  offer_.active = offer.state == "active";
  if (0 < offer.percent_off) offer_.percentOff = offer.percent_off;
  if (0 < offer.months_free) offer_.monthsFree = offer.months_free;
  if (0 < offer.regular_year_usd) offer_.regularYear = offer.regular_year_usd;
  // the year it renews at, when the server left it out: the tier's, never a
  // number of the app's own (OfferView)
  if (offer_.regularYear <= 0) offer_.regularYear = tier_.yearly;
  offer_.firstYear = 0 < offer.first_year_usd ? offer.first_year_usd
                                              : OfferFirstYear(offer_.regularYear, offer_.percentOff);
  if (!offer.currency.empty()) offer_.currency = offer.currency;
  offer_.expiresAt = offer.expires_at;
}

std::vector<crypto_pay::PaymentTabView> SubscriptionBalanceStore::PaymentTabs(
    const std::string& plan) const {
  std::vector<crypto_pay::PaymentTabView> tabs;
  try {
    // USDC on Solana, Zcash, Monero, then More coins, each coin saying whether
    // it sells the plan now; a coin the balance lists as unavailable stays in
    // its place, greyed, and whether there is a selector at all (none while
    // neither list names a coin) is the SDK's to say
    const auto answer = urnet::cryptoPaymentTabs(cryptoAssets_, cryptoUnavailableAssets_,
                                                 urnet::StringList{plan});
    if (!answer) return tabs;
    for (const urnet::CryptoPaymentTab& sdkTab : *answer) {
      crypto_pay::PaymentTabView tab;
      tab.id = sdkTab.id;
      tab.label = sdkTab.label;
      tab.labelKey = sdkTab.label_key;
      if (sdkTab.icon_keys) tab.iconKeys = *sdkTab.icon_keys;
      if (sdkTab.coins) {
        for (const urnet::CryptoPaymentCoin& sdkCoin : *sdkTab.coins) {
          crypto_pay::PaymentCoinView coin;
          coin.asset = sdkCoin.asset;
          coin.label = sdkCoin.label;
          coin.labelKey = sdkCoin.label_key;
          coin.iconKey = sdkCoin.icon_key;
          coin.available = sdkCoin.available;
          // the line under it in the More coins list: the network it is sent on
          if (const auto lines = urnet::cryptoAssetLinesFor(sdkCoin.asset)) {
            coin.networkLine = {lines->network_line_key, lines->network_line};
          }
          tab.coins.push_back(std::move(coin));
        }
      }
      tab.available = sdkTab.available;
      tabs.push_back(std::move(tab));
    }
  } catch (const std::exception& e) {
    g_warning("balance: the payment methods could not be read: %s", e.what());
    tabs.clear();
  }
  return tabs;
}

bool SubscriptionBalanceStore::CryptoTermNoticeDue() const {
  if (!cryptoTerm_) return false;
  try {
    return urnet::cryptoTermNoticeDue(cryptoTerm_);
  } catch (const std::exception& e) {
    g_warning("balance: the crypto term could not be read: %s", e.what());
    return false;
  }
}

std::string SubscriptionBalanceStore::CryptoTermGraceEnd() const {
  return cryptoTerm_ ? cryptoTerm_->grace_end_time : std::string();
}

std::string SubscriptionBalanceStore::CryptoTermEnd() const {
  return cryptoTerm_ ? cryptoTerm_->term_end_time : std::string();
}

void SubscriptionBalanceStore::ReadProDetailsIfDue() {
  if (detailsLoading_ || !started_) return;
  const int64_t now = NowMillis();
  if (!plan_alerts::DetailsDue(isPro_, SignsInFirst(), detailsNextReadAtMillis_, now)) return;
  detailsLoading_ = true;
  // asked again in 12 hours, or 10 minutes after a failure (below)
  detailsNextReadAtMillis_ = now + plan_alerts::kDetailsRefreshMillis;
  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  host_.api().subscriptionDetails([this, epoch, issued](
                                      std::optional<urnet::SubscriptionDetailsResult> result,
                                      std::optional<std::string> err) {
    PostToMain([this, epoch, issued, result = std::move(result), err = std::move(err)] {
      if (*epoch != issued) return;  // logged out (or re-logged-in) since
      detailsLoading_ = false;
      if (err || !result) {
        if (err) std::fprintf(stderr, "[balance] subscription details failed: %s\n", err->c_str());
        // no windows meanwhile: no Pro ending
        detailsNextReadAtMillis_ = NowMillis() + plan_alerts::kDetailsRetryMillis;
        return;
      }
      std::vector<plan_alerts::ProWindow> windows;
      if (result->subscriptions) {
        for (const urnet::SubscriptionDetail& detail : *result->subscriptions) {
          plan_alerts::ProWindow window;
          window.store = detail.store;
          window.endUnix = UnixSeconds(detail.end_time);
          window.autoRenew = detail.auto_renew;
          window.autoRenewKnown = detail.auto_renew_known;
          window.cancelAtPeriodEnd = detail.cancel_at_period_end;
          window.cadence = detail.cadence;
          window.inTrial = detail.trial.has_value();
          window.gift = GiftStore(detail.store);
          windows.push_back(std::move(window));
        }
      }
      proWindows_ = std::move(windows);
      Emit();
    });
  });
}

std::string SubscriptionBalanceStore::ExperimentVariant(const std::string& surface) const {
  for (const auto& a : experiments_) {
    if (a.surface == surface) return a.variant;
  }
  return "";
}

std::string SubscriptionBalanceStore::ExperimentId(const std::string& surface) const {
  for (const auto& a : experiments_) {
    if (a.surface == surface) return a.experiment_id;
  }
  return "";
}

// ---- the referral program (urnet::ReferralCodeViewController) --------------

// One controller per signed-in session, on the Api this process holds: the
// app's device exists only while the daemon connects, and the referral figures
// show while disconnected too. The controller decides what every referral
// surface draws (the load state of the code and its counts, the terms with
// their display defaults, the referral network's state, a link's or an
// unlink's outcome); this store marshals its snapshot to the main loop and
// keeps only the celebrations' baseline. Its poll runs while the window shows.
void SubscriptionBalanceStore::OpenReferral() {
  CloseReferral();
  try {
    urnet::ReferralCodeViewController controller = host_.api().openReferralCodeViewController();
    if (!controller) {
      g_warning("balance: the api opened no referral controller");
      return;
    }
    referralVc_.emplace(std::move(controller));
    auto epoch = epoch_;
    const uint64_t issued = *epoch;
    // Coalesced, on a goroutine of the controller's: marshal only. The main
    // loop reads the latest snapshot, so a post that lands late still shows
    // the newest, and the epoch drops a change of a controller another Start
    // or a Stop has replaced.
    referralSub_.emplace(referralVc_->addSnapshotListener(
        [this, epoch, issued](std::optional<urnet::ReferralSnapshot>) {
          PostToMain([this, epoch, issued] {
            if (*epoch != issued) return;
            ReadReferral();
            Emit();
          });
        }));
    // a listener hears only later changes: the state now
    ReadReferral();
    // the code and its counts are read now, then every 30 s while shown
    if (windowVisible_) referralVc_->start();
  } catch (const std::exception& e) {
    g_warning("balance: the referral controller could not be opened: %s", e.what());
    CloseReferral();
  }
}

void SubscriptionBalanceStore::CloseReferral() {
  // the listener first: nothing is posted for the controller that closes
  referralSub_.reset();
  if (referralVc_) {
    try {
      referralVc_->close();
    } catch (const std::exception& e) {
      g_warning("balance: the referral controller could not be closed: %s", e.what());
    }
    referralVc_.reset();
  }
  ShowDefaultReferral();
}

void SubscriptionBalanceStore::ReadReferral() {
  if (!referralVc_) return;
  try {
    referral_ = referralVc_->getSnapshot().value_or(DefaultReferral());
  } catch (const std::exception& e) {
    g_warning("balance: the referral snapshot could not be read: %s", e.what());
    return;
  }
  // the terms the royal sheets print, as the controller has them (with the
  // display defaults while the server reports none)
  SetCurrentReferralTerms(ReferralTerms{referral_.max_referrals, referral_.bonus_gib_per_day,
                                        referral_.referred_bonus_gib_per_day});
  // the counts the screens show: a failed poll after a read keeps them loaded
  if (referral_.load_state == urnet::ReferralLoadLoaded) {
    MaybeCelebrateReferrals(referral_.total_referrals);
  }
}

// The celebration baseline is the count the last celebration (or the first
// observation) left behind, persisted per network in the app prefs so an
// increment observed on this machine celebrates exactly once.
void SubscriptionBalanceStore::MaybeCelebrateReferrals(int64_t count) {
  auto byJwt = host_.ParseByJwt();
  if (!byJwt || !byJwt->NetworkId) return;
  const std::string key = "referral_celebrated_count_" + *byJwt->NetworkId;

  const nlohmann::json all = prefs::ReadAll();
  if (all.find(key) == all.end()) {
    // first observation for this network on this machine: baseline only --
    // pre-existing referrals (reinstall, second machine) are old news
    prefs::Set<int64_t>(key.c_str(), count);
    return;
  }

  const int64_t previous = prefs::Get<int64_t>(key.c_str(), 0);
  if (count > previous) {
    ReferralCelebration celebration{count - previous, previous == 0};
    prefs::Set<int64_t>(key.c_str(), count);
    if (onReferralCelebration_) onReferralCelebration_(celebration);
  } else if (count < previous) {
    // referrals can be unlinked; re-baseline quietly
    prefs::Set<int64_t>(key.c_str(), count);
  }
}

void SubscriptionBalanceStore::RetryReferral() {
  if (!referralVc_) return;
  try {
    referralVc_->retry();
  } catch (const std::exception& e) {
    g_warning("balance: the referral read could not be retried: %s", e.what());
  }
}

void SubscriptionBalanceStore::RefreshReferral() {
  // hidden, the poll is stopped and no screen shows the figures
  if (!referralVc_ || !windowVisible_) return;
  try {
    referralVc_->start();  // a Start while polling reads now
  } catch (const std::exception& e) {
    g_warning("balance: the referral code could not be read again: %s", e.what());
  }
}

void SubscriptionBalanceStore::RefreshReferralNetwork() {
  if (!referralVc_) return;
  try {
    referralVc_->refreshReferralNetwork();
  } catch (const std::exception& e) {
    g_warning("balance: the referral network could not be looked up: %s", e.what());
  }
}

bool SubscriptionBalanceStore::UpdateReferralNetwork(const std::string& code,
                                                     ReferralNetworkUpdateHandler done) {
  if (!referralVc_) return false;
  bool sent = false;
  try {
    sent = referralVc_->updateReferralNetwork(code, ReferralOutcomeTo(std::move(done)));
  } catch (const std::exception& e) {
    g_warning("balance: the referral network could not be linked: %s", e.what());
    return false;
  }
  // in flight from here: the update sheet's actions go disabled now
  if (sent) {
    ReadReferral();
    Emit();
  }
  return sent;
}

bool SubscriptionBalanceStore::UnlinkReferralNetwork(ReferralNetworkUpdateHandler done) {
  if (!referralVc_) return false;
  bool sent = false;
  try {
    sent = referralVc_->unlinkReferralNetwork(ReferralOutcomeTo(std::move(done)));
  } catch (const std::exception& e) {
    g_warning("balance: the referral network could not be unlinked: %s", e.what());
    return false;
  }
  if (sent) {
    ReadReferral();
    Emit();
  }
  return sent;
}

urnet::ReferralNetworkUpdateCallback SubscriptionBalanceStore::ReferralOutcomeTo(
    ReferralNetworkUpdateHandler done) {
  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  // Once, on an sdk goroutine: marshal only. The controller applied the
  // change before it called back, so the snapshot read first is the one the
  // outcome describes. A sign-out or a new session since drops it.
  return [this, epoch, issued, done = std::move(done)](std::string outcome) {
    PostToMain([this, epoch, issued, done, outcome = std::move(outcome)] {
      if (*epoch != issued) return;
      ReadReferral();
      Emit();
      if (done) done(outcome);
    });
  };
}

void SubscriptionBalanceStore::StartBackgroundPolling(bool fetchNow) {
  backgroundTimer_.disconnect();
  if (!windowVisible_) return;
  if (fetchNow) FetchNow();
  backgroundTimer_ = Glib::signal_timeout().connect_seconds(
      [this]() -> bool {
        FetchNow();
        return true;
      },
      kBackgroundPollingSeconds);
}

void SubscriptionBalanceStore::StartConfirmationPolling(bool alreadyPro) {
  confirmingAlreadyPro_ = alreadyPro;
  if (gate_.Confirming()) return;
  backgroundTimer_.disconnect();

  // A fresh confirmation attempt: clear any previous give-up and grant the
  // full budget. The gate spends it only while the poll runs, so hidden or
  // unfocused stretches (the user paying in the browser) never count toward
  // the 2 minutes.
  purchaseConfirmationTimedOut_ = false;
  gate_.Start(NowMillis());

  Emit();
  ResumeConfirmationPolling();
}

void SubscriptionBalanceStore::ResumeConfirmationPolling() {
  // hidden or unfocused: the gate holds the budget until it opens again
  if (!started_ || !gate_.Running()) return;
  if (gate_.ExpiredAt(NowMillis())) {
    // resumed with nothing left (the budget ran out exactly at pause time)
    GiveUpConfirmationPolling();
    Emit();
    return;
  }

  // immediate poll on resume: a webhook that landed while hidden confirms now
  FetchNow();
  pollingTimer_.disconnect();
  pollingTimer_ = Glib::signal_timeout().connect_seconds(
      [this]() -> bool {
        // Check independently of the API callback. A callback that is delayed
        // or never arrives must not keep the confirmation timer alive forever.
        if (gate_.ExpiredAt(NowMillis())) {
          GiveUpConfirmationPolling();
          Emit();
          return false;
        }
        FetchNow();
        return true;
      },
      kConfirmationPollingSeconds);
}

// The confirmation window is spent: stop hammering the api, raise the
// timed-out flag for the sheet, and fall back to the background cadence so a
// late webhook is still picked up (and can clear the flag again).
void SubscriptionBalanceStore::GiveUpConfirmationPolling() {
  StopPolling();
  purchaseConfirmationTimedOut_ = true;
  if (!isPro_ && !IsSupporterWithBalance()) StartBackgroundPolling();
}

void SubscriptionBalanceStore::StopPolling() {
  backgroundTimer_.disconnect();
  pollingTimer_.disconnect();
  if (gate_.Confirming()) {
    gate_.Stop();
    Emit();
  }
}

void SubscriptionBalanceStore::ClearPurchaseConfirmationTimeout() {
  purchaseConfirmationTimedOut_ = false;
  confirmingAlreadyPro_ = false;
  Emit();
}

void SubscriptionBalanceStore::StopConfirmationPolling() {
  const bool confirming = gate_.Confirming();
  if (!confirming && !purchaseConfirmationTimedOut_) return;
  purchaseConfirmationTimedOut_ = false;
  confirmingAlreadyPro_ = false;
  if (confirming) {
    pollingTimer_.disconnect();
    gate_.Stop();
    // back to the cadence a free network reads its balance at (a give-up
    // went back to it already). Nothing changed, so no read now.
    if (started_ && !isPro_) StartBackgroundPolling(/*fetchNow=*/false);
  }
  Emit();
}

// ---- the subscription state (urnet::SubscriptionStateTracker) ---------------------

void SubscriptionBalanceStore::OpenSubscriptionState() {
  CloseSubscriptionState();
  try {
    stateTracker_.emplace(urnet::newSubscriptionStateTracker(host_.api(), kCryptoPaySupported));
    if (!*stateTracker_) {
      stateTracker_.reset();
      g_warning("balance: no subscription state tracker");
      return;
    }
    auto epoch = epoch_;
    const uint64_t issued = *epoch;
    // Any thread, and inside updateBalance and refresh on this one: marshal
    // only. The epoch drops a change of a tracker another Start or a Stop
    // has replaced.
    stateTrackerSub_.emplace(stateTracker_->addSubscriptionStateListener([this, epoch, issued] {
      PostToMain([this, epoch, issued] {
        if (*epoch != issued) return;
        ReadSubscriptionState();
      });
    }));
  } catch (const std::exception& e) {
    g_warning("balance: the subscription state tracker could not be made: %s", e.what());
    CloseSubscriptionState();
  }
}

void SubscriptionBalanceStore::CloseSubscriptionState() {
  // the listener first: nothing is posted for the tracker that closes
  stateTrackerSub_.reset();
  if (stateTracker_) {
    try {
      stateTracker_->close();
    } catch (const std::exception& e) {
      g_warning("balance: the subscription state tracker could not be closed: %s", e.what());
    }
    stateTracker_.reset();
  }
  subscriptionState_ = urnet::SubscriptionState{};
}

void SubscriptionBalanceStore::ReadSubscriptionState() {
  if (!stateTracker_) return;
  try {
    subscriptionState_ = stateTracker_->getState().value_or(urnet::SubscriptionState{});
  } catch (const std::exception& e) {
    g_warning("balance: the subscription state could not be read: %s", e.what());
    return;
  }
  Emit();
  if (onSubscriptionState_) onSubscriptionState_();
}

std::optional<urnet::TrialReminderPlan> SubscriptionBalanceStore::ReminderPlan(
    bool enabled, const std::string& scheduledReminderId) const {
  if (!stateTracker_) return std::nullopt;
  try {
    return stateTracker_->trialReminderPlan(enabled, scheduledReminderId);
  } catch (const std::exception& e) {
    g_warning("balance: the trial reminder plan could not be read: %s", e.what());
    return std::nullopt;
  }
}

std::optional<urnet::BuyProOffer> SubscriptionBalanceStore::BuyPro() const {
  if (!stateTracker_) return std::nullopt;
  try {
    return stateTracker_->getBuyProOffer(proTracker_.getShownPlan());
  } catch (const std::exception& e) {
    g_warning("balance: the button that sells Pro could not be read: %s", e.what());
    return std::nullopt;
  }
}

std::string SubscriptionBalanceStore::PlanNote(bool yearly, bool card) const {
  if (!stateTracker_) return std::string();
  try {
    return stateTracker_->getPlanNote(yearly, card);
  } catch (const std::exception& e) {
    g_warning("balance: the plan's line could not be read: %s", e.what());
    return std::string();
  }
}

bool SubscriptionBalanceStore::AsksBeforeSignOut() const {
  if (!stateTracker_) return false;
  try {
    return stateTracker_->asksBeforeSignOut();
  } catch (const std::exception& e) {
    g_warning("balance: the question before a sign-out could not be read: %s", e.what());
    return false;
  }
}

bool SubscriptionBalanceStore::AsksGuestSignIn() const {
  return subscriptionState_.GuestSignIn == urnet::GuestSignInAfterPayment;
}

void SubscriptionBalanceStore::PutOffGuestSignIn() {
  if (!stateTracker_) return;
  try {
    // the tracker's listener brings the state without the request
    stateTracker_->putOffGuestSignIn();
  } catch (const std::exception& e) {
    g_warning("balance: the sign-in request could not be put off: %s", e.what());
  }
}

std::string SubscriptionBalanceStore::GuestSignInCodeUserAuth(
    const std::optional<urnet::NetworkUser>& user) const {
  if (!stateTracker_ || !user) return std::string();
  try {
    return stateTracker_->getGuestSignInCodeUserAuth(user);
  } catch (const std::exception& e) {
    g_warning("balance: the sign-in still to be verified could not be read: %s", e.what());
    return std::string();
  }
}

void SubscriptionBalanceStore::CloseOtherPlanNotice() {
  if (!stateTracker_) return;
  try {
    // the tracker's listener brings the state without it (ReadSubscriptionState)
    stateTracker_->closeOtherPlanNotice();
  } catch (const std::exception& e) {
    g_warning("balance: the other-plan notice could not be closed: %s", e.what());
  }
}

void SubscriptionBalanceStore::RefreshSubscriptionState() {
  if (!stateTracker_) return;
  try {
    stateTracker_->refresh();
  } catch (const std::exception& e) {
    g_warning("balance: the subscription details could not be read again: %s", e.what());
  }
}

}  // namespace urnw
