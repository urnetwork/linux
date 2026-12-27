// What the connect page's Optimize row draws of the sdk's snapshot
// (OptimizePresentation.hpp; owner, 2026-12-26). The sdk decides everything;
// these hold the row to its answers: each state's mark and words, a tap only
// where the sdk takes one, and nothing drawn for what this app does not know.
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <limits>
#include <string>

#include "GlyphPath.hpp"
#include "OptimizePresentation.hpp"
#include "TestHarness.hpp"

namespace {

namespace opt = urnw::optimize;

opt::Snapshot Ready() {
  opt::Snapshot snapshot;
  snapshot.shown = true;
  snapshot.state = "ready";
  snapshot.canTap = true;
  snapshot.textKey = "connect_optimize";
  return snapshot;
}

opt::Snapshot Running(double progress, bool automatic) {
  opt::Snapshot snapshot;
  snapshot.shown = true;
  snapshot.state = "running";
  snapshot.progress = progress;
  snapshot.automatic = automatic;
  snapshot.textKey = "connect_optimizing";
  return snapshot;
}

opt::Snapshot Done(const std::string& result, int64_t removed, const std::string& key) {
  opt::Snapshot snapshot;
  snapshot.shown = true;
  snapshot.state = "done";
  snapshot.result = result;
  snapshot.removedCount = removed;
  snapshot.textKey = key;
  return snapshot;
}

opt::Snapshot Waiting() {
  opt::Snapshot snapshot;
  snapshot.shown = true;
  snapshot.state = "waiting";
  return snapshot;
}

}  // namespace

UR_TEST(Optimize_ReadyIsTheOneButton) {
  const opt::Row row = opt::RowFor(Ready());
  UR_EXPECT_TRUE(row.shows);
  UR_EXPECT_TRUE(row.mark == opt::Mark::Gauge);
  UR_EXPECT_TRUE(row.words == opt::Words::Optimize);
  UR_EXPECT_TRUE(row.tap);
}

// While a run goes the ring stands where the gauge stood, and a tap does
// nothing, whatever started the run.
UR_TEST(Optimize_ARunIsTheRingAndTakesNoTap) {
  for (const bool automatic : {false, true}) {
    const opt::Row row = opt::RowFor(Running(0.4, automatic));
    UR_EXPECT_TRUE(row.shows);
    UR_EXPECT_TRUE(row.mark == opt::Mark::Ring);
    UR_EXPECT_TRUE(row.words == opt::Words::Optimizing);
    UR_EXPECT_FALSE(row.tap);
  }
}

UR_TEST(Optimize_ADoneRunReadsItsResult) {
  const opt::Row removed = opt::RowFor(Done("removed", 3, "connect_optimize_removed"));
  UR_EXPECT_TRUE(removed.shows && removed.mark == opt::Mark::Check);
  UR_EXPECT_TRUE(removed.words == opt::Words::Removed);
  UR_EXPECT_FALSE(removed.tap);
  const opt::Row none = opt::RowFor(Done("none", 0, "connect_optimize_none"));
  UR_EXPECT_TRUE(none.shows && none.mark == opt::Mark::Check);
  UR_EXPECT_TRUE(none.words == opt::Words::NoneSlow);
  // nothing could be tested: never a check
  const opt::Row failed = opt::RowFor(Done("failed", 0, "connect_optimize_failed"));
  UR_EXPECT_TRUE(failed.shows && failed.mark == opt::Mark::Notice);
  UR_EXPECT_TRUE(failed.words == opt::Words::Failed);
}

// "Optimize" never flashes before the first ring: a window still filling draws
// nothing, and neither does a daemon without Optimize or no controller.
UR_TEST(Optimize_NothingIsDrawnWhileWaitingOrHidden) {
  UR_EXPECT_FALSE(opt::RowFor(Waiting()).shows);
  UR_EXPECT_FALSE(opt::RowFor(opt::Snapshot{}).shows);
  opt::Snapshot hidden = Ready();
  hidden.shown = false;
  UR_EXPECT_FALSE(opt::RowFor(hidden).shows);
  UR_EXPECT_FALSE(opt::RowFor(hidden).tap);
  hidden = Ready();
  hidden.state = "hidden";
  UR_EXPECT_FALSE(opt::RowFor(hidden).shows);
}

