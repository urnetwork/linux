// The Top 200 claim's one notification (src/SnFleetReminder.hpp): the SDK names
// the moment, this app keeps it, and it posts once.
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>

#include "SnFleetReminder.hpp"
#include "TestHarness.hpp"

namespace {

namespace claim = urnw::fleet_claim;
constexpr int64_t kNow = 1'800'000'000'000;
constexpr int64_t kHour = 60 * 60 * 1000;

bool DoesNothing(const claim::ReminderStep& step) {
  return !step.withdraw && !step.post && !step.rearm;
}

}  // namespace

UR_TEST(SnFleetReminder_PostsOnceAtItsMoment) {
  claim::Reminder reminder;
  claim::ReminderStep step = reminder.Observe(true, kNow + 12 * kHour, kNow);
  UR_EXPECT_TRUE(step.rearm && !step.post);
  UR_EXPECT_EQ(claim::kReminderRecheckMillis, step.waitMillis);
  // the waits before it post nothing, and the last one ends at the moment
  step = reminder.Tick(kNow + 12 * kHour - 1000);
  UR_EXPECT_TRUE(step.rearm && !step.post);
  UR_EXPECT_EQ(int64_t{1000}, step.waitMillis);
  step = reminder.Tick(kNow + 12 * kHour);
  UR_EXPECT_TRUE(step.post && !step.rearm);
  // the same moment again, and a stray timer, post nothing more
  UR_EXPECT_TRUE(DoesNothing(reminder.Observe(true, kNow + 12 * kHour, kNow + 13 * kHour)));
  UR_EXPECT_TRUE(DoesNothing(reminder.Tick(kNow + 13 * kHour)));
}

// The timer's clock stops while the machine sleeps: no wait is longer than the
// re-check, and a moment that passed in the meantime is posted at once.
UR_TEST(SnFleetReminder_ASleepIsCaughtUp) {
  claim::Reminder reminder;
  UR_EXPECT_TRUE(reminder.Observe(true, kNow + kHour, kNow).waitMillis <=
                 claim::kReminderRecheckMillis);
  UR_EXPECT_TRUE(reminder.Tick(kNow + 9 * kHour).post);
  // a moment already past when it is named goes through the timer too
  claim::Reminder late;
  const claim::ReminderStep step = late.Observe(true, kNow - kHour, kNow);
  UR_EXPECT_TRUE(step.rearm && !step.post);
  UR_EXPECT_EQ(int64_t{1}, step.waitMillis);
  UR_EXPECT_TRUE(late.Tick(kNow).post);
}

UR_TEST(SnFleetReminder_UnknownLeavesItAlone) {
  claim::Reminder reminder;
  UR_EXPECT_TRUE(DoesNothing(reminder.Observe(false, 0, kNow)));
  reminder.Observe(true, kNow + kHour, kNow);
  UR_EXPECT_TRUE(DoesNothing(reminder.Observe(false, 0, kNow)));
  UR_EXPECT_TRUE(reminder.Tick(kNow + kHour).post);
}

// 0 takes it back: the pending one, and one that is up, an earlier run's too.
UR_TEST(SnFleetReminder_ZeroTakesItBack) {
  claim::Reminder fresh;
  UR_EXPECT_TRUE(fresh.Observe(true, 0, kNow).withdraw);
  UR_EXPECT_TRUE(DoesNothing(fresh.Observe(true, 0, kNow)));

  claim::Reminder reminder;
  reminder.Observe(true, kNow + kHour, kNow);
  const claim::ReminderStep step = reminder.Observe(true, 0, kNow);
  UR_EXPECT_TRUE(step.withdraw && step.rearm);
  UR_EXPECT_EQ(int64_t{0}, step.waitMillis);
  UR_EXPECT_TRUE(DoesNothing(reminder.Tick(kNow + kHour)));
}

// A later moment takes the pending one's place, and what is up stays until then.
UR_TEST(SnFleetReminder_ALaterMomentReplacesThePending) {
  claim::Reminder reminder;
  reminder.Observe(true, kNow + kHour, kNow);
  claim::ReminderStep step = reminder.Observe(true, kNow + 2 * kHour, kNow);
  UR_EXPECT_TRUE(step.rearm && !step.withdraw);
  UR_EXPECT_FALSE(reminder.Tick(kNow + kHour).post);
  UR_EXPECT_TRUE(reminder.Tick(kNow + 2 * kHour).post);
  step = reminder.Observe(true, kNow + 5 * kHour, kNow + 2 * kHour);
  UR_EXPECT_TRUE(step.rearm && !step.withdraw);
  UR_EXPECT_TRUE(reminder.Tick(kNow + 5 * kHour).post);
}

// The app in front answers what is up; the pending one still comes.
UR_TEST(SnFleetReminder_OpeningTheAppAnswersIt) {
  claim::Reminder reminder;
  reminder.Observe(true, kNow + kHour, kNow);
  UR_EXPECT_TRUE(reminder.Seen().withdraw);  // an earlier run's, if one is up
  UR_EXPECT_TRUE(DoesNothing(reminder.Seen()));
  UR_EXPECT_TRUE(reminder.Tick(kNow + kHour).post);
  UR_EXPECT_TRUE(reminder.Seen().withdraw);
  UR_EXPECT_TRUE(DoesNothing(reminder.Seen()));
}

UR_TEST(SnFleetReminder_ASignOutDropsIt) {
  claim::Reminder reminder;
  reminder.Observe(true, kNow + kHour, kNow);
  const claim::ReminderStep step = reminder.Drop();
  UR_EXPECT_TRUE(step.withdraw && step.rearm);
  UR_EXPECT_EQ(int64_t{0}, step.waitMillis);
  UR_EXPECT_TRUE(DoesNothing(reminder.Tick(kNow + kHour)));
  // the next sign-in starts over
  UR_EXPECT_TRUE(reminder.Observe(true, kNow + kHour, kNow).rearm);
}
