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

// The desktop card form test (config main/onboarding.yml
// desktop_card_checkout_1): the plan response's assignment on this surface
// says which card form a card purchase opens first. The server stamps the
// purchase's events with the same arm. Windows CheckoutSessionMode.h parity.
inline constexpr const char* kCardFormExperimentSurface = "purchase.desktop_card";
// the arm that opens Stripe's hosted Checkout in the system browser first
inline constexpr const char* kCardFormHostedCheckout = "hosted_checkout";

// Only the hosted_checkout arm opens hosted Checkout first: the control
// arm, an arm this build does not know, a paused arm (the server serves it as
// control) and no assignment (a draft or stopped test, an older server) keep
// the pay sheet when a web view can be made. The sheet asks this before it
// makes one (UpgradeSheet::EnsureWebView), so the hosted arm makes none.
inline bool CardFormHostedFirst(const std::string& variant) {
  return variant == kCardFormHostedCheckout;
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
