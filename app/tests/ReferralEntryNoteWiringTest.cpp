// A sign-up referral code whose check failed (the sdk ReferralCodeEntry's
// check_failed) shows a neutral note in the plain caption style, not a red
// error: the code still goes with network create, and the server checks it
// there (coordinator 2026-12-08, under the owner's "Fix now, through the
// SDK"). The box showed "Something went wrong." in the error red, which it
// gave every line. Read from the sources with their comments blanked.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(ReferralEntryNote_ACheckThatFailedIsANeutralNote) {
  const std::string box = ReadCode("ReferralCodeBox.cpp");
  const std::string apply = FunctionBody(box, "void ReferralCodeBox::ApplyVerdict()");
  UR_EXPECT_TRUE(Before(apply, "urnet::ReferralCodeVerdictCheckFailed",
                        "T_(\"referral_code_check_failed\","));
  UR_EXPECT_FALSE(Contains(apply, "something_went_wrong"));
  // the error red only for a refused code: the line takes it per verdict
  UR_EXPECT_TRUE(Before(apply, "if (message && !checkFailed) {",
                        "supporting_->add_css_class(\"ur-error-text\");"));
  UR_EXPECT_TRUE(Contains(apply, "supporting_->remove_css_class(\"ur-error-text\");"));
  UR_EXPECT_FALSE(Contains(FunctionBody(box, "ReferralCodeBox::ReferralCodeBox("),
                           "supporting_->add_css_class(\"ur-error-text\");"));
}
