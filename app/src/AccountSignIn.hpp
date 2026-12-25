// The account's sign-in beside a device that stays signed in (sidecar DESIGN.md §18.7, D-SDK-11).
//
// The app keeps no sign-in to the account where another program of the person could read it: the
// sdk holds it in memory, and what is stored is this device's client, which can't administer the
// account. So after a start the VPN, Burner and Bot work as before, and a page of the account asks
// for a sign-in once. The sign-in screens are the app's own. An attempt of one of them carries the
// auth epoch it began in (SdkHost::CaptureAuthEpoch); one made for the account's pages carries its
// number as well, so its answer is kept beside the device's client and never signs the device in
// anew, and closing the screen ends it: an answer that comes later is dropped.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string_view>

namespace urnw::account_sign_in {

// An epoch counts sign-ins and sign-outs, and an attempt counts openings: neither gets near these.
inline constexpr int kAttemptShift = 40;
inline constexpr uint64_t kEpochMask = (uint64_t{1} << kAttemptShift) - 1;

// `attempt` is 0 for the app's ordinary sign-in.
inline constexpr uint64_t WithAttempt(uint64_t epoch, uint64_t attempt) {
  return epoch | attempt << kAttemptShift;
}
inline constexpr uint64_t EpochOf(uint64_t value) { return value & kEpochMask; }
inline constexpr uint64_t AttemptOf(uint64_t value) { return value >> kAttemptShift; }

// Whether `value` belongs to the sign-in now, `epoch`, and where it is an attempt for the account's
// pages, to the one that is open, `open` (0 for none).
inline constexpr bool Current(uint64_t value, uint64_t epoch, uint64_t open) {
  return EpochOf(value) == epoch && (AttemptOf(value) == 0 || AttemptOf(value) == open);
}

// What the sign-in screen says where a sign-in wasn't kept, by the sdk's outcome
// (NetworkSpace::keepAccountSignIn): a store key and its English.
struct Text {
  const char* key;
  const char* english;
};
inline constexpr Text kOtherAccount{"account_sign_in_other_account",
                                    "That’s a different account. Sign in with the account this "
                                    "device uses, or sign out first."};
inline constexpr Text kNotKept{"account_sign_in_not_kept",
                               "That sign-in couldn’t be saved. Try again."};

inline constexpr Text RefusalText(std::string_view outcome) {
  return outcome == "other_account" ? kOtherAccount : kNotKept;
}

}  // namespace urnw::account_sign_in
