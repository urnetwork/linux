// The upgrade sheet's checkout calls that failed before any answer
// (CheckoutSessionMode.hpp, ServerRefusalText.hpp): after a busy server
// (retry_shortly: nothing ran, and the server asked for a pause) the sheet
// stops and says so, instead of falling through to two more keyed money
// calls at once; any other failure goes on to the next leg (linux audit
// LIN-15). A crypto invoice whose start may have opened it says so, never
// the controller's error text (LIN-8).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "CheckoutSessionMode.hpp"
#include "ServerRefusalText.hpp"

UR_TEST(CheckoutCallFailure_ABusyServerStopsTheFallThrough) {
  UR_EXPECT_TRUE(urnw::CheckoutFallthroughFor("retry_shortly") == urnw::CheckoutFallthrough::Stop);
  for (const char* kind : {"outcome_unknown", "in_progress", "not_sent", "failed", ""}) {
    UR_EXPECT_TRUE_MSG(kind, urnw::CheckoutFallthroughFor(kind) == urnw::CheckoutFallthrough::Next);
  }
}

UR_TEST(CheckoutCallFailure_AnInvoiceThatMayHaveOpenedSaysSo) {
  for (const char* kind : {"outcome_unknown", "in_progress"}) {
    const urnw::ServerRefusalText text =
        urnw::ServerRefusalTextFor(kind, "Post \"https://api.example/pay/crypto/intent\": EOF",
                                   urnw::kUpgradeSheetRefusalLine, urnw::kCryptoInvoiceUnconfirmedLine);
    UR_EXPECT_TRUE_MSG(kind, std::string(text.line.key) == "crypto_invoice_outcome_unknown");
    UR_EXPECT_TRUE_MSG(kind, text.detail.empty());
  }
  // the sheet's crypto start: the same line, and one that says nothing was
  // charged for a start whose answer never came or could not be read
  for (const char* kind : {"outcome_unknown", "in_progress"}) {
    const urnw::ServerRefusalText text = urnw::CryptoStartFailureTextFor(kind, "EOF");
    UR_EXPECT_TRUE_MSG(kind, std::string(text.line.key) == "crypto_invoice_outcome_unknown");
  }
  for (const char* kind : {"", "failed"}) {
    const urnw::ServerRefusalText text =
        urnw::CryptoStartFailureTextFor(kind, "Post \"https://api.example/pay/crypto/intent\": EOF");
    UR_EXPECT_TRUE_MSG(kind, std::string(text.line.key) == "site_payment_error_outcome_unknown");
    UR_EXPECT_TRUE_MSG(kind, text.detail.empty());
  }
  UR_EXPECT_TRUE(std::string(urnw::CryptoStartFailureTextFor("retry_shortly", "EOF").line.key) ==
                 "api_error_busy");
  const urnw::ServerRefusalText limited =
      urnw::CryptoStartFailureTextFor("rate_limited", "The server's words.");
  UR_EXPECT_TRUE(std::string(limited.line.key) == "payment_failed_not_charged");
  UR_EXPECT_TRUE(limited.detail == "The server's words.");
  // a refusal keeps its code's line
  const urnw::ServerRefusalText refused = urnw::ServerRefusalTextFor(
      "plan_unavailable", "", urnw::kUpgradeSheetRefusalLine, urnw::kCryptoInvoiceUnconfirmedLine);
  UR_EXPECT_TRUE(std::string(refused.line.key) == "site_payment_error_plan_unavailable");
}
