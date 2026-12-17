// With no referral controller (signed out, or a preview), the screens draw the
// sdk's default referral snapshot: loading, with the display default terms (a
// cap of 20, +3 GiB/day each way), never a zero value (coordinator
// 2026-12-08, under the owner's "Fix now, through the SDK"). The balance store
// held a zero snapshot there, so the Refer and earn panel read "0 GiB/day" and
// "0 / 0". Read from the sources with their comments blanked.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(ReferralDefaultTerms_NoControllerDrawsTheSdksDefault) {
  const std::string store = ReadCode("SubscriptionBalance.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(store, "static urnet::ReferralSnapshot DefaultReferral()"),
                          "urnet::defaultReferralSnapshot()"));
  const std::string show =
      FunctionBody(store, "void SubscriptionBalanceStore::ShowDefaultReferral()");
  UR_EXPECT_TRUE(Contains(show, "referral_ = DefaultReferral();"));
  UR_EXPECT_TRUE(Contains(show, "SetCurrentReferralTerms("));
  // from the start, and again whenever the controller closes
  UR_EXPECT_TRUE(Contains(
      FunctionBody(store, "SubscriptionBalanceStore::SubscriptionBalanceStore(SdkHost& host)"),
      "ShowDefaultReferral();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(store, "void SubscriptionBalanceStore::CloseReferral()"),
                          "ShowDefaultReferral();"));
  UR_EXPECT_FALSE(Contains(store, "referral_ = urnet::ReferralSnapshot{};"));
  UR_EXPECT_FALSE(Contains(store, "value_or(urnet::ReferralSnapshot{})"));
}
