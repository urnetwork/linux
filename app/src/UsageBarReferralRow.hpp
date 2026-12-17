// The usage bar's referral row ("Total referrals: N" / "+N GiB/Day"), drawn
// from the referral controller's snapshot (urnet::ReferralSnapshot). Pure so
// tests/UsageBarReferralRowTest.cpp can pin it without GTK or the SDK.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string_view>

namespace urnw {

// The controller's load states of the code and its counts
// (urnet::ReferralLoad*), by their text: SubscriptionBalance.cpp asserts they
// match the sdk's.
inline constexpr std::string_view kReferralLoadLoaded = "loaded";
inline constexpr std::string_view kReferralLoadFailed = "failed";

// What the row shows.
enum class UsageBarReferralKind {
  Loading,      // the referral read has not answered: no figures yet
  Unavailable,  // the read failed with no count to show: no figures
  Earned,       // the count and the GiB/day it earns
};

struct UsageBarReferralRow {
  UsageBarReferralKind kind = UsageBarReferralKind::Loading;
  int64_t totalReferrals = 0;
  int64_t earnedGibPerDay = 0;
};

// The row for the snapshot's load state, count and earned GiB per day
// (earned_gib_per_day: the paid referrals at the server's bonus, as the sdk
// works it out). The figures wait for a read, and a failed read is not
// "+0 GiB/Day"; the sdk decides that a failed poll after a read stays loaded.
inline UsageBarReferralRow UsageBarReferralRowFor(std::string_view loadState,
                                                  int64_t totalReferrals,
                                                  int64_t earnedGibPerDay) {
  if (loadState == kReferralLoadLoaded) {
    return {UsageBarReferralKind::Earned, totalReferrals, earnedGibPerDay};
  }
  if (loadState == kReferralLoadFailed) return {UsageBarReferralKind::Unavailable};
  return {UsageBarReferralKind::Loading};
}

}  // namespace urnw
