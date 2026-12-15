// What a sign-up page does after its create failed, by the sdk's kind of the
// failure (ApiFailureText.hpp api_error) and how long ago the sign-up was
// first sent: send the same request again, wait, run the discovery sign-in,
// or let a new attempt start.
//
// The sdk keeps a sign-up's idempotency key until a definitive answer, and
// for its resume window (urnet::defaultSignUpResumeSettings, 4 minutes from
// the first request) a create of the same request, byte for byte, resends the
// first key, so the server answers with what the first copy did: the
// network, and for a recovery phrase its phrase (API-FOR-APPS.md section 5;
// owner decision 3: sign-ups resume with the same key, no second account, no
// lost phrase). So:
//
//   - outcome_unknown: the first copy may have made the account. Resend the
//     same request now.
//   - in_progress: the first copy may still run. Wait the server's ask, at
//     least Settings::inProgressHoldMs, then Resend.
//   - retry_shortly: nothing ran, and the server asked for a pause. Wait it,
//     then Resend (the sdk keeps the sign-up waiting on a 503).
//   - past the window, any of these: a resend would be a new sign-up under a
//     new key, refused for an account the first copy made. Discover first
//     (the email's, the provider's or the wallet's sign-in).
//   - not_sent (a create needs no credential, so never in practice) and
//     failed: nothing waits; a new attempt may start.
//
// Pure C++17 (no GTK, no SDK), so tests/SignUpRetryPolicyTest.cpp runs it on
// a manual clock; the pages and SdkHost call it with the main loop's
// monotonic milliseconds.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <string_view>

#include "ApiFailureText.hpp"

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

// A failure of this kind leaves the sign-up waiting to resume.
inline bool Waits(std::string_view kind) {
  return api_error::Unconfirmed(kind) || kind == api_error::kRetryShortly;
}

// `kind`: the last create's failure; `startedAtMs`: the sign-up's first
// request; `failedAtMs`: the last create's failure; `retryAfterMillis`: the
// server's ask with it.
inline Decision Decide(std::string_view kind, int64_t startedAtMs, int64_t failedAtMs,
                       int64_t nowMs, int64_t retryAfterMillis, const Settings& settings) {
  if (!Waits(kind)) return Decision{};
  if (settings.resumeWindowMs <= 0 || settings.resumeWindowMs <= nowMs - startedAtMs) {
    return Decision{Action::Discover, 0};
  }
  int64_t holdMs = std::max<int64_t>(retryAfterMillis, 0);
  if (kind == api_error::kInProgress) holdMs = std::max(holdMs, settings.inProgressHoldMs);
  const int64_t remaining = failedAtMs + holdMs - nowMs;
  if (0 < remaining) return Decision{Action::Wait, remaining};
  return Decision{Action::Resend, 0};
}

}  // namespace urnw::signup
