// Account > sign-in methods when an add or a remove failed
// (SignInMethodFailure.hpp): a refusal shows its words or the action's line,
// a busy server and a call needing a sign-in say so, and any other call
// failure, which may have lost the answer of a change that went through,
// reads the methods again and says it couldn't confirm only when they don't
// show the change. The page showed the call's own text (owner decision 5;
// the linux audit's section 7).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>
#include <vector>

#include "SignInMethodFailure.hpp"
#include "WiringSource.hpp"

namespace sm = urnw::sign_in_method;

UR_TEST(SignInMethodFailure_ARefusalShowsItsWordsOrTheLine) {
  sm::Verdict v = sm::AfterFailure(false, "", "That email is already used.", sm::kAddFailed);
  UR_EXPECT_TRUE(v.next == sm::Next::Words);
  v = sm::AfterFailure(false, "", "", sm::kRemoveFailed);
  UR_EXPECT_TRUE(v.next == sm::Next::Line && std::string(v.line.key) == "sign_in_method_remove_failed");
}

UR_TEST(SignInMethodFailure_ACallsFailureIsWordedByItsKindOrReadsTheListAgain) {
  sm::Verdict v = sm::AfterFailure(true, "retry_shortly", "", sm::kAddFailed);
  UR_EXPECT_TRUE(v.next == sm::Next::Line && std::string(v.line.key) == "api_error_busy");
  v = sm::AfterFailure(true, "not_sent", "", sm::kAddFailed);
  UR_EXPECT_TRUE(v.next == sm::Next::Line && std::string(v.line.key) == "api_error_sign_in_again");
  for (const char* kind : {"failed", "outcome_unknown", "in_progress"}) {
    v = sm::AfterFailure(true, kind, "", sm::kRemoveFailed);
    UR_EXPECT_TRUE_MSG(kind, v.next == sm::Next::Reread &&
                                 std::string(v.line.key) == "sign_in_method_outcome_unknown");
  }
}

UR_TEST(SignInMethodFailure_TheListReadAgainDecides) {
  const std::vector<std::string> methods{"Email", "google"};
  UR_EXPECT_TRUE(sm::AddShows(methods, "email"));
  UR_EXPECT_FALSE(sm::AddShows(methods, "phone"));
  UR_EXPECT_TRUE(sm::RemoveShows(methods, "solana"));
  UR_EXPECT_FALSE(sm::RemoveShows(methods, "GOOGLE"));
}

UR_TEST(SignInMethodFailureWiring_TheAccountPageWordsAddAndRemove) {
  using urnw::testing::wiring::Contains;
  using urnw::testing::wiring::FunctionBody;
  using urnw::testing::wiring::ReadCode;
  const std::string account = ReadCode("AccountPage.cpp");
  const std::string remove = FunctionBody(account, "void AccountPage::RemoveAuth(const std::string& authType) {");
  UR_EXPECT_TRUE(Contains(remove, "sign_in_method::AfterFailure("));
  UR_EXPECT_TRUE(Contains(remove, "RereadAfterRemove(authType);"));
  UR_EXPECT_TRUE(Contains(account, "sign_in_method::kAddFailed"));
  UR_EXPECT_TRUE(Contains(account, "sheet.RereadAfterAdd(method, done);"));
}
