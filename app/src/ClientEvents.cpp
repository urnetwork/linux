// SPDX-License-Identifier: MPL-2.0
#include "ClientEvents.hpp"

#include <glib.h>
#include <nlohmann/json.hpp>
#include <urnetwork_sdk.h>

namespace urnw {

namespace {

// A GLib language name as a BCP 47 tag: "en_US.UTF-8" is "en-US"; the C and
// POSIX locales name no language and are "".
std::string LanguageNameTag(std::string tag) {
  if (const auto dot = tag.find('.'); dot != std::string::npos) tag.erase(dot);
  if (const auto at = tag.find('@'); at != std::string::npos) tag.erase(at);
  if (tag.empty() || tag == "C" || tag == "POSIX") return std::string();
  for (auto& c : tag) {
    if (c == '_') c = '-';
  }
  return tag;
}

}  // namespace

std::string ClientEventLocale() {
  const char* const* names = g_get_language_names();
  // an unknown language is not English: the server falls back to the
  // reader's country for an unknown language, and never for English
  return LanguageNameTag(names && names[0] ? names[0] : "");
}

std::vector<std::string> DeviceLanguages() {
  std::vector<std::string> languages;
  const char* const* names = g_get_language_names();
  for (size_t i = 0; names && names[i]; ++i) {
    std::string tag = LanguageNameTag(names[i]);
    if (tag.empty()) continue;
    bool seen = false;
    for (const auto& language : languages) {
      if (language == tag) seen = true;
    }
    if (!seen) languages.push_back(std::move(tag));
  }
  return languages;
}

std::string LocalTimeZoneId() {
  std::string id;
  GTimeZone* tz = g_time_zone_new_local();
  if (tz) {
    const char* identifier = g_time_zone_get_identifier(tz);
    if (identifier) id = identifier;
    g_time_zone_unref(tz);
  }
  // GLib reports "localtime" (or a bare offset) when TZ is unset and the zone
  // file carries no name; the /etc/localtime symlink usually names it
  const bool named = !id.empty() && id != "localtime" && id[0] != '+' && id[0] != '-' &&
                     id.find('/') != std::string::npos;
  if (!named) {
    char* target = g_file_read_link("/etc/localtime", nullptr);
    if (target) {
      const std::string link(target);
      g_free(target);
      if (const auto at = link.find("zoneinfo/"); at != std::string::npos) {
        id = link.substr(at + 9);
      }
    }
  }
  return id;
}

std::string DeviceRegion() {
  const char* locale = nullptr;
  for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
    const char* value = g_getenv(name);
    if (value && *value) {
      locale = value;
      break;
    }
  }
  if (!locale) return std::string();
  // language[_territory][.codeset][@modifier]
  std::string tag(locale);
  if (const auto dot = tag.find('.'); dot != std::string::npos) tag.erase(dot);
  if (const auto at = tag.find('@'); at != std::string::npos) tag.erase(at);
  const auto underscore = tag.find('_');
  if (underscore == std::string::npos) return std::string();
  std::string territory = tag.substr(underscore + 1);
  if (territory.size() != 2) return std::string();
  for (auto& c : territory) {
    if (!g_ascii_isalpha(c)) return std::string();
    c = g_ascii_toupper(c);
  }
  return territory;
}

ClientEventQueue::ClientEventQueue(uint64_t networkSpace, const std::string& appVersion,
                                   const std::string& locale)
    : handle_(urnet_new_client_event_queue(networkSpace, "linux", appVersion.c_str(),
                                           locale.c_str())) {}

ClientEventQueue::~ClientEventQueue() {
  {
    std::lock_guard<std::mutex> lock(purchaseLock_);
    if (purchaseAttempt_) urnet_release(purchaseAttempt_);
    purchaseAttempt_ = 0;
  }
  if (!handle_) return;
  urnet_client_event_queue_close(handle_);
  urnet_release(handle_);
  handle_ = 0;
}

void ClientEventQueue::Flush() {
  if (handle_) urnet_client_event_queue_flush(handle_);
}

void ClientEventQueue::FlushAndWait(int64_t timeoutMillis) {
  if (handle_) urnet_client_event_queue_flush_and_wait(handle_, timeoutMillis);
}

void ClientEventQueue::NewSession() {
  if (handle_) urnet_client_event_queue_new_session(handle_);
}

int64_t ClientEventQueue::Pending() const {
  return handle_ ? urnet_client_event_queue_pending_count(handle_) : 0;
}

std::string ClientEventQueue::Session() const {
  if (!handle_) return "";
  char* s = urnet_client_event_queue_get_session(handle_);
  std::string out = s ? s : "";
  if (s) urnet_free_string(s);
  return out;
}

uint64_t ClientEventQueue::NewReengageInApp(uint64_t networkSpace) const {
  if (!networkSpace) return 0;
  return urnet_new_reengage_in_app(networkSpace, "linux", handle_);
}

void ClientEventQueue::Add(char* sdkEventJson) {
  if (!sdkEventJson) return;
  if (handle_) urnet_client_event_queue_add(handle_, sdkEventJson);
  urnet_free_string(sdkEventJson);
}

