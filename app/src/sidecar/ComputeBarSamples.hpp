// The states of the compute balance bar, for the previews and its test on a display.
// Compiled into a developer's build alone (the developer_shell option).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#ifdef UR_DEVELOPER_SHELL

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "sidecar/ComputeBarView.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {

inline ComputeBarView ComputeBarSample(const std::string& state) {
  constexpr int64_t kCent = 10'000'000;
  urnet::SidecarComputeBarSnapshot bar;
  bar.version = 1;
  bar.shown = state != "not_shown";
  urnet::SidecarReadState read;
  read.state = state == "loading" || state == "empty" || state == "failed" ? state : "content";
  read.can_retry = state == "failed";
  bar.read = read;
  if (read.state != "content") return ComputeBarViewOf(&bar);
  bar.period = urnet::SidecarComputeBarPeriodPlan;
  bar.period_start_day = "2026-12-14";
  const auto amounts = [&bar](int64_t used, int64_t setAside, int64_t available) {
    bar.used_nano_usd = used * kCent;
    bar.set_aside_nano_usd = setAside * kCent;
    bar.available_nano_usd = available * kCent;
  };
  const auto points = [&bar](int64_t used, int64_t setAside, int64_t available) {
    bar.used_points = used;
    bar.set_aside_points = setAside;
    bar.available_points = available;
  };
  const auto storage = [&bar](int64_t gigabyteTenths, int64_t used, int64_t left) {
    bar.storage_shown = true;
    bar.storage_used_byte_count = gigabyteTenths * 100'000'000;
    bar.storage_included_byte_count = 10'000'000'000;
    bar.storage_used_points = used;
    bar.storage_left_points = left;
  };
  if (state == "storage" || state == "storage_unused" || state == "storage_full" ||
      state == "storage_above") {
    amounts(310, 432, 1240);
    points(1376, 1919, 5505);
    if (state == "storage") storage(32, 384, 816);
    if (state == "storage_unused") storage(0, 0, 1200);
    if (state == "storage_full") storage(100, 1200, 0);
    if (state == "storage_above") storage(124, 1200, 0);
  } else if (state == "storage_alone") {
    storage(32, 3200, 6800);
  } else if (state == "below_zero") {
    amounts(1840, 0, -120);
    points(10'000, 0, 0);
  } else if (state == "largest") {
    amounts(987'654'321, 123'456'789, 999'999'999);
    points(2339, 293, 2368);
    storage(98'765'432, 4840, 160);
    bar.storage_included_byte_count = 9'999'900'000'000'000;
  } else if (state == "smallest_parts") {
    amounts(1, 1, 5000);
    points(150, 150, 9700);
  } else {
    amounts(310, 432, 1240);
    points(1564, 2180, 6256);
  }
  return ComputeBarViewOf(&bar);
}

// The title first: a state before it reads like a word's key and its English, which the
// catalog's test looks for.
inline const std::vector<std::pair<const char*, const char*>>& ComputeBarSampleNames() {
  static const std::vector<std::pair<const char*, const char*>> names = {
      {"Content", "content"},
      {"With included storage", "storage"},
      {"None of it used", "storage_unused"},
      {"All of it used", "storage_full"},
      {"More than it", "storage_above"},
      {"Included storage alone", "storage_alone"},
      {"Loading", "loading"},
      {"Nothing bought", "empty"},
      {"Not read", "failed"},
      {"Below zero", "below_zero"},
      {"The smallest parts", "smallest_parts"},
      {"The largest", "largest"}};
  return names;
}

}  // namespace urnw::sidecar

#endif  // UR_DEVELOPER_SHELL
