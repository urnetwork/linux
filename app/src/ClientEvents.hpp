// The app-wide client event queue: the one place the desktop app records the
// product events the onboarding optimization loop reads (POST /client/events,
// a closed schema the server validates).
//
// The SDK owns both the schema and the queue. Every event is built by an SDK
// constructor (urnet_new_*_event, which returns the event as JSON with its
// props) and handed to the SDK's ClientEventQueue over the C ABI
// (urnet_client_event_queue_add), which fills the envelope (at, platform,
// app_version, locale, session), persists the pending events in the network
// space, batches them to the server and retries. Nothing here assembles an
// event by hand (but AddNamed, a stopgap for the events the SDK has no
// constructor for yet), so the desktop cannot drift from the other apps; the typed
// hpp wrapper (ClientEventQueue::add(ClientEvent)) is deliberately not used
// because the typed ClientEvent carries no props.
//
// Threading: the facade may be called from the GTK main loop; the SDK queue
// is thread-safe on its own.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace urnw {

class ClientEventQueue {
 public:
  // networkSpace: the SDK network space's C handle (the queue sends through
  // its Api, so a session's jwt applies).
  ClientEventQueue(uint64_t networkSpace, const std::string& appVersion, const std::string& locale);
  ~ClientEventQueue();

  ClientEventQueue(const ClientEventQueue&) = delete;
  ClientEventQueue& operator=(const ClientEventQueue&) = delete;

  // Sends what is pending now (window hide, logout, quit).
  void Flush();
  // Sends and waits for the batch, bounded (quit).
  void FlushAndWait(int64_t timeoutMillis);
  // A new session id for the events that follow (launch, sign-in).
  void NewSession();
  int64_t Pending() const;
  std::string Session() const;
  // The in-app re-engagement rules of `networkSpace` (the SDK network space's
  // C handle), recording their events on this queue (sdk reengage_in_app.go).
  // Made over the C ABI (urnet_new_reengage_in_app), as this facade makes the
  // queue: the typed urnet::newReengageInApp takes the typed queue it does not
  // use. The caller owns the returned C handle, 0 when the SDK made none
  // (wrap it in urnet::ReengageInApp, which releases it).
  uint64_t NewReengageInApp(uint64_t networkSpace) const;

  // ---- the facade: one method per SDK event constructor -------------------
  void OnboardingStepShown(const std::string& step, int64_t index, int64_t elapsedMs);
  void OnboardingStepCompleted(const std::string& step, int64_t index, int64_t elapsedMs);
  void OnboardingStepSkipped(const std::string& step, int64_t index, int64_t elapsedMs);
  void ConnectFirst();
  void FeedbackSubmitted(int64_t rating, const std::string& reason, const std::string& text);
  // paywall.shown: a surface that sells Pro was presented, opened from
  // entryPoint (URNET_PAYWALL_ENTRY_POINT_*), about feature for a feature
  // gate (URNET_PAYWALL_FEATURE_*), with the welcome offer on it or not.
  // Once per presentation: the caller guards it.
  void PaywallShown(const std::string& entryPoint, const std::string& feature, bool offer);

  // ---- the purchase attempt (the sdk's PurchaseAttempt) -------------------
  // One purchase at a time: its purchase.started, then exactly one end, all
  // with the attempt's purchase_id; the sdk builds nothing for a second end
  // or an end with no attempt. StartPurchase first ends the attempt an earlier
  // purchase left open as abandoned, so every start gets its end.
  void StartPurchase(const std::string& store, const std::string& product,
                     const std::string& plan, bool trial, double price,
                     const std::string& currency);
  // What the store will actually charge, once it says so: the end carries it.
  void SetPurchaseTerms(bool trial, double price, const std::string& currency);
  // storeId: the store's id of the purchase (a Stripe subscription or checkout
  // session id; the sdk cuts a client secret to its id and sends none for a
  // coin), "" when there is none.
  void CompletePurchase(const std::string& storeId);
  void CancelPurchase();
  void FailPurchase(const std::string& errorClass, const std::string& storeId);
  void OfferScreenShown(const std::string& surface, const std::string& experiment,
                        const std::string& variant, const std::string& tier, double priceShown,
                        const std::string& currency, int64_t expiresInS);
  void OfferCardTapped(const std::string& plan);
  void OfferCtaTapped(const std::string& plan, const std::string& store);
  void OfferDeclined(const std::string& control, int64_t elapsedMs);
  // The onboarding's welcome offer decision, sent in every arm (the holdout
  // where it would have seen the offer) so the in-app offer experiments count
  // the networks that reached it: the SDK's urnet_new_offer_screen_eligible_event,
  // whose shows prop is urnet_welcome_offer_shows. None when the offer cannot
  // be shown here in any arm (available false).
  void OfferScreenEligible(const std::string& surface, const std::string& experiment,
                           const std::string& variant, bool available);
  void SignupOptoutChanged(bool productUpdates);
  void WidgetAdded(const std::string& kind);

  // ---- events the SDK has no constructor for yet ---------------------------
  // A STOPGAP until the SDK has constructors for the out-of-data upsell and
  // the data and plan alerts (upsell.out_of_data.shown/tapped,
  // alert.data_low.shown, alert.pro_ending.shown; DataPlanAlerts.hpp): the
  // one event this app assembles itself, {"name": name, "props": props}, handed
  // to the same SDK queue, which fills the envelope (at, platform,
  // app_version, locale, session) and the event_id as for any other. A server
  // that does not know the name rejects that event alone, final, and stores
  // the rest of the batch, so it is safe best-effort. Props are strings.
  void AddNamed(const std::string& name,
                const std::vector<std::pair<std::string, std::string>>& props);

 private:
  // Hands the SDK constructor's JSON to the SDK queue (ownership: freed with
  // urnet_free_string).
  void Add(char* sdkEventJson);
  // Ends the open attempt with the event `end` builds from its handle, and
  // releases it.
  template <typename End>
  void EndPurchase(End end);

  uint64_t handle_ = 0;
  std::mutex purchaseLock_;
  // the open purchase attempt's handle, 0 when none
  uint64_t purchaseAttempt_ = 0;
};

// The locale tag the events and the client registration carry ("en-US", BCP
// 47), from the process's language list. Empty when unknown (the C and POSIX
// locales): an unknown language is not English.
std::string ClientEventLocale();
// The user's languages, most preferred first, as BCP 47 tags, from LANGUAGE,
// LC_ALL, LC_MESSAGES and LANG (g_get_language_names), each once; empty
// when none names one. The sdk sends them with sign-up, sign-in and
// auth-client so the campaign emails are written in the reader's language
// (Api::setMailLocale).
std::vector<std::string> DeviceLanguages();
// The IANA time zone id the client registration carries ("Europe/Berlin"),
// from the local time zone, resolved through /etc/localtime when GLib only
// knows it as "localtime" or an offset. Empty when unknown.
std::string LocalTimeZoneId();
// The device's region setting as an ISO 3166 country code ("US" for
// en_US.UTF-8), from the first of LC_ALL, LC_MESSAGES and LANG that is set,
// the order the C library reads them in. Empty when that names no territory
// (C, POSIX, a language alone, a region that is not a country such as es_419).
// Never from the network: the re-engagement items for one country read it
// (urnet::ReengageInApp::setDeviceRegion).
std::string DeviceRegion();

}  // namespace urnw
