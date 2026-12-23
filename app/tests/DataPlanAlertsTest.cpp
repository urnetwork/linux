// The out-of-data upsell and the data and plan alerts (DataPlanAlerts.hpp;
// owner 2026-12-15, the monetize spec's D1 to D4): the rules, run on any
// host, and the window's wiring of them, read from the sources with the
// comments blanked (WiringSource.hpp) so prose cannot satisfy a contract.
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "DataPlanAlerts.hpp"
#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace alerts = urnw::plan_alerts;
namespace wiring = urnw::testing::wiring;

using alerts::ProWindow;
using alerts::UpsellRoute;

constexpr int64_t kDay = 86400;

// A window; a gift's store is the sdk's gift family (ProWindow::gift).
ProWindow Window(const std::string& store, std::optional<int64_t> end, bool autoRenewKnown,
                 bool autoRenew, bool cancelAtPeriodEnd = false, const std::string& cadence = "") {
  ProWindow window;
  window.store = store;
  window.endUnix = end;
  window.autoRenewKnown = autoRenewKnown;
  window.autoRenew = autoRenew;
  window.cancelAtPeriodEnd = cancelAtPeriodEnd;
  window.cadence = cadence;
  window.gift = store == "gift";
  return window;
}

std::optional<int64_t> EndOf(const std::optional<alerts::ProEnd>& end) {
  return end ? std::optional<int64_t>(end->endUnix) : std::nullopt;
}

}  // namespace

// ---- D1 ------------------------------------------------------------------------

// No store sells this app, so the Pro path links out to ur.io's data packs.
UR_TEST(DataPlanAlerts_BuyDataIsUrIo) {
  UR_EXPECT_TRUE(std::string(alerts::kBuyDataUrl) == "https://ur.io/buy-data");
}

// A running tunnel holds the page too: Buy data disconnects first; with
// nothing connected it opens at once (owner 2026-12-15 "Disconnect first, say
// so").
UR_TEST(DataPlanAlerts_BuyDataRoute) {
  using alerts::BuyDataRoute;
  UR_EXPECT_TRUE(alerts::BuyDataRouteFor(false) == BuyDataRoute::Open);
  UR_EXPECT_TRUE(alerts::BuyDataRouteFor(true) == BuyDataRoute::DisconnectFirst);
}

// After the disconnect the page opens once the tunnel is down, or at the cap.
UR_TEST(DataPlanAlerts_BuyDataOpensNow) {
  UR_EXPECT_EQ(250, alerts::kBuyDataDisconnectPollMillis);
  UR_EXPECT_EQ(int64_t{10000}, alerts::kBuyDataDisconnectCapMillis);
  UR_EXPECT_TRUE(alerts::BuyDataOpensNow(false, 0));
  UR_EXPECT_TRUE(alerts::BuyDataOpensNow(false, 250));
  UR_EXPECT_FALSE(alerts::BuyDataOpensNow(true, 0));
  UR_EXPECT_FALSE(alerts::BuyDataOpensNow(true, alerts::kBuyDataDisconnectCapMillis - 1));
  UR_EXPECT_TRUE(alerts::BuyDataOpensNow(true, alerts::kBuyDataDisconnectCapMillis));
}

// ---- D2: the route --------------------------------------------------------------

// An offer that can be redeemed is shown; a network that never had one gets it
// issued once; anything else is the regular trial.
UR_TEST(DataPlanAlerts_OutOfDataRoute) {
  UR_EXPECT_TRUE(alerts::OutOfDataRoute(true, true, false) == UpsellRoute::WelcomeOffer);
  UR_EXPECT_TRUE(alerts::OutOfDataRoute(true, true, true) == UpsellRoute::WelcomeOffer);
  // never issued, not asked yet: issue it
  UR_EXPECT_TRUE(alerts::OutOfDataRoute(false, false, false) == UpsellRoute::IssueOffer);
  // asked and answered without one (held out, refused, an older server)
  UR_EXPECT_TRUE(alerts::OutOfDataRoute(false, false, true) == UpsellRoute::Trial);
  // issued once, expired or redeemed: never issued again
  UR_EXPECT_TRUE(alerts::OutOfDataRoute(true, false, false) == UpsellRoute::Trial);
  UR_EXPECT_TRUE(alerts::OutOfDataRoute(true, false, true) == UpsellRoute::Trial);
  UR_EXPECT_TRUE(std::string(alerts::kOfferSurfaceOutOfData) == "out_of_data");
}

// Active and its deadline ahead: an active offer past its deadline, or with
// none that parses, is not shown.
UR_TEST(DataPlanAlerts_OfferEligible) {
  const int64_t now = 1'800'000'000;
  UR_EXPECT_TRUE(alerts::OfferEligible(true, now + 60, now));
  UR_EXPECT_FALSE(alerts::OfferEligible(true, now, now));
  UR_EXPECT_FALSE(alerts::OfferEligible(true, now - 1, now));
  UR_EXPECT_FALSE(alerts::OfferEligible(true, std::nullopt, now));
  UR_EXPECT_FALSE(alerts::OfferEligible(false, now + 60, now));
  UR_EXPECT_TRUE(std::string(alerts::FreeOfferProp(true)) == "welcome");
  UR_EXPECT_TRUE(std::string(alerts::FreeOfferProp(false)) == "trial");
}

// The shown event goes once per episode, which ends when data is back.
UR_TEST(DataPlanAlerts_UpsellEpisode) {
  alerts::UpsellEpisode episode;
  UR_EXPECT_TRUE(episode.Show());
  UR_EXPECT_FALSE(episode.Show());
  UR_EXPECT_TRUE(episode.Shown());
  episode.End();
  UR_EXPECT_TRUE(episode.Show());
  UR_EXPECT_TRUE(alerts::DataBack(true, 1, false, false));
  UR_EXPECT_FALSE(alerts::DataBack(false, 1, false, false));
  UR_EXPECT_FALSE(alerts::DataBack(true, 0, false, false));
  UR_EXPECT_FALSE(alerts::DataBack(true, 1, true, false));
  UR_EXPECT_FALSE(alerts::DataBack(true, 1, false, true));
}

