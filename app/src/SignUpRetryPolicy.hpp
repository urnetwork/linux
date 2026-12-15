// What a sign-up page does after its create failed, by the sdk's kind of the
// failure (ApiFailureText.hpp api_error) and how long ago the sign-up was
// first sent: send the same request again, wait, run the discovery sign-in,
// or let a new attempt start.
//
// Today every failure lets a new attempt start: the form unlocks, and the
// next Continue builds its request from the form again.
//
// Pure C++17 (no GTK, no SDK), so tests/SignUpRetryPolicyTest.cpp runs it on
// a manual clock; the pages and SdkHost call it with the main loop's
// monotonic milliseconds.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string_view>

namespace urnw::signup {

// The policy's tunables (connect/CODESTYLE.md "Tunables live in settings").
struct Settings {
  // How long after its first request a sign-up resumes, in ms: the sdk's
  // window (urnet::defaultSignUpResumeSettings, 4 minutes), which SdkHost
  // reads; past it a create is a new sign-up. Non-positive never resumes.
  int64_t resumeWindowMs = 0;
  // How long Try again waits after an in_progress outcome, in ms: the first
  // copy may still be running. Non-positive waits only for the server's ask.
  int64_t inProgressHoldMs = 0;
};

inline Settings DefaultSettings() {
  Settings settings;
  settings.inProgressHoldMs = 3 * 1000;
  return settings;
}

enum class Action {
  Resend,      // send the waiting request again, unchanged: it resumes
  Wait,        // hold Try again for waitMs, then Resend
  Discover,    // the window passed: the discovery sign-in first
  NewAttempt,  // nothing waits: the form unlocks for a new sign-up
};

struct Decision {
  Action action = Action::NewAttempt;
  int64_t waitMs = 0;  // Wait: how much longer
};

// `kind`: the last create's failure; `startedAtMs`: the sign-up's first
// request; `failedAtMs`: the last create's failure; `retryAfterMillis`: the
// server's ask with it.
inline Decision Decide(std::string_view kind, int64_t startedAtMs, int64_t failedAtMs,
                       int64_t nowMs, int64_t retryAfterMillis, const Settings& settings) {
  (void)kind;
  (void)startedAtMs;
  (void)failedAtMs;
  (void)nowMs;
  (void)retryAfterMillis;
  (void)settings;
  return Decision{};
}

}  // namespace urnw::signup
