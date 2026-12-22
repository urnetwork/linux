// The Top 200 claim's one notification, from the SDK's snapshots (sdk
// SnFleetClaimSnapshot remind_known and remind_at_millis) to what this app does
// about it. The SDK decides when; no Linux notification server holds a
// notification for later, so this app keeps the moment itself, in the tray too,
// and posts when the wall clock reaches it.
//
// Free of GTK and the SDK (tests/SnFleetReminderTest.cpp): SnFleetClaimHost owns
// the timer and the notification.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>

namespace urnw::fleet_claim {

// The one notification's id: a later post replaces the one that is up, and a
// withdraw always finds it.
inline constexpr const char* kReminderNoticeId = "network.ur.top200-claim";

// The longest single wait. The timer's clock stops while the machine sleeps, so
// a moment that passes during a sleep is posted at most this long after it.
inline constexpr int64_t kReminderRecheckMillis = 15 * 60 * 1000;

// What to do now.
struct ReminderStep {
  bool withdraw = false;   // take the posted notification down
  bool post = false;       // post it
  bool rearm = false;      // replace the timer:
  int64_t waitMillis = 0;  // with one of this long, or with none (0)
};

class Reminder {
 public:
  // A snapshot arrived. Not known: whatever is posted or pending stays as it is.
  // A later moment replaces the pending one, and what is up stays until the new
  // post replaces it: the SDK counts the moment anew at every look.
  ReminderStep Observe(bool known, int64_t atMillis, int64_t nowMillis) {
    ReminderStep step;
    if (!known || (observed_ && atMillis == atMillis_)) return step;
    observed_ = true;
    atMillis_ = atMillis;
    pending_ = 0 < atMillis;
    step.rearm = true;
    if (pending_) {
      step.waitMillis = WaitFor(nowMillis);
    } else {
      // nothing left to remind of
      step.withdraw = true;
      mayBeUp_ = false;
    }
    return step;
  }

  // The timer ran out: the moment came, or the wait goes on.
  ReminderStep Tick(int64_t nowMillis) {
    ReminderStep step;
    if (!pending_) return step;
    if (atMillis_ <= nowMillis) {
      pending_ = false;
      mayBeUp_ = true;
      step.post = true;
      return step;
    }
    step.rearm = true;
    step.waitMillis = WaitFor(nowMillis);
    return step;
  }

  // The user is in the app: a notification that asked them to open it is
  // answered. A pending one stays.
  ReminderStep Seen() {
    ReminderStep step;
    step.withdraw = mayBeUp_;
    mayBeUp_ = false;
    return step;
  }

  // Signed out: the notification was the leaving account's.
  ReminderStep Drop() {
    *this = Reminder();
    mayBeUp_ = false;
    ReminderStep step;
    step.withdraw = true;
    step.rearm = true;
    return step;
  }

 private:
  // at least a millisecond, so a moment already past is posted by the timer too
  int64_t WaitFor(int64_t nowMillis) const {
    return std::clamp<int64_t>(atMillis_ - nowMillis, 1, kReminderRecheckMillis);
  }

  int64_t atMillis_ = 0;
  bool observed_ = false;  // a snapshot has named the moment in this sign-in
  bool pending_ = false;   // the moment is still to come
  bool mayBeUp_ = true;    // one may be up, from an earlier run too
};

}  // namespace urnw::fleet_claim