UR_TEST(DataPlanAlerts_EventNames) {
  UR_EXPECT_TRUE(std::string(alerts::kEventUpsellShown) == "upsell.out_of_data.shown");
  UR_EXPECT_TRUE(std::string(alerts::kEventUpsellTapped) == "upsell.out_of_data.tapped");
  UR_EXPECT_TRUE(std::string(alerts::kEventDataLowShown) == "alert.data_low.shown");
  UR_EXPECT_TRUE(std::string(alerts::kEventProEndingShown) == "alert.pro_ending.shown");
}

// ---- D4: low data ----------------------------------------------------------------

// A fifth or less of the day's free data, on a free plan, with some left.
UR_TEST(DataPlanAlerts_DataLow) {
  const int64_t start = 5'000'000'000;
  UR_EXPECT_TRUE(alerts::DataLow(true, false, start, start / 5));
  UR_EXPECT_TRUE(alerts::DataLow(true, false, start, 1));
  UR_EXPECT_FALSE(alerts::DataLow(true, false, start, start / 5 + 1));
  UR_EXPECT_FALSE(alerts::DataLow(true, false, start, 0));  // out of data: not this alert's
  UR_EXPECT_FALSE(alerts::DataLow(true, true, start, 1));   // Pro: never
  UR_EXPECT_FALSE(alerts::DataLow(false, false, start, 1)); // not read yet
  UR_EXPECT_FALSE(alerts::DataLow(true, false, 0, 1));      // no start balance
}

// The UTC day, everywhere (parity P10): no local offset moves it.
UR_TEST(DataPlanAlerts_UtcDay) {
  UR_EXPECT_EQ(int64_t{0}, alerts::UtcDay(0));
  UR_EXPECT_EQ(int64_t{0}, alerts::UtcDay(kDay - 1));
  UR_EXPECT_EQ(int64_t{1}, alerts::UtcDay(kDay));
  UR_EXPECT_EQ(int64_t{10}, alerts::UtcDay(10 * kDay + 23 * 3600 + 1800));
  UR_EXPECT_EQ(int64_t{-1}, alerts::UtcDay(-1));
  UR_EXPECT_EQ(int64_t{-1}, alerts::UtcDay(-kDay));
  UR_EXPECT_EQ(int64_t{-2}, alerts::UtcDay(-kDay - 1));
}

// Each banner shows while due, except on the UTC day its close was pressed;
// the low-data notification at most once a UTC day, out of sight, with the
// switch on; each banner's event once a UTC day, for the banner on screen only.
UR_TEST(DataPlanAlerts_BannersAndTheDay) {
  UR_EXPECT_TRUE(alerts::BannerShows(true, std::nullopt, 7));
  UR_EXPECT_TRUE(alerts::BannerShows(true, int64_t{6}, 7));   // closed yesterday
  UR_EXPECT_FALSE(alerts::BannerShows(true, int64_t{7}, 7));  // closed today
  UR_EXPECT_FALSE(alerts::BannerShows(false, std::nullopt, 7));

  UR_EXPECT_TRUE(alerts::DataLowNotifies(true, true, true, true, 7, std::nullopt));
  UR_EXPECT_TRUE(alerts::DataLowNotifies(true, true, true, true, 7, int64_t{6}));
  UR_EXPECT_FALSE(alerts::DataLowNotifies(true, true, true, true, 7, int64_t{7}));
  UR_EXPECT_FALSE(alerts::DataLowNotifies(true, false, true, true, 7, std::nullopt));  // switch off
  UR_EXPECT_FALSE(alerts::DataLowNotifies(true, true, false, true, 7, std::nullopt));  // nowhere to post
  UR_EXPECT_FALSE(alerts::DataLowNotifies(true, true, true, false, 7, std::nullopt));  // in front
  UR_EXPECT_FALSE(alerts::DataLowNotifies(false, true, true, true, 7, std::nullopt));

  UR_EXPECT_TRUE(alerts::BannerEventDue(true, true, 7, std::nullopt));
  UR_EXPECT_TRUE(alerts::BannerEventDue(true, true, 7, int64_t{6}));
  UR_EXPECT_FALSE(alerts::BannerEventDue(true, true, 7, int64_t{7}));
  UR_EXPECT_FALSE(alerts::BannerEventDue(true, false, 7, std::nullopt));  // window hidden
  UR_EXPECT_FALSE(alerts::BannerEventDue(false, true, 7, std::nullopt));  // banner closed or not due
  UR_EXPECT_TRUE(alerts::kAlertsByDefault);
  UR_EXPECT_TRUE(std::string(alerts::kAlertsPrefKey) == "data_plan_alerts");
  UR_EXPECT_TRUE(std::string(alerts::kDataLowClosedDayKey) == "data_low_closed_day");
  UR_EXPECT_TRUE(std::string(alerts::kProEndingClosedDayKey) == "pro_ending_closed_day");
  UR_EXPECT_TRUE(std::string(alerts::kDataLowEventDayKey) == "data_low_event_day");
  UR_EXPECT_TRUE(std::string(alerts::kProEndingEventDayKey) == "pro_ending_event_day");
}

// ---- D4: Pro ending ------------------------------------------------------------

// A window renews by its store's answer; an unknown answer renews for every
// store, gamma included (parity P5); a cancel at the period's end never
// renews; a family member's App Store Pro renews with the organizer's.
UR_TEST(DataPlanAlerts_WindowRenews) {
  UR_EXPECT_TRUE(alerts::WindowRenews(Window("stripe", 0, true, true)));
  UR_EXPECT_FALSE(alerts::WindowRenews(Window("stripe", 0, true, false)));
  UR_EXPECT_FALSE(alerts::WindowRenews(Window("stripe", 0, true, true, true)));
  for (const char* store : {"stripe", "apple", "google", "gamma", "gift", "manual", "solana", "x402", ""}) {
    UR_EXPECT_TRUE_MSG(std::string("unknown renews: ") + store,
                       alerts::WindowRenews(Window(store, 0, false, false)));
    UR_EXPECT_TRUE_MSG(std::string("cancelled: ") + store,
                       !alerts::WindowRenews(Window(store, 0, false, false, true)));
  }
  UR_EXPECT_FALSE(alerts::WindowRenews(Window("gamma", 0, true, false)));
  UR_EXPECT_FALSE(alerts::WindowRenews(Window("gift", 0, true, false)));
  UR_EXPECT_FALSE(alerts::WindowRenews(Window("solana", 0, true, false)));
  UR_EXPECT_TRUE(alerts::WindowRenews(Window("apple_family", 0, true, false)));
  UR_EXPECT_TRUE(alerts::WindowRenews(Window("apple_family", 0, true, false, true)));
}

