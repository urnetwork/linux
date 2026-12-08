// What is left of the referral code field's own rules once the sdk took them
// (owner 2026-12-08: "Fix now, through the SDK"): the sign-up field's
// normalizing, check delay, verdicts and the code network create carries are
// the sdk's urnet::ReferralCodeEntry, which ReferralCodeBox draws. This keeps
// only the Referrals page's offer of the code entry. Pure (no GTK, no SDK) so
// tests/ReferralCodeFieldTest.cpp pins it.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

namespace urnw {

// The Referrals page's referral network row: once the lookup answered that
// no network is linked, the row is the "Add referral code" action itself
// instead of "None" (a friend who missed the field at sign-up adds it there).
inline bool ReferralNetworkOffersAddCode(bool answeredNone, const std::string& networkName) {
  return answeredNone && networkName.empty();
}

}  // namespace urnw
