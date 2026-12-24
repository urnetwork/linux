// SPDX-License-Identifier: MPL-2.0
#include "SnFleetKeyStore.hpp"

#include <glib.h>
#include <libsecret/secret.h>

#include <mutex>
#include <utility>

#include "BittensorKeyDbus.hpp"
#include "BittensorKeyPlatform.hpp"
#include "BittensorKeyStore.hpp"
#include "SnFleetKeyRules.hpp"

namespace urnw {
namespace {

// The keyring attribute that scopes this app's items, as the payout key's.
constexpr const char* kApplicationAttribute = "com.bringyour.network";
// What the desktop's keyring manager (Seahorse, KWalletManager) lists the item
// as. Not translated: it is the item's name, as the payout key's is.
constexpr const char* kItemLabel = "URnetwork Top 200 spot key";

const SecretSchema kSpotSchema = [] {
  // Zero-initialize libsecret's reserved ABI fields explicitly, as the payout
  // key's schema does.
  SecretSchema schema{};
  schema.name = "network.ur.sn-fleet-hotkey";
  schema.flags = SECRET_SCHEMA_NONE;
  schema.attributes[0] = {"application", SECRET_SCHEMA_ATTRIBUTE_STRING};
  schema.attributes[1] = {"network_id", SECRET_SCHEMA_ATTRIBUTE_STRING};
  return schema;
}();

// One call at a time: a write is a search, a store and a read back.
std::mutex& StoreLock() {
  static std::mutex lock;
  return lock;
}

// The state a failed call leaves, and the error freed.
fleet_key::Search::State StateFor(GError* error) {
  const bittensor_key::StoreFailure failure =
      bittensor_key::StoreFailureFor(bittensor_key::DbusErrorName(error));
  g_error_free(error);
  return failure == bittensor_key::StoreFailure::Absent ? fleet_key::Search::State::Absent
                                                        : fleet_key::Search::State::Unavailable;
}

// The default collection, where the item would be. Asked only when a search found
// none: a keyring that has no database while it is locked (KeePassXC) finds
// nothing then, and reports no failure.
enum class DefaultCollection {
  Open,      // it holds what it shows; or there is none yet, so nothing is in it
  Unlocked,  // it was locked, and the desktop has just opened it: search again
  Locked,
  Unknown,
};
DefaultCollection ReadDefaultCollection(bool askToUnlock) {
  // no Secret Service, though the search ran: it was the sandbox's own keyring
  // file, which is never locked
  const auto failed = [](GError* error) {
    return StateFor(error) == fleet_key::Search::State::Absent ? DefaultCollection::Open
                                                               : DefaultCollection::Unknown;
  };
  GError* error = nullptr;
  SecretService* service = secret_service_get_sync(SECRET_SERVICE_NONE, nullptr, &error);
  if (error != nullptr) return failed(error);
  if (service == nullptr) return DefaultCollection::Unknown;
  DefaultCollection out = DefaultCollection::Open;
  SecretCollection* collection = secret_collection_for_alias_sync(
      service, SECRET_COLLECTION_DEFAULT, SECRET_COLLECTION_NONE, nullptr, &error);
  if (error != nullptr) {
    out = failed(error);
  } else if (collection != nullptr && secret_collection_get_locked(collection)) {
    out = DefaultCollection::Locked;
    if (askToUnlock) {
      GList* objects = g_list_prepend(nullptr, collection);
      const gint unlocked =
          secret_service_unlock_sync(service, objects, nullptr, nullptr, &error);
      g_list_free(objects);
      if (error != nullptr) {
        g_error_free(error);
      } else if (0 < unlocked) {
        out = DefaultCollection::Unlocked;
      }
    }
  }
  if (collection != nullptr) g_object_unref(collection);
  g_object_unref(service);
  return out;
}

fleet_key::Search SearchSpot(const std::string& networkId, bool loadSecret, bool mayAskToUnlock) {
  fleet_key::Search out;
  // the GTK main loop never waits on a keyring prompt
  const bool askToUnlock =
      mayAskToUnlock && !g_main_context_is_owner(g_main_context_default());
  int flags = SECRET_SEARCH_ALL;
  if (askToUnlock) flags |= SECRET_SEARCH_UNLOCK;
  if (loadSecret) flags |= SECRET_SEARCH_LOAD_SECRETS;
  GError* error = nullptr;
  GList* items = secret_password_search_sync(
      &kSpotSchema, static_cast<SecretSearchFlags>(flags), nullptr, &error, "application",
      kApplicationAttribute, "network_id", networkId.c_str(), nullptr);
  if (error != nullptr) {
    if (items != nullptr) g_list_free_full(items, g_object_unref);
    out.state = StateFor(error);
    return out;
  }
  out.state = fleet_key::Search::State::Ran;
  out.items = static_cast<int>(g_list_length(items));
  if (items == nullptr) {
    switch (ReadDefaultCollection(askToUnlock)) {
      case DefaultCollection::Open:
        break;
      case DefaultCollection::Unlocked:
        return SearchSpot(networkId, loadSecret, /*mayAskToUnlock=*/false);
      case DefaultCollection::Locked:
        out.locked = true;
        break;
      case DefaultCollection::Unknown:
        out.state = fleet_key::Search::State::Unavailable;
        break;
    }
  } else {
    gpointer item = items->data;
    out.locked = SECRET_IS_ITEM(item) && secret_item_get_locked(SECRET_ITEM(item));
    if (loadSecret && !out.locked) {
      SecretValue* value = secret_retrievable_retrieve_secret_sync(SECRET_RETRIEVABLE(item),
                                                                   nullptr, &error);
      if (error != nullptr) {
        // the item is there and can't be read: never "no key", nor "no
        // storage", whatever the error is named
        g_error_free(error);
        out.state = fleet_key::Search::State::Unavailable;
      } else if (value != nullptr) {
        const gchar* text = secret_value_get_text(value);
        if (text != nullptr) out.seedHex = text;
      }
      if (value != nullptr) secret_value_unref(value);
    }
    g_list_free_full(items, g_object_unref);
  }
  return out;
}

bool StoreSpot(const std::string& networkId, const std::string& seedHex) {
  GError* error = nullptr;
  const gboolean stored = secret_password_store_sync(
      &kSpotSchema, SECRET_COLLECTION_DEFAULT, kItemLabel, seedHex.c_str(), nullptr, &error,
      "application", kApplicationAttribute, "network_id", networkId.c_str(), nullptr);
  if (error != nullptr) {
    g_error_free(error);
    return false;
  }
  return stored != FALSE;
}

bool ClearSpot(const std::string& networkId) {
  GError* error = nullptr;
  secret_password_clear_sync(&kSpotSchema, nullptr, &error, "application", kApplicationAttribute,
                             "network_id", networkId.c_str(), nullptr);
  if (error != nullptr) {
    g_error_free(error);
    return false;
  }
  return true;
}

fleet_key::Keyring SecretServiceKeyring(bool mayAskToUnlock) {
  fleet_key::Keyring keyring;
  keyring.search = [mayAskToUnlock](const std::string& networkId, bool loadSecret) {
    return SearchSpot(networkId, loadSecret, mayAskToUnlock);
  };
  keyring.store = StoreSpot;
  keyring.clear = ClearSpot;
  return keyring;
}

std::string AnswerFor(fleet_key::Loaded loaded) {
  switch (loaded.kind) {
    case fleet_key::Loaded::Kind::Found:
      return std::move(loaded.seedHex);
    case fleet_key::Loaded::Kind::None:
      return {};
    case fleet_key::Loaded::Kind::Absent:
      return urnet::BittensorLocalKeyStoreAbsent;
    case fleet_key::Loaded::Kind::Unavailable:
      break;
  }
  return urnet::BittensorLocalKeyStoreUnavailable;
}

}  // namespace

urnet::SnFleetClaimStore NewSnFleetClaimStore(std::function<bool()> mayAskToUnlock) {
  const auto mayAsk = [ask = std::move(mayAskToUnlock)] { return ask && ask(); };
  urnet::SnFleetClaimStore store;
  store.load_sn_fleet_hotkey_seed = [mayAsk](std::string networkId) {
    std::scoped_lock lock(StoreLock());
    return AnswerFor(fleet_key::Load(SecretServiceKeyring(mayAsk()), networkId));
  };
  store.save_sn_fleet_hotkey_seed = [mayAsk](std::string networkId, std::string seedHex) {
    std::scoped_lock lock(StoreLock());
    return fleet_key::Save(SecretServiceKeyring(mayAsk()), networkId, seedHex);
  };
  store.load_sn_fleet_coldkey_phrase = [mayAsk](std::string networkId) {
    return NewBittensorKeyStore(mayAsk()).key_phrase(std::move(networkId));
  };
  return store;
}

bool SnFleetKeyForgetNetwork(const std::string& networkId) {
  std::scoped_lock lock(StoreLock());
  return fleet_key::Forget(SecretServiceKeyring(/*mayAskToUnlock=*/true), networkId);
}

}  // namespace urnw