// Only a year of Pro (parity P6, as Android's nonRenewingProEndWindow): over
// the windows held now, none if any renews or is in a store trial, or the last
// to end is monthly; the latest end otherwise; on a tie the one that posts.
UR_TEST(DataPlanAlerts_NonRenewingProEnd) {
  const int64_t t = 1'800'000'000;
  const int64_t now = t - 10 * kDay;
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd({}, now).has_value());
  UR_EXPECT_TRUE(EndOf(alerts::NonRenewingProEnd({Window("gift", t, true, false)}, now)) ==
                 std::optional<int64_t>(t));
  // a renewing subscription beside a gift: Pro goes on
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd(
                      {Window("gift", t, true, false), Window("stripe", t + kDay, true, true)}, now)
                      .has_value());
  // an unknown renewal beside it: no alert on a guess
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd(
                      {Window("gift", t, true, false), Window("gamma", t + kDay, false, false)}, now)
                      .has_value());
  // the latest of two that end
  UR_EXPECT_TRUE(EndOf(alerts::NonRenewingProEnd(
                     {Window("gift", t, true, false), Window("stripe", t + kDay, true, false, false, "yearly")},
                     now)) == std::optional<int64_t>(t + kDay));
  // a window already over is not held now: it neither ends Pro nor holds it
  UR_EXPECT_TRUE(EndOf(alerts::NonRenewingProEnd(
                     {Window("stripe", now - kDay, true, true), Window("gift", t, true, false)}, now)) ==
                 std::optional<int64_t>(t));
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd({Window("gift", now, true, false)}, now).has_value());
  // a monthly window ending last: the words are for a year
  UR_EXPECT_FALSE(
      alerts::NonRenewingProEnd({Window("stripe", t, true, false, false, "monthly")}, now).has_value());
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd(
                      {Window("gift", t - kDay, true, false), Window("stripe", t, true, false, false, "Monthly")},
                      now)
                      .has_value());
  // a monthly one ending before a gift's year: the year's end
  UR_EXPECT_TRUE(EndOf(alerts::NonRenewingProEnd(
                     {Window("stripe", t - kDay, true, false, false, "monthly"), Window("gift", t, true, false)},
                     now)) == std::optional<int64_t>(t));
  // a store trial anywhere: none
  ProWindow trial = Window("apple", t, true, false, false, "yearly");
  trial.inTrial = true;
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd({trial}, now).has_value());
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd({Window("gift", t + kDay, true, false), trial}, now).has_value());
  // a coin's window ends at its own end_time, the grace's end, every coin
  const int64_t graceEnd = t + 30 * kDay;
  for (const char* coin : {"solana", "monero", "zcash", "bittensor", "bitcoin", "ethereum"}) {
    const std::optional<alerts::ProEnd> end = alerts::NonRenewingProEnd({Window(coin, graceEnd, true, false)}, now);
    UR_EXPECT_TRUE(EndOf(end) == std::optional<int64_t>(graceEnd));
    UR_EXPECT_TRUE(end && end->coin && !end->posts);
  }
  // a failed lookup and a family's share renew
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd(
                      {Window("zcash", graceEnd, true, false), Window("apple", t, false, false)}, now)
                      .has_value());
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd(
                      {Window("zcash", graceEnd, true, false), Window("apple_family", t, true, false)}, now)
                      .has_value());
  // an end that did not parse adds nothing, unless it renews
  UR_EXPECT_TRUE(EndOf(alerts::NonRenewingProEnd(
                     {Window("gift", std::nullopt, true, false), Window("manual", t, true, false)}, now)) ==
                 std::optional<int64_t>(t));
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd(
                      {Window("stripe", std::nullopt, true, true), Window("manual", t, true, false)}, now)
                      .has_value());
  // on a tie, the window whose notification posts, in either order
  const std::optional<alerts::ProEnd> tie1 = alerts::NonRenewingProEnd(
      {Window("zcash", graceEnd, true, false), Window("gift", graceEnd, true, false)}, now);
  const std::optional<alerts::ProEnd> tie2 = alerts::NonRenewingProEnd(
      {Window("gift", graceEnd, true, false), Window("zcash", graceEnd, true, false)}, now);
  UR_EXPECT_TRUE(tie1 && tie1->posts && !tie1->coin);
  UR_EXPECT_TRUE(tie2 && tie2->posts && !tie2->coin);
}

