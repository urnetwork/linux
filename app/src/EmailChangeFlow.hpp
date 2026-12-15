// What the email change sheet does with each answer (AccountPage.cpp
// AccountEmailChangeSheet): the request for codes, then their confirmation.
// The sheet turns each call's answer into a plain SendAnswer or ConfirmAnswer
// on the sdk's thread, and applies the verdict decided here on the main loop:
// which step shows, what its line says, which codes were confirmed, how long
// the next request waits, and whether closing the sheet ends the change.
//
// Today a call that got no answer says "Something went wrong." on the step it
// came from, and the next press sends again.
//
// Pure C++17 (no GTK, no SDK), so tests/EmailChangeFlowTest.cpp runs it; the
// sheet words a refusal by its code (AccountCodeText.hpp), and a line by its
// store key.
// SPDX-License-Identifier: MPL-2.0
#pragma once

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
};

// `typedEmail`: the address the request was for.
inline SendVerdict DecideSend(const SendAnswer& answer, const std::string& typedEmail,
                              const Settings& settings) {
  (void)settings;
  SendVerdict verdict;
  if (!answer.answered) {
    verdict.line = TextLine(kSomethingWentWrong);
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

// `sentEmail`: the new address the change is to.
inline ConfirmVerdict DecideConfirm(const ConfirmAnswer& answer, const std::string& sentEmail,
                                    const Settings& settings) {
  (void)settings;
  ConfirmVerdict verdict;
  if (!answer.answered) {
    verdict.line = TextLine(kSomethingWentWrong);
    return verdict;
  }
  const bool refused = !answer.refusalCode.empty() || !answer.refusalMessage.empty();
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
  if (refused) verdict.line = RefusalLine(answer.refusalCode, answer.refusalMessage);
  return verdict;
}

}  // namespace urnw::email_change
