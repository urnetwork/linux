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
inline constexpr ApiLine kStillWorking{"still_working", "Still working…"};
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

// ---- a sign-in call that failed (SdkHost's SignInCallErrored) ----------------
// The sdk's kinds of a failed sign-in call (urnet::SignInFailureKind*,
// urnet::signInFailureKindForError), read in its callback: too many tries (a
// 429: the api's attempt limit, or the edge's own), no answer, busy (a 503),
// else failed. The api's attempt limit read as the screen's generic line, so a
// person tried again on every device and each try was refused and counted
// again (support inbox 10236). No line tells whether an account exists.
namespace sign_in_failure {
inline constexpr const char* kTooManyTries = "too_many_tries";
inline constexpr const char* kUnreachable = "unreachable";
inline constexpr const char* kBusy = "busy";
inline constexpr const char* kFailed = "failed";
}  // namespace sign_in_failure

inline constexpr ApiLine kSignInTooManyTries{"account_too_many_tries",
                                             "Too many tries. Please try again later."};
inline constexpr ApiLine kSignInUnreachable{
    "site_payment_error_network", "Could not connect. Check your internet connection and try again."};

// A failed sign-in call's line by its kind: too many tries, could not
// connect, busy; {"", ""} for any other kind, which keeps the screen's line.
inline ApiLine SignInFailureKindLine(std::string_view kind) {
  if (kind == sign_in_failure::kTooManyTries) return kSignInTooManyTries;
  if (kind == sign_in_failure::kUnreachable) return kSignInUnreachable;
  if (kind == sign_in_failure::kBusy) return kApiBusy;
  return ApiLine{"", ""};
}

// ---- the code of a sign-in added to the account ------------------------------
// A failed verify's kinds (urnet::VerifyRefusalKind*,
// urnet::verifyRefusalKindForError) are a failed sign-in call's, for a code
// that was not checked, and a refused code's.
inline constexpr const char* kVerifyCodeRefusedKind = "code";
inline constexpr ApiLine kVerifyCodeRefused{
    "verify_input_invalid", "There was a problem authenticating your verification code."};
inline constexpr ApiLine kVerifyFailed{"something_went_wrong", "Something went wrong."};

// A failed verify's line by its kind, the verify page's for a refused code and
// for one that was not checked (AuthViews.cpp).
inline ApiLine VerifyFailureLine(std::string_view kind) {
  if (kind == kVerifyCodeRefusedKind) return kVerifyCodeRefused;
  const ApiLine line = SignInFailureKindLine(kind);
  return line.key[0] != '\0' ? line : kVerifyFailed;
}

// ---- a sign-in to finish (SdkHost::RetryClientStep) ---------------------------
// The account exists (a create, a verify or a sign-in answered with its
// token), and only this device's client did not register: the screen's
// primary action becomes Finish signing in, which registers it alone, never
// a create or a verify again (owner decision 10, 2026-12-15).
inline constexpr ApiLine kFinishSigningIn{"finish_signing_in", "Finish signing in"};
inline constexpr ApiLine kClientStepFailed{
    "create_network_client_failed",
    "Your account was created, but this device couldn't finish signing in. Try again."};
// Shown with Finish signing in on the login screen.
inline constexpr ApiLine kFinishSigningInNotice{
    "finish_signing_in_notice", "This device hasn't finished signing in to your account."};
inline constexpr ApiLine kClientStepUnconfirmed{
    "login_client_outcome_unknown", "We couldn't confirm this device was signed in. Try again."};

// ---- a sign-up that may resume (SdkHost::RetryPendingSignUp) -----------------
// The instant page's own failure line.
inline constexpr ApiLine kInstantAccountFailed{"instant_account_failed",
                                               "Could not create the account. Please try again."};
// outcome_unknown, in_progress on the instant page: Create sends the same
// sign-up again, which answers with the first copy's account and phrase.
inline constexpr ApiLine kCreateInstantUnconfirmed{
    "create_instant_outcome_unknown",
    "We couldn't confirm your account was created. Try again now without changing anything: if "
    "it was created, its recovery phrase will be shown."};
// The instant page opens on a recovery-phrase sign-up that still waits.
inline constexpr ApiLine kCreateInstantWaiting{
    "create_instant_waiting",
    "Your account may already be created. To finish, try again without changing anything: its "
    "recovery phrase will be shown."};
// The create page's own failure line.
inline constexpr ApiLine kCreateNetworkFailed{
    "error_creating_network", "There was an error creating your network. Please try again later."};
// outcome_unknown, in_progress: the first copy may have made the account, and
// Continue sends the same sign-up again, which the sdk resumes.
// It is also the line when the page opens on a sign-up of its kind that
// still waits.
inline constexpr ApiLine kCreateNetworkUnconfirmed{
    "create_network_outcome_unknown",
    "We couldn't confirm your account was created. Try again without changing anything: if it "
    "was created, you'll be signed in to it."};
// Past the window the discovery sign-in found the email's account (its
// password step) or could not tell.
inline constexpr ApiLine kCreateNetworkAccountMayExist{
    "create_network_account_may_exist",
    "Your account may already have been created. Sign in to continue."};
// Past the window, a wallet sign-up: a new wallet sign-in finds the network.
inline constexpr ApiLine kCreateNetworkWalletSignInAgain{
    "create_network_wallet_sign_in_again",
    "Your account may already have been created. Sign in with your wallet again to continue."};

// The client step's failure, by its kind.
inline ApiLine ClientStepLine(std::string_view kind) {
  return ApiFailureLine(kind, kClientStepFailed, kClientStepUnconfirmed);
}

}  // namespace urnw