// Several windows (parity P21): any window held now that renews means Pro
// does not end, whichever ends last; only windows that have ended drop out; a
// monthly-versus-yearly tie is the year's.
UR_TEST(DataPlanAlerts_SeveralWindows) {
  const int64_t t = 1'800'000'000;
  const int64_t now = t - 10 * kDay;
  const ProWindow gift = Window("gift", t, true, false);
  const ProWindow renewing = Window("stripe", t - kDay, true, true, false, "yearly");
  // a gift and a renewing store window: no end, in either order
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd({gift, renewing}, now).has_value());
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd({renewing, gift}, now).has_value());
  // the gift ends after the renewing window: still no end ("Pro ends" would
  // be wrong while the subscription keeps Pro)
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd({Window("gift", t + 30 * kDay, true, false), renewing}, now)
                      .has_value());
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd({renewing, Window("gift", t + 30 * kDay, true, false)}, now)
                      .has_value());
  // the same with an unknown renewal (P5) and a store trial
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd({gift, Window("gamma", t - kDay, false, false)}, now).has_value());
  ProWindow trial = Window("apple", t - kDay, true, false, false, "yearly");
  trial.inTrial = true;
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd({gift, trial}, now).has_value());
  // a renewing window that has ended, beside a gift held now: the gift's end
  const ProWindow ended = Window("stripe", now - kDay, true, true, false, "yearly");
  UR_EXPECT_TRUE(EndOf(alerts::NonRenewingProEnd({ended, gift}, now)) == std::optional<int64_t>(t));
  UR_EXPECT_TRUE(EndOf(alerts::NonRenewingProEnd({gift, ended}, now)) == std::optional<int64_t>(t));
  // one ending right now has ended
  UR_EXPECT_TRUE(EndOf(alerts::NonRenewingProEnd({Window("stripe", now, true, true), gift}, now)) ==
                 std::optional<int64_t>(t));
  // an end that did not parse counts as held now: renewing, it holds Pro
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd({Window("google", std::nullopt, true, true), gift}, now).has_value());
  // otherwise the latest end among them
  UR_EXPECT_TRUE(EndOf(alerts::NonRenewingProEnd(
                     {Window("manual", t - 3 * kDay, true, false), gift,
                      Window("stripe", t - kDay, true, false, false, "yearly")},
                     now)) == std::optional<int64_t>(t));
  // a monthly-versus-yearly tie: the year decides, in either order
  const ProWindow monthly = Window("stripe", t, true, false, false, "monthly");
  const ProWindow yearly = Window("apple", t, true, false, false, "yearly");
  const std::optional<alerts::ProEnd> tieA = alerts::NonRenewingProEnd({monthly, yearly}, now);
  const std::optional<alerts::ProEnd> tieB = alerts::NonRenewingProEnd({yearly, monthly}, now);
  UR_EXPECT_TRUE(tieA && tieA->store == "apple" && tieA->endUnix == t);
  UR_EXPECT_TRUE(tieB && tieB->store == "apple" && tieB->endUnix == t);
  // a monthly window alone ending last: none
  UR_EXPECT_FALSE(alerts::NonRenewingProEnd({Window("gift", t - kDay, true, false), monthly}, now).has_value());
}

// The notification's allowlist (parity P7): a gift (the sdk's family), a
// manual grant, Google Play, the App Store, a card and Gamma; never a coin or
// x402, nor a store no one decided on.
UR_TEST(DataPlanAlerts_EndNoticePosts) {
  for (const char* store : {"manual", "google", "apple", "stripe", "gamma", "GAMMA", "Stripe"}) {
    UR_EXPECT_TRUE_MSG(store, alerts::EndNoticePosts(store, false));
  }
  for (const char* store : {"solana", "monero", "zcash", "bittensor", "bitcoin", "ethereum", "x402", "other", ""}) {
    UR_EXPECT_TRUE_MSG(store, !alerts::EndNoticePosts(store, false));
  }
  UR_EXPECT_TRUE(alerts::EndNoticePosts("gift_card", true));
  UR_EXPECT_TRUE(alerts::EndNoticePosts("", true));
}

// A crypto year is never asked to renew before its paid term ends (parity
// P8): the balance's crypto term, when its grace end is this end, floors the
// prompt; a coin's year without that term is never prompted.
UR_TEST(DataPlanAlerts_ProEndingPromptFrom) {
  const int64_t graceEnd = 1'800'000'000;
  const int64_t termEnd = graceEnd - 30 * kDay;
  alerts::ProEnd coin;
  coin.endUnix = graceEnd;
  coin.store = "zcash";
  coin.coin = true;
  const alerts::CryptoTermEnds term{termEnd, graceEnd};
  // a 30-day grace: 14 days before the end, which is after the paid term ends
  UR_EXPECT_TRUE(alerts::ProEndingPromptFrom(coin, term) == std::optional<int64_t>(graceEnd - 14 * kDay));
  // a grace shorter than 14 days: still the term's end
  const alerts::CryptoTermEnds shortGrace{graceEnd - 7 * kDay, graceEnd};
  UR_EXPECT_TRUE(alerts::ProEndingPromptFrom(coin, shortGrace) == std::optional<int64_t>(graceEnd - 7 * kDay));
  // the same end within a minute
  const alerts::CryptoTermEnds near{termEnd, graceEnd + 59};
  UR_EXPECT_TRUE(alerts::ProEndingPromptFrom(coin, near) == std::optional<int64_t>(graceEnd - 14 * kDay));
  // no term, or another term's: no crypto prompt
  UR_EXPECT_FALSE(alerts::ProEndingPromptFrom(coin, std::nullopt).has_value());
  const alerts::CryptoTermEnds other{termEnd, graceEnd + kDay};
  UR_EXPECT_FALSE(alerts::ProEndingPromptFrom(coin, other).has_value());
  // a gift: 14 days before, and a term that is not its end changes nothing
  alerts::ProEnd gift;
  gift.endUnix = graceEnd + kDay;
  gift.store = "gift";
  gift.posts = true;
  UR_EXPECT_TRUE(alerts::ProEndingPromptFrom(gift, std::nullopt) ==
                 std::optional<int64_t>(graceEnd + kDay - 14 * kDay));
  UR_EXPECT_TRUE(alerts::ProEndingPromptFrom(gift, term) == std::optional<int64_t>(graceEnd + kDay - 14 * kDay));
}

