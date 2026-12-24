// The provider identities are a set (IdentityRow.hpp). The device collects them
// from a map, so each read of the same ones comes in another order; compared in
// order, the Provider Identities list and the provider locations' badges were
// torn down and built again at almost every read (owner, 2026-12-18: the
// comparison is independent of order).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "IdentityRow.hpp"

namespace {

urnw::IdentityRow Row(const std::string& id) {
  urnw::IdentityRow row;
  row.clientId = "client-" + id;
  row.hash = "hash-" + id;
  row.displayHash = "display-" + id;
  return row;
}

bool ById(const urnw::IdentityRow& a, const urnw::IdentityRow& b) { return a.clientId < b.clientId; }

UR_TEST(sameIdentitiesInAnyOrderAreNotAChange) {
  std::vector<urnw::IdentityRow> rows = {Row("a"), Row("b"), Row("c"), Row("d")};
  const std::vector<urnw::IdentityRow> shown = rows;
  int rebuilds = 0;
  do {
    if (!urnw::SameIdentityRows(rows, shown)) ++rebuilds;
  } while (std::next_permutation(rows.begin(), rows.end(), ById));
  UR_EXPECT_EQ(0, rebuilds);
}

UR_TEST(aChangedIdentityIsAChangeInAnyOrder) {
  const std::vector<urnw::IdentityRow> shown = {Row("a"), Row("b"), Row("c")};
  // a provider whose session verified, one whose session ended, another key
  UR_EXPECT_FALSE(urnw::SameIdentityRows({Row("d"), Row("c"), Row("b"), Row("a")}, shown));
  UR_EXPECT_FALSE(urnw::SameIdentityRows({Row("c"), Row("a")}, shown));
  std::vector<urnw::IdentityRow> rekeyed = {Row("c"), Row("b"), Row("a")};
  rekeyed[1].hash = "hash-new";
  UR_EXPECT_FALSE(urnw::SameIdentityRows(rekeyed, shown));
  // one gone and another twice is not the same set
  UR_EXPECT_FALSE(urnw::SameIdentityRows({Row("a"), Row("a"), Row("b")}, shown));
  UR_EXPECT_FALSE(urnw::SameIdentityRows(shown, {Row("a"), Row("a"), Row("b")}));
  UR_EXPECT_TRUE(urnw::SameIdentityRows({}, {}));
}

}  // namespace
