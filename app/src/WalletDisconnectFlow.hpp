// What the payout wallet's disconnect dialog does with each answer
// (EarningsPage.cpp SendWalletDisconnectCode, DisconnectWallet): the request
// for a code, then the disconnect. The page turns each call's answer into a
// plain CodeAnswer or DisconnectAnswer on the sdk's thread, and applies the
// verdict decided here on the main loop: the code step, a refusal (which the
// page words by its code, AccountCodeText.hpp), the disconnect done, or a
// line on the step it came from, and how long the next request waits.
//
// Today a call that got no answer says "Something went wrong." on the step it
// came from, and the next press sends again.
//
// Pure C++17 (no GTK, no SDK), so tests/WalletDisconnectFlowTest.cpp runs it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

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

inline Verdict DecideCode(const CodeAnswer& answer, const Settings& settings) {
  (void)settings;
  Verdict verdict;
  if (!answer.answered) {
    verdict.line = kSomethingWentWrong;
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
  (void)settings;
  Verdict verdict;
  const bool refused = !answer.refusalCode.empty() || !answer.refusalMessage.empty();
  if (!answer.answered || (!refused && !answer.disconnected)) {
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
