// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ProviderKeyWords.hpp"

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotWords.hpp"

namespace urnw::sidecar::bot {
namespace {

// The form of an address: nobody's own, and the same in every language.
constexpr const char* kAddressExample = "https://models.example.com/v1";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string Of(const char* words, const std::string& name) {
  return Format(words, InSentence(Shown(name)));
}

}  // namespace

std::string KeyTitle(const std::string& name) {
  return Of(T_("provider_key_title", "{} key"), name);
}

std::string KeyLimitWords(bool noLimit, int64_t limitNanoUsd) {
  if (noLimit) return T_("provide_share_no_limit", "No limit");
  return Format(T_("compute_per_month", "{} a month"), MoneyText(limitNanoUsd, Money::Balance));
}

std::string KeyMonthWords(const urnet::SidecarProviderKeyRow& key) {
  if (key.can_connect) return {};
  if (!key.spent_known) return KeyLimitWords(key.no_limit, key.limit_nano_usd);
  const std::string spent = MoneyText(key.spent_nano_usd, Money::Balance);
  if (key.no_limit) return Format(T_("provider_keys_spent_no_limit", "About {} this month"), spent);
  return Format(T_("provider_keys_spent", "About {0} of {1} this month"), spent,
                MoneyText(key.limit_nano_usd, Money::Balance));
}

std::string KeyStateWords(const urnet::SidecarProviderKeyRow& key) {
  if (key.state == urnet::SidecarProviderKeyRefused ||
      key.state == urnet::SidecarProviderKeyTypeAgain) {
    return T_("provider_key_needs_new", "Needs a new key");
  }
  if (key.state == urnet::SidecarProviderKeyWaiting) {
    return T_("plans_waiting_for_copy", "Waiting for another of your devices");
  }
  return {};
}

std::string KeyPriceWords(const urnet::SidecarProviderKeyModelRow& model) {
  if (!model.price_known) return T_("provider_key_price_unknown", "Price unknown");
  return Format(T_("models_price", "In {0} · Out {1} per million tokens"),
                PriceText(model.input_nano_usd), PriceText(model.output_nano_usd));
}

std::string KeyErrorWords(const std::string& error, const std::string& name,
                          const std::string& other, int64_t most) {
  if (error == urnet::SidecarProviderKeyErrorOffline)
    return T_("compute_pay_offline", "You’re offline. Connect, then try again.");
  if (error == urnet::SidecarProviderKeyErrorChanged)
    return T_("agent_prefs_moved", "This was changed on another device. Here is what it is now.");
  if (error == urnet::SidecarProviderKeyErrorNotAllowed)
    return T_("provider_key_error_device",
              "This device can’t change provider keys. Use another of your devices.");
  if (error == urnet::SidecarProviderKeyErrorOff)
    return Of(T_("provider_key_error_off", "{} is turned off for now."), name);
  if (error == urnet::SidecarProviderKeyErrorWaiting)
    return T_("plans_waiting_for_copy", "Waiting for another of your devices");
  if (error == urnet::SidecarProviderKeyErrorNeedsLimit)
    return T_("provider_key_error_needs_limit",
              "Other programs can use this key only while it has a monthly limit.");
  if (error == urnet::SidecarProviderKeyErrorTooMany)
    return Format(T_("provider_key_error_too_many", "You can have up to {} addresses."),
                  CountText(most));
  if (error == urnet::SidecarProviderKeyErrorName)
    return T_("provider_key_error_name", "Lowercase letters and digits, beginning with a letter");
  if (error == urnet::SidecarProviderKeyErrorNameTaken)
    return T_("provider_key_error_name_taken", "You already have an address with this name.");
  if (error == urnet::SidecarProviderKeyErrorAddressHttps)
    return T_("provider_key_error_https", "The address must start with https://.");
  if (error == urnet::SidecarProviderKeyErrorAddressForm ||
      error == urnet::SidecarProviderKeyErrorAddressName) {
    return Format(T_("provider_key_error_address", "Enter a full address with a name, such as {}."),
                  InSentence(kAddressExample));
  }
  if (error == urnet::SidecarProviderKeyErrorAddressLocal ||
      error == urnet::SidecarProviderKeyErrorAddressPrivate ||
      error == urnet::SidecarProviderKeyErrorAddressOwn) {
    return T_("provider_key_error_private",
              "This address can’t be used. It has to be on the public internet, outside your own "
              "network.");
  }
  if (error == urnet::SidecarProviderKeyErrorAddressListed)
    return T_("provider_key_error_listed", "This provider is in the list. Connect it there.");
  if (error == urnet::SidecarProviderKeyErrorAddressPort)
    return T_("provider_key_error_port", "This port can’t be used.");
  if (error == urnet::SidecarProviderKeyErrorKeyForm)
    return T_("provider_key_error_key", "This doesn’t look like a key. Copy the whole key again.");
  if (error == urnet::SidecarProviderKeyErrorKeyOther)
    return Of(T_("provider_key_error_other", "This is a key from {}. It wasn’t sent."), other);
  if (error == urnet::SidecarProviderKeyErrorUnreachable)
    return Of(T_("provider_key_error_unreachable", "Couldn’t reach {}."), name);
  if (error == urnet::SidecarProviderKeyErrorRefused)
    return Of(T_("provider_key_refused", "{} refused this key."), name);
  if (error == urnet::SidecarProviderKeyErrorLimit)
    return Of(T_("provider_key_error_limit", "This key has reached its limit at {}."), name);
  if (error == urnet::SidecarProviderKeyErrorRegion)
    return Of(T_("provider_key_error_region", "{} doesn’t serve the country your calls leave from."),
              name);
  if (error == urnet::SidecarProviderKeyErrorWorkspace)
    return T_("provider_key_error_workspace",
              "This key belongs to a whole organization. Enter its workspace too.");
  if (error == urnet::SidecarProviderKeyErrorBusy || error == urnet::SidecarProviderKeyErrorModel ||
      error == urnet::SidecarProviderKeyErrorRequest ||
      error == urnet::SidecarProviderKeyErrorProvider) {
    return Of(T_("provider_key_error_provider", "{} couldn’t check the key. Try again later."),
              name);
  }
  if (error == urnet::SidecarProviderKeyErrorNoModel)
    return T_("provider_key_error_no_model", "Choose at least one model.");
  if (error == urnet::SidecarProviderKeyErrorManyModels)
    return Format(T_("provider_key_error_many_models", "A key can have up to {} models."),
                  CountText(most));
  if (error == urnet::SidecarProviderKeyErrorModelName)
    return Of(T_("provider_key_error_model_name", "Enter the model’s name as {} writes it."), name);
  if (error == urnet::SidecarProviderKeyErrorAmount)
    return T_("provider_key_error_amount", "Enter an amount in dollars, such as 4.50.");
  return T_("models_change_failed", "The change wasn’t saved. Try again.");
}

std::string KeyReader(const urnet::SidecarProviderKeyStep& step) {
  return step.host.empty() ? step.name : step.host;
}

}  // namespace urnw::sidecar::bot
