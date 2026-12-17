// The out-of-data upsell and the data and plan alerts
// (owner, 2026-12-15: "When people run out of data, we want them to subscribe
// first, then if they are already subscribed, buy data packs"; the monetize
// spec's D1 to D4, mirrored from the Windows app's DataPlanAlerts.h):
//
//   - A free network out of data (the out-of-balance gate, which never holds a
//     Pro plan) is offered Pro first: the welcome offer, issued at that moment
//     from the out_of_data surface when the network never had one, shown while
//     it can be redeemed, and the regular trial otherwise. Never data packs.
//   - A Pro network out of data (the server's data-limit refusal, a paying
//     account's) is offered data: Buy data on ur.io and Redeem a data code.
//   - Low data, free networks only: a fifth or less of the day's free data
//     left. A Connect page banner with Get Pro (the D2 offer) and a close
//     that holds for the rest of the UTC day.
//   - Pro ending, a year of Pro that will not renew on its own (a year paid
//     once in a coin, a gift, a manual grant, a store's yearly subscription
//     with renewal off; never a monthly one or a store trial): a Connect page
//     banner from 14 days before its end (a coin's year: the grace's end, and
//     never before its paid term ends), with Renew and the same close.
//   - Each alert may also post a desktop notification, at most once a UTC
//     day for low data and once per end for Pro ending (only for a gift, a
//     manual grant or a store's: never a coin's year or x402, whose renewal
//     notice is never a system notification and whose ending the server
//     mails), while Settings' "Data and plan alerts" (on by default) is on. Linux asks no permission to
//     notify (ReengageHost kNotificationsPermitted): the desktop shows it or
//     not. The switch governs the notifications only, never the alerts.
//
// This app is sold outside any store (AppImage, deb, rpm, Flatpak: no store
// listing), so the Pro path always links out to buy data (D1).
//
// Pure and header-only, free of GTK, glib and the sdk: tests/DataPlanAlertsTest.cpp
// runs it. The window and the balance store only feed it facts and show what
// it decides.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace urnw::plan_alerts {

// ---- D1: where data is bought -------------------------------------------------

inline constexpr const char* kBuyDataUrl = "https://ur.io/buy-data";

// At the data limit a running tunnel holds all traffic until the user
// disconnects, and no page on this machine is exempt (the daemon's own sockets
// alone are), so ur.io could not load (owner 2026-12-15: "Disconnect first,
// say so"). `tunnelUp` is the Connect page's own reading of when it offers
// Disconnect: a session running or connecting, or a disconnect still running
// (ConnectPage::ConnectOffersDisconnect). The kill switch does not change it:
// a user's Disconnect lifts its floor too (TunnelHost's stop for a user), so
// the page loads after it (the coordinator dropped D3 addendum 2, 2026-12-15).
enum class BuyDataRoute {
  // nothing captured: the page, now
  Open,
  // disconnect, say so (out_of_data_buy_data_disconnect_note), then the page
  // once the disconnect settled, or at the cap
  DisconnectFirst,
};

constexpr BuyDataRoute BuyDataRouteFor(bool tunnelUp) {
  return tunnelUp ? BuyDataRoute::DisconnectFirst : BuyDataRoute::Open;
}

// How often the disconnect is looked at, and the most the page waits on it:
// past the cap it opens anyway, and the browser says whatever it can.
inline constexpr int kBuyDataDisconnectPollMillis = 250;
inline constexpr int64_t kBuyDataDisconnectCapMillis = 10000;

// The page opens once the tunnel is down, or at the cap.
constexpr bool BuyDataOpensNow(bool tunnelUp, int64_t waitedMillis) {
  return !tunnelUp || kBuyDataDisconnectCapMillis <= waitedMillis;
}

// ---- the client events (POST /client/events) ----------------------------------
// The sdk has no constructors for these yet, so ClientEventQueue::AddNamed hands
// them to its queue by name. A server that does not know a name answers it in
// its rejected list, for that event alone: the rest of the batch is stored and
// nothing waits on the answer.