// A newer sdk's state or text shows nothing rather than a raw key or a button
// that does something else.
UR_TEST(Optimize_WhatThisAppDoesNotKnowShowsNothing) {
  opt::Snapshot snapshot = Ready();
  snapshot.state = "paused";
  UR_EXPECT_FALSE(opt::RowFor(snapshot).shows);
  UR_EXPECT_FALSE(opt::RowFor(snapshot).tap);
  snapshot = Ready();
  snapshot.textKey = "connect_optimize_later";
  UR_EXPECT_FALSE(opt::RowFor(snapshot).shows);
  UR_EXPECT_FALSE(opt::RowFor(snapshot).tap);
}

// The row acts where the sdk takes a tap and nowhere else.
UR_TEST(Optimize_TheTapIsTheSdks) {
  opt::Snapshot snapshot = Ready();
  snapshot.canTap = false;
  UR_EXPECT_TRUE(opt::RowFor(snapshot).shows);
  UR_EXPECT_FALSE(opt::RowFor(snapshot).tap);
}

// A screen reader hears a run the user started on this row and each result
// once; a run that starts by itself or in the Advanced panel says nothing at
// its start, and neither does a window shown again in the middle of one.
UR_TEST(Optimize_WhatAScreenReaderIsTold) {
  const opt::Snapshot removed = Done("removed", 3, "connect_optimize_removed");
  UR_EXPECT_TRUE(opt::Announces(Ready(), Running(0, false), true));
  // the Advanced panel's speed check, which nobody tapped here
  UR_EXPECT_FALSE(opt::Announces(Ready(), Running(0, false), false));
  UR_EXPECT_FALSE(opt::Announces(Ready(), Running(0, true), false));
  UR_EXPECT_FALSE(opt::Announces(Ready(), Running(0, true), true));
  UR_EXPECT_FALSE(opt::Announces(Waiting(), Running(0, true), false));
  UR_EXPECT_FALSE(opt::Announces(Running(0.2, false), Running(0.3, false), true));
  UR_EXPECT_TRUE(opt::Announces(Running(0.9, false), removed, false));
  UR_EXPECT_TRUE(opt::Announces(Running(0.9, true), removed, false));
  UR_EXPECT_FALSE(opt::Announces(removed, removed, false));
  UR_EXPECT_FALSE(opt::Announces(removed, Ready(), false));
  UR_EXPECT_FALSE(opt::Announces(opt::Snapshot{}, Running(0.4, false), true));
  UR_EXPECT_FALSE(opt::Announces(opt::Snapshot{}, removed, false));
}

UR_TEST(Optimize_ThePercentIsSpokenInTens) {
  UR_EXPECT_EQ(opt::SpokenPercent(0), 0);
  UR_EXPECT_EQ(opt::SpokenPercent(0.09), 0);
  UR_EXPECT_EQ(opt::SpokenPercent(0.1), 10);
  UR_EXPECT_EQ(opt::SpokenPercent(0.3), 30);
  UR_EXPECT_EQ(opt::SpokenPercent(0.49), 40);
  UR_EXPECT_EQ(opt::SpokenPercent(0.7), 70);
  UR_EXPECT_EQ(opt::SpokenPercent(1), 100);
  UR_EXPECT_EQ(opt::SpokenPercent(7), 100);
  UR_EXPECT_EQ(opt::SpokenPercent(-1), 0);
  UR_EXPECT_EQ(opt::SpokenPercent(std::numeric_limits<double>::quiet_NaN()), 0);
}

// Every mark but the ring has a path that reads whole and stays in its box.
UR_TEST(Optimize_EveryMarksPathReads) {
  for (const opt::Mark mark : {opt::Mark::Gauge, opt::Mark::Check, opt::Mark::Notice}) {
    const auto segments = urnw::glyph::ParsePath(opt::MarkPath(mark));
    UR_EXPECT_TRUE(segments.has_value());
    if (!segments) continue;
    UR_EXPECT_TRUE(segments->size() >= 3);
    for (const urnw::glyph::Segment& segment : *segments) {
      if (segment.kind == urnw::glyph::Segment::Kind::Close) continue;
      UR_EXPECT_TRUE(0 <= segment.x && segment.x <= 16 && 0 <= segment.y && segment.y <= 16);
    }
  }
  UR_EXPECT_TRUE(opt::MarkPath(opt::Mark::Ring).empty());
  UR_EXPECT_TRUE(opt::MarkPath(opt::Mark::None).empty());
}
