// What the email change sheet does with each answer (AccountPage.cpp
// AccountEmailChangeSheet): the request for codes, then their confirmation.
// The sheet turns each call's answer into a plain SendAnswer or ConfirmAnswer
// on the sdk's thread, and applies the verdict decided here on the main loop:
// which step shows, what its line says, which codes were confirmed, how long
// the next request waits, and whether closing the sheet ends the change.
//
// Both calls go through the sdk's re-check helpers
// (authEmailChangeAndRecheck, authEmailChangeConfirmAndRecheck): an unknown
// outcome is decided by reading the change's status, and the network user's
// email, before the sheet says anything (API-FOR-APPS.md section 2). So:
//
//   - a request the re-check found waiting goes to its codes, and is never
//     sent again: a second request voids the codes already sent, owes a
//     second notice and spends one of three changes a day (linux audit
//     LIN-5);
//   - a confirmation the re-check found complete is done; one it found
//     still waiting stays on the codes step with the sides confirmed; one
//     that ended reads as ended; never "ended" for a change that was made
//     (LIN-6). The server says "ended" of a change that an earlier
//     confirmation without an answer made, too: the account's email is read
//     before the sheet says it (DecideEnded);
//   - when the re-check can't tell, the sheet says it couldn't confirm
//     (owner decision 2), holds the next request while a first copy may run,
//     and after a request, closing the sheet cancels the change it may have
//     left;
//   - a failure that changed nothing is worded by its kind: not_sent signs in
//     again, retry_shortly is busy and holds for the server's wait, failed is
//     "Something went wrong.". No call text is ever shown.
//
// Pure C++17 (no GTK, no SDK), so tests/EmailChangeFlowTest.cpp runs it; the
// sheet words a refusal by its code (AccountCodeText.hpp), and a line by its
// store key.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

#include "ApiFailureText.hpp"

