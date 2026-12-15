// What a screen says about an api call that failed or has not answered yet,
// by the sdk's kind of its error (urnet::apiErrorKindFor), never by the
// call's text (owner decisions 1 and 5, 2026-12-14: errors are classified only
// through ApiErrorKindFor, and no raw error text is shown).
//
// A kind is read once, in the sdk's callback, on the sdk's thread: the C ABI
// resolves an error's text back to the Go error from the errors it handed out
// most recently, so the callback classifies the very text it was handed and
// carries the kind and the wait to the main loop, never the text (the API's
// rule B-3). A text the app made itself ("no result") is never classified:
// it is `failed`.
//
// Lines are a store key and its English (the gettext msgid; po/ is generated
// from the localization store, never edited by hand). Dependency-free so the
// unit tests run it without GTK or the SDK; SdkHost.cpp pins the kinds to the
// sdk's constants.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace urnw {

// A line a screen shows: a store key and its English.
struct ApiLine {
  const char* key;
  const char* english;
};

// The sdk's kinds of a failed call (urnet::ApiErrorKind*, API-FOR-APPS.md
// section 1), and "" for no error.
namespace api_error {
// A keyed call ended without a definitive answer: it may or may not have
// taken effect.
inline constexpr const char* kOutcomeUnknown = "outcome_unknown";
// The same, while its first copy may still be running.
inline constexpr const char* kInProgress = "in_progress";
// Refused before anything was sent (no network credential): nothing ran.
inline constexpr const char* kNotSent = "not_sent";
// HTTP 503: the server could not take the request now; nothing ran.
inline constexpr const char* kRetryShortly = "retry_shortly";
// Anything else: a refusal without a result, a server error, a plain call
// with no answer.
inline constexpr const char* kFailed = "failed";

// The call may have taken effect: the screen says it couldn't confirm.
inline bool Unconfirmed(std::string_view kind) {
  return kind == kOutcomeUnknown || kind == kInProgress;
}
}  // namespace api_error

// A failed call's kind and the server's wait, as the callback read them.
struct ApiFailure {
  std::string kind;              // an api_error kind, "" for none
  int64_t retryAfterMillis = 0;  // the server's Retry-After, 0 for none
};

// A keyed call still running past keyed::Settings::slowNoticeMs (owner
// decision 8: "Show 'Still working…' after about 10 s"). Nothing has failed:
// the sdk's operation is still out, and its answer is applied when it comes.
inline constexpr ApiLine kStillWorking{"api_still_working", "Still working…"};
// retry_shortly: nothing ran, and the server asked for a pause.
inline constexpr ApiLine kApiBusy{"api_error_busy",
                                  "The service is busy right now. Try again in a moment."};
// not_sent: nothing ran, for want of the network credential.
inline constexpr ApiLine kApiSignInAgain{"api_error_sign_in_again",
                                         "Sign in again, then try once more."};

// A failed call's line by its kind: `unconfirmed` (the screen's "couldn't
// confirm") for outcome_unknown and in_progress, busy for retry_shortly, sign
// in again for not_sent, and the screen's `failed` line for the rest. It never
// takes the call's text.
inline ApiLine ApiFailureLine(std::string_view kind, const ApiLine& failed,
                              const ApiLine& unconfirmed) {
  if (api_error::Unconfirmed(kind)) return unconfirmed;
  if (kind == api_error::kRetryShortly) return kApiBusy;
  if (kind == api_error::kNotSent) return kApiSignInAgain;
  return failed;
}

// ---- a sign-in to finish (SdkHost::RetryClientStep) ---------------------------
// The account exists (a create, a verify or a sign-in answered with its
// token), and only this device's client did not register: the screen's
// primary action becomes Finish signing in, which registers it alone, never
// a create or a verify again (owner decision 10, 2026-12-15).
inline constexpr ApiLine kFinishSigningIn{"finish_signing_in", "Finish signing in"};
inline constexpr ApiLine kClientStepFailed{
    "sign_in_client_step_failed",
    "Your account is ready, but this device couldn't finish signing in. Try again."};
inline constexpr ApiLine kClientStepUnconfirmed{
    "login_client_outcome_unknown", "We couldn't confirm this device was signed in. Try again."};

// The client step's failure, by its kind.
inline ApiLine ClientStepLine(std::string_view kind) {
  return ApiFailureLine(kind, kClientStepFailed, kClientStepUnconfirmed);
}

}  // namespace urnw
