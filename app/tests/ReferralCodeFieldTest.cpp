// Support inbox 1698: invitees missed the referral code entry, a flat "Add
// referral code" toggle with an Apply button. Sign-up now shows the optional
// field above Continue (the Windows sign-up's bonus code box).
//
// The field's rules are the sdk's ReferralCodeEntry (owner 2026-12-08: "Fix
// now, through the SDK"), pinned by the sdk's own tests: what the typed text
// means, the check delay, the verdicts, that an answer for changed text is
// dropped, and which code network create carries. Read from the sources with
// their comments blanked, the box hands every edit to the entry, Enter asks
// for the check, the box draws the entry's verdict, the create call carries
// the entry's create_code as it is, and the app keeps no copy of the rules.
// The Referrals page's "Add referral code" action is pinned here too.
//
// SPDX-License-Identifier: MPL-2.0
#include "ReferralCodeField.hpp"
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

namespace {

using urnw::ReferralNetworkOffersAddCode;
using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(referralCodeFieldIsTheSdksEntry) {
  const std::string box = ReadCode("ReferralCodeBox.cpp");
  UR_EXPECT_TRUE(!box.empty());
  // one entry per fresh form, on the Api as it is then, closed with the box
  UR_EXPECT_TRUE(Contains(FunctionBody(box, "void ReferralCodeBox::OpenEntry()"),
                          "urnet::newReferralCodeEntry(host_.api())"));
  UR_EXPECT_TRUE(Contains(FunctionBody(box, "void ReferralCodeBox::Reset()"), "OpenEntry();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(box, "void ReferralCodeBox::CloseEntry()"),
                          "entry_->close();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(box, "ReferralCodeBox::~ReferralCodeBox()"),
                          "CloseEntry();"));
  // every edit goes to the entry, and Enter asks for the check now
  UR_EXPECT_TRUE(Contains(FunctionBody(box, "void ReferralCodeBox::OnChanged()"),
                          "entry_->setCode(code_->get_text().raw());"));
  UR_EXPECT_TRUE(Contains(box, "code_->signal_activate().connect([this] { CheckNow(); });"));
  UR_EXPECT_TRUE(Contains(FunctionBody(box, "void ReferralCodeBox::CheckNow()"),
                          "entry_->checkNow();"));
}

UR_TEST(referralCodeFieldDrawsTheEntrysVerdict) {
  const std::string apply =
      FunctionBody(ReadCode("ReferralCodeBox.cpp"), "void ReferralCodeBox::ApplyVerdict()");
  UR_EXPECT_TRUE(Before(apply, "urnet::ReferralCodeVerdictInvalid", "T_(\"invalid_referral_code\""));
  UR_EXPECT_TRUE(Before(apply, "urnet::ReferralCodeVerdictCapped", "T_(\"referral_code_capped\""));
  // a check that did not answer is no verdict on the code
  UR_EXPECT_TRUE(
      Before(apply, "urnet::ReferralCodeVerdictCheckFailed", "T_(\"referral_code_check_failed\""));
  UR_EXPECT_TRUE(Before(apply, "if (message && !checkFailed)",
                         "supporting_->add_css_class(\"ur-error-text\");"));
  UR_EXPECT_TRUE(Contains(apply, "supporting_->remove_css_class(\"ur-error-text\");"));
  UR_EXPECT_TRUE(
      Contains(apply, "appliedRow_->set_visible(verdict == urnet::ReferralCodeVerdictValid);"));
}

// Audit item 19 (Windows): the code went with create only once its check had
// passed. Here create carries the entry's create_code, whatever the verdict.
UR_TEST(referralCodeCreateCarriesTheEntrysCodeAsItIs) {
  const std::string createCode = FunctionBody(ReadCode("ReferralCodeBox.cpp"),
                                              "std::string ReferralCodeBox::CreateCode() const");
  UR_EXPECT_TRUE(Contains(createCode, "return snapshot->create_code;"));
  const std::string cont =
      FunctionBody(ReadCode("AuthViews.cpp"), "void CreateNetworkPage::OnContinue()");
  UR_EXPECT_TRUE(Contains(cont, "const std::string referralCode = referralCode_->CreateCode();"));
  UR_EXPECT_TRUE(
      Contains(cont, "host_.CreateNetwork(networkName, userAuth, password, referralCode, done);"));
  UR_EXPECT_TRUE(
      Contains(cont, "host_.CreateNetworkWithPendingWallet(networkName, referralCode, done);"));
  UR_EXPECT_TRUE(
      Contains(cont, "host_.CreateNetworkWithPendingSso(networkName, referralCode, done);"));
  // no gate of the page's own on the verdict
  UR_EXPECT_FALSE(Contains(cont, "Verdict"));
}

UR_TEST(referralCodeFieldKeepsNoCopyOfTheSdksRules) {
  const std::string field = ReadCode("ReferralCodeField.hpp");
  UR_EXPECT_TRUE(!field.empty());
  UR_EXPECT_FALSE(Contains(field, "NormalizeReferralCode"));
  UR_EXPECT_FALSE(Contains(field, "ReferralCodeVerdictOf"));
  UR_EXPECT_FALSE(Contains(field, "ReferralCodeForCreate"));
  UR_EXPECT_FALSE(Contains(field, "class ReferralCodeEntry"));
  UR_EXPECT_FALSE(Contains(field, "kReferralCheckDelayMs"));
  // the box's own debounce and check
  const std::string box = ReadCode("ReferralCodeBox.cpp");
  UR_EXPECT_FALSE(Contains(box, "signal_timeout"));
  UR_EXPECT_FALSE(Contains(box, "ValidateReferralCode"));
  UR_EXPECT_FALSE(Contains(ReadCode("SdkHost.hpp"), "ValidateReferralCode"));
}

UR_TEST(referralNetworkWithNoneLinkedOffersTheCodeEntry) {
  UR_EXPECT_TRUE(ReferralNetworkOffersAddCode(true, ""));
  UR_EXPECT_TRUE(!ReferralNetworkOffersAddCode(true, "parent_network"));
  // still loading or failed: the row stays (it opens the sheet too)
  UR_EXPECT_TRUE(!ReferralNetworkOffersAddCode(false, ""));
}

}  // namespace
