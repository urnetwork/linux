// The Top 200 spot's key in the keyring (src/SnFleetKeyRules.hpp): the SDK makes
// a new key when the store says there is none, so "none" may only come from a
// search of an open keyring that found nothing. Before the locked case was a case
// of its own, a keyring that shows nothing while it is locked read as "no key",
// and the spot that was paid for would have been left behind for a second one.
//
// The seeds are made up here; nothing in this file is a key.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "SnFleetKeyRules.hpp"
#include "TestHarness.hpp"

namespace {

namespace key = urnw::fleet_key;
using State = key::Search::State;
using Kind = key::Loaded::Kind;

const std::string kNetworkA = "01890000-0000-7000-8000-000000000001";
const std::string kNetworkB = "01890000-0000-7000-8000-000000000002";
const std::string kSeed(64, 'a');
const std::string kOtherSeed(64, 'b');

// A keyring in memory, with what a real one can do to the rules.
struct FakeKeyring {
  std::vector<std::pair<std::string, std::string>> items;  // network id, seed
  State state = State::Ran;
  bool locked = false;      // items show, their secrets don't
  bool hidesItems = false;  // while it is locked, not even the items show
  bool storeFails = false;
  bool storeLoses = false;    // says it stored, and holds nothing
  bool storeGarbles = false;  // holds something else
  bool clearFails = false;
  bool clearKeeps = false;  // says it cleared, and still holds the item
  int stores = 0;
  int secretReads = 0;

  key::Keyring Ring() {
    key::Keyring ring;
    ring.search = [this](const std::string& networkId, bool loadSecret) {
      key::Search out;
      out.state = state;
      if (state != State::Ran) return out;
      out.locked = locked;
      if (locked && hidesItems) return out;
      for (const auto& [network, seed] : items) {
        if (network != networkId) continue;
        ++out.items;
        if (out.items != 1 || !loadSecret || locked) continue;
        ++secretReads;
        out.seedHex = seed;
      }
      return out;
    };
    ring.store = [this](const std::string& networkId, const std::string& seedHex) {
      ++stores;
      if (storeFails) return false;
      if (!storeLoses) items.emplace_back(networkId, storeGarbles ? kOtherSeed : seedHex);
      return true;
    };
    ring.clear = [this](const std::string& networkId) {
      if (clearFails) return false;
      if (clearKeeps) return true;
      std::vector<std::pair<std::string, std::string>> kept;
      for (auto& item : items) {
        if (item.first != networkId) kept.push_back(std::move(item));
      }
      items = std::move(kept);
      return true;
    };
    return ring;
  }
};

}  // namespace

UR_TEST(SnFleetKeyRules_ANetworkFindsItsOwnKeyOnly) {
  FakeKeyring keyring;
  keyring.items = {{kNetworkA, kSeed}};
  const key::Loaded found = key::Load(keyring.Ring(), kNetworkA);
  UR_EXPECT_TRUE(found.kind == Kind::Found);
  UR_EXPECT_TRUE(found.seedHex == kSeed);
  UR_EXPECT_TRUE(key::Load(keyring.Ring(), kNetworkB).kind == Kind::None);
}

// The one that costs money: anything but an open keyring with no item is not "none".
UR_TEST(SnFleetKeyRules_OnlyAnOpenEmptyKeyringSaysNone) {
  FakeKeyring keyring;
  UR_EXPECT_TRUE(key::Load(keyring.Ring(), kNetworkA).kind == Kind::None);

  keyring.state = State::Unavailable;
  UR_EXPECT_TRUE(key::Load(keyring.Ring(), kNetworkA).kind == Kind::Unavailable);
  keyring.state = State::Absent;
  UR_EXPECT_TRUE(key::Load(keyring.Ring(), kNetworkA).kind == Kind::Absent);
  keyring.state = State::Ran;

  // locked, with the item in view
  keyring.items = {{kNetworkA, kSeed}};
  keyring.locked = true;
  UR_EXPECT_TRUE(key::Load(keyring.Ring(), kNetworkA).kind == Kind::Unavailable);
  // locked, and it shows nothing
  keyring.hidesItems = true;
  UR_EXPECT_TRUE(key::Load(keyring.Ring(), kNetworkA).kind == Kind::Unavailable);
  keyring.locked = false;

  // an item with no secret, and two items
  keyring.items = {{kNetworkA, ""}};
  UR_EXPECT_TRUE(key::Load(keyring.Ring(), kNetworkA).kind == Kind::Unavailable);
  keyring.items = {{kNetworkA, kSeed}, {kNetworkA, kOtherSeed}};
  const key::Loaded two = key::Load(keyring.Ring(), kNetworkA);
  UR_EXPECT_TRUE(two.kind == Kind::Unavailable);
  UR_EXPECT_TRUE(two.seedHex.empty());

  // no network is no question
  UR_EXPECT_TRUE(key::Load(keyring.Ring(), "").kind == Kind::Unavailable);
}

