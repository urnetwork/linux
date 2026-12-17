// The provider identities draw the sdk's rows (owner, 2026-12-08: "Fix now,
// through the SDK"): PostQuantumIdentityViewController's
// getProviderIdentityRows carries each provider's canonical key hash and the
// display form a row shows (groups of 4, the first 4, an ellipsis, the last 2),
// the same on every platform. The app hashed each key itself
// (urnet::publicIdentityKeyHash, since the ProviderIdentity method does not
// cross the c abi) and grouped the hash with its own copy of the rule
// (FormatIdentityKeyHashForDisplay). Read from SdkHost.cpp and
// PostQuantumIdentity.cpp/.hpp with their comments blanked.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(PostQuantumIdentityRows_TheHostReadsTheControllersRows) {
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string rows = FunctionBody(host, "SdkHost::ProviderIdentityRows() {");
  UR_EXPECT_TRUE(Contains(rows, "pqiVc_->getProviderIdentityRows()"));
  // the identities without the sdk's hash forms
  UR_EXPECT_FALSE(Contains(host, "pqiVc_->getProviderIdentities()"));
}

UR_TEST(PostQuantumIdentityRows_TheRowsTakeTheSdksHashes) {
  const std::string identity = ReadCode("PostQuantumIdentity.cpp");
  const std::string read =
      FunctionBody(identity, "std::vector<IdentityRow> ReadProviderIdentityRows(SdkHost& host)");
  UR_EXPECT_TRUE(Contains(read, "host.ProviderIdentityRows()"));
  UR_EXPECT_TRUE(Contains(read, "row.hash = identity.PublicKeyHash;"));
  UR_EXPECT_TRUE(Contains(read, "row.displayHash = identity.DisplayHash;"));
  // the hash the app computed itself
  UR_EXPECT_FALSE(Contains(identity, "publicIdentityKeyHash("));
}

UR_TEST(PostQuantumIdentityRows_TheSheetDrawsTheSdksDisplayHash) {
  const std::string identity = ReadCode("PostQuantumIdentity.cpp");
  const std::string refresh = FunctionBody(identity, "void ProviderIdentitiesSheet::Refresh()");
  UR_EXPECT_TRUE(Contains(refresh, "Gtk::make_managed<Gtk::Label>(row.displayHash)"));
  // a copy still takes the canonical hash, never a grouped form
  UR_EXPECT_TRUE(Contains(refresh, "copyable(hashLabel, row.hash,"));
  // the app's own grouping rule is gone
  for (const std::string& copy : {std::string("FormatIdentityKeyHashForDisplay"),
                                  std::string("HashGroups"), std::string("JoinGroups")}) {
    UR_EXPECT_TRUE_MSG(copy, !Contains(identity, copy));
    UR_EXPECT_TRUE_MSG(copy, !Contains(ReadCode("PostQuantumIdentity.hpp"), copy));
  }
}
