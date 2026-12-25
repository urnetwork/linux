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
// Pure (tests/ReadingOrderTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <atomic>
#include <cstdint>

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

}  // namespace urnw::reading_order
