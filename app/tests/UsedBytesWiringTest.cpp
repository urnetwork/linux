// The usage bar's used data is the SDK's rule (urnet::usedBalanceByteCount,
// never below 0; owner 2026-12-08: "Fix now, through the SDK"). The balance
// store subtracted on its own, and the server samples the start, available
// and pending counts on their own, so the raw difference could go negative
// and print "-N B". The store needs GTK and the SDK, so this reads its source.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Contains;
using urnw::testing::wiring::ReadCode;

UR_TEST(UsedBytesWiring_TheUsedDataIsTheSdksRule) {
  const std::string store = ReadCode("SubscriptionBalance.cpp");
  UR_EXPECT_TRUE(Contains(store, "usedByteCount_ = urnet::usedBalanceByteCount(result);"));
  for (const char* file : {"SubscriptionBalance.cpp", "AccountPage.cpp", "MainWindow.cpp", "ConnectPage.cpp"}) {
    UR_EXPECT_TRUE_MSG(file, !Contains(ReadCode(file), "start_balance_byte_count -"));
  }
}
