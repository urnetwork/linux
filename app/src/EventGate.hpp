// One post to the main loop for each kind of event that waits there.
//
// An event here names what changed and carries nothing: its handler re-reads
// the feed whole. So a second one behind a first still waiting is the same
// work again. A main loop held for a moment (a page built, a location list drawn)
// used to come back to every event of the meantime, one full re-read each.
//
// Queue is the raising side, any thread: true when this event has no post
// waiting, and the caller posts. Take is the handler's first act, BEFORE it
// reads anything: a change from then on queues a post of its own, and one
// before it is in the read, so no change is missed. Free of GTK and the SDK
// (tests/EventGateTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <atomic>
#include <cstdint>

namespace urnw {

class EventGate {
 public:
  // events are the numbers below this
  static constexpr unsigned kMaxEvents = 64;

  bool Queue(unsigned event) {
    const uint64_t bit = uint64_t{1} << event;
    return (waiting_.fetch_or(bit) & bit) == 0;
  }

  void Take(unsigned event) { waiting_.fetch_and(~(uint64_t{1} << event)); }

 private:
  std::atomic<uint64_t> waiting_{0};
};

}  // namespace urnw
