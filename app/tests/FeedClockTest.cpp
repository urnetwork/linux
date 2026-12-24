// The Connect page's clock reads its feeds as a safety net once their events
// come (FeedClock.hpp). The charts were pulled twice a second beside the
// throughput event that brings the same points once a second.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "FeedClock.hpp"
#include "WiringSource.hpp"

namespace {

using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

struct Counts {
  int throughput = 0;
  int feeds = 0;
};

// What a minute of ticks reads.
Counts Minute(bool eventsWired) {
  Counts counts;
  for (int tick = 1; tick <= 60 * urnw::feed_clock::kTicksPerSecond; ++tick) {
    const urnw::feed_clock::Due due = urnw::feed_clock::At(tick, eventsWired);
    counts.throughput += due.throughput ? 1 : 0;
    counts.feeds += due.feeds ? 1 : 0;
  }
  return counts;
}

UR_TEST(FeedClock_OnceTheEventsComeTheClockIsASafetyNet) {
  const Counts wired = Minute(/*eventsWired=*/true);
  // every 5 s, where the charts' 120 pulls doubled their 60 events
  UR_EXPECT_EQ(12, wired.throughput);
  UR_EXPECT_EQ(12, wired.feeds);
}

UR_TEST(FeedClock_BeforeAnyEventTheClockIsTheFeed) {
  const Counts unwired = Minute(/*eventsWired=*/false);
  UR_EXPECT_EQ(120, unwired.throughput);
  UR_EXPECT_EQ(60, unwired.feeds);
}

// Both reads are the clock's to decide, and the event still brings the points.
UR_TEST(FeedClockWiring_TheTickReadsWhatIsDue) {
  const std::string page = ReadCode("ConnectPage.cpp");
  const std::string tick = FunctionBody(page, "void ConnectPage::Tick()");
  UR_EXPECT_TRUE(Contains(tick, "feed_clock::At(tickCount_, eventsWired_);"));
  UR_EXPECT_TRUE(Contains(tick, "if (due.throughput) PullThroughput();"));
  UR_EXPECT_TRUE(Contains(tick, "if (due.feeds) PollFeeds();"));
  UR_EXPECT_EQ(1, int(CountOf(tick, "PullThroughput()")));
  UR_EXPECT_EQ(1, int(CountOf(tick, "PollFeeds()")));
  const std::string events = FunctionBody(page, "void ConnectPage::OnHostEvent(DrawerEvent event)");
  UR_EXPECT_TRUE(Contains(events, "case DrawerEvent::Throughput:\n      PullThroughput();"));
}

}  // namespace
