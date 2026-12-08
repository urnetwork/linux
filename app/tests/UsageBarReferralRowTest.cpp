// The usage bar's referral row draws the referral controller's snapshot: the
// figures wait for its read (a raw count of 0 read "Total referrals: 0" and
// "+0 GiB/Day" for a new user), a failed read is no "+0", and the GiB per day
// is the sdk's earned figure as it is. The capped, paid-referrals arithmetic
// is the sdk's (referral_snapshot_test.go), so the row works out nothing.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "UsageBarReferralRow.hpp"

namespace {

using urnw::UsageBarReferralKind;
using urnw::UsageBarReferralRowFor;

UR_TEST(usageBarReferralRowWaitsForTheRead) {
  UR_EXPECT_TRUE(UsageBarReferralRowFor("loading", 0, 0).kind == UsageBarReferralKind::Loading);
  // no session: an empty snapshot shows no figures either
  UR_EXPECT_TRUE(UsageBarReferralRowFor("", 0, 0).kind == UsageBarReferralKind::Loading);
}

UR_TEST(usageBarReferralRowFailedReadIsNotAZeroBonus) {
  const auto row = UsageBarReferralRowFor("failed", 0, 0);
  UR_EXPECT_TRUE(row.kind == UsageBarReferralKind::Unavailable);
}

UR_TEST(usageBarReferralRowShowsTheLandedCount) {
  auto row = UsageBarReferralRowFor("loaded", 2, 6);
  UR_EXPECT_TRUE(row.kind == UsageBarReferralKind::Earned);
  UR_EXPECT_EQ(int64_t{2}, row.totalReferrals);
  UR_EXPECT_EQ(int64_t{6}, row.earnedGibPerDay);
  // no referrals really earns nothing once the read says so
  row = UsageBarReferralRowFor("loaded", 0, 0);
  UR_EXPECT_TRUE(row.kind == UsageBarReferralKind::Earned);
  UR_EXPECT_EQ(int64_t{0}, row.earnedGibPerDay);
}

// 25 referrals on a cap of 20 at 3 GiB/day: the sdk's snapshot says 60, and
// the row shows 60. It no longer caps or multiplies anything itself.
UR_TEST(usageBarReferralRowShowsTheSdksEarnedFigure) {
  const auto row = UsageBarReferralRowFor("loaded", 25, 60);
  UR_EXPECT_EQ(int64_t{25}, row.totalReferrals);
  UR_EXPECT_EQ(int64_t{60}, row.earnedGibPerDay);
}

}  // namespace
