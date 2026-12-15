// The daemon's runs as the health poll sees them (DaemonRuns.hpp), which the
// GUI reports to the sdk's TunnelStartBackoff so the connect page says when
// urnetworkd keeps stopping as it starts, as every app does (owner
// 2026-12-15). The sdk's rule itself (three quick stops, Failing while the
// service is gone) is the sdk's test,
// TestTunnelStartBackoffServiceRunsFailingWhileDown; this binary does not link
// the SDK, so the window, the host and the page are read as source.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "DaemonRuns.hpp"
#include "WiringSource.hpp"

namespace dr = urnw::daemon_runs;
using namespace urnw::testing::wiring;

namespace {

dr::Reading Answered(uint64_t generation) { return dr::Reading{true, generation}; }
dr::Reading Missed() { return dr::Reading{false, 0}; }

bool IsStep(const dr::Step& step, bool stop, bool start) {
  return step.stop == stop && step.start == start;
}

}  // namespace

// A read that reaches the daemon with no run open opens one; more reads on the
// same connection are the same run.
UR_TEST(DaemonRuns_AReadThatReachesTheDaemonOpensARun) {
  dr::Tracker tracker;
  UR_EXPECT_TRUE(IsStep(tracker.Observe(Answered(1)), false, true));
  UR_EXPECT_TRUE(IsStep(tracker.Observe(Answered(1)), false, false));
  UR_EXPECT_TRUE(IsStep(tracker.Observe(Answered(1)), false, false));
}

// A read that does not reach the daemon ends the run, once; the next read that
// reaches it opens another.
UR_TEST(DaemonRuns_AMissedReadStopsTheRun) {
  dr::Tracker tracker;
  tracker.Observe(Answered(1));
  UR_EXPECT_TRUE(IsStep(tracker.Observe(Missed()), true, false));
  UR_EXPECT_TRUE(IsStep(tracker.Observe(Missed()), false, false));
  UR_EXPECT_TRUE(IsStep(tracker.Observe(Answered(2)), false, true));
}

// A daemon that restarted between two reads is seen on a new connection: the
// old run stopped and a new one started, in that order.
UR_TEST(DaemonRuns_ANewConnectionIsAnotherRun) {
  dr::Tracker tracker;
  tracker.Observe(Answered(1));
  UR_EXPECT_TRUE(IsStep(tracker.Observe(Answered(2)), true, true));
  UR_EXPECT_TRUE(IsStep(tracker.Observe(Answered(2)), false, false));
}

// A daemon that is never reached has no run to stop.
UR_TEST(DaemonRuns_NoRunNoStop) {
  dr::Tracker tracker;
  UR_EXPECT_TRUE(IsStep(tracker.Observe(Missed()), false, false));
  UR_EXPECT_TRUE(IsStep(tracker.Observe(Missed()), false, false));
}

// After the backoff was set aside (a sign-out or a sign-in), the next read
// opens a run of its own and reports no stop for the one it forgot.
UR_TEST(DaemonRuns_ForgetOpensTheNextRunWithoutAStop) {
  dr::Tracker tracker;
  tracker.Observe(Answered(1));
  tracker.Forget();
  UR_EXPECT_TRUE(IsStep(tracker.Observe(Answered(1)), false, true));
  tracker.Forget();
  UR_EXPECT_TRUE(IsStep(tracker.Observe(Missed()), false, false));
}

// A crash loop: the daemon comes up for a read and is gone by the next. Each
// cycle reports one stop and one start, so the sdk counts each quick stop as
// one failure in a row.
UR_TEST(DaemonRuns_ACrashLoopReportsEveryStop) {
  dr::Tracker tracker;
  int stops = 0;
  int starts = 0;
  for (uint64_t generation = 1; generation <= 3; ++generation) {
    const dr::Step up = tracker.Observe(Answered(generation));
    const dr::Step down = tracker.Observe(Missed());
    stops += (up.stop ? 1 : 0) + (down.stop ? 1 : 0);
    starts += (up.start ? 1 : 0) + (down.start ? 1 : 0);
  }
  UR_EXPECT_EQ(3, stops);
  UR_EXPECT_EQ(3, starts);
  // a restart between two reads is counted as well
  tracker.Observe(Answered(4));
  const dr::Step missedRestart = tracker.Observe(Answered(5));
  UR_EXPECT_TRUE(missedRestart.stop && missedRestart.start);
}