inline constexpr const char* kEventUpsellShown = "upsell.out_of_data.shown";
inline constexpr const char* kEventUpsellTapped = "upsell.out_of_data.tapped";
inline constexpr const char* kEventDataLowShown = "alert.data_low.shown";
inline constexpr const char* kEventProEndingShown = "alert.pro_ending.shown";
// the upsell events' props
inline constexpr const char* kPlanFree = "free";
inline constexpr const char* kPlanPro = "pro";
inline constexpr const char* kOfferWelcome = "welcome";
inline constexpr const char* kOfferTrial = "trial";
inline constexpr const char* kOfferData = "data";

// ---- app_prefs.json (AppPrefs.hpp) ---------------------------------------------

// Settings' "Data and plan alerts": the D4 notifications, on when absent.
inline constexpr const char* kAlertsPrefKey = "data_plan_alerts";
inline constexpr bool kAlertsByDefault = true;
// The UTC day (UtcDay) each banner was closed on: it stays closed the rest of
// that day, a restart included (parity P10).
inline constexpr const char* kDataLowClosedDayKey = "data_low_closed_day";
inline constexpr const char* kProEndingClosedDayKey = "pro_ending_closed_day";
// The UTC day the low-data notification was last posted on.
inline constexpr const char* kDataLowNotifiedDayKey = "data_low_notified_day";
// The UTC day each banner's event was last sent on (parity P14).
inline constexpr const char* kDataLowEventDayKey = "data_low_event_day";
inline constexpr const char* kProEndingEventDayKey = "pro_ending_event_day";
// The end (unix seconds) the Pro ending notification was posted for.
inline constexpr const char* kProEndingNotifiedEndKey = "pro_ending_notified_end";

// ---- D2: a free network out of data --------------------------------------------

// The welcome offer's surface for this moment (POST /onboarding/offer/issue
// surface, and the offer page's offer.screen.shown surface). The sdk has no
// constant for it yet. A server before it answers "Unknown surface", which
// reads as no offer: the regular trial.
inline constexpr const char* kOfferSurfaceOutOfData = "out_of_data";

// How long a tap that needs the offer issued waits for the server before the
// regular trial opens instead (a held tunnel can keep the call from answering).
// One wait for every app (parity P2).
inline constexpr int kIssueWaitMillis = 4000;

// Whether the welcome offer can be redeemed now: the server answered it active
// and its deadline, which must parse, is still ahead (the sdk's
// OnboardingOffer.IsRedeemableAt: an answer kept past the deadline still reads
// active).
constexpr bool OfferEligible(bool active, std::optional<int64_t> expiresAtUnix, int64_t nowUnix) {
  return active && expiresAtUnix.has_value() && nowUnix < *expiresAtUnix;
}

enum class UpsellRoute {
  // the welcome offer's page (the onboarding offer page on its own)
  WelcomeOffer,
  // the network never had the offer: issue it from out_of_data, then route again
  IssueOffer,
  // the regular trial at the regular price (the upgrade sheet)
  Trial,
};

// `issued`: the plan response carried the network's offer, in any state, or an
// issue answered with one. `issueTried`: this app asked to issue it this
// session and the server answered (or the ask is still out). An offer issued
// once is never issued again: an expired, redeemed, refused or held-out one,
// or a server that does not know the surface, is the trial.
constexpr UpsellRoute OutOfDataRoute(bool issued, bool eligible, bool issueTried) {
  if (eligible) return UpsellRoute::WelcomeOffer;
  if (!issued && !issueTried) return UpsellRoute::IssueOffer;
  return UpsellRoute::Trial;
}

// The upsell events' offer prop for a free network.
constexpr const char* FreeOfferProp(bool eligible) { return eligible ? kOfferWelcome : kOfferTrial; }

// The upsell's shown event goes once per out-of-data episode: from the first
// time an out-of-data surface shows (the Connect page's alert, or the upsell a
// blocked connect opens) until data is back.
class UpsellEpisode {
 public:
  // An out-of-data surface shows: true the first time in this episode.
  bool Show() {
    if (shown_) return false;
    shown_ = true;
    return true;
  }
  // Data is back (DataBack), or the session ended: the next surface starts a
  // new episode.
  void End() { shown_ = false; }
  bool Shown() const { return shown_; }

 private:
  bool shown_ = false;
};

// Data is back: a balance was read with data on it, and neither refusal stands.
constexpr bool DataBack(bool loaded, int64_t available, bool insufficientBalance, bool dataLimit) {
  return loaded && 0 < available && !insufficientBalance && !dataLimit;
}