// Due from its prompt until the end, on Pro, never a guest's; the crypto
// term's own notice does not hide it (parity P15).
UR_TEST(DataPlanAlerts_ProEndingDue) {
  const int64_t end = 1'800'000'000;
  const std::optional<int64_t> from = end - 14 * kDay;
  UR_EXPECT_TRUE(alerts::ProEndingDue(true, false, end, from, end - 14 * kDay));
  UR_EXPECT_TRUE(alerts::ProEndingDue(true, false, end, from, end - 1));
  UR_EXPECT_FALSE(alerts::ProEndingDue(true, false, end, from, end - 14 * kDay - 1));
  UR_EXPECT_FALSE(alerts::ProEndingDue(true, false, end, from, end));
  UR_EXPECT_FALSE(alerts::ProEndingDue(false, false, end, from, end - kDay));
  UR_EXPECT_FALSE(alerts::ProEndingDue(true, true, end, from, end - kDay));
  UR_EXPECT_FALSE(alerts::ProEndingDue(true, false, std::nullopt, from, end - kDay));
  UR_EXPECT_FALSE(alerts::ProEndingDue(true, false, end, std::nullopt, end - kDay));
  // a crypto year: not before the term's end, even inside the 14 days
  const int64_t termEnd = end - 5 * kDay;
  UR_EXPECT_FALSE(alerts::ProEndingDue(true, false, end, termEnd, end - 10 * kDay));
  UR_EXPECT_TRUE(alerts::ProEndingDue(true, false, end, termEnd, termEnd));
  // the notification once per end, for a window that posts, with the switch on
  UR_EXPECT_TRUE(alerts::ProEndingNotifies(true, true, true, true, end, std::nullopt));
  UR_EXPECT_TRUE(alerts::ProEndingNotifies(true, true, true, true, end, end - 365 * kDay));
  UR_EXPECT_FALSE(alerts::ProEndingNotifies(true, true, true, true, end, end));
  UR_EXPECT_FALSE(alerts::ProEndingNotifies(true, false, true, true, end, std::nullopt));
  UR_EXPECT_FALSE(alerts::ProEndingNotifies(true, true, false, true, end, std::nullopt));
  UR_EXPECT_FALSE(alerts::ProEndingNotifies(true, true, true, false, end, std::nullopt));
  UR_EXPECT_FALSE(alerts::ProEndingNotifies(false, true, true, true, end, std::nullopt));
}

// Renew (parity P9, Windows' RenewBuysAgain): a store's subscription switched
// off is turned back on where it is managed; anything else is bought again.
UR_TEST(DataPlanAlerts_RenewBuysAgain) {
  const int64_t t = 1'800'000'000;
  UR_EXPECT_TRUE(alerts::RenewBuysAgain({}));
  for (const char* store : {"gift", "manual", "zcash", "solana", "gamma", "x402"}) {
    UR_EXPECT_TRUE_MSG(store, alerts::RenewBuysAgain({Window(store, t, true, false)}));
  }
  for (const char* store : {"stripe", "apple", "google", "Stripe"}) {
    UR_EXPECT_TRUE_MSG(store, !alerts::RenewBuysAgain({Window(store, t, true, false)}));
    UR_EXPECT_TRUE_MSG(store, !alerts::RenewBuysAgain({Window("gift", t, true, false), Window(store, t, true, false)}));
  }
}

// The title's medium date (parity P16) from the C library's date order.
UR_TEST(DataPlanAlerts_MediumDatePattern) {
  UR_EXPECT_TRUE(std::string("%b %-d, %Y") == alerts::MediumDatePattern("%m/%d/%Y"));  // en_US
  UR_EXPECT_TRUE(std::string("%b %-d, %Y") == alerts::MediumDatePattern("%m/%d/%y"));
  UR_EXPECT_TRUE(std::string("%-d %b %Y") == alerts::MediumDatePattern("%d/%m/%Y"));   // en_GB, fr, es
  UR_EXPECT_TRUE(std::string("%-d %b %Y") == alerts::MediumDatePattern("%d.%m.%Y"));   // de, ru
  UR_EXPECT_TRUE(std::string("%-d %b %Y") == alerts::MediumDatePattern("%e/%m/%y"));
  UR_EXPECT_TRUE(std::string("%x") == alerts::MediumDatePattern("%Y-%m-%d"));         // sv, ISO
  UR_EXPECT_TRUE(std::string("%x") == alerts::MediumDatePattern("%Y年%m月%d日"));      // ja, zh
  UR_EXPECT_TRUE(std::string("%x") == alerts::MediumDatePattern("%D"));
  UR_EXPECT_TRUE(std::string("%x") == alerts::MediumDatePattern(""));
  UR_EXPECT_TRUE(std::string("%b %-d, %Y") == alerts::MediumDatePattern("%-m/%-d/%Y"));
}

// The Pro ending notification, from the windows to the post: once per end for
// a gift, a manual grant and a store with auto-renew off; never for a coin's
// year or x402, whose ending the server mails (ZCASH-CONTRACT.md §6.2).
UR_TEST(DataPlanAlerts_ProEndingNotifiesOnceButNeverForACoin) {
  const int64_t t = 1'800'000'000;
  const int64_t now = t - 10 * kDay;
  auto notifies = [&](const std::vector<ProWindow>& windows, std::optional<alerts::CryptoTermEnds> term,
                      std::optional<int64_t> notifiedEnd) {
    const std::optional<alerts::ProEnd> proEnd = alerts::NonRenewingProEnd(windows, now);
    if (!proEnd) return false;
    const bool due = alerts::ProEndingDue(true, false, proEnd->endUnix,
                                          alerts::ProEndingPromptFrom(*proEnd, term), now);
    return alerts::ProEndingNotifies(due, proEnd->posts, true, true, proEnd->endUnix, notifiedEnd);
  };
  for (const ProWindow& window :
       {Window("gift", t, true, false), Window("manual", t, true, false), Window("stripe", t, true, false),
        Window("google", t, true, true, true), Window("gamma", t, true, false)}) {
    UR_EXPECT_TRUE(notifies({window}, std::nullopt, std::nullopt));
    UR_EXPECT_FALSE(notifies({window}, std::nullopt, t));
  }
  const alerts::CryptoTermEnds term{t - 30 * kDay, t};
  for (const char* store : {"solana", "monero", "zcash", "bittensor", "bitcoin", "ethereum", "x402"}) {
    UR_EXPECT_TRUE_MSG(store, !notifies({Window(store, t, true, false)}, term, std::nullopt));
  }
  // mixed: a gift ending after the coin's grace notifies, a coin after a gift does not
  UR_EXPECT_TRUE(notifies({Window("zcash", t - kDay, true, false), Window("gift", t, true, false)},
                          std::nullopt, std::nullopt));
  UR_EXPECT_FALSE(notifies({Window("gift", t - kDay, true, false), Window("zcash", t, true, false)}, term,
                           std::nullopt));
}

