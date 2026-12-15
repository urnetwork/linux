// The line Claim now shows when the claim relay's Claim now failed
// (EarningsPage.cpp StartClaimNow, ClaimRelay.cpp): by the failure's code, the
// sdk's SnError code (urnet::SnErrorCode*) or, for a call that failed before
// any answer, its kind.
//
// A code with a line of its own reads as that line. The sdk's codes of a call
// whose outcome is unknown, or that ran nothing (urnet::SnErrorCode*,
// API-FOR-APPS.md section 3), read as their kind's line: couldn't confirm the
// claim, checking its status (the page reads it again, and a second tap is
// safe: the money route deduplicates), sign in again, busy. Anything else,
// server_error included, reads as "The claim couldn't be asked for", never the
// error's text (owner decision 5; linux audit LIN-8). `detail` is always
// empty: the text is for the log.
//
// Pure C++17 (no GTK, no SDK), so tests/ClaimNowFailureTest.cpp runs it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "ApiFailureText.hpp"

namespace urnw::claim_now {

// What the sheet shows: `detail` when there is one, else `line`.
struct FailureText {
  ApiLine line{"", ""};
  std::string detail;
};

inline constexpr ApiLine kClaimNowUnconfirmed{"sn_claim_now_outcome_unknown",
                                              "We couldn't confirm the claim. Checking its status."};
inline constexpr ApiLine kClaimNowFailed{"sn_claim_now_failed",
                                         "The claim couldn't be asked for. Try again later."};

// `code`: the SnError code or the call's kind; `message`: the error's text.
inline FailureText FailureTextFor(const std::string& code, const std::string& message) {
  if (code == "invalid_ss58_address") {
    return {{"invalid_ss58_address", "That is not a valid Bittensor address."}, {}};
  }
  if (code == "wallet_blocked") {
    return {{"wallet_blocked", "This wallet can't be used with URnetwork."}, {}};
  }
  if (code == "connect_wallet_first") {
    return {{"connect_wallet_first", "Connect a Bittensor wallet first."}, {}};
  }
  if (code == "chain_rpc_unreachable" || code == "chain_rpc_error") {
    return {{"chain_rpc_unreachable", "The chain RPC is unreachable. Try again."}, {}};
  }
  if (code == "needs_gas") return {{"add_tao_for_gas", "Add TAO for gas"}, {}};
  (void)message;
  return {ApiFailureLine(code, kClaimNowFailed, kClaimNowUnconfirmed), {}};
}

}  // namespace urnw::claim_now
