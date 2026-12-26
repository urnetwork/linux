// The order connect readings are drawn in (SdkHost::ReadConnectFacts;
// MainWindow and ConnectPage::ApplyConnectReading).
//
// Every report of the device makes a reading of its own, on the sdk thread it
// came on, and a reading takes as long as its slowest getter. So readings reach
// the main loop in the order they finished: one that began before a change
// could arrive after the reading that has the change, and the window and the
// tray said the old status until the next report. Each reading takes a number
// as it begins, before it reads anything, and one that began before the
// reading a surface holds is not drawn. The last change's report makes the
// newest reading, so nothing is lost with it.
//
// The status a session said last is kept for the readings that find none
// (Kept), such as those of a hidden window. It goes by the same number: the
// older reading left its old status there for all of them.
//
// Pure (tests/ReadingOrderTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

namespace urnw::reading_order {

// Numbers the readings as they begin, from 1. Safe for concurrent use.
class Numbers {
 public:
  uint64_t Next() { return last_.fetch_add(1) + 1; }

 private:
  std::atomic<uint64_t> last_{0};
};

// Whether `reading` is to be drawn by the surface that holds `held`: false for
// one that began earlier. `held` takes the number of one that is, also when it
// says the same and the surface has nothing to draw. The reading a surface
// holds may be drawn again. Main loop only.
template <class Reading>
bool Admit(Reading& held, const Reading& reading) {
  if (reading.readSequence < held.readSequence) return false;
  held.readSequence = reading.readSequence;
  return true;
}

// A value one reading leaves for the ones after it. Readings run side by side,
// so what counts is the newest that left one, not the last to do it. Safe for
// concurrent use.
template <class T>
class Kept {
 public:
  explicit Kept(T none) : value_(none) {}

  // The reading with the number `readSequence` found `value`, or that there is
  // none any more.
  void Keep(uint64_t readSequence, T value) {
    std::scoped_lock lock(mutex_);
    if (readSequence < readSequence_) return;
    readSequence_ = readSequence;
    value_ = value;
  }

  T Get() const {
    std::scoped_lock lock(mutex_);
    return value_;
  }

 private:
  mutable std::mutex mutex_;
  uint64_t readSequence_ = 0;
  T value_;
};

}  // namespace urnw::reading_order
