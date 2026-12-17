// What the usage bar shows, read from the balance store in one place so every
// bar gets its figures and the referral controller's snapshot together. The
// connect drawer filled the bar's figures but never its terms, so its referral
// bonus always used the bar's own defaults; the bar now has no terms of its
// own, and its referral row draws the snapshot's figures, which the sdk works
// out from the server's terms. Pure (the store is a template parameter) so
// tests/UsageBarDataTest.cpp can pin it without GTK or the SDK.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

#include "UsageBarReferralRow.hpp"

namespace urnw {

struct UsageBarData {
  int64_t usedByteCount = 0;
  int64_t pendingByteCount = 0;
  int64_t availableByteCount = 0;
  int64_t dailyBalanceByteCount = 0;
  // the store's referral snapshot (Referral()): the load state of the counts
  // (urnet::ReferralLoad*), the count and the GiB per day it earns
  std::string referralLoadState;
  int64_t totalReferrals = 0;
  int64_t earnedGibPerDay = 0;
};

// Balance: SubscriptionBalanceStore (or a test fake with the same getters).
template <class Balance>
UsageBarData UsageBarDataFrom(const Balance& balance) {
  UsageBarData data;
  data.usedByteCount = balance.UsedByteCount();
  data.pendingByteCount = balance.PendingByteCount();
  data.availableByteCount = balance.AvailableByteCount();
  data.dailyBalanceByteCount = balance.StartBalanceByteCount();
  const auto& referral = balance.Referral();
  data.referralLoadState = referral.load_state;
  data.totalReferrals = referral.total_referrals;
  data.earnedGibPerDay = referral.earned_gib_per_day;
  return data;
}

inline UsageBarReferralRow UsageBarReferralRowFor(const UsageBarData& data) {
  return UsageBarReferralRowFor(data.referralLoadState, data.totalReferrals,
                                data.earnedGibPerDay);
}

}  // namespace urnw
