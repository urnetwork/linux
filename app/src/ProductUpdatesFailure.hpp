// What Settings' product-updates row does after a change's call failed
// (SettingsPage.cpp OnProductUpdatesToggled, SendProductUpdates): whether it
// reads the row again, and the row's error code (urnet::ProductUpdatesEmailError*).
//
// Today any failure is "failed": nothing is read again, and the row goes back
// to what it was.
//
// Pure C++17 (no GTK, no SDK), so tests/ProductUpdatesFailureTest.cpp runs it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

namespace urnw::product_updates {

// The row's error codes this decides (the sdk's ProductUpdatesEmailError*
// values, pinned in SettingsPage.cpp).
inline constexpr const char* kErrorFailed = "failed";

struct AfterSetFailure {
  bool rereadRow = false;  // read the row again: the change may have taken effect
  std::string errorCode;   // the row's error code
};

// `kind`: the sdk's kind of the change's error (api_error).
inline AfterSetFailure AfterSetFailureFor(const std::string& kind) {
  (void)kind;
  return {false, kErrorFailed};
}

}  // namespace urnw::product_updates
