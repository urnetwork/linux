// The clocks that tell the machine's sleep (SuspendClock.hpp), and who counts
// on which: an age or a wait in real time on the clock that runs through a
// suspend, a budget of the app's own running time on the one that stops.
//
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <string>

#include "InsufficientBalanceNotice.hpp"
#include "SuspendClock.hpp"
#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

}  // namespace

// Each sleep is returned once, from a second up; what was slept before the
// first step is not.
UR_TEST(suspendClockTheSleepIsTakenOnce) {
  urnw::SleepMeter sleep;
  UR_EXPECT_EQ(0, sleep.Take(7'000));
  UR_EXPECT_EQ(0, sleep.Take(7'000));
  UR_EXPECT_EQ(0, sleep.Take(6'999));
  UR_EXPECT_EQ(0, sleep.Take(7'900));
  UR_EXPECT_EQ(1'500, sleep.Take(8'500));
  UR_EXPECT_EQ(0, sleep.Take(8'500));
  // the rest of a short one counts with the next
  UR_EXPECT_EQ(0, sleep.Take(9'400));
  UR_EXPECT_EQ(600'000, sleep.Take(608'500));
}

// Awake, the clock moves forward and nothing was slept.
UR_TEST(suspendClockReadsTheMachine) {
  const int64_t before = urnw::BootMillis();
  urnw::SleepMeter sleep;
  UR_EXPECT_EQ(0, sleep.Take(urnw::SuspendedMillis()));
  UR_EXPECT_EQ(0, sleep.Take(urnw::SuspendedMillis()));
  UR_EXPECT_TRUE(before <= urnw::BootMillis());
  const auto first = urnw::BootClock::now();
  const auto second = urnw::BootClock::now();
  UR_EXPECT_TRUE(first <= second);
}

// A balance read before a night's sleep is old after it, so a start reads it
// again rather than refusing on it: the free data may have come back. On the
// clock that stops asleep it read ten seconds old.
UR_TEST(suspendClockABalanceFromBeforeASleepIsOld) {
  namespace bn = urnw::balance_notice;
  bn::StartConnectInputs in;
  in.balance.known = true;
  in.balance.fetchedAtMillis = 50'000;
  const int64_t awake = 10'000;
  const int64_t asleep = 8LL * 3600 * 1000;
  in.nowMillis = in.balance.fetchedAtMillis + awake;
  UR_EXPECT_TRUE(bn::DecideStartConnect(in) == bn::StartConnectStep::Upgrade);
  in.nowMillis += asleep;
  UR_EXPECT_TRUE(bn::DecideStartConnect(in) == bn::StartConnectStep::FetchBalance);

  // the store stamps and the window reads it on the clock that counts the
  // sleep, and the purchase confirmation's budget stays on the one that stops
  const std::string store = wiring::ReadCode("SubscriptionBalance.cpp");
  UR_EXPECT_TRUE(wiring::Contains(store, "fetchedAtMillis_ = BootMillis();"));
  UR_EXPECT_TRUE(wiring::Contains(
      store, "int64_t NowMillis() { return g_get_monotonic_time() / 1000; }"));
  UR_EXPECT_TRUE(wiring::Contains(store, "gate_.Start(NowMillis());"));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(
      wiring::Contains(window, "int64_t BalanceClockMillis() { return BootMillis(); }"));
}
