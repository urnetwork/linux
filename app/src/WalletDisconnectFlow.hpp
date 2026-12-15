// What the payout wallet's disconnect dialog does with each answer
// (EarningsPage.cpp SendWalletDisconnectCode, DisconnectWallet): the request
// for a code, then the disconnect. The page turns each call's answer into a
// plain CodeAnswer or DisconnectAnswer on the sdk's thread, and applies the
// verdict decided here on the main loop: the code step, a refusal (which the
// page words by its code, AccountCodeText.hpp), the disconnect done, or a
// line on the step it came from, and how long the next request waits.
//
// The disconnect goes through the sdk's re-check helper
// (snWalletDisconnectAndRecheck), which reads the wallets when the outcome is
// unknown (API-FOR-APPS.md section 2); the code request has none, and is
// decided by the sdk's kind of its error. So (linux audit LIN-7):
//
//   - a disconnect the re-check found done (no wallet left) is done, never
//     "code expired": the first copy used the code as it disconnected;
//   - a disconnect the re-check can't tell keeps the code step and its code,
//     which still works if the first copy did not use it, and says it
//     couldn't confirm (owner decision 2);
//   - a code request with an unknown outcome opens the code step with no
//     address ("if a code arrives, enter it"), and Email me a code waits a
//     minute: the server may still be mailing the first code, and a second
//     voids it;
//   - a failure that changed nothing is worded by its kind: not_sent signs
//     in again, retry_shortly is busy and holds for the server's wait,
//     failed is "Something went wrong.". No call text is ever shown.
//
// Pure C++17 (no GTK, no SDK), so tests/WalletDisconnectFlowTest.cpp runs it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

#include "ApiFailureText.hpp"

namespace urnw::wallet_disconnect {

// The flow's tunables (connect/CODESTYLE.md "Tunables live in settings").
struct Settings {
  // How long Email me a code waits after a code request whose outcome is
  // unknown, in ms: the server may still be mailing the first code (it holds
  // the request up to 3 minutes), and a new code voids it. Non-positive
  // waits only for the server.
  int64_t codeUnknownHoldMs = 0;
  // How long Disconnect wallet waits after a disconnect whose outcome is
  // unknown, in ms: a first copy may still run.
  int64_t disconnectUnknownHoldMs = 0;
};

inline Settings DefaultSettings() {
  Settings settings;
  settings.codeUnknownHoldMs = 60 * 1000;
  settings.disconnectUnknownHoldMs = 3 * 1000;
  return settings;
}

inline constexpr ApiLine kSomethingWentWrong{"something_went_wrong", "Something went wrong."};
inline constexpr ApiLine kDisconnectUnconfirmed{
    "wallet_disconnect_outcome_unknown",
    "We couldn't confirm the wallet was disconnected. Try again: the code still works if it "
    "wasn't used."};
inline constexpr ApiLine kCodeUnconfirmed{
    "wallet_disconnect_code_outcome_unknown",
    "We couldn't confirm a code was sent. If one arrives, enter it. Otherwise, ask for a new one "
    "in a minute."};

// The re-check's outcomes (urnet::RecheckOutcome*, pinned in EarningsPage.cpp).
inline constexpr const char* kRecheckDone = "done";
inline constexpr const char* kRecheckUnknown = "outcome_unknown";

// The code request's answer, as plain data (SnWalletDisconnectCodeResult).
struct CodeAnswer {
  bool answered = false;  // a result came
  std::string sentTo;     // the masked sign-in addresses, joined
  std::string refusalCode;
  std::string refusalMessage;
  std::string errorKind;  // the call's own failure (api_error), "" for none
  int64_t retryAfterMillis = 0;
};

// The disconnect's answer (SnWalletDisconnectResult, or its re-check
// SnWalletDisconnectRecheck).
struct DisconnectAnswer {
  std::string outcome;  // the re-check's RecheckOutcome*, "" for none
  bool answered = false;
  bool disconnected = false;
  std::string refusalCode;
  std::string refusalMessage;
  std::string errorKind;
  int64_t retryAfterMillis = 0;
};

enum class Next {
  CodeStep,  // the code step: the code went to sentTo, or may be on its way
  Refusal,   // the server refused: the page words refusalCode
  Line,      // a line on the step the call came from
  Done,      // the wallet is disconnected
};

struct Verdict {
  Next next = Next::Line;
  ApiLine line{"", ""};  // Line, or the code step's notice when sentTo is unknown
  std::string sentTo;    // CodeStep: "" when the code's addresses are unknown
  int64_t holdMs = 0;    // the step's action waits this long
};

// A failure that changed nothing, by its kind: the line and its hold.
inline void CallFailed(const std::string& errorKind, int64_t retryAfterMillis, Verdict& verdict) {
  verdict.next = Next::Line;
  if (errorKind == api_error::kNotSent) {
    verdict.line = kApiSignInAgain;
  } else if (errorKind == api_error::kRetryShortly) {
    verdict.line = kApiBusy;
    verdict.holdMs = retryAfterMillis;
  } else {
    verdict.line = kSomethingWentWrong;
  }
}

inline Verdict DecideCode(const CodeAnswer& answer, const Settings& settings) {
  Verdict verdict;
  if (api_error::Unconfirmed(answer.errorKind)) {
    // a code may be on its way: the code step, with no address
    verdict.next = Next::CodeStep;
    verdict.line = kCodeUnconfirmed;
    verdict.holdMs = std::max<int64_t>(answer.retryAfterMillis, settings.codeUnknownHoldMs);
    return verdict;
  }
  if (!answer.answered) {
    CallFailed(answer.errorKind, answer.retryAfterMillis, verdict);
    return verdict;
  }
  if (!answer.refusalCode.empty() || !answer.refusalMessage.empty()) {
    verdict.next = Next::Refusal;
    return verdict;
  }
  verdict.next = Next::CodeStep;
  verdict.sentTo = answer.sentTo;
  return verdict;
}

inline Verdict DecideDisconnect(const DisconnectAnswer& answer, const Settings& settings) {
  Verdict verdict;
  const bool refused = !answer.refusalCode.empty() || !answer.refusalMessage.empty();
  if (answer.outcome == kRecheckUnknown) {
    // the code step stays, with its code
    verdict.line = kDisconnectUnconfirmed;
    verdict.holdMs = std::max<int64_t>(answer.retryAfterMillis, settings.disconnectUnknownHoldMs);
    return verdict;
  }
  if (answer.outcome == kRecheckDone && !refused) {
    verdict.next = Next::Done;
    return verdict;
  }
  if (!answer.answered) {
    CallFailed(answer.errorKind, answer.retryAfterMillis, verdict);
    return verdict;
  }
  if (!refused && !answer.disconnected) {
    verdict.line = kSomethingWentWrong;
    return verdict;
  }
  if (refused) {
    verdict.next = Next::Refusal;
    return verdict;
  }
  verdict.next = Next::Done;
  return verdict;
}

}  // namespace urnw::wallet_disconnect