// The details once a session while Pro, then when the last read says.
UR_TEST(DataPlanAlerts_DetailsDue) {
  UR_EXPECT_TRUE(alerts::DetailsDue(true, false, std::nullopt, 0));
  UR_EXPECT_FALSE(alerts::DetailsDue(false, false, std::nullopt, 0));
  UR_EXPECT_FALSE(alerts::DetailsDue(true, true, std::nullopt, 0));
  UR_EXPECT_FALSE(alerts::DetailsDue(true, false, int64_t{1000}, 999));
  UR_EXPECT_TRUE(alerts::DetailsDue(true, false, int64_t{1000}, 1000));
  UR_EXPECT_EQ(int64_t{12} * 60 * 60 * 1000, alerts::kDetailsRefreshMillis);
}

// ---- the wiring -----------------------------------------------------------------

// Every out-of-data upgrade takes the one route, and the route issues the
// offer from out_of_data, opens the offer page from out_of_data, or the trial.
UR_TEST(DataPlanAlertsWiring_OneRoute) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(wiring::Contains(window, "connectPage_->on_open_upgrade = [this] { OpenOutOfDataUpsell(UpsellOpening::Tap); };"));
  const std::string route = wiring::FunctionBody(
      window, "void MainWindow::OpenOutOfDataUpsell(UpsellOpening opening, bool freeRefresh) {");
  UR_EXPECT_TRUE(wiring::Before(route, "if (balance_.SignsInFirst()) {", "if (balance_.IsPro()) {"));
  UR_EXPECT_TRUE(wiring::Before(route, "if (balance_.IsPro()) {", "ShowOutOfDataProDialog();"));
  UR_EXPECT_TRUE(wiring::Before(route, "== plan_alerts::UpsellRoute::IssueOffer", "IssueOutOfDataOffer();"));
  UR_EXPECT_TRUE(wiring::Contains(route, "FinishOutOfDataUpsell(opening, freeRefresh);"));
  // the tap opens the plans whatever became of the offer: nothing in the route
  // waits for the issue (it used to, up to 4 s), and the answer goes on the
  // plans already open
  UR_EXPECT_TRUE(wiring::Before(
      route, "if (OutOfDataRouteNow() == plan_alerts::UpsellRoute::IssueOffer) IssueOutOfDataOffer();",
      "FinishOutOfDataUpsell(opening, freeRefresh);"));
  UR_EXPECT_FALSE(wiring::Contains(route, "signal_timeout()"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(window, "void MainWindow::OnOutOfDataOfferIssued() {"),
      "if (upgradeSheet_) upgradeSheet_->OnBalanceChanged();"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(wiring::ReadCode("UpgradeSheet.cpp"), "void UpgradeSheet::OnBalanceChanged() {"),
      "ApplyPrices();"));
  const std::string finish = wiring::FunctionBody(
      window, "void MainWindow::FinishOutOfDataUpsell(UpsellOpening opening, bool freeRefresh) {");
  UR_EXPECT_TRUE(wiring::Before(finish, "if (OutOfDataOfferEligible()) {", "OpenOutOfDataOffer();"));
  UR_EXPECT_TRUE(wiring::Contains(finish, "OpenOutOfDataTrial(freeRefresh);"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(window, "void MainWindow::OpenOutOfDataOffer() {"),
      "onboarding_->OpenOffer(URNET_PAYWALL_ENTRY_POINT_OUT_OF_DATA, plan_alerts::kOfferSurfaceOutOfData);"));
  const std::string issue = wiring::FunctionBody(window, "void MainWindow::IssueOutOfDataOffer() {");
  UR_EXPECT_TRUE(wiring::Before(issue, "args.surface = plan_alerts::kOfferSurfaceOutOfData;",
                                "host_.api().onboardingOfferIssue("));
  UR_EXPECT_TRUE(wiring::Contains(issue, "balance_.SetOffer(*result->offer);"));
  // the low-data alert's Get Pro is the same route
  UR_EXPECT_TRUE(wiring::Contains(window, "OpenOutOfDataUpsell(UpsellOpening::LowData);"));
  // the offer page on its own reads its impressions from its caller
  const std::string onboarding = wiring::ReadCode("Onboarding.cpp");
  UR_EXPECT_TRUE(wiring::Contains(onboarding, "standalone_ ? standaloneEntryPoint_"));
  UR_EXPECT_TRUE(wiring::Contains(onboarding, "standalone_ ? standaloneOfferSurface_"));
}

// A paying account at its limit: Buy data and Redeem, and Buy data opens ur.io.
UR_TEST(DataPlanAlertsWiring_ProIsOfferedData) {
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "T_(\"out_of_data_buy_data\", \"Buy data\")"));
  UR_EXPECT_TRUE(wiring::Contains(page, "if (on_buy_data) on_buy_data();"));
  UR_EXPECT_TRUE(wiring::Contains(page, "if (on_redeem_data_code) on_redeem_data_code();"));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string buy = wiring::FunctionBody(window, "void MainWindow::OnBuyDataTapped() {");
  UR_EXPECT_TRUE(wiring::Before(buy, "SendUpsellEvent(plan_alerts::kEventUpsellTapped, true);",
                                "LaunchBuyData();"));
  const std::string launch = wiring::FunctionBody(window, "void MainWindow::LaunchBuyData() {");
  UR_EXPECT_TRUE(wiring::Contains(launch, "ext_launch::OpenUri(plan_alerts::kBuyDataUrl)"));
}

