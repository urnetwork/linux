// The trial reminder (owner, 2026-11-30: "Emails + in-app status +
// reminder"): a local notification 2 days before a free trial ends, with the
// date and the price, while Settings' "Trial reminder" is on (the default).
//
// The sdk plans it (urnet::SubscriptionStateTracker TrialReminderPlan, sdk
// subscription_state.go): whether there is one, its id, when it shows and the
// keys of its words. The app applies each plan, at a sign-in, on every state
// change of the tracker and when the switch changes: it cancels CancelId,
// keeps the planned reminder ("schedule") or none ("cancel"), and keeps the id
// it scheduled last for the next plan. "none" changes nothing. While the
// trial is not known (SubscriptionState.TrialKnown: the balance is read
// before the details, right after a launch) the plan is none, so a plan may
// be applied whenever it comes; only once the trial is known does none also
// say the kept reminder is still the one the sdk plans.
//
// The reminder is one family of the app's local notifications (the sdk's
// LocalNotificationPlan). Linux has no scheduled notification: a
// GNotification (as any freedesktop notification) shows now or never, and
// nothing wakes an app that is not running. So the sdk's plan for the
// reminder (TrialReminderNotificationPlan: its own kind and key) is kept
// pending by the app's one timer, the one that keeps the connection reminders
// (ReengageHost), which hands it back when its time comes; the window then
// shows it while the plan still names it. That timer keeps nothing across
// runs, so what outlives a run is the id of a reminder that showed, which the
// sdk then never schedules again (IdAcrossRuns): at the next run a reminder
// that never showed is planned again, at its time, or soon after the start
// while the sdk's catch-up allows (12 hours or more left). The limits that
// leaves:
//   * nothing shows while the app is not running;
//   * the main loop's timers stop while the machine sleeps, so the timer reads
//     the clock again at least every 15 minutes (reengage::Settings);
//   * the tracker knows the trial only once it has read a balance and the
//     details, and the balance store reads balances only while the window
//     shows (or for a connect). A due reminder whose trial is not known yet
//     asks for one read (MainWindow::ApplyTrialReminder).
//
// Pure: no GTK, no glib and no SDK (tests/TrialReminderTest.cpp). The GTK main
// loop's.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace urnw::trial_reminder {

// app_prefs.json: Settings' switch, true when absent
inline constexpr const char* kEnabledPrefKey = "trial_reminder";
inline constexpr bool kEnabledByDefault = true;
// app_prefs.json: the id of the reminder that showed (IdAcrossRuns), "" for
// none: the sdk's scheduledReminderId at the next start
inline constexpr const char* kShownIdPrefKey = "trial_reminder_shown_id";

// The sdk's actions (urnet::TrialReminderAction*), by their text.
inline constexpr const char* kActionNone = "none";
inline constexpr const char* kActionSchedule = "schedule";
inline constexpr const char* kActionCancel = "cancel";

// A reminder pending in the app's one timer: the sdk's id (the notification's
// id too), when it shows (unix ms), and its words as they read when it was
// scheduled.
struct Pending {
  std::string id;
  int64_t fireTimeMillis = 0;
  std::string title;
  std::string body;
};

// What the app keeps.
struct Kept {
  // the sdk's scheduledReminderId: the reminder scheduled last, pending or
  // shown; "" for none. What the next plan is asked against.
  std::string scheduledId;
  // that reminder while it is pending; nullopt once it showed, and for an id
  // kept from an earlier run
  std::optional<Pending> pending;
  // its time came: the timer handed it back (AtItsTime)
  bool due = false;
};

// The sdk's plan, as plain values (urnet::TrialReminderPlan).
struct Plan {
  std::string action;
  // cancel this one first; "" for none
  std::string cancelId;
  // a schedule's reminder: its id ("" without one) and when it shows
  std::string reminderId;
  int64_t fireTimeMillis = 0;
};

// What applying a plan keeps, and the notification it withdraws ("" for none).
struct Step {
  Kept kept;
  std::string withdrawId;
};

// Applies `plan` to `kept`; `title` and `body` are a schedule's words. None,
// and a schedule without a reminder, change nothing.
inline Step Apply(const Kept& kept, const Plan& plan, const std::string& title,
                  const std::string& body) {
  Step step{kept, std::string()};
  if (plan.action == kActionSchedule) {
    if (plan.reminderId.empty()) return step;
    step.withdrawId = plan.cancelId;
    step.kept = Kept{plan.reminderId, Pending{plan.reminderId, plan.fireTimeMillis, title, body}, false};
  } else if (plan.action == kActionCancel) {
    step.withdrawId = plan.cancelId;
    step.kept = Kept{};
  }
  return step;
}

// The kept reminder when the timer hands it back at its time: due. Nothing
// pending (canceled since, or shown) changes nothing.
inline Kept AtItsTime(Kept kept) {
  if (kept.pending) kept.due = true;
  return kept;
}

// The kept reminder waits to show: the one scheduled, pending, its time come.
inline bool Due(const Kept& kept) {
  return kept.due && kept.pending && !kept.scheduledId.empty() && kept.pending->id == kept.scheduledId;
}

// The kept reminder shows now: it is due, the trial is known (`trialKnown`,
// SubscriptionState.TrialKnown), and the plan for it is none, so it is still
// the reminder the sdk plans. Before the trial is known, none says nothing
// about it. Once: it is kept as shown after (AfterShown).
inline bool ShowsNow(const Kept& kept, const std::string& planAction, bool trialKnown) {
  return planAction == kActionNone && trialKnown && Due(kept);
}

// The kept reminder after it showed: its id alone, so the sdk never schedules
// it again.
inline Kept AfterShown(const Kept& kept) { return Kept{kept.scheduledId, std::nullopt, false}; }

// The id that outlives the run (kShownIdPrefKey): a shown reminder's. A
// pending one's does not, since the timer keeps nothing across runs: the next
// run's plan schedules it again.
inline std::string IdAcrossRuns(const Kept& kept) {
  return kept.pending ? std::string() : kept.scheduledId;
}

// What an earlier run kept, read from the prefs object: the id of the
// reminder that showed. A value of another type reads as none.
inline Kept KeptFrom(const nlohmann::json& prefs) {
  Kept kept;
  if (!prefs.is_object()) return kept;
  if (auto it = prefs.find(kShownIdPrefKey); it != prefs.end() && it->is_string()) {
    kept.scheduledId = it->get<std::string>();
  }
  return kept;
}

}  // namespace urnw::trial_reminder
