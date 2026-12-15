// What a sign-up page does after its create failed (SignUpRetryPolicy.hpp),
// on a manual clock: an unknown outcome resends the same request, which the
// sdk resumes under the first key within its window; one still in progress
// or a busy server waits first; past the window the discovery sign-in runs
// first; a plain failure lets a new attempt start (linux audit LIN-4; owner
// decision 3). Every failure used to let a new attempt start, so the next
// Continue built a different request, a second sign-up under a new key.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include "ApiFailureText.hpp"
#include "SignUpRetryPolicy.hpp"

namespace s = urnw::signup;
namespace e = urnw::api_error;

namespace {

s::Settings FourMinutes() {
  s::Settings settings = s::DefaultSettings();
  settings.resumeWindowMs = 240000;
  return settings;
}

constexpr int64_t kStart = 1000000;  // the sign-up's first request, ms

}  // namespace

UR_TEST(SignUpRetryPolicy_AnUnknownOutcomeResendsTheSameRequest) {
  const s::Decision d = s::Decide(e::kOutcomeUnknown, kStart, kStart + 60000, kStart + 60000, 0,
                                  FourMinutes());
  UR_EXPECT_TRUE(d.action == s::Action::Resend);
}

UR_TEST(SignUpRetryPolicy_OneStillInProgressWaitsAtLeastTheHold) {
  const s::Settings settings = FourMinutes();
  const int64_t failedAt = kStart + 61000;
  s::Decision d = s::Decide(e::kInProgress, kStart, failedAt, failedAt, 0, settings);
  UR_EXPECT_TRUE(d.action == s::Action::Wait);
  UR_EXPECT_EQ(3000, d.waitMs);
  // the server's longer ask wins
  d = s::Decide(e::kInProgress, kStart, failedAt, failedAt, 5000, settings);
  UR_EXPECT_EQ(5000, d.waitMs);
  // ...and once it passed, the same request again
  d = s::Decide(e::kInProgress, kStart, failedAt, failedAt + 5000, 5000, settings);
  UR_EXPECT_TRUE(d.action == s::Action::Resend);
}

UR_TEST(SignUpRetryPolicy_ABusyServerWaitsItsAsk) {
  const int64_t failedAt = kStart + 1000;
  s::Decision d = s::Decide(e::kRetryShortly, kStart, failedAt, failedAt, 1000, FourMinutes());
  UR_EXPECT_TRUE(d.action == s::Action::Wait);
  UR_EXPECT_EQ(1000, d.waitMs);
  d = s::Decide(e::kRetryShortly, kStart, failedAt, failedAt + 1000, 1000, FourMinutes());
  UR_EXPECT_TRUE(d.action == s::Action::Resend);
}

UR_TEST(SignUpRetryPolicy_PastTheWindowDiscoversFirst) {
  for (const char* kind : {e::kOutcomeUnknown, e::kInProgress, e::kRetryShortly}) {
    const s::Decision d =
        s::Decide(kind, kStart, kStart + 240000, kStart + 240000, 0, FourMinutes());
    UR_EXPECT_TRUE_MSG(kind, d.action == s::Action::Discover);
  }
}

UR_TEST(SignUpRetryPolicy_APlainFailureLetsANewAttemptStart) {
  for (const char* kind : {e::kFailed, e::kNotSent, ""}) {
    const s::Decision d = s::Decide(kind, kStart, kStart + 1000, kStart + 1000, 0, FourMinutes());
    UR_EXPECT_TRUE_MSG(kind, d.action == s::Action::NewAttempt);
  }
}