// Buy data on a running tunnel: the route reads the Connect page's own offer
// of Disconnect; then the note, the user's own Disconnect, and the page once
// it settled or at the cap. The kill switch is not asked (D3 addendum 2 was
// dropped: a user's Disconnect lifts its floor).
UR_TEST(DataPlanAlertsWiring_BuyDataDisconnectsFirst) {
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(wiring::Before(page, "failedDisconnectBtn_->set_visible(control && control->DisconnectBeside);",
                                "disconnectBeside_ = control && control->DisconnectBeside;"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("ConnectPage.hpp"),
                                  "return actionIsDisconnect_ || disconnectBeside_;"));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(window, "bool MainWindow::BuyDataTunnelUp() const {"),
                                  "return connectPage_ && connectPage_->ConnectOffersDisconnect();"));
  const std::string buy = wiring::FunctionBody(window, "void MainWindow::OnBuyDataTapped() {");
  UR_EXPECT_TRUE(wiring::Before(buy, "buyDataWait_.disconnect();",
                                "plan_alerts::BuyDataRouteFor(BuyDataTunnelUp())"));
  UR_EXPECT_TRUE(wiring::Before(buy, "plan_alerts::BuyDataRouteFor(BuyDataTunnelUp())", "LaunchBuyData();"));
  UR_EXPECT_FALSE(wiring::Contains(buy, "CurrentKillSwitch"));
  UR_EXPECT_FALSE(wiring::Contains(window, "out_of_data_buy_data_kill_switch_note"));
  // the disconnect first: said, done, then waited on
  UR_EXPECT_TRUE(wiring::Before(buy, "T_(\"out_of_data_buy_data_disconnect_note\",",
                                "DisconnectFromBalanceNotice();"));
  UR_EXPECT_TRUE(wiring::Before(buy, "DisconnectFromBalanceNotice();",
                                "plan_alerts::BuyDataOpensNow(BuyDataTunnelUp(), waited)"));
  UR_EXPECT_TRUE(wiring::Contains(buy, "plan_alerts::kBuyDataDisconnectPollMillis"));
  // the wait carries `this`: the window's teardown ends it
  const std::string teardown = wiring::FunctionBody(window, "MainWindow::~MainWindow() {");
  UR_EXPECT_TRUE(wiring::Contains(teardown, "buyDataWait_.disconnect();"));
}

// The sdk's 10% / 1 GiB warning stays a paying plan's; a free plan's low data
// is the new alert's.
UR_TEST(DataPlanAlertsWiring_LowDataIsTheFreePlansAlert) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string warn = wiring::FunctionBody(
      window, "void MainWindow::OnLowDataWarning(const urnet::LowDataWarning& warning) {");
  UR_EXPECT_TRUE(wiring::Before(warn, "if (!balance_.IsPro()) return;", "send_notification("));
  const std::string low = wiring::FunctionBody(window, "void MainWindow::ObserveDataLow() {");
  UR_EXPECT_TRUE(wiring::Contains(low, "plan_alerts::DataLow("));
  UR_EXPECT_TRUE(wiring::Contains(low, "plan_alerts::UtcDay(WallClockSeconds())"));
  // a Connect page banner, not a dialog (P10), closed for the UTC day
  UR_EXPECT_TRUE(wiring::Before(
      low, "plan_alerts::BannerShows(low, PrefInt64(plan_alerts::kDataLowClosedDayKey), today)",
      "connectPage_->ApplyDataLowNotice(shows, body)"));
  UR_EXPECT_FALSE(wiring::Contains(low, "adw_message_dialog"));
  UR_EXPECT_FALSE(wiring::Contains(window, "DataLowDialog"));
  UR_EXPECT_TRUE(wiring::Contains(low, "prefs::Get<bool>(plan_alerts::kAlertsPrefKey, plan_alerts::kAlertsByDefault)"));
  UR_EXPECT_TRUE(wiring::Contains(low, "!windowVisible_ || !appFocused_"));
  // its event for the banner on screen, once a UTC day (P14), never from the
  // notification
  UR_EXPECT_TRUE(wiring::Before(low, "plan_alerts::BannerEventDue(shows, windowVisible_, today,",
                                "host_.events().AddNamed(plan_alerts::kEventDataLowShown, {});"));
  UR_EXPECT_TRUE(wiring::Before(low, "host_.events().AddNamed(plan_alerts::kEventDataLowShown, {});",
                                "send_notification("));
  // Get Pro is the out-of-data route without its events (P1); the close
  // holds for the UTC day
  UR_EXPECT_TRUE(wiring::Contains(
      window, "connectPage_->on_data_low_get_pro = [this] { OpenOutOfDataUpsell(UpsellOpening::LowData); };"));
  UR_EXPECT_TRUE(wiring::Contains(
      window, "prefs::Set(plan_alerts::kDataLowClosedDayKey, plan_alerts::UtcDay(WallClockSeconds()));"));
  const std::string finish =
      wiring::FunctionBody(window, "void MainWindow::FinishOutOfDataUpsell(UpsellOpening opening, bool freeRefresh) {");
  UR_EXPECT_TRUE(wiring::Before(finish, "if (opening != UpsellOpening::LowData) {", "SendUpsellEvent("));
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "T_(\"data_low_title\", \"Most of today's free data is used\")"));
  UR_EXPECT_TRUE(wiring::Contains(page, "if (on_data_low_get_pro) on_data_low_get_pro();"));
  UR_EXPECT_TRUE(wiring::Contains(page, "if (on_data_low_dismiss) on_data_low_dismiss();"));
  // from every balance the store publishes
  const std::string changed = wiring::FunctionBody(window, "balance_.SetChangedHandler([this] {");
  UR_EXPECT_TRUE(wiring::Contains(changed, "ObserveDataPlanAlerts();"));
}

// The low-data notification states the balance and the refresh, with no Pro
// line; the banner the click opens keeps its body and its Get Pro (owner
// decision 12, 2026-12-16).
UR_TEST(DataPlanAlertsWiring_LowDataNotificationLeavesGetProToTheBanner) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string low = wiring::FunctionBody(window, "void MainWindow::ObserveDataLow() {");
  UR_EXPECT_TRUE(wiring::Before(
      low, "T_(\"data_low_body\", \"{0} left. Free data refreshes in {1}. UR Pro adds 10 TiB a month.\")",
      "connectPage_->ApplyDataLowNotice(shows, body)"));
  const std::string notification = low.substr(low.find("Gio::Notification::create("));
  UR_EXPECT_TRUE(wiring::Contains(
      notification, "T_(\"data_low_notification_body\", \"{0} left. Free data refreshes in {1}.\")"));
  UR_EXPECT_FALSE(wiring::Contains(notification, "set_body(body)"));
  UR_EXPECT_FALSE(wiring::Contains(notification, "UR Pro"));
}

