// The royal welcome, shown when a referral network is linked, names both
// bonuses from the referral controller's terms: "you get +A GiB/day and your
// friend gets +B GiB/day" (coordinator 2026-12-08, under the owner's "Fix now,
// through the SDK"). It said "you and your friend each get +N" with the bonus
// per referral, one figure for two terms: the referred bonus this network gets
// and the bonus per referral its friend gets. Read from the sources with their
// comments blanked.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(ReferralWelcomeCopy_TheWelcomeNamesBothBonuses) {
  const std::string panel =
      FunctionBody(ReadCode("ReferralRoyalty.cpp"), "Gtk::Box* MakeRoyalWelcomePanel()");
  UR_EXPECT_TRUE(Contains(panel, "T_(\"referral_royal_welcome_bonuses\","));
  // this network's referred bonus first, then the friend's bonus per referral
  UR_EXPECT_TRUE(Before(panel, "CurrentReferralTerms().referredBonusGibPerDay,",
                        "CurrentReferralTerms().bonusGibPerDay)"));
}

UR_TEST(ReferralWelcomeCopy_TheEachCopyIsRetired) {
  for (const char* file : {"ReferralRoyalty.cpp", "ReferralsPage.cpp", "AccountPage.cpp",
                           "MainWindow.cpp"}) {
    UR_EXPECT_FALSE(Contains(ReadCode(file), "referral_royal_welcome_detail"));
  }
}