void ClientEventQueue::AddNamed(const std::string& name,
                                const std::vector<std::pair<std::string, std::string>>& props) {
  if (name.empty() || !handle_) return;
  nlohmann::json event = {{"name", name}, {"props", nlohmann::json::object()}};
  for (const auto& [key, value] : props) event["props"][key] = value;
  urnet_client_event_queue_add(handle_, event.dump().c_str());
}

// ---- the facade -------------------------------------------------------------

void ClientEventQueue::OnboardingStepShown(const std::string& step, int64_t index, int64_t elapsedMs) {
  Add(urnet_new_onboarding_step_shown_event(step.c_str(), index, elapsedMs));
}
void ClientEventQueue::OnboardingStepCompleted(const std::string& step, int64_t index, int64_t elapsedMs) {
  Add(urnet_new_onboarding_step_completed_event(step.c_str(), index, elapsedMs));
}
void ClientEventQueue::OnboardingStepSkipped(const std::string& step, int64_t index, int64_t elapsedMs) {
  Add(urnet_new_onboarding_step_skipped_event(step.c_str(), index, elapsedMs));
}
void ClientEventQueue::ConnectFirst() { Add(urnet_new_connect_first_event()); }
void ClientEventQueue::FeedbackSubmitted(int64_t rating, const std::string& reason,
                                         const std::string& text) {
  Add(urnet_new_feedback_submitted_event(rating, reason.c_str(), text.c_str()));
}
void ClientEventQueue::PaywallShown(const std::string& entryPoint, const std::string& feature,
                                    bool offer) {
  Add(urnet_new_paywall_shown_event(entryPoint.c_str(), feature.c_str(), offer));
}

void ClientEventQueue::StartPurchase(const std::string& store, const std::string& product,
                                     const std::string& plan, bool trial, double price,
                                     const std::string& currency) {
  const uint64_t attempt = urnet_new_purchase_attempt(store.c_str(), product.c_str(),
                                                      plan.c_str(), trial, price, currency.c_str());
  uint64_t previous = 0;
  {
    std::lock_guard<std::mutex> lock(purchaseLock_);
    previous = purchaseAttempt_;
    purchaseAttempt_ = attempt;
  }
  if (previous) {
    // an earlier purchase that never reached an outcome
    Add(urnet_purchase_attempt_abandon(previous));
    urnet_release(previous);
  }
  if (attempt) Add(urnet_purchase_attempt_start(attempt));
}

void ClientEventQueue::SetPurchaseTerms(bool trial, double price, const std::string& currency) {
  std::lock_guard<std::mutex> lock(purchaseLock_);
  if (purchaseAttempt_) urnet_purchase_attempt_set_terms(purchaseAttempt_, trial, price, currency.c_str());
}

template <typename End>
void ClientEventQueue::EndPurchase(End end) {
  uint64_t attempt = 0;
  {
    std::lock_guard<std::mutex> lock(purchaseLock_);
    attempt = purchaseAttempt_;
    purchaseAttempt_ = 0;
  }
  if (!attempt) return;
  Add(end(attempt));
  urnet_release(attempt);
}

void ClientEventQueue::CompletePurchase(const std::string& storeId) {
  EndPurchase([&](uint64_t attempt) { return urnet_purchase_attempt_complete(attempt, storeId.c_str()); });
}
void ClientEventQueue::CancelPurchase() {
  EndPurchase([](uint64_t attempt) { return urnet_purchase_attempt_cancel(attempt); });
}
void ClientEventQueue::FailPurchase(const std::string& errorClass, const std::string& storeId) {
  EndPurchase([&](uint64_t attempt) {
    return urnet_purchase_attempt_fail(attempt, errorClass.c_str(), storeId.c_str());
  });
}
void ClientEventQueue::OfferScreenShown(const std::string& surface, const std::string& experiment,
                                        const std::string& variant, const std::string& tier,
                                        double priceShown, const std::string& currency,
                                        int64_t expiresInS) {
  Add(urnet_new_offer_screen_shown_event(surface.c_str(), experiment.c_str(), variant.c_str(),
                                         tier.c_str(), priceShown, currency.c_str(), expiresInS));
}
void ClientEventQueue::OfferCardTapped(const std::string& plan) {
  Add(urnet_new_offer_card_tapped_event(plan.c_str()));
}
void ClientEventQueue::OfferCtaTapped(const std::string& plan, const std::string& store) {
  Add(urnet_new_offer_cta_tapped_event(plan.c_str(), store.c_str()));
}
void ClientEventQueue::OfferDeclined(const std::string& control, int64_t elapsedMs) {
  Add(urnet_new_offer_declined_event(control.c_str(), elapsedMs));
}
void ClientEventQueue::OfferScreenEligible(const std::string& surface,
                                           const std::string& experiment,
                                           const std::string& variant, bool available) {
  Add(urnet_new_offer_screen_eligible_event(surface.c_str(), experiment.c_str(), variant.c_str(),
                                            available));
}
void ClientEventQueue::SignupOptoutChanged(bool productUpdates) {
  Add(urnet_new_signup_optout_changed_event(productUpdates));
}
void ClientEventQueue::WidgetAdded(const std::string& kind) {
  Add(urnet_new_widget_added_event(kind.c_str()));
}

}  // namespace urnw