// The window reports every health read, reached or not, before anything else
// it does with the read, and hands the page the answer.
UR_TEST(DaemonRuns_TheHealthPollReportsEveryRead) {
  const std::string window = ReadCode("MainWindow.cpp");
  const std::string apply = FunctionBody(window, "void MainWindow::ApplyDaemonHealth(");
  UR_EXPECT_TRUE(Contains(apply, "host_.ObserveDaemonRun(status.has_value())"));
  UR_EXPECT_TRUE(Contains(apply, "connectPage_->SetServiceKeepsStopping(serviceKeepsStopping)"));
  UR_EXPECT_TRUE(Before(apply, "host_.ObserveDaemonRun(", "if (status) {"));
}

// The host reports a stop before the next start, and a start as connected:
// the daemon's run is up once the app reaches it. It never starts anything.
UR_TEST(DaemonRuns_TheHostReportsRunsToTheSdkBackoff) {
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string observe = FunctionBody(host, "bool SdkHost::ObserveDaemonRun(");
  UR_EXPECT_TRUE(Contains(observe, "urnet::newTunnelStartBackoffWithDefaults()"));
  UR_EXPECT_TRUE(Contains(observe, "IsLoggedIn()"));
  UR_EXPECT_TRUE(Before(observe, "->setWanted(wanted)", "daemonRuns_.Observe("));
  UR_EXPECT_TRUE(Before(observe, "daemonRuns_.Forget()", "daemonRuns_.Observe("));
  UR_EXPECT_TRUE(Contains(observe, "control_.SessionGeneration()"));
  UR_EXPECT_TRUE(Before(observe, "->stopped(nowMillis)", "->started(nowMillis)"));
  UR_EXPECT_TRUE(Before(observe, "->started(nowMillis)", "->connected(nowMillis)"));
  UR_EXPECT_TRUE(Contains(observe, "return daemonRunBackoff_->failing(nowMillis)"));
  UR_EXPECT_FALSE(Contains(observe, "StartTunnel"));
  UR_EXPECT_FALSE(Contains(observe, "StartProvider"));
  UR_EXPECT_FALSE(Contains(observe, "Connect("));
}

// The page shows the store's line in a line of its own, in the failure colour,
// and the daemon's notice keeps its own line; a sign-out clears it.
UR_TEST(DaemonRuns_ThePageShowsTheLineBesideTheDaemonNotice) {
  const std::string page = ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(Contains(page, "serviceKeepsStoppingText_->add_css_class(\"ur-error-text\")"));
  UR_EXPECT_TRUE(Before(page, "statusColumn->append(*daemonNoticeText_);",
                        "statusColumn->append(*serviceKeepsStoppingText_);"));
  UR_EXPECT_TRUE(Contains(page, "kit::SetTextOrCollapse(*daemonNoticeText_, notice);"));
  UR_EXPECT_TRUE(Contains(page, "T_(\"vpn_tunnel_keeps_stopping\","));
  const std::string reset = FunctionBody(page, "void ConnectPage::ResetForSignOut(");
  UR_EXPECT_TRUE(Contains(reset, "SetServiceKeepsStopping(false);"));
  const std::string en = ReadRaw("../po/en.po");
  UR_EXPECT_TRUE(Contains(en, "msgctxt \"vpn_tunnel_keeps_stopping\""));
  const std::string keys = ReadRaw("../po/linux-keys.txt");
  UR_EXPECT_TRUE(Contains(keys, "\nvpn_tunnel_keeps_stopping\n"));
}
