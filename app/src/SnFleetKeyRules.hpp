// What the store of the Top 200 spot's key answers (SnFleetKeyStore.hpp), over
// a keyring it is given: which reads say "there is no key", which say "can't
// say now", and when a write counts. The one rule that matters most: only a
// search of an open keyring that found nothing answers None, because the SDK
// makes a new key on it. A locked keyring, two items, an empty secret or a failed
// call is never None.
//
// Free of GTK, libsecret and the SDK (tests/SnFleetKeyRulesTest.cpp). Nothing
// here logs, and no text it returns but the seed itself comes from a secret.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <utility>

namespace urnw::fleet_key {

// One search of the keyring for a network's items.
struct Search {
  enum class State {
    Ran,          // the keyring answered: `items`, and what the one item holds
    Unavailable,  // it can't answer now
    Absent,       // there is no keyring on this device
  };
  State state = State::Unavailable;
  int items = 0;
  // the collection stayed locked: the item's, or with no item the default one,
  // which may hold one it doesn't show while it is locked
  bool locked = false;
  std::string seedHex;  // the first item's secret, when it was asked for and read
};

// The keyring as the rules use it.
struct Keyring {
  std::function<Search(const std::string& networkId, bool loadSecret)> search;
  std::function<bool(const std::string& networkId, const std::string& seedHex)> store;
  // removes every item of the network; no item isn't a failure
  std::function<bool(const std::string& networkId)> clear;
};

struct Loaded {
  enum class Kind {
    Found,        // `seedHex`
    None,         // certainly no key here: the SDK may make one
    Unavailable,  // unknown now: the SDK must not make one
    Absent,       // no secure storage on this device
  };
  Kind kind = Kind::Unavailable;
  std::string seedHex;
};

inline Loaded Load(const Keyring& keyring, const std::string& networkId) {
  Loaded out;
  if (networkId.empty()) return out;
  Search search = keyring.search(networkId, /*loadSecret=*/true);
  switch (search.state) {
    case Search::State::Unavailable:
      return out;
    case Search::State::Absent:
      out.kind = Loaded::Kind::Absent;
      return out;
    case Search::State::Ran:
      break;
  }
  if (search.locked) return out;
  if (search.items == 0) {
    out.kind = Loaded::Kind::None;
    return out;
  }
  // two items weren't written by this app, which never adds a second one: it
  // can't say which is the spot's key
  if (search.items != 1 || search.seedHex.empty()) return out;
  out.kind = Loaded::Kind::Found;
  out.seedHex = std::move(search.seedHex);
  return out;
}

// True once the seed is written and read back. An item that is there already is
// never replaced, whatever it holds, and a keyring that can't say refuses.
inline bool Save(const Keyring& keyring, const std::string& networkId,
                 const std::string& seedHex) {
  if (networkId.empty() || seedHex.empty()) return false;
  const Search before = keyring.search(networkId, /*loadSecret=*/false);
  if (before.state != Search::State::Ran || before.locked || before.items != 0) return false;
  if (!keyring.store(networkId, seedHex)) return false;
  const Loaded after = Load(keyring, networkId);
  return after.kind == Loaded::Kind::Found && after.seedHex == seedHex;
}

// True once a search shows the network has no key here.
inline bool Forget(const Keyring& keyring, const std::string& networkId) {
  if (networkId.empty()) return false;
  if (!keyring.clear(networkId)) return false;
  const Search after = keyring.search(networkId, /*loadSecret=*/false);
  return after.state == Search::State::Ran && !after.locked && after.items == 0;
}

}  // namespace urnw::fleet_key