// ---- D4: low data, free networks only -----------------------------------------

// Low is no more than this part of the day's start balance left.
inline constexpr int64_t kLowDataPercent = 20;

// `start` and `available` are the plan response's start_balance_byte_count and
// balance_byte_count, as the usage bar reads them. Nothing left is the
// out-of-data alert's, not this one's.
constexpr bool DataLow(bool loaded, bool pro, int64_t start, int64_t available) {
  return loaded && !pro && 0 < start && 0 < available && available * 100 <= start * kLowDataPercent;
}

// The UTC calendar day of `unixSeconds`, as a count of days since the epoch:
// "once a day" and "the day" of every alert, in every app (parity P10).
constexpr int64_t UtcDay(int64_t unixSeconds) {
  return 0 <= unixSeconds ? unixSeconds / 86400 : -((-unixSeconds + 86399) / 86400);
}

// A Connect page banner (low data, Pro ending) shows while it is due, except
// on the UTC day its close was pressed: closed, it stays closed the rest of
// that day, a restart included (parity P10).
constexpr bool BannerShows(bool due, std::optional<int64_t> closedDay, int64_t today) {
  return due && closedDay != today;
}

// The desktop notification for low data: at most once a UTC day, with the
// switch on and an application to post through, while the window is out of
// the user's sight (hidden to the tray, or another app in front), as the
// low-data warning's.
constexpr bool DataLowNotifies(bool low, bool alertsOn, bool permitted, bool outOfSight,
                               int64_t today, std::optional<int64_t> notifiedDay) {
  return low && alertsOn && permitted && outOfSight && notifiedDay != today;
}

// A banner's event (alert.data_low.shown, alert.pro_ending.shown): once a UTC
// day per kind, for the banner only, when it shows in a window on screen; a
// notification sends none (parity P14).
constexpr bool BannerEventDue(bool bannerShows, bool windowVisible, int64_t today,
                              std::optional<int64_t> eventDay) {
  return bannerShows && windowVisible && eventDay != today;
}

// ---- D4: Pro ending, a year of Pro that will not renew -------------------------

inline constexpr int64_t kProEndingLeadSeconds = 14 * 86400;

// One store's window of Pro (GET /subscription/details, the sdk's
// SubscriptionDetail).
struct ProWindow {
  std::string store;
  // end_time, unix seconds; nullopt when it did not parse
  std::optional<int64_t> endUnix;
  bool autoRenew = false;
  bool autoRenewKnown = false;
  bool cancelAtPeriodEnd = false;
  // cadence: yearly, monthly or "" (the sdk's SubscriptionCadence*)
  std::string cadence;
  // in a store's free trial (SubscriptionDetail.trial)
  bool inTrial = false;
  // the sdk's gift family (urnet::classifySubscriptionStore == "gift")
  bool gift = false;
};

