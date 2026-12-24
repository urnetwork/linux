// What the Account page's Plan pane (pane A) shows in its plan value and its
// figure rows, decided pure so tests/AccountPlanRowsTest.cpp pins it without
// gtk.
//
// The plan value is the sdk's decision (urnet::SubscriptionProTracker
// getShownPlan, getLastReadFailed): Pro or Free as the server answered, Pro
// also by the stored jwt's claim before it answers. Until the server answers
// the plan is unknown, and the value shows its state, never Free: a claim of
// Free stays Free after a purchase until the network jwt renews, and in
// December 2025 a balance read that failed under database load showed paying
// networks Free, with Upgrade (support inbox 4074). Every plan but Pro offers
// Upgrade, one still being read or whose read failed too: buying never waits
// for a read (owner, 2026-12-22). A read that failed offers Try again beside it.
//
// Under the usage bar, which shows the balance's shape and whose legend only
// colours its parts, rows carry the figures: the daily balance, then Used,
// Pending and Available. Before a balance snapshot has landed none of them has
// a figure, so each shows its state instead of an invented "0 B" (spec §0.4):
// Loading while the read is on its way, and the failure once it failed or ran
// past its deadline (BalanceReadGate.hpp), with the plan value's Try again. A
// failed read once had no state of its own here, so the figures read
// "Loading..." for the whole session (monitor alert 213, support inbox 8769).
// Above Redeem, a Balance Codes row counts the redeemed codes for every
// answered fetch, zero included; with no answer the row is hidden rather than
// drawn over nothing.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace urnw::account_plan {

// What the plan value can show: the server's answer, or the states of a plan
// it has not answered yet.
enum class PlanView {
  Pro,
  Free,
  Loading,    // unknown: the first balance read is on its way
  Failed,     // unknown: a read failed and none has loaded since
  NoSession,  // unknown, and no session to ask with
};

// The sdk's plan values (urnet::ShownPlanPro, ShownPlanFree, ShownPlanUnknown;
// SubscriptionBalance.cpp asserts they match).
inline constexpr std::string_view kShownPlanPro = "pro";
inline constexpr std::string_view kShownPlanFree = "free";
inline constexpr std::string_view kShownPlanUnknown = "unknown";

// The value's view of the sdk's decision: `shownPlan` is its getShownPlan and
// `lastReadFailed` its getLastReadFailed; any value but Pro and Free is
// unknown, and an unknown plan with no session to ask with is NoSession.
constexpr PlanView PlanViewFor(std::string_view shownPlan, bool lastReadFailed,
                               bool canCallApi) {
  if (shownPlan == kShownPlanPro) return PlanView::Pro;
  if (shownPlan == kShownPlanFree) return PlanView::Free;
  if (!canCallApi) return PlanView::NoSession;
  return lastReadFailed ? PlanView::Failed : PlanView::Loading;
}

// Upgrade below the plan: every plan but Pro, an unknown one too, as long as
// there is a session to pay with. What someone with Pro can buy is the quiet
// button (SubscriptionState.hpp ShowsBuyMorePro). `signsInFirst`: a guest whose
// payment the server refuses (GuestConversion.hpp GuestSignsInFirst) gets
// "Create an account" there instead.
constexpr bool OffersUpgrade(PlanView planView, bool signsInFirst) {
  return !signsInFirst && planView != PlanView::Pro && planView != PlanView::NoSession;
}

// Try again beside the plan value: a read failed and the server has not
// answered since.
constexpr bool OffersRetry(PlanView planView, bool guest) {
  return !guest && planView == PlanView::Failed;
}

enum class FigureView {
  Figure,     // the snapshot's figure
  Loading,    // no snapshot yet, and the read is on its way
  Failed,     // no snapshot, and the last read failed: Try again
  NoSession,  // no snapshot, and no session to ask with
};

// `lastReadFailed` is the sdk's getLastReadFailed, as for the plan value: a
// read failed, or ran past its deadline, and none has loaded since. A snapshot
// that landed stays the figure through a later failure, as the plan does.
constexpr FigureView FigureFor(bool snapshotLoaded, bool lastReadFailed, bool canCallApi) {
  if (snapshotLoaded) return FigureView::Figure;
  if (!canCallApi) return FigureView::NoSession;
  return lastReadFailed ? FigureView::Failed : FigureView::Loading;
}

// Try again beside the plan value: the plan shows a failed read (OffersRetry),
// or the figures do. A Pro claim reads Pro before the server answers and a
// guest's plan reads Guest, so their failed first read shows only in the
// figures; the one Try again reads the balance again for both.
constexpr bool OffersBalanceRetry(PlanView planView, FigureView figureView, bool guest) {
  return OffersRetry(planView, guest) || figureView == FigureView::Failed;
}

// The Balance Codes row's count, or nothing to hide the row. `answered`: the
// fetch returned a list, empty or not.
inline std::optional<std::string> CodeCountText(bool answered, size_t count) {
  if (!answered) return std::nullopt;
  return std::to_string(count);
}

}  // namespace urnw::account_plan
