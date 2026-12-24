// What the Connect page's 100 ms clock re-reads at a tick (ConnectPage::Tick).
//
// Every feed the page draws tells its changes (DrawerEvent), the throughput
// series once a second while any of its points is live and once more as the last
// one dies. So the clock's reads are a safety net for a push dropped while the
// window was hidden or before the feeds were wired, not the feed: once an event
// has come they run every 5 s. The charts used to be pulled twice a second
// beside their own event, three reads of the whole series and of the transport
// distribution a second where one had news.
//
// Free of GTK and the SDK (tests/FeedClockTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

namespace urnw::feed_clock {

inline constexpr int kTicksPerSecond = 10;
// before any event: the charts at 2 a second, the other feeds each second
inline constexpr int kUnwiredThroughputTicks = kTicksPerSecond / 2;
inline constexpr int kUnwiredFeedTicks = kTicksPerSecond;
// the safety net once the events come
inline constexpr int kWiredTicks = 5 * kTicksPerSecond;

struct Due {
  bool throughput = false;  // the series and the distribution
  bool feeds = false;       // every other feed the page has no event path for
};

// `tick` counts from 1; `eventsWired` once any event has come.
inline constexpr Due At(int tick, bool eventsWired) {
  Due due;
  due.throughput = tick % (eventsWired ? kWiredTicks : kUnwiredThroughputTicks) == 0;
  due.feeds = tick % (eventsWired ? kWiredTicks : kUnwiredFeedTicks) == 0;
  return due;
}

}  // namespace urnw::feed_clock