// Pro ending: the windows' year that will not renew, floored at a crypto
// year's paid term end read from the balance (P8), on the Connect page even
// while Account's crypto term notice is due (P15), closed for the UTC day
// (P10), its event for the banner only (P14), its notification only for a
// window that posts (P7), withdrawn when it is no longer due (P12), and Renew
// by the store (P9).
UR_TEST(DataPlanAlertsWiring_ProEndingTakesTheTermNotice) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string body = wiring::FunctionBody(window, "void MainWindow::ObserveProEnding() {");
  UR_EXPECT_TRUE(wiring::Contains(body, "plan_alerts::NonRenewingProEnd(*windows, now)"));
  UR_EXPECT_TRUE(wiring::Before(body, "UnixSecondsOf(balance_.CryptoTermEnd())",
                                "plan_alerts::ProEndingPromptFrom(*proEnd, term)"));
  UR_EXPECT_TRUE(wiring::Contains(body, "UnixSecondsOf(balance_.CryptoTermGraceEnd())"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("SubscriptionBalance.cpp"),
                                  "return cryptoTerm_ ? cryptoTerm_->term_end_time : std::string();"));
  UR_EXPECT_FALSE(wiring::Contains(body, "CryptoTermNoticeDue"));
  UR_EXPECT_TRUE(wiring::Before(
      body, "plan_alerts::BannerShows(due, PrefInt64(plan_alerts::kProEndingClosedDayKey), today)",
      "connectPage_->ApplyProEndingNotice(shows, shows ? LocalMediumDate(*end) : std::string())"));
  UR_EXPECT_TRUE(wiring::Before(body, "plan_alerts::BannerEventDue(shows, windowVisible_, today,",
                                "host_.events().AddNamed(plan_alerts::kEventProEndingShown, {});"));
  UR_EXPECT_TRUE(wiring::Before(body, "host_.events().AddNamed(plan_alerts::kEventProEndingShown, {});",
                                "send_notification("));
  UR_EXPECT_TRUE(wiring::Contains(
      body, "plan_alerts::ProEndingNotifies(due, proEnd->posts, alertsOn, static_cast<bool>(app), *end,"));
  UR_EXPECT_TRUE(wiring::Before(body, "if (!due) {", "app->withdraw_notification(kProEndingNoticeId);"));
  UR_EXPECT_TRUE(wiring::Contains(body, "proEndingRenewBuysAgain_ = !windows || plan_alerts::RenewBuysAgain(*windows);"));
  UR_EXPECT_TRUE(wiring::Before(window, "if (proEndingRenewBuysAgain_) {", "shell_->Navigate(\"account\");"));
  UR_EXPECT_TRUE(wiring::Contains(
      window, "prefs::Set(plan_alerts::kProEndingClosedDayKey, plan_alerts::UtcDay(WallClockSeconds()));"));
  // the medium date (P16)
  const std::string date = wiring::FunctionBody(wiring::ReadCode("Formatters.cpp"),
                                                "std::string LocalMediumDate(int64_t unixSeconds) {");
  UR_EXPECT_TRUE(wiring::Before(date, "nl_langinfo(D_FMT)", "plan_alerts::MediumDatePattern("));
  UR_EXPECT_FALSE(wiring::Contains(window, "LocalDateTextOf("));
  // the details carry each window's cadence, trial and gift family (P6, P7)
  const std::string balance = wiring::ReadCode("SubscriptionBalance.cpp");
  UR_EXPECT_TRUE(wiring::Contains(balance, "window.cadence = detail.cadence;"));
  UR_EXPECT_TRUE(wiring::Contains(balance, "window.inTrial = detail.trial.has_value();"));
  UR_EXPECT_TRUE(wiring::Contains(balance, "urnet::classifySubscriptionStore(store) == urnet::SubscriptionStoreGift"));
  // the term notice stays Account's
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("AccountPage.cpp"),
                                  "const bool termNotice = balance_.cryptoTermNotice && !balance_.signsInFirst;"));
}

// The switch off and a sign-in or sign-out withdraw both notifications,
// whether this run posted them or not (P12, P13); the sign-out leaves the
// switch as it was set.
UR_TEST(DataPlanAlertsWiring_WithdrawBoth) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string withdraw = wiring::FunctionBody(window, "void MainWindow::WithdrawDataPlanNotifications() {");
  UR_EXPECT_TRUE(wiring::Contains(withdraw, "app->withdraw_notification(kDataLowNoticeId);"));
  UR_EXPECT_TRUE(wiring::Contains(withdraw, "app->withdraw_notification(kProEndingNoticeId);"));
  UR_EXPECT_FALSE(wiring::Contains(withdraw, "if (dataLowNoticePosted_)"));
  const std::string reset = wiring::FunctionBody(window, "void MainWindow::ResetDataPlanAlerts() {");
  UR_EXPECT_TRUE(wiring::Contains(reset, "WithdrawDataPlanNotifications();"));
  UR_EXPECT_FALSE(wiring::Contains(reset, "kAlertsPrefKey"));
}

// Settings' Data and plan alerts switch: a local preference, on by default;
// off withdraws the notifications.
UR_TEST(DataPlanAlertsWiring_Settings) {
  const std::string settings = wiring::ReadCode("SettingsPage.cpp");
  UR_EXPECT_TRUE(wiring::Before(settings, "dataPlanAlerts_ = AddToggleRow(",
                                "prefs::Get<bool>(plan_alerts::kAlertsPrefKey, plan_alerts::kAlertsByDefault)"));
  UR_EXPECT_TRUE(wiring::Contains(settings, "prefs::Set(plan_alerts::kAlertsPrefKey, on);"));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(wiring::Contains(window, "WithdrawDataPlanNotifications();"));
}

// The events the sdk has no constructors for go through the one stopgap.
UR_TEST(DataPlanAlertsWiring_NamedEvents) {
  const std::string events = wiring::ReadCode("ClientEvents.cpp");
  const std::string add = wiring::FunctionBody(
      events, "void ClientEventQueue::AddNamed(const std::string& name,");
  UR_EXPECT_TRUE(wiring::Contains(add, "{\"name\", name}"));
  UR_EXPECT_TRUE(wiring::Contains(add, "urnet_client_event_queue_add(handle_, event.dump().c_str());"));
}
