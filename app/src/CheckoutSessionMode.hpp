// The upgrade sheet's checkout session shape (UpgradeSheet.cpp; windows
// CheckoutSessionMode.h parity).
//
// Dependency-free so tests/CheckoutSessionModeTest.cpp runs it without WebKit
// or the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

namespace urnw {

// The checkout session the upgrade sheet asks Stripe for, and how its page
// hands control back. The strings are the SDK's (urnet::StripeUiModeEmbedded,
// urnet::StripeUiModeHosted, urnet::StripeRedirectOnCompletionNever).
//
// Embedded sessions are "never": Stripe fires onComplete on the ur.io/checkout
// bridge instead of redirecting the webview through the server's return_url,
// and the bridge hands back from that callback only when its url says the
// session is "never" (urnet::buildInlineCheckoutBridgeUrl). The two go
// together: a "never" session on the plain bridge url would finish with no
// hand-back. Hosted sessions run in the browser and leave
// redirect_on_completion unset.
struct CheckoutSessionMode {
  std::string uiMode;
  // empty: redirect_on_completion stays unset
  std::string redirectOnCompletion;
  // open the session with urnet::buildInlineCheckoutBridgeUrl
  bool inlineBridge = false;
};

inline CheckoutSessionMode CheckoutSessionModeFor(bool embedded) {
  if (embedded) {
    return {"embedded", "never", true};
  }
  return {"hosted", "", false};
}

// What the upgrade sheet does after a checkout leg's call failed with `kind`
// (the sdk's kind of its error, ApiFailureText.hpp): the payment sheet falls
// through to an embedded session, and that to a hosted one, each a keyed
// money call. After a 503 (retry_shortly) nothing ran and the server asked
// for a pause, so the sheet stops and says the service is busy, rather than
// sending two more at once (linux audit LIN-15). Anything else goes on: a new
// session is harmless, since nothing is charged until the person pays.
enum class CheckoutFallthrough { Next, Stop };

inline CheckoutFallthrough CheckoutFallthroughFor(const std::string& kind) {
  return kind == "retry_shortly" ? CheckoutFallthrough::Stop : CheckoutFallthrough::Next;
}

}  // namespace urnw