namespace detail {
inline std::string Lower(const std::string& text) {
  std::string out = text;
  for (char& c : out) {
    if ('A' <= c && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}
}  // namespace detail

// A family member's Pro from the organizer's App Store subscription: the
// member is billed nothing, so its lookup answers no renewal, but it renews
// with the organizer's. Never told it ends.
inline bool StoreSharedByFamily(const std::string& store) {
  return detail::Lower(store) == "apple_family";
}

// The stores of a year paid once in a coin.
inline bool CoinStore(const std::string& store) {
  const std::string s = detail::Lower(store);
  return s == "solana" || s == "monero" || s == "zcash" || s == "bittensor" || s == "bitcoin" ||
         s == "ethereum";
}

// Whether a window renews. An unknown renewal renews, for every store, gamma
// included (parity P5): no alert on a guess. A cancel at the period's end
// does not; an App Store family member's always does.
inline bool WindowRenews(const ProWindow& window) {
  if (StoreSharedByFamily(window.store)) return true;
  if (window.cancelAtPeriodEnd) return false;
  return !window.autoRenewKnown || window.autoRenew;
}

// Whether the end of a window may post the Pro ending notification (parity
// P7): a gift, a manual grant, or a store subscription with renewal off
// (Google Play, the App Store, a card, Gamma, which renews by default like a
// store). A year paid in a coin or by x402 never: its renewal notice is in the
// app only, and the server mails at 14 and 2 days (ZCASH-CONTRACT.md 6.2). A
// store no one has decided on posts none. Its banner shows either way.
inline bool EndNoticePosts(const std::string& store, bool gift) {
  if (gift) return true;
  const std::string s = detail::Lower(store);
  return s == "manual" || s == "google" || s == "apple" || s == "stripe" || s == "gamma";
}

// SubscriptionDetail.cadence for a monthly plan (the sdk's
// SubscriptionCadenceMonthly)
inline constexpr const char* kCadenceMonthly = "monthly";

// The end of a year of Pro that will not renew, and the window it is.
struct ProEnd {
  int64_t endUnix = 0;
  std::string store;
  // a coin's year: its end is the crypto term's grace end, and its renewal is
  // never asked for before the paid term ends (ProEndingPromptFrom)
  bool coin = false;
  // EndNoticePosts for its window
  bool posts = false;
};

// When a year of Pro that will not renew ends (parity P6 and P21, as
// Android's nonRenewingProEndWindow): over the windows the network holds now
// (`now` before their end; one whose end did not parse counts as held now),
// nullopt when there is none, when ANY of them renews or is in a store's free
// trial (Pro goes on, whichever window ends last; a trial's status line
// speaks for it), and when the one that ends last is a monthly one (the words
// are for a year of Pro). Otherwise the latest end among them. A window held
// now whose end did not parse adds no end. On a tie for the last end, a
// yearly window over a monthly one, then the window whose notification posts.
inline std::optional<ProEnd> NonRenewingProEnd(const std::vector<ProWindow>& windows,
                                               int64_t nowUnix) {
  std::vector<const ProWindow*> current;
  for (const ProWindow& window : windows) {
    if (!window.endUnix) {
      if (WindowRenews(window) || window.inTrial) return std::nullopt;
      continue;
    }
    if (nowUnix < *window.endUnix) current.push_back(&window);
  }
  if (current.empty()) return std::nullopt;
  // any window held now that renews: Pro does not end (P21)
  for (const ProWindow* window : current) {
    if (WindowRenews(*window) || window->inTrial) return std::nullopt;
  }
  const auto monthly = [](const ProWindow* window) {
    return detail::Lower(window->cadence) == kCadenceMonthly;
  };
  const auto posts = [](const ProWindow* window) {
    return EndNoticePosts(window->store, window->gift);
  };
  const ProWindow* last = nullptr;
  for (const ProWindow* window : current) {
    if (last == nullptr || *last->endUnix < *window->endUnix) {
      last = window;
    } else if (*last->endUnix == *window->endUnix) {
      // a tie: a year over a month, then the one whose notification posts
      if (monthly(last) != monthly(window)) {
        if (monthly(last)) last = window;
      } else if (!posts(last) && posts(window)) {
        last = window;
      }
    }
  }
  if (monthly(last)) return std::nullopt;
  ProEnd end;
  end.endUnix = *last->endUnix;
  end.store = last->store;
  end.coin = CoinStore(last->store);
  end.posts = EndNoticePosts(last->store, last->gift);
  return end;
}

// The plan response's crypto_term (the balance's), in unix seconds: when the
// paid term ends and when its grace, and Pro with it, ends.
struct CryptoTermEnds {
  int64_t termEndUnix = 0;
  int64_t graceEndUnix = 0;
};

// How close the term's grace end and a window's end must be to be the same end.
inline constexpr int64_t kSameEndSeconds = 60;

// The first moment the Pro ending may be shown or posted: 14 days before the
// end, and for a crypto year (the balance's crypto term ends its grace at
// this end) never before its paid term ends (parity P8). nullopt: never, for
// a coin's year whose crypto term the balance did not carry (no crypto
// prompt without the term).
inline std::optional<int64_t> ProEndingPromptFrom(const ProEnd& end,
                                                  std::optional<CryptoTermEnds> term) {
  const int64_t from = end.endUnix - kProEndingLeadSeconds;
  if (term) {
    const int64_t apart = term->graceEndUnix - end.endUnix;
    if (-kSameEndSeconds < apart && apart < kSameEndSeconds) {
      return from < term->termEndUnix ? term->termEndUnix : from;
    }
  }
  if (end.coin) return std::nullopt;
  return from;
}

// Pro ending is due from its prompt (ProEndingPromptFrom) until the end, on a
// Pro plan, never a guest's. The Connect page's banner shows while it is due
// (BannerShows); the crypto term's own notice is on Account only, so it does
// not hide this one (one renewal notice per screen, parity P15).
constexpr bool ProEndingDue(bool pro, bool guest, std::optional<int64_t> end,
                            std::optional<int64_t> promptFrom, int64_t nowUnix) {
  return pro && !guest && end.has_value() && promptFrom.has_value() && *promptFrom <= nowUnix &&
         nowUnix < *end;
}

// The desktop notification for Pro ending: once per end, at the first reading
// while it is due, with the switch on and an application to post through, for
// a window whose notification posts (ProEnd::posts, parity P7). The window in
// front does not hold it back: a Pro plan's balance is read as the window
// comes forward, so it may never be read out of sight.
constexpr bool ProEndingNotifies(bool due, bool posts, bool alertsOn, bool permitted, int64_t end,
                                 std::optional<int64_t> notifiedEnd) {
  return due && posts && alertsOn && permitted && notifiedEnd != end;
}

// Where the banner's Renew goes (parity P9, Windows' RenewBuysAgain): a card
// (stripe), App Store or Google Play subscription switched off is turned back
// on where it is managed, Account's plan, never bought a second time beside
// it; a gift, a manual grant, a coin's year and Gamma are bought again (the
// upgrade sheet, as the crypto year's Renew).
inline bool StoreManagesRenewal(const std::string& store) {
  const std::string s = detail::Lower(store);
  return s == "stripe" || s == "apple" || s == "google";
}

inline bool RenewBuysAgain(const std::vector<ProWindow>& windows) {
  for (const ProWindow& window : windows) {
    if (StoreManagesRenewal(window.store)) return false;
  }
  return true;
}

// The pro_ending_title's date (parity P16): the locale's medium date, with no
// time ("Dec 29, 2026"). No ICU here, so it is built from the C library's
// date order (nl_langinfo(D_FMT)) and its abbreviated month names: month
// first "%b %-d, %Y", day first "%-d %b %Y"; a year-first locale (and an
// order that cannot be read) keeps its own numeric date, "%x".
inline std::string MediumDatePattern(const std::string& dFmt) {
  std::string::size_type day = std::string::npos;
  std::string::size_type month = std::string::npos;
  std::string::size_type year = std::string::npos;
  for (std::string::size_type i = 0; i + 1 < dFmt.size(); ++i) {
    if (dFmt[i] != '%') continue;
    std::string::size_type at = i + 1;
    // flags and widths (%-d, %_m, %Ey, %Od)
    while (at < dFmt.size() && (dFmt[at] == '-' || dFmt[at] == '_' || dFmt[at] == '0' ||
                                dFmt[at] == '^' || dFmt[at] == '#' || dFmt[at] == 'E' ||
                                dFmt[at] == 'O' || ('1' <= dFmt[at] && dFmt[at] <= '9'))) {
      ++at;
    }
    if (at >= dFmt.size()) break;
    const char c = dFmt[at];
    if ((c == 'd' || c == 'e') && day == std::string::npos) day = i;
    if ((c == 'm' || c == 'b' || c == 'B' || c == 'h') && month == std::string::npos) month = i;
    if ((c == 'Y' || c == 'y' || c == 'C' || c == 'G') && year == std::string::npos) year = i;
    i = at;
  }
  if (day == std::string::npos || month == std::string::npos || year == std::string::npos) {
    return "%x";
  }
  if (year < day && year < month) return "%x";
  return month < day ? "%b %-d, %Y" : "%-d %b %Y";
}

// How often a Pro plan's details are read again while the app runs, and how
// soon again after a read that failed.
inline constexpr int64_t kDetailsRefreshMillis = 12LL * 60 * 60 * 1000;
inline constexpr int64_t kDetailsRetryMillis = 10LL * 60 * 1000;

// `nextReadAtMillis`: when the last read (or failure) said to read again;
// nullopt before the session's first read.
constexpr bool DetailsDue(bool pro, bool guest, std::optional<int64_t> nextReadAtMillis,
                          int64_t nowMillis) {
  return pro && !guest && (!nextReadAtMillis || *nextReadAtMillis <= nowMillis);
}

}  // namespace urnw::plan_alerts
