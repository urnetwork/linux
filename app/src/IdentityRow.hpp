// One provider's post-quantum identity as the app's surfaces hold it, and whether
// two reads of them are the same identities. The identities are a set: the
// device collects them from a map, so a read of the same ones comes in another
// order, and an order is never a change (owner, 2026-12-18: the comparison is
// independent of order). Free of GTK and the SDK, so tests/IdentityRowTest.cpp
// runs it anywhere; PostQuantumIdentity.hpp reads the rows and draws them.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace urnw {

// One identity row (each provider in the list and the provider-locations
// badge join): the client id, the canonical hash (what a copy takes), the
// SDK's display form of it (urnet::PostQuantumIdentityRow DisplayHash: groups
// of 4, the first 4, an ellipsis, the last 2), and the raw public identity key
// the identicons render from.
struct IdentityRow {
  std::string clientId;
  std::string hash;
  std::string displayHash;
  std::vector<uint8_t> key;
};

// The same identities, by (client id, hash), in any order: the identicons derive
// from the key, which the hash captures (apple ProviderIdentityRow ==).
inline bool SameIdentityRows(const std::vector<IdentityRow>& a, const std::vector<IdentityRow>& b) {
  return a.size() == b.size() &&
         std::is_permutation(a.begin(), a.end(), b.begin(),
                             [](const IdentityRow& x, const IdentityRow& y) {
                               return x.clientId == y.clientId && x.hash == y.hash;
                             });
}

}  // namespace urnw