UR_TEST(SnFleetKeyRules_ASaveCountsOnceItIsReadBack) {
  FakeKeyring keyring;
  UR_EXPECT_TRUE(key::Save(keyring.Ring(), kNetworkA, kSeed));
  UR_EXPECT_TRUE(key::Load(keyring.Ring(), kNetworkA).seedHex == kSeed);
  UR_EXPECT_EQ(1, keyring.stores);

  FakeKeyring fails;
  fails.storeFails = true;
  UR_EXPECT_FALSE(key::Save(fails.Ring(), kNetworkA, kSeed));
  FakeKeyring loses;
  loses.storeLoses = true;
  UR_EXPECT_FALSE(key::Save(loses.Ring(), kNetworkA, kSeed));
  FakeKeyring garbles;
  garbles.storeGarbles = true;
  UR_EXPECT_FALSE(key::Save(garbles.Ring(), kNetworkA, kSeed));
}

// An item that is there is never replaced, whatever it holds, and a keyring that
// can't say whether one is there takes none.
UR_TEST(SnFleetKeyRules_ASaveNeverReplaces) {
  FakeKeyring keyring;
  keyring.items = {{kNetworkA, kSeed}};
  UR_EXPECT_FALSE(key::Save(keyring.Ring(), kNetworkA, kOtherSeed));
  UR_EXPECT_FALSE(key::Save(keyring.Ring(), kNetworkA, kSeed));
  UR_EXPECT_EQ(0, keyring.stores);
  UR_EXPECT_TRUE(key::Load(keyring.Ring(), kNetworkA).seedHex == kSeed);
  // the search before a save asks for no secret
  UR_EXPECT_EQ(1, keyring.secretReads);

  FakeKeyring hides;
  hides.items = {{kNetworkA, kSeed}};
  hides.locked = true;
  hides.hidesItems = true;
  UR_EXPECT_FALSE(key::Save(hides.Ring(), kNetworkA, kOtherSeed));
  for (const State state : {State::Unavailable, State::Absent}) {
    FakeKeyring away;
    away.state = state;
    UR_EXPECT_FALSE(key::Save(away.Ring(), kNetworkA, kSeed));
    UR_EXPECT_EQ(0, away.stores);
  }
  UR_EXPECT_EQ(0, hides.stores);
  UR_EXPECT_FALSE(key::Save(FakeKeyring().Ring(), "", kSeed));
  FakeKeyring empty;
  UR_EXPECT_FALSE(key::Save(empty.Ring(), kNetworkA, ""));
  UR_EXPECT_EQ(0, empty.stores);
}

UR_TEST(SnFleetKeyRules_ADeletedAccountsKeyIsShownGone) {
  FakeKeyring keyring;
  keyring.items = {{kNetworkA, kSeed}, {kNetworkB, kOtherSeed}};
  UR_EXPECT_TRUE(key::Forget(keyring.Ring(), kNetworkA));
  UR_EXPECT_TRUE(key::Load(keyring.Ring(), kNetworkA).kind == Kind::None);
  UR_EXPECT_TRUE(key::Load(keyring.Ring(), kNetworkB).seedHex == kOtherSeed);
  // nothing there is gone already
  UR_EXPECT_TRUE(key::Forget(keyring.Ring(), kNetworkA));

  keyring.clearKeeps = true;
  UR_EXPECT_FALSE(key::Forget(keyring.Ring(), kNetworkB));
  keyring.clearKeeps = false;
  keyring.clearFails = true;
  UR_EXPECT_FALSE(key::Forget(keyring.Ring(), kNetworkB));
  keyring.clearFails = false;
  // a locked keyring can't show it gone
  keyring.locked = true;
  keyring.hidesItems = true;
  UR_EXPECT_FALSE(key::Forget(keyring.Ring(), kNetworkA));
  UR_EXPECT_FALSE(key::Forget(keyring.Ring(), ""));
}
