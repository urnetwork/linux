// The line Claim now shows for a failure (ClaimNowFailure.hpp), by its code:
// the sdk's codes of a call whose outcome is unknown or that ran nothing read
// as their kind's line (couldn't confirm the claim, sign in again, busy), and
// server_error, or any other code, as "The claim couldn't be asked for";
// the error's text never shows (linux audit LIN-8; owner decision 5). The
// page showed the text after "server_error: ", Go's words or a 503's.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "ClaimNowFailure.hpp"

namespace cn = urnw::claim_now;

namespace {

const std::string kCallText =
    "the operation failed and may or may not have taken effect: 503 Service Unavailable: "
    "{\"error\":\"idempotency_unavailable\",\"message\":\"Retry shortly with the same "
    "idempotency key.\"}";

}  // namespace

UR_TEST(ClaimNowFailure_EachCodeHasItsLineAndNoText) {
  const struct {
    const char* code;
    const char* key;
  } cases[] = {
      {"outcome_unknown", "sn_claim_now_outcome_unknown"},
      {"in_progress", "sn_claim_now_outcome_unknown"},
      {"not_sent", "api_error_sign_in_again"},
      {"retry_shortly", "api_error_busy"},
      {"server_error", "sn_claim_now_failed"},
      {"failed", "sn_claim_now_failed"},
      {"", "sn_claim_now_failed"},
  };
  for (const auto& c : cases) {
    const cn::FailureText text = cn::FailureTextFor(c.code, kCallText);
    UR_EXPECT_TRUE_MSG(c.code, std::string(text.line.key) == c.key);
    UR_EXPECT_TRUE_MSG(c.code, text.detail.empty());
  }
}

UR_TEST(ClaimNowFailure_TheCodesWithALineKeepIt) {
  UR_EXPECT_TRUE(std::string(cn::FailureTextFor("wallet_blocked", kCallText).line.key) == "wallet_blocked");
  UR_EXPECT_TRUE(std::string(cn::FailureTextFor("needs_gas", "").line.key) == "add_tao_for_gas");
  UR_EXPECT_TRUE(cn::FailureTextFor("chain_rpc_error", kCallText).detail.empty());
}
