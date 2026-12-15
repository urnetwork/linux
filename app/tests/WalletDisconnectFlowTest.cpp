// The payout wallet disconnect dialog's verdicts (WalletDisconnectFlow.hpp)
// on the sdk's answers: a disconnect the re-check found done is done, never
// "code expired"; one it can't tell keeps the code step and its code and says
// it couldn't confirm; a code request with an unknown outcome opens the code
// step with no address and holds Email me a code a minute, so a code on its
// way is not voided; a failure that changed nothing is worded by its kind
// (linux audit LIN-7; owner decision 2). Every unanswered call used to read
// "Something went wrong.", with nothing held.
//
// WalletDisconnectWiring reads the page: the disconnect goes through the
// sdk's re-check helper, and the code request reads its kind in its callback.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WalletDisconnectFlow.hpp"
#include "WiringSource.hpp"

namespace wd = urnw::wallet_disconnect;
namespace e = urnw::api_error;

namespace {

bool IsLine(const wd::Verdict& v, const char* key) { return std::string(v.line.key) == key; }

}  // namespace

UR_TEST(WalletDisconnectFlow_ADisconnectTheRecheckFoundDoneIsDone) {
  wd::DisconnectAnswer answer;
  answer.outcome = "done";
  answer.answered = true;
  answer.disconnected = true;
  answer.errorKind = e::kOutcomeUnknown;  // the call's answer was lost
  UR_EXPECT_TRUE(wd::DecideDisconnect(answer, wd::DefaultSettings()).next == wd::Next::Done);
}

UR_TEST(WalletDisconnectFlow_ADisconnectTheRecheckCantTellKeepsTheCodeStep) {
  wd::DisconnectAnswer answer;
  answer.outcome = "outcome_unknown";
  answer.errorKind = e::kInProgress;
  const wd::Verdict v = wd::DecideDisconnect(answer, wd::DefaultSettings());
  UR_EXPECT_TRUE(v.next == wd::Next::Line);
  UR_EXPECT_TRUE(IsLine(v, "wallet_disconnect_outcome_unknown"));
  UR_EXPECT_TRUE(3000 <= v.holdMs);
}

UR_TEST(WalletDisconnectFlow_ACodeThatMayBeOnItsWayIsWaitedFor) {
  wd::CodeAnswer answer;
  answer.errorKind = e::kOutcomeUnknown;
  const wd::Verdict v = wd::DecideCode(answer, wd::DefaultSettings());
  UR_EXPECT_TRUE(v.next == wd::Next::CodeStep);
  UR_EXPECT_TRUE(v.sentTo.empty());
  UR_EXPECT_TRUE(IsLine(v, "wallet_disconnect_code_outcome_unknown"));
  UR_EXPECT_EQ(60000, v.holdMs);
}

UR_TEST(WalletDisconnectFlow_AFailureThatChangedNothingIsWordedByItsKind) {
  wd::CodeAnswer busy;
  busy.errorKind = e::kRetryShortly;
  busy.retryAfterMillis = 1000;
  wd::Verdict v = wd::DecideCode(busy, wd::DefaultSettings());
  UR_EXPECT_TRUE(v.next == wd::Next::Line && IsLine(v, "api_error_busy"));
  UR_EXPECT_EQ(1000, v.holdMs);
  wd::DisconnectAnswer notSent;
  notSent.outcome = "not_done";
  notSent.errorKind = e::kNotSent;
  v = wd::DecideDisconnect(notSent, wd::DefaultSettings());
  UR_EXPECT_TRUE(v.next == wd::Next::Line && IsLine(v, "api_error_sign_in_again"));
  wd::CodeAnswer failed;
  failed.errorKind = e::kFailed;
  v = wd::DecideCode(failed, wd::DefaultSettings());
  UR_EXPECT_TRUE(IsLine(v, "something_went_wrong"));
  UR_EXPECT_EQ(0, v.holdMs);
}

UR_TEST(WalletDisconnectFlow_ARefusalIsTheRefusal) {
  wd::DisconnectAnswer answer;
  answer.outcome = "not_done";
  answer.answered = true;
  answer.refusalCode = "code_invalid";
  UR_EXPECT_TRUE(wd::DecideDisconnect(answer, wd::DefaultSettings()).next == wd::Next::Refusal);
  wd::CodeAnswer sent;
  sent.answered = true;
  sent.sentTo = "p***@example.com";
  const wd::Verdict v = wd::DecideCode(sent, wd::DefaultSettings());
  UR_EXPECT_TRUE(v.next == wd::Next::CodeStep && v.sentTo == "p***@example.com");
}

UR_TEST(WalletDisconnectWiring_TheDisconnectIsRechecked) {
  using urnw::testing::wiring::Contains;
  using urnw::testing::wiring::FunctionBody;
  using urnw::testing::wiring::ReadCode;
  const std::string earnings = ReadCode("EarningsPage.cpp");
  const std::string disconnect =
      FunctionBody(earnings, "void EarningsPage::DisconnectWallet(const std::string& code) {");
  UR_EXPECT_TRUE(Contains(disconnect, ".snWalletDisconnectAndRecheck("));
  UR_EXPECT_FALSE(Contains(disconnect, ".snWalletDisconnect("));
  const std::string code = FunctionBody(earnings, "void EarningsPage::SendWalletDisconnectCode() {");
  UR_EXPECT_TRUE(Contains(code, "ApiFailureOf(err)"));
}
