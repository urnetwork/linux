// When Approve of an agent's request works (sidecar/SeenToEnd.hpp).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "sidecar/SeenToEnd.hpp"

using urnw::sidecar::SeenToEnd;

UR_TEST(SidecarSeenToEndLongRequest) {
  SeenToEnd seen;
  seen.Show("rm -rf /srv/web/releases/2.9.4 ...");
  UR_EXPECT_TRUE(!seen.isSeen());
  UR_EXPECT_TRUE(!seen.isWaiting());  // not laid out yet
  seen.LaidOut(100, 400);
  UR_EXPECT_TRUE(!seen.isSeen() && seen.isWaiting() && seen.isMore());
  seen.Scrolled(390, 400);
  UR_EXPECT_TRUE(!seen.isSeen() && seen.isWaiting() && seen.isMore());
  seen.Scrolled(400, 400);
  UR_EXPECT_TRUE(seen.isSeen() && !seen.isWaiting() && !seen.isMore());
  // it stays seen as the person goes back up, and as the same request comes again
  seen.Scrolled(100, 400);
  seen.Show("rm -rf /srv/web/releases/2.9.4 ...");
  UR_EXPECT_TRUE(seen.isSeen() && !seen.isWaiting() && seen.isMore());
}

UR_TEST(SidecarSeenToEndShortRequest) {
  SeenToEnd seen;
  seen.Show("make test");
  seen.LaidOut(40, 40);
  UR_EXPECT_TRUE(seen.isSeen() && !seen.isWaiting() && !seen.isMore());
}

// What is chosen from stands under what is asked: more follows, and the end was seen.
UR_TEST(SidecarSeenToEndBeforeWhatFollows) {
  SeenToEnd seen;
  seen.Show("one");
  seen.LaidOut(100, 400, false);
  UR_EXPECT_TRUE(seen.isWaiting() && seen.isMore());
  seen.Scrolled(200, 400, true);
  UR_EXPECT_TRUE(seen.isSeen() && !seen.isWaiting() && seen.isMore());
  seen.Scrolled(400, 400, true);
  UR_EXPECT_TRUE(seen.isSeen() && !seen.isMore());
}

UR_TEST(SidecarSeenToEndChangedRequest) {
  SeenToEnd seen;
  seen.Show("one");
  seen.LaidOut(40, 40);
  seen.Show("another, longer one");
  UR_EXPECT_TRUE(!seen.isSeen());
  // the view as it was for the first one
  seen.Scrolled(40, 40);
  UR_EXPECT_TRUE(!seen.isSeen());
  seen.LaidOut(40, 90);
  UR_EXPECT_TRUE(!seen.isSeen() && seen.isWaiting());
  // a larger window has all of it
  seen.LaidOut(90, 90);
  UR_EXPECT_TRUE(seen.isSeen() && !seen.isWaiting());
}
