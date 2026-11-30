// The trial reminder (owner, 2026-11-30: "Emails + in-app status +
// reminder"): a local notification 2 days before a free trial ends, with the
// date and the price, while Settings' "Trial reminder" is on (the default).
//
// The sdk plans it (urnet::SubscriptionStateTracker TrialReminderPlan, sdk
// subscription_state.go): whether there is one, its id, when it shows and the
// keys of its words. The app applies each plan, at a sign-in, on every state
// change of the tracker and when the switch changes: it cancels CancelId,
// keeps the planned reminder ("schedule") or none ("cancel"), and keeps the id
// it scheduled last for the next plan, across runs. "none" changes nothing.
// While the trial is not known (SubscriptionState.TrialKnown: the balance is
// read before the details, right after a launch) the plan is none, so a plan
// may be applied whenever it comes; only once the trial is known does none
// also say the kept reminder is still the one the sdk plans.
//
// Linux has no scheduled notification. A GNotification (as any freedesktop
// notification) shows now or never: no desktop keeps one for later, and
// nothing wakes an app that is not running. So the reminder is kept in
// app_prefs.json (its id, when it shows, its title and body, and whether it
// showed), and this app's own timer shows it while the app runs, the tray
// included. The limits that leaves:
//   * nothing shows while the app is not running. A reminder whose time passed
//     meanwhile shows once the app runs again, as soon as the tracker knows
//     the trial and its plan still names that reminder (none for its id);
//   * the main loop's timers stop while the machine sleeps, so the timer reads
//     the clock again at least every Settings.maxWaitMillis;
//   * the tracker knows the trial only once it has read a balance and the
//     details, and the balance store reads balances only while the window
//     shows (or for a connect). A due reminder whose trial is not known yet
//     asks for one read (MainWindow::ApplyTrialReminder).
//
// Pure: no GTK, no glib and no SDK (tests/TrialReminderTest.cpp). The GTK main
// loop's.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace urnw::trial_reminder {

// app_prefs.json: Settings' switch, true when absent
inline constexpr const char* kEnabledPrefKey = "trial_reminder";
inline constexpr bool kEnabledByDefault = true;
// app_prefs.json: the id of the reminder scheduled last (the sdk's
// scheduledReminderId), "" for none
inline constexpr const char* kScheduledIdPrefKey = "trial_reminder_scheduled_id";
// app_prefs.json: the reminder kept to show (Pending), null for none
inline constexpr const char* kPendingPrefKey = "trial_reminder_pending";

// The sdk's actions (urnet::TrialReminderAction*), by their text.
inline constexpr const char* kActionNone = "none";
inline constexpr const char* kActionSchedule = "schedule";
inline constexpr const char* kActionCancel = "cancel";

// The reminder's tunables (connect/CODESTYLE.md "Tunables live in settings").
struct Settings {
  // The longest the timer waits before it reads the clock again, in ms. The
  // main loop's timers stop while the machine sleeps, so a wait of days ends
  // late by every sleep in it; 15 minutes bounds that, for a wakeup every 15
  // minutes while a reminder waits. Non-positive waits for the whole time.
  int64_t maxWaitMillis = 0;
};

// A new instance on every call.
inline Settings DefaultSettings() {
  Settings settings;
  settings.maxWaitMillis = 15 * 60 * 1000;
  return settings;
}

// A reminder kept to show: the sdk's id (the notification's id too), when it
// shows (unix ms), its words as they read when it was scheduled, and whether
// it showed.
struct Pending {
  std::string id;
  int64_t fireTimeMillis = 0;
  std::string title;
  std::string body;
  bool shown = false;
};

// What the app keeps across runs.
struct Kept {
  // the id scheduled last, "" for none: what the next plan is asked against
  std::string scheduledId;
  std::optional<Pending> pending;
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
    step.kept.scheduledId = plan.reminderId;
    step.kept.pending = Pending{plan.reminderId, plan.fireTimeMillis, title, body, false};
  } else if (plan.action == kActionCancel) {
    step.withdrawId = plan.cancelId;
    step.kept = Kept{};
  }
  return step;
}

// The kept reminder is the one scheduled, has not shown, and its time has come.
inline bool Due(const Kept& kept, int64_t nowMillis) {
  return kept.pending && !kept.pending->shown && !kept.scheduledId.empty() &&
         kept.pending->id == kept.scheduledId && kept.pending->fireTimeMillis <= nowMillis;
}

// The kept reminder shows now: it is due, the trial is known
// (`trialKnown`, SubscriptionState.TrialKnown), and the plan for it is none,
// so it is still the reminder the sdk plans. Before the trial is known, none
// says nothing about it. Once: it is kept as shown after.
inline bool ShowsNow(const Kept& kept, const std::string& planAction, bool trialKnown,
                     int64_t nowMillis) {
  return planAction == kActionNone && trialKnown && Due(kept, nowMillis);
}

// How long the timer waits, in ms: until the kept reminder's time, at most
// settings.maxWaitMillis. nullopt with nothing to wait for: none kept, shown,
// not the one scheduled, or its time has come (a due one waits for the
// tracker's next state).
inline std::optional<int64_t> WaitMillis(const Kept& kept, int64_t nowMillis,
                                         const Settings& settings) {
  if (!kept.pending || kept.pending->shown || kept.pending->id != kept.scheduledId) {
    return std::nullopt;
  }
  const int64_t left = kept.pending->fireTimeMillis - nowMillis;
  if (left <= 0) return std::nullopt;
  return 0 < settings.maxWaitMillis ? std::min(left, settings.maxWaitMillis) : left;
}

// What is kept, read from the prefs object; a value of another type, or a
// reminder missing a field, reads as none.
inline Kept KeptFrom(const nlohmann::json& prefs) {
  Kept kept;
  if (!prefs.is_object()) return kept;
  if (auto it = prefs.find(kScheduledIdPrefKey); it != prefs.end() && it->is_string()) {
    kept.scheduledId = it->get<std::string>();
  }
  const auto it = prefs.find(kPendingPrefKey);
  if (it == prefs.end() || !it->is_object()) return kept;
  const nlohmann::json& value = *it;
  const auto field = [&value](const char* name) {
    const auto found = value.find(name);
    return found == value.end() ? nlohmann::json() : *found;
  };
  const nlohmann::json id = field("id");
  const nlohmann::json fireTime = field("fire_time_millis");
  const nlohmann::json title = field("title");
  const nlohmann::json body = field("body");
  const nlohmann::json shown = field("shown");
  if (!id.is_string() || !fireTime.is_number_integer() || !title.is_string() ||
      !body.is_string() || !shown.is_boolean()) {
    return kept;
  }
  kept.pending = Pending{id.get<std::string>(), fireTime.get<int64_t>(), title.get<std::string>(),
                         body.get<std::string>(), shown.get<bool>()};
  return kept;
}

// The prefs keys for what is kept, both in one object (prefs::SetAll writes
// them in one write).
inline nlohmann::json PrefsOf(const Kept& kept) {
  nlohmann::json pending = nullptr;
  if (kept.pending) {
    pending = nlohmann::json::object();
    pending["id"] = kept.pending->id;
    pending["fire_time_millis"] = kept.pending->fireTimeMillis;
    pending["title"] = kept.pending->title;
    pending["body"] = kept.pending->body;
    pending["shown"] = kept.pending->shown;
  }
  nlohmann::json values = nlohmann::json::object();
  values[kScheduledIdPrefKey] = kept.scheduledId;
  values[kPendingPrefKey] = pending;
  return values;
}

}  // namespace urnw::trial_reminder