namespace urnw::email_change {

enum class Step { Address, Codes, Done };

// The flow's tunables (connect/CODESTYLE.md "Tunables live in settings").
struct Settings {
  // How long the next request waits after one whose outcome is unknown, in
  // ms: a first copy may still run. Non-positive waits only for the server.
  int64_t unknownHoldMs = 0;
};

inline Settings DefaultSettings() {
  Settings settings;
  settings.unknownHoldMs = 3 * 1000;
  return settings;
}

// What a step's line says: nothing, a refusal (worded by the sheet from its
// code and message), or one of the store's lines.
struct Line {
  enum class Kind { None, Refusal, Text };
  Kind kind = Kind::None;
  std::string refusalCode;
  std::string refusalMessage;
  ApiLine text{"", ""};
};

inline Line TextLine(const ApiLine& text) {
  Line line;
  line.kind = Line::Kind::Text;
  line.text = text;
  return line;
}

inline Line RefusalLine(const std::string& code, const std::string& message) {
  Line line;
  line.kind = Line::Kind::Refusal;
  line.refusalCode = code;
  line.refusalMessage = message;
  return line;
}

inline constexpr ApiLine kSomethingWentWrong{"something_went_wrong", "Something went wrong."};
// not_sent: the email change's own sign-in line (AccountCodeText.hpp
// kEmailChangeSignInRequired).
inline constexpr ApiLine kEmailChangeSignInRequired{
    "email_change_sign_in_required", "Sign in again to change your email."};
inline constexpr ApiLine kEmailChangeSendUnconfirmed{
    "email_change_send_outcome_unknown",
    "We couldn't confirm the codes were sent. Check your inbox, and wait a moment before asking "
    "again: a new request makes the first codes stop working."};
inline constexpr ApiLine kEmailChangeConfirmUnconfirmed{
    "email_change_confirm_outcome_unknown",
    "We couldn't confirm the change yet. Wait a moment, then try again: a code that wasn't used "
    "still works."};
inline constexpr ApiLine kEmailChangeConfirmAgain{
    "email_change_confirm_again",
    "Your email isn't changed yet. Try again: a code that wasn't used still works."};

// The re-check's outcomes (urnet::RecheckOutcome*, pinned in AccountPage.cpp).
inline constexpr const char* kRecheckDone = "done";
inline constexpr const char* kRecheckNotDone = "not_done";
inline constexpr const char* kRecheckUnknown = "outcome_unknown";

// The refusal of a confirmation where no change waits
// (urnet::AuthEmailChangeErrorCodeNoChange, pinned in AccountPage.cpp).
inline constexpr const char* kNoChange = "no_change";

// A failure that changed nothing, by its kind, on the step it came from.
inline Line CallFailedLine(const std::string& errorKind) {
  if (errorKind == api_error::kNotSent) return TextLine(kEmailChangeSignInRequired);
  if (errorKind == api_error::kRetryShortly) return TextLine(kApiBusy);
  return TextLine(kSomethingWentWrong);
}

// The request for codes's answer, as plain data (the sdk's
// AuthEmailChangeResult, or its re-check AuthEmailChangeRecheck).
struct SendAnswer {
  std::string outcome;     // the re-check's RecheckOutcome*, "" for none
  bool answered = false;   // a result came: the server's answer or the status's
  std::string currentEmail;
  std::string newEmail;
  std::string refusalCode;  // the result's error, "" for none
  std::string refusalMessage;
  std::string errorKind;    // the call's own failure (api_error), "" for none
  int64_t retryAfterMillis = 0;
};

// The confirmation's answer (AuthEmailChangeConfirmResult, or its re-check
// AuthEmailChangeConfirmRecheck).
struct ConfirmAnswer {
  std::string outcome;
  bool answered = false;
  bool complete = false;
  bool currentConfirmed = false;
  bool newConfirmed = false;
  bool otherSessionsSignedOut = false;
  std::string email;  // the sign-in email once complete
  std::string refusalCode;
  std::string refusalMessage;
  bool endsRequest = false;  // the refusal ends the request (urnet::authEmailChangeErrorEndsRequest)
  std::string errorKind;
  int64_t retryAfterMillis = 0;
};

struct SendVerdict {
  Step step = Step::Address;
  Line line;
  std::string currentEmail;
  std::string newEmail;
  int64_t holdMs = 0;         // the next request waits this long
  bool closeCancels = false;  // a change may wait: closing the sheet cancels it
};

struct ConfirmVerdict {
  Step step = Step::Codes;
  Line line;
  bool currentConfirmed = false;  // the side the answer confirmed
  bool newConfirmed = false;
  bool clearCodes = false;
  std::string email;  // Done: the new email
  bool othersSignedOut = false;
  int64_t holdMs = 0;
  bool mayBeChanged = false;  // no answer came: this confirmation may have changed the email
  bool readsEmail = false;    // the account's email decides (DecideEnded); nothing else is said yet
};

// `typedEmail`: the address the request was for.
inline SendVerdict DecideSend(const SendAnswer& answer, const std::string& typedEmail,
                              const Settings& settings) {
  SendVerdict verdict;
  if (answer.outcome == kRecheckUnknown) {
    // the change may wait for codes on their way: no second request for a
    // while, and closing the sheet ends what may wait
    verdict.line = TextLine(kEmailChangeSendUnconfirmed);
    verdict.holdMs = std::max<int64_t>(answer.retryAfterMillis, settings.unknownHoldMs);
    verdict.closeCancels = true;
    return verdict;
  }
  if (!answer.answered) {
    verdict.line = CallFailedLine(answer.errorKind);
    if (answer.errorKind == api_error::kRetryShortly) verdict.holdMs = answer.retryAfterMillis;
    return verdict;
  }
  if (!answer.refusalCode.empty() || !answer.refusalMessage.empty()) {
    verdict.line = RefusalLine(answer.refusalCode, answer.refusalMessage);
    return verdict;
  }
  verdict.step = Step::Codes;
  verdict.currentEmail = answer.currentEmail;
  verdict.newEmail = answer.newEmail.empty() ? typedEmail : answer.newEmail;
  return verdict;
}

// `sentEmail`: the new address the change is to. `mayBeChanged`: an earlier
// confirmation of this change got no answer.
inline ConfirmVerdict DecideConfirm(const ConfirmAnswer& answer, const std::string& sentEmail,
                                    bool mayBeChanged, const Settings& settings) {
  ConfirmVerdict verdict;
  if (answer.outcome == kRecheckUnknown) {
    // the codes step stays: a code the first copy did not use still works
    verdict.line = TextLine(kEmailChangeConfirmUnconfirmed);
    verdict.holdMs = std::max<int64_t>(answer.retryAfterMillis, settings.unknownHoldMs);
    verdict.mayBeChanged = true;
    return verdict;
  }
  if (!answer.answered) {
    verdict.line = CallFailedLine(answer.errorKind);
    if (answer.errorKind == api_error::kRetryShortly) verdict.holdMs = answer.retryAfterMillis;
    return verdict;
  }
  const bool refused = !answer.refusalCode.empty() || !answer.refusalMessage.empty();
  if (mayBeChanged && answer.refusalCode == kNoChange && answer.errorKind.empty()) {
    verdict.readsEmail = true;
    return verdict;
  }
  if (refused && answer.endsRequest) {
    // nothing waits any more: back to the address, saying why
    verdict.step = Step::Address;
    verdict.clearCodes = true;
    verdict.line = RefusalLine(answer.refusalCode, answer.refusalMessage);
    return verdict;
  }
  if (!refused && answer.complete) {
    verdict.step = Step::Done;
    verdict.email = answer.email.empty() ? sentEmail : answer.email;
    verdict.othersSignedOut = answer.otherSessionsSignedOut;
    return verdict;
  }
  // a wrong code keeps both fields; a side the server confirmed is done
  verdict.currentConfirmed = answer.currentConfirmed;
  verdict.newConfirmed = answer.newConfirmed;
  if (refused) {
    verdict.line = RefusalLine(answer.refusalCode, answer.refusalMessage);
  } else if (!answer.errorKind.empty()) {
    // the call's answer was lost and the re-check found the change still
    // waiting: not changed yet, and the codes not used still work
    verdict.line = TextLine(kEmailChangeConfirmAgain);
  }
  return verdict;
}

// The verdict that readsEmail asks for: `answer` said that no change waits, and
// `email` is the account's email now, "" where it couldn't be read. Compared as
// the server normalizes an address, in lower case.
inline ConfirmVerdict DecideEnded(const ConfirmAnswer& answer, const std::string& email,
                                  const std::string& sentEmail, const Settings& settings) {
  if (email.empty()) {
    ConfirmAnswer unknown;
    unknown.outcome = kRecheckUnknown;
    return DecideConfirm(unknown, sentEmail, true, settings);
  }
  const auto lower = [](std::string text) {
    for (char& c : text) {
      if ('A' <= c && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
  };
  if (lower(email) == lower(sentEmail)) {
    ConfirmVerdict verdict;
    verdict.step = Step::Done;
    verdict.email = email;
    return verdict;
  }
  return DecideConfirm(answer, sentEmail, false, settings);
}

}  // namespace urnw::email_change
