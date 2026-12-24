// What the page of lost keys shows of its snapshot. Free of GTK and of the sdk's header, so
// the unit tests reach it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

namespace urnw::sidecar::account {

// The app has the page where a device that waits to be let in takes the recovery code
// (kWaiting): the sdk sends a person to it only then. The two ship together.
inline constexpr bool kHasCodePage = true;

// It worked, or nothing is lost any more: the page it was opened from goes on.
inline bool IsLostKeysOver(std::string_view step, std::string_view read) {
  return step == "opened" || step == "started" || read == "empty";
}

// Not where nobody could let the new device in.
inline bool OffersStartNew(std::string_view admitter) { return admitter != "nobody"; }

// What starting new costs.
enum class StartCost { Final, BackWithPass, BackWithCode };
inline StartCost StartCostOf(bool canComeBack, bool passOpens) {
  if (!canComeBack) return StartCost::Final;
  return passOpens ? StartCost::BackWithPass : StartCost::BackWithCode;
}

// Where it is said that the tries are used up: once, at the code where there is one. Both
// count together.
enum class TriesAt { Nowhere, Pass, Code };
inline TriesAt TriesUsedUpAt(bool waits, bool hasCode) {
  if (!waits) return TriesAt::Nowhere;
  return hasCode ? TriesAt::Code : TriesAt::Pass;
}

}  // namespace urnw::sidecar::account
