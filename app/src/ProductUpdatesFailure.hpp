// What Settings' product-updates row does after a change's call failed
// (SettingsPage.cpp OnProductUpdatesToggled, SendProductUpdates): whether it
// reads the row again, and the row's error code (urnet::ProductUpdatesEmailError*).
//
// By the sdk's kind of the change's error (linux audit LIN-10; owner
// decision 2), with the semantics of the sdk's AccountPreferencesViewController
// (API-FOR-APPS.md section 3), which Linux, calling accountPreferencesUpdate
// itself, does not drive (audit Q4: classifying here is the smaller change):
//
//   - outcome_unknown, in_progress: the change may have taken effect, so the
//     row is read again; a read that shows the change is no error, else
//     "outcome_unknown": "We couldn't confirm the change. This shows what's
//     saved." with the row as read (AfterReread);
//   - not_sent: nothing changed; sign in again;
//   - retry_shortly: nothing changed; busy;
//   - failed: nothing changed; the row goes back to what it was, as before.
//
// Pure C++17 (no GTK, no SDK), so tests/ProductUpdatesFailureTest.cpp runs it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

namespace urnw::product_updates {

// The row's error codes this decides (the sdk's ProductUpdatesEmailError*
// values, pinned in SettingsPage.cpp).
inline constexpr const char* kErrorFailed = "failed";
inline constexpr const char* kErrorOutcomeUnknown = "outcome_unknown";
inline constexpr const char* kErrorNotSent = "not_sent";
inline constexpr const char* kErrorRetryShortly = "retry_shortly";

struct AfterSetFailure {
  bool rereadRow = false;  // read the row again: the change may have taken effect
  std::string errorCode;   // the row's error code
};

// `kind`: the sdk's kind of the change's error (api_error).
inline AfterSetFailure AfterSetFailureFor(const std::string& kind) {
  if (kind == "outcome_unknown" || kind == "in_progress") return {true, kErrorOutcomeUnknown};
  if (kind == "not_sent") return {false, kErrorNotSent};
  if (kind == "retry_shortly") return {false, kErrorRetryShortly};
  return {false, kErrorFailed};
}

// After the read again: no error when the row shows the change asked for,
// else the unknown outcome, with the row as read.
inline std::string AfterReread(bool requestedChecked, bool readChecked) {
  return requestedChecked == readChecked ? std::string() : std::string(kErrorOutcomeUnknown);
}

}  // namespace urnw::product_updates
