// The line Claim now shows when the claim relay's Claim now failed
// (EarningsPage.cpp StartClaimNow, ClaimRelay.cpp): by the failure's code, the
// sdk's SnError code (urnet::SnErrorCode*) or, for a call that failed before
// any answer, its kind.
//
// Today a code with a line of its own reads as that line; any other code
// reads as its server text (`detail`), and no code as the call's own text.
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

inline constexpr ApiLine kSomethingWentWrong{"something_went_wrong", "Something went wrong."};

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
  return {kSomethingWentWrong, message};
}

}  // namespace urnw::claim_now
