// The account points as wired into the app (owner, 2026-12-08, through the
// coordinator: account points join the earnings work in the sdk): the Earnings
// page reloads them through the sdk's AccountPointsViewController, one per
// session on the Api, which reads them, sums them by event and keeps a load
// state in which a failed reload keeps the figures shown, with its tests in
// the sdk. Linux read and bucketed them itself, and hid the points card while
// every reload was out and after a failure. The Refer page's referral figure
// is the sdk's sum too. The page needs GTK and the SDK, so this reads its
// sources.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(AccountPointsWiring_TheEarningsPageReloadsThroughTheSdk) {
  const std::string page = ReadCode("EarningsPage.cpp");
  const std::string open = FunctionBody(page, "void EarningsPage::OpenAccountPoints()");
  UR_EXPECT_TRUE(Contains(open, "host_.api().openAccountPointsViewController();"));
  UR_EXPECT_TRUE(Contains(open, "accountPointsSub_.emplace(accountPointsVc_->addSnapshotListener("));
  const std::string load = FunctionBody(page, "void EarningsPage::LoadEarnings()");
  UR_EXPECT_TRUE(Contains(load, "if (accountPointsVc_) accountPointsVc_->refresh();"));
  UR_EXPECT_FALSE(Contains(page, "getAccountPoints"));
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void EarningsPage::ResetForSignOut()"),
                          "CloseAccountPoints();"));
  // no buckets of the page's own
  UR_EXPECT_FALSE(Contains(page, "AggregatePoints"));
  UR_EXPECT_FALSE(Contains(page, "struct PointsBreakdown"));
}

// The card stays through a reload and a failed one: only the first load, and a
// failure with nothing shown, put it away
UR_TEST(AccountPointsWiring_AFailedReloadKeepsTheCard) {
  const std::string apply =
      FunctionBody(ReadCode("EarningsPage.cpp"), "void EarningsPage::ApplyPoints(");
  UR_EXPECT_TRUE(Before(apply, "if (snapshot.load_state == urnet::AccountPointsLoadLoaded) {",
                        "pointsCard_->set_visible(true);"));
  UR_EXPECT_FALSE(Contains(apply, "Fetch::"));
  UR_EXPECT_FALSE(Contains(apply, "points_.clear();"));
}

UR_TEST(AccountPointsWiring_TheReferralFigureIsTheSdksSum) {
  const std::string page = ReadCode("ReferralsPage.cpp");
  UR_EXPECT_TRUE(Contains(page, "urnet::accountPointsSumsOf(result->network_points)"));
  UR_EXPECT_FALSE(Contains(page, "ReferralPointsOf"));
}
