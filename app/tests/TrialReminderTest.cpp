// The trial reminder (TrialReminder.hpp; owner 2026-11-30, "Emails + in-app
// status + reminder"). The sdk plans it; the app applies each plan to what it
// keeps and, with no scheduled notification on Linux, keeps it pending in the
// connection reminders' timer (ReengageHost, the app's one scheduler of local
// notifications), which hands it back at its time; the window shows it then,
// while the plan still names it, and once. The plan is none while the trial
// is not known (a launch reads the balance before the details), so a plan
// applies whenever it comes; a due reminder shows only once the trial is
// known, since none says nothing about it before. Only a shown reminder's id
// outlives the run. The window, the timer, Settings and main.cpp need GTK and
// the SDK, so their wiring is read as source.
// SPDX-License-Identifier: MPL-2.0
#include <cctype>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "TestHarness.hpp"
#include "TrialReminder.hpp"
#include "WiringSource.hpp"

using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

namespace tr = urnw::trial_reminder;

namespace {

constexpr int64_t kDay = 24 * 60 * 60 * 1000;

std::string Compact(const std::string& text) {
  std::string out;
  for (const char c : text) {
    if (std::isspace(static_cast<unsigned char>(c)) == 0) out += c;
  }
  return out;
}

// Each needle occurs in `text`, whitespace aside, in this order.
bool InOrder(const std::string& text, std::initializer_list<const char*> needles) {
  const std::string compact = Compact(text);
  size_t at = 0;
  for (const char* needle : needles) {
    const size_t found = compact.find(Compact(needle), at);
    if (found == std::string::npos) {
      UR_FAIL(std::string("missing or out of order: ") + needle);
      return false;
    }
    at = found + 1;
  }
  return true;
}

bool Has(const std::string& text, const std::string& needle) {
  if (Contains(Compact(text), Compact(needle))) return true;
  UR_FAIL("missing: " + needle);
  return false;
}

// What is kept with reminder `id` scheduled and pending, showing at
// `fireTimeMillis`; `due` once the timer handed it back.
tr::Kept KeptWith(const std::string& id, int64_t fireTimeMillis, bool due = false) {
  tr::Kept kept;
  kept.scheduledId = id;
  kept.pending = tr::Pending{id, fireTimeMillis, "Title " + id, "Body " + id};
  kept.due = due;
  return kept;
}

tr::Plan PlanOf(const char* action, const std::string& cancelId, const std::string& reminderId = "",
                int64_t fireTimeMillis = 0) {
  tr::Plan plan;
  plan.action = action;
  plan.cancelId = cancelId;
  plan.reminderId = reminderId;
  plan.fireTimeMillis = fireTimeMillis;
  return plan;
}

bool SamePending(const std::optional<tr::Pending>& a, const std::optional<tr::Pending>& b) {
  if (a.has_value() != b.has_value()) return false;
  if (!a) return true;
  return a->id == b->id && a->fireTimeMillis == b->fireTimeMillis && a->title == b->title &&
         a->body == b->body;
}

}  // namespace

// The switch is on by default, its default in code; the shown id has its own
// key.
UR_TEST(trialReminderDefaults) {
  UR_EXPECT_TRUE(tr::kEnabledByDefault);
  UR_EXPECT_TRUE(std::string(tr::kEnabledPrefKey) == "trial_reminder");
  UR_EXPECT_TRUE(std::string(tr::kShownIdPrefKey) == "trial_reminder_shown_id");
  UR_EXPECT_TRUE(std::string(tr::kActionNone) == "none" &&
                 std::string(tr::kActionSchedule) == "schedule" &&
                 std::string(tr::kActionCancel) == "cancel");
}

// A schedule keeps its reminder, pending and not due, and the id for the next
// plan; it withdraws the reminder it replaces, shown or not.
UR_TEST(trialReminderScheduleKeepsTheReminder) {
  const tr::Step first =
      tr::Apply(tr::Kept{}, PlanOf(tr::kActionSchedule, "", "trial-a", 5 * kDay), "Title", "Body");
  UR_EXPECT_TRUE(first.withdrawId.empty());
  UR_EXPECT_TRUE(first.kept.scheduledId == "trial-a" && !first.kept.due);
  UR_EXPECT_TRUE(SamePending(first.kept.pending, tr::Pending{"trial-a", 5 * kDay, "Title", "Body"}));

  const tr::Step next = tr::Apply(tr::AfterShown(KeptWith("trial-a", 5 * kDay, /*due=*/true)),
                                  PlanOf(tr::kActionSchedule, "trial-a", "trial-b", 9 * kDay),
                                  "Title b", "Body b");
  UR_EXPECT_TRUE(next.withdrawId == "trial-a");
  UR_EXPECT_TRUE(next.kept.scheduledId == "trial-b" && !next.kept.due);
  UR_EXPECT_TRUE(SamePending(next.kept.pending, tr::Pending{"trial-b", 9 * kDay, "Title b", "Body b"}));
}

