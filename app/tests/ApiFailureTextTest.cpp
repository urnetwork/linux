// A failed call's line by the sdk's kind of its error (ApiFailureText.hpp):
// "couldn't confirm" for an unknown outcome or one still in progress, busy
// for retry_shortly, sign in again for not_sent, the screen's own line for the
// rest; the table never takes the call's text, so none can reach a screen
// (owner decisions 1, 2 and 5, 2026-12-14).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "ApiFailureText.hpp"

namespace {

constexpr urnw::ApiLine kFailed{"screen_failed", "The screen's own line."};
constexpr urnw::ApiLine kUnconfirmed{"screen_unconfirmed", "We couldn't confirm it."};

bool Same(const urnw::ApiLine& a, const urnw::ApiLine& b) {
  return std::string(a.key) == b.key && std::string(a.english) == b.english;
}

}  // namespace

UR_TEST(ApiFailureText_EachKindHasItsLine) {
  namespace e = urnw::api_error;
  UR_EXPECT_TRUE(Same(kUnconfirmed, urnw::ApiFailureLine(e::kOutcomeUnknown, kFailed, kUnconfirmed)));
  UR_EXPECT_TRUE(Same(kUnconfirmed, urnw::ApiFailureLine(e::kInProgress, kFailed, kUnconfirmed)));
  UR_EXPECT_TRUE(Same(urnw::kApiBusy, urnw::ApiFailureLine(e::kRetryShortly, kFailed, kUnconfirmed)));
  UR_EXPECT_TRUE(
      Same(urnw::kApiSignInAgain, urnw::ApiFailureLine(e::kNotSent, kFailed, kUnconfirmed)));
  UR_EXPECT_TRUE(Same(kFailed, urnw::ApiFailureLine(e::kFailed, kFailed, kUnconfirmed)));
  // a kind a newer sdk adds, or none, is the screen's own line
  UR_EXPECT_TRUE(Same(kFailed, urnw::ApiFailureLine("", kFailed, kUnconfirmed)));
  UR_EXPECT_TRUE(Same(kFailed, urnw::ApiFailureLine("a_newer_kind", kFailed, kUnconfirmed)));
}

UR_TEST(ApiFailureText_OnlyAnUnknownOutcomeIsUnconfirmed) {
  namespace e = urnw::api_error;
  UR_EXPECT_TRUE(e::Unconfirmed(e::kOutcomeUnknown));
  UR_EXPECT_TRUE(e::Unconfirmed(e::kInProgress));
  UR_EXPECT_FALSE(e::Unconfirmed(e::kNotSent));
  UR_EXPECT_FALSE(e::Unconfirmed(e::kRetryShortly));
  UR_EXPECT_FALSE(e::Unconfirmed(e::kFailed));
  UR_EXPECT_FALSE(e::Unconfirmed(""));
}
