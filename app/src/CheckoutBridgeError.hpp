// What the upgrade sheet says when its checkout page fails (UpgradeSheet.cpp
// HandleCheckoutCallback; windows CheckoutBridgeError.h parity).
//
// The ur.io checkout page hands a failure back as
// urnetwork://checkout?errorCode=<code>&errorMessage=<its English text>, and the
// SDK's urnet::parseCheckoutRedirect passes the code on as sent
// (CheckoutRedirect::ErrorCode, one of urnet::CheckoutBridgeError*). A code
// this app knows reads in its own words; any other failure says whether money
// moved (owner 2026-12-22), with the page's text, which says what happened,
// under it (the page's invalid_request and checkout_error, a code this app does
// not know, and the -1 of pages before the codes). The checkout page fails only
// before its form is up: nothing was charged. The pay page keeps its failures
// to itself today; one that hands a failure back after its form was up leaves
// the charge unknown, and so does a hand-back that names no failure at all (a
// link this app could not read).
//
// Dependency-free so tests/CheckoutBridgeErrorTest.cpp runs it without WebKit
// or the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <string_view>

#include "ServerRefusalText.hpp"

namespace urnw {

// The words for a failed hand-back: a store key and its English (the gettext
// msgid), and the page's own text to show under it ("" for none).
struct CheckoutFailureText {
  const char* key;
  const char* english;
  std::string pageText;
};

inline CheckoutFailureText CheckoutFailureTextFor(std::string_view code,
                                                  const std::string& errorMessage,
                                                  bool payPage) {
  if (code == "checkout_unavailable") {
    return {"checkout_error_unavailable",
            "Checkout isn't available right now. Please try again later.", std::string()};
  }
  if (code == "stripe_unavailable") {
    return {"checkout_error_payment_form_unavailable",
            "The payment form couldn't load. Check your internet connection, then try again.",
            std::string()};
  }
  const bool unknown = payPage || (code.empty() && errorMessage.empty());
  const RefusalLine& line = unknown ? kPaymentOutcomeUnknownLine : kUpgradeSheetRefusalLine;
  return {line.key, line.english, errorMessage};
}

}  // namespace urnw
