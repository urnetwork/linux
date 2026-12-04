// The time the machine sleeps, told by two clocks. CLOCK_BOOTTIME keeps
// counting through a suspend. CLOCK_MONOTONIC (g_get_monotonic_time, GLib's
// timeouts and std::chrono::steady_clock) stops in it, so a time measured on it
// leaves out the sleep, and what the first gains on the second is the sleep.
// Setting the system time moves neither.
//
// An age or a wait in real time (how old a balance is, how long a server asked
// to wait) belongs on BootMillis or BootClock. A budget that only counts while
// the app runs belongs on the monotonic clock.
//
// Header-only and dependency-free (tests/SuspendClockTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <chrono>
#include <cstdint>
#include <ctime>

namespace urnw {

// Monotonic, and runs through a suspend. A macOS dev build has no
// CLOCK_BOOTTIME; its CLOCK_MONOTONIC runs through a sleep.
struct BootClock {
  using duration = std::chrono::nanoseconds;
  using rep = duration::rep;
  using period = duration::period;
  using time_point = std::chrono::time_point<BootClock>;
  static constexpr bool is_steady = true;

  static time_point now() noexcept {
    timespec now{};
#if defined(CLOCK_BOOTTIME)
    ::clock_gettime(CLOCK_BOOTTIME, &now);
#else
    ::clock_gettime(CLOCK_MONOTONIC, &now);
#endif
    return time_point(std::chrono::seconds(now.tv_sec) + std::chrono::nanoseconds(now.tv_nsec));
  }
};

inline int64_t BootMillis() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(BootClock::now().time_since_epoch())
      .count();
}

// How long the machine has slept since it booted. 0 on a macOS dev build.
inline int64_t SuspendedMillis() {
#if defined(CLOCK_BOOTTIME)
  timespec monotonic{};
  ::clock_gettime(CLOCK_MONOTONIC, &monotonic);
  return BootMillis() -
         (static_cast<int64_t>(monotonic.tv_sec) * 1000 + monotonic.tv_nsec / 1000000);
#else
  return 0;
#endif
}

// How long the machine slept between the steps of something that counts time.
class SleepMeter {
 public:
  // A shorter sleep waits for the next time: the two clocks are read one after
  // the other, a moment apart.
  static constexpr int64_t kMinimumMillis = 1000;

  // The sleep since the last step that returned one, given SuspendedMillis()
  // now; 0 for less than the minimum. The first step returns 0.
  int64_t Take(int64_t suspendedMillis) {
    if (!started_) {
      started_ = true;
      taken_ = suspendedMillis;
      return 0;
    }
    const int64_t slept = suspendedMillis - taken_;
    if (slept < kMinimumMillis) return 0;
    taken_ = suspendedMillis;
    return slept;
  }

 private:
  bool started_ = false;
  // the sleep returned so far
  int64_t taken_ = 0;
};

}  // namespace urnw
