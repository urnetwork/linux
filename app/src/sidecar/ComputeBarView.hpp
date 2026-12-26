// What a compute balance bar draws of the sdk's snapshot. The sdk makes every amount and
// share (the shares are of 10,000, and the smallest that is drawn is wide enough to see),
// so nothing here adds, rounds or widens one. Free of GTK and the SDK, so its test
// compiles it as is.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace urnw::sidecar {

// The parts from the bar's start. What the plan includes of storage is used before any of
// the balance, so it comes first (decision 1426).
enum ComputeBarPartOf : size_t {
  kStorageUsed,
  kStorageLeft,
  kComputeUsed,
  kComputeSetAside,
  kComputeAvailable,
  kComputeBarParts,
};
using ComputeBarPoints = std::array<int64_t, kComputeBarParts>;

struct ComputeBarView {
  enum class Amount {
    None,     // it couldn't be read: the name alone
    Loading,  // not read yet, and never "$0"
    Money,
  };

  // False draws nothing and keeps no room: the server has no compute yet, or this
  // person's role may not see the network's spending.
  bool shown = false;
  Amount amount = Amount::None;
  int64_t usedNanoUsd = 0;
  int64_t setAsideNanoUsd = 0;
  int64_t availableNanoUsd = 0;  // below zero for a balance that ran under
  // Whether the plan includes storage that this network can use. What is stored may be more
  // than that: both are said as they are.
  bool storageShown = false;
  int64_t storageUsedByteCount = 0;
  int64_t storageIncludedByteCount = 0;
  ComputeBarPoints points{};  // all 0 for the empty track
  std::string usedSinceDay;   // the first UTC day that Used counts, "2026-12-14"
  bool canRetry = false;

  bool operator==(const ComputeBarView& other) const {
    return shown == other.shown && amount == other.amount && usedNanoUsd == other.usedNanoUsd &&
           setAsideNanoUsd == other.setAsideNanoUsd &&
           availableNanoUsd == other.availableNanoUsd && storageShown == other.storageShown &&
           storageUsedByteCount == other.storageUsedByteCount &&
           storageIncludedByteCount == other.storageIncludedByteCount && points == other.points &&
           usedSinceDay == other.usedSinceDay && canRetry == other.canRetry;
  }
};

// `Snapshot` is the sdk's SidecarComputeBarSnapshot, null before the first. What an
// earlier read gave stays in it while a newer one fails, as the transfer balance's does.
template <typename Snapshot>
ComputeBarView ComputeBarViewOf(const Snapshot* snapshot) {
  ComputeBarView view;
  if (!snapshot || !snapshot->shown) return view;
  view.shown = true;
  view.amount = ComputeBarView::Amount::Loading;
  if (!snapshot->read || snapshot->read->state == "loading") return view;
  view.canRetry = snapshot->read->can_retry;
  if (snapshot->read->state != "content" && snapshot->read->state != "empty") {
    view.amount = ComputeBarView::Amount::None;
    return view;
  }
  view.amount = ComputeBarView::Amount::Money;
  view.usedNanoUsd = snapshot->used_nano_usd;
  view.setAsideNanoUsd = snapshot->set_aside_nano_usd;
  view.availableNanoUsd = snapshot->available_nano_usd;
  view.points = {0, 0, snapshot->used_points, snapshot->set_aside_points,
                 snapshot->available_points};
  if (snapshot->storage_shown) {
    view.storageShown = true;
    view.storageUsedByteCount = snapshot->storage_used_byte_count;
    view.storageIncludedByteCount = snapshot->storage_included_byte_count;
    view.points[kStorageUsed] = snapshot->storage_used_points;
    view.points[kStorageLeft] = snapshot->storage_left_points;
  }
  view.usedSinceDay = snapshot->period_start_day;
  return view;
}

struct ComputeBarPart {
  size_t index = 0;  // a ComputeBarPartOf
  double left = 0;
  double right = 0;
};

// The parts across `width`, `gap` apart, and `storageGap` between the two of the storage,
// which read as one piece. The last runs to the end, so that no rounding leaves a line of
// nothing there.
inline std::vector<ComputeBarPart> ComputeBarParts(const ComputeBarPoints& points, double width,
                                                   double gap, double storageGap = 0) {
  int64_t all = 0;
  for (const int64_t part : points) all += part > 0 ? part : 0;
  std::vector<ComputeBarPart> parts;
  int64_t before = 0;
  for (size_t i = 0; i < points.size(); ++i) {
    if (points[i] <= 0) continue;
    const double left = width * static_cast<double>(before) / static_cast<double>(all);
    before += points[i];
    const double right =
        before == all ? width : width * static_cast<double>(before) / static_cast<double>(all);
    const double apart = parts.empty() ? 0 : i == kStorageLeft ? storageGap : gap;
    parts.push_back({i, left + apart, right});
  }
  return parts;
}

}  // namespace urnw::sidecar