// A cancel withdraws its reminder and keeps none; none changes nothing; a
// schedule without a reminder changes nothing either.
UR_TEST(trialReminderCancelAndNone) {
  const tr::Kept kept = KeptWith("trial-a", 5 * kDay);
  const tr::Step cancel = tr::Apply(kept, PlanOf(tr::kActionCancel, "trial-a"), "", "");
  UR_EXPECT_TRUE(cancel.withdrawId == "trial-a");
  UR_EXPECT_TRUE(cancel.kept.scheduledId.empty() && !cancel.kept.pending && !cancel.kept.due);

  const tr::Step none = tr::Apply(kept, PlanOf(tr::kActionNone, ""), "", "");
  UR_EXPECT_TRUE(none.withdrawId.empty());
  UR_EXPECT_TRUE(none.kept.scheduledId == "trial-a" && SamePending(none.kept.pending, kept.pending));

  const tr::Step empty = tr::Apply(kept, PlanOf(tr::kActionSchedule, "trial-a"), "", "");
  UR_EXPECT_TRUE(empty.withdrawId.empty());
  UR_EXPECT_TRUE(empty.kept.scheduledId == "trial-a" && SamePending(empty.kept.pending, kept.pending));
}

// A kept reminder shows once the timer handed it back, while the trial is
// known and the plan still names it (none for its id), once: not before its
// time, not before the trial is known (none says nothing then), not under
// another plan, not again once shown, and not when it is not the one
// scheduled.
UR_TEST(trialReminderShowsOnceWhenDueAndStillPlanned) {
  const tr::Kept waiting = KeptWith("trial-a", 5 * kDay);
  UR_EXPECT_FALSE(tr::Due(waiting));
  UR_EXPECT_FALSE(tr::ShowsNow(waiting, tr::kActionNone, true));
  const tr::Kept kept = tr::AtItsTime(waiting);
  UR_EXPECT_TRUE(kept.due && tr::Due(kept));
  UR_EXPECT_TRUE(tr::ShowsNow(kept, tr::kActionNone, true));
  UR_EXPECT_FALSE(tr::ShowsNow(kept, tr::kActionNone, /*trialKnown=*/false));
  UR_EXPECT_FALSE(tr::ShowsNow(kept, tr::kActionCancel, true));
  UR_EXPECT_FALSE(tr::ShowsNow(kept, tr::kActionSchedule, true));
  const tr::Kept shown = tr::AfterShown(kept);
  UR_EXPECT_TRUE(shown.scheduledId == "trial-a" && !shown.pending && !shown.due);
  UR_EXPECT_FALSE(tr::ShowsNow(shown, tr::kActionNone, true));
  UR_EXPECT_FALSE(tr::AtItsTime(shown).due);
  tr::Kept other = kept;
  other.scheduledId = "trial-b";
  UR_EXPECT_FALSE(tr::ShowsNow(other, tr::kActionNone, true));
  UR_EXPECT_FALSE(tr::ShowsNow(tr::Kept{}, tr::kActionNone, true));
  UR_EXPECT_FALSE(tr::AtItsTime(tr::Kept{}).due);
}

// Only a shown reminder's id outlives the run, so the sdk never schedules it
// again; a pending one's does not, since the timer keeps nothing across runs,
// and the next run's plan schedules it again (at its time, or by the sdk's
// catch-up). What an earlier run kept reads back as that id alone; a value of
// the wrong type reads as none.
UR_TEST(trialReminderOnlyAShownIdOutlivesTheRun) {
  UR_EXPECT_TRUE(tr::IdAcrossRuns(tr::Kept{}).empty());
  UR_EXPECT_TRUE(tr::IdAcrossRuns(KeptWith("trial-a", 5 * kDay)).empty());
  UR_EXPECT_TRUE(tr::IdAcrossRuns(tr::AtItsTime(KeptWith("trial-a", 5 * kDay))).empty());
  const tr::Kept shown = tr::AfterShown(tr::AtItsTime(KeptWith("trial-a", 5 * kDay)));
  UR_EXPECT_TRUE(tr::IdAcrossRuns(shown) == "trial-a");

  nlohmann::json prefs = nlohmann::json::object();
  prefs[tr::kShownIdPrefKey] = tr::IdAcrossRuns(shown);
  const tr::Kept next = tr::KeptFrom(nlohmann::json::parse(prefs.dump()));
  UR_EXPECT_TRUE(next.scheduledId == "trial-a" && !next.pending && !next.due);
  // the next run's none keeps it, and it never shows again
  const tr::Step none = tr::Apply(next, PlanOf(tr::kActionNone, ""), "", "");
  UR_EXPECT_TRUE(none.kept.scheduledId == "trial-a" && !none.kept.pending);
  UR_EXPECT_FALSE(tr::ShowsNow(tr::AtItsTime(next), tr::kActionNone, true));

  nlohmann::json wrong = nlohmann::json::object();
  wrong[tr::kShownIdPrefKey] = 7;
  UR_EXPECT_TRUE(tr::KeptFrom(wrong).scheduledId.empty());
  UR_EXPECT_TRUE(tr::KeptFrom(nlohmann::json::array()).scheduledId.empty());
  UR_EXPECT_TRUE(tr::KeptFrom(nlohmann::json::object()).scheduledId.empty());
}

// Settings' switch: on by default from the code's default, saved at once, and
// handed to the window, which applies the plan as the user's change.
UR_TEST(trialReminderSettingsSwitch) {
  const std::string settings = ReadCode("SettingsPage.cpp");
  InOrder(FunctionBody(settings, "void SettingsPage::BuildGeneralSection(Gtk::Box& host) {"),
          {"trialReminder_ = AddToggleRow(", "T_(\"settings_trial_reminder\", \"Trial reminder\")",
           "T_(\"settings_trial_reminder_description\", \"Notify me 2 days before my free trial ends\")",
           "trialReminder_->set_active(",
           "prefs::Get<bool>(trial_reminder::kEnabledPrefKey, trial_reminder::kEnabledByDefault)",
           "prefs::Set(trial_reminder::kEnabledPrefKey, on);",
           "if (on_trial_reminder) on_trial_reminder(on);", "autoCheckUpdates_ = AddToggleRow("});
  const std::string window = ReadCode("MainWindow.cpp");
  Has(window, "settingsPage_->on_trial_reminder = [this](bool) { ApplyTrialReminder(); };");
}

// The plan is applied on every state change of the tracker, at a sign-in once
// the timer it is kept by is signed in, at its time and from the switch; a
// sign-out drops the departed network's reminder, pending (the timer drops
// both families) and on screen, and keeps no id. The reminder has no timer or
// prefs record of its own.
UR_TEST(trialReminderAppliedOnEveryChange) {
  const std::string window = ReadCode("MainWindow.cpp");
  Has(window, "trialReminder_ = trial_reminder::KeptFrom(prefs::ReadAll());");
  Has(window, "balance_.SetSubscriptionStateHandler([this] { ApplyTrialReminder(); });");
  Has(window, "reengage_.on_trial_reminder_due = [this] { OnTrialReminderDue(); };");
  const std::string auth = FunctionBody(window, "void MainWindow::ApplyAuthState(bool loggedIn) {");
  InOrder(auth, {"balance_.Start();", "reengage_.SignedIn();", "ApplyTrialReminder();", "} else {",
                 "reengage_.SignedOut();", "balance_.Stop();", "DropTrialReminder();"});
  InOrder(FunctionBody(window, "void MainWindow::DropTrialReminder() {"),
          {"app->withdraw_notification(trialReminder_.scheduledId);",
           "KeepTrialReminder(trial_reminder::Kept{});"});
  InOrder(FunctionBody(window, "void MainWindow::OnTrialReminderDue() {"),
          {"trial_reminder::AtItsTime(trialReminder_);", "if (!kept.due) return;",
           "trialReminder_ = kept;", "ApplyTrialReminder();"});
  InOrder(FunctionBody(window, "void MainWindow::KeepTrialReminder(const trial_reminder::Kept& kept) {"),
          {"trial_reminder::IdAcrossRuns(trialReminder_);", "trialReminder_ = kept;",
           "trial_reminder::IdAcrossRuns(trialReminder_);",
           "if (after != before) prefs::Set(trial_reminder::kShownIdPrefKey, after);"});
  for (const char* gone : {"trialReminderTimer_", "trialReminderSettings_", "PrefsOf(", "WaitMillis("}) {
    UR_EXPECT_FALSE(Contains(window, gone));
    UR_EXPECT_FALSE(Contains(ReadCode("MainWindow.hpp"), gone));
  }
}

// What a reconcile does, in order: the plan for the switch and the id kept,
// handed to the timer as the family's notifications, applied when it is not
// none, with the words by the sdk's keys; else a due reminder the plan still
// names, the trial known, shows once; else a due one whose trial is not known
// asks for a balance read. Nothing here disconnects or asks for a permission.
UR_TEST(trialReminderReconcile) {
  const std::string window = ReadCode("MainWindow.cpp");
  const std::string apply = FunctionBody(window, "void MainWindow::ApplyTrialReminder() {");
  InOrder(apply,
          {"if (!host_.IsLoggedIn()) return;",
           "prefs::Get<bool>(trial_reminder::kEnabledPrefKey, trial_reminder::kEnabledByDefault)",
           "balance_.ReminderPlan(enabled, trialReminder_.scheduledId)", "if (!plan) return;",
           "reengage_.ApplyPlan(TrialReminderNotifications(*plan));",
           "const bool trialKnown = balance_.TrialKnown();",
           "if (plan->Action != trial_reminder::kActionNone) {", "step.reminderId = reminder.Id;",
           "step.fireTimeMillis = reminder.FireTimeMillis;",
           "subscription_state::kReminderTitle;",
           "subscription_state::ReminderBodyCopyFor(reminder.BodyKey);",
           "Format(T_(titleCopy.key, titleCopy.english), LocalDate(trial.EndTimeMillis / 1000));",
           "Format(T_(bodyCopy.key, bodyCopy.english),",
           "subscription_state::PriceText(trial.HasPrice, trial.PriceAmountMicros,",
           "trial_reminder::Apply(trialReminder_, step, title, body);",
           "app->withdraw_notification(applied.withdrawId);",
           "KeepTrialReminder(applied.kept);",
           "} else if (trial_reminder::ShowsNow(trialReminder_, plan->Action, trialKnown)) {",
           "if (PostTrialReminder(*trialReminder_.pending)) {",
           "KeepTrialReminder(trial_reminder::AfterShown(trialReminder_));",
           "} else if (trial_reminder::Due(trialReminder_) && !trialKnown) {",
           "balance_.FetchNow();"});
  Has(window, "return urnet::trialReminderNotificationPlan(plan);");
  UR_EXPECT_FALSE(Contains(apply, "Disconnect") || Contains(apply, "StopTunnel"));
}

// The connection reminders' timer is the app's one scheduler: it keeps the
// trial reminder's kind beside its own, under its key; hands it back at its
// time before anything else, connected or not, and never asks the
// re-engagement rules for it; and a sign-out drops both families.
UR_TEST(trialReminderSharesTheConnectionRemindersTimer) {
  const std::string host = ReadCode("ReengageHost.cpp");
  InOrder(FunctionBody(host, "void ReengageHost::Schedule(const std::optional<urnet::LocalNotificationPlan>& plan) {"),
          {"for (const std::string& key : *plan->keys) forget(key);",
           "if (notification.kind != urnet::LocalNotificationKindReengageReminder &&",
           "notification.kind != urnet::LocalNotificationKindTrialReminder) {", "continue;",
           "pending.kind = notification.kind;"});
  Has(FunctionBody(host, "void ReengageHost::ApplyPlan(const std::optional<urnet::LocalNotificationPlan>& plan) {"),
      "Schedule(plan);");
  InOrder(FunctionBody(host, "void ReengageHost::OnTimer() {"),
          {"return pending.kind == urnet::LocalNotificationKindTrialReminder &&",
           "pending_.erase(std::remove_if(pending_.begin(), pending_.end(), trialDue), pending_.end());",
           "if (on_trial_reminder_due) on_trial_reminder_due();",
           "return pending.kind == urnet::LocalNotificationKindReengageReminder &&",
           "if (reminderDue(pending)) dueDays.push_back(pending.day);", "if (connected_) {",
           "pending_.erase(std::remove_if(pending_.begin(), pending_.end(), reminderDue), pending_.end());",
           "TakeDue(dueDays);"});
  Has(FunctionBody(host, "void ReengageHost::SignedOut() {"), "pending_.clear();");
}

// The reminder posts under its sdk id (a cancel withdraws it by that id), and
// its click opens Account through app.trial-reminder, registered in main.cpp.
UR_TEST(trialReminderPostsUnderTheSdksId) {
  const std::string window = ReadCode("MainWindow.cpp");
  InOrder(FunctionBody(window, "bool MainWindow::PostTrialReminder(const trial_reminder::Pending& pending) {"),
          {"auto app = NotifyingApp();", "if (!app) return false;",
           "Gio::Notification::create(pending.title);", "notification->set_body(pending.body);",
           "notification->set_default_action(std::string(\"app.\") + kTrialReminderAction);",
           "app->send_notification(pending.id, notification);"});
  InOrder(FunctionBody(window, "void MainWindow::OpenTrialReminder() {"),
          {"present();", "if (!host_.IsLoggedIn() || !shell_) return;", "shell_->Navigate(\"account\");"});
  Has(ReadCode("MainWindow.hpp"), "static constexpr const char* kTrialReminderAction = \"trial-reminder\";");
  InOrder(ReadCode("main.cpp"), {"app->add_action(urnw::MainWindow::kTrialReminderAction, [&] {",
                                 "if (window) window->OpenTrialReminder();"});
}
