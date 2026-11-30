// The trial reminder (TrialReminder.hpp; owner 2026-11-30, "Emails + in-app
// status + reminder"). The sdk plans it; the app applies each plan to what it
// keeps in app_prefs.json and, with no scheduled notification on Linux, shows
// a kept reminder from its own timer once its time has come, while the plan
// still names it, and once. The plan is none while the trial is not known (a
// launch reads the balance before the details), so a plan applies whenever it
// comes; a due reminder shows only once the trial is known, since none says
// nothing about it before. The window, Settings and main.cpp need GTK and the
// SDK, so their wiring is read as source.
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

constexpr int64_t kMinute = 60 * 1000;
constexpr int64_t kDay = 24 * 60 * kMinute;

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

// What is kept with reminder `id` scheduled, showing at `fireTimeMillis`.
tr::Kept KeptWith(const std::string& id, int64_t fireTimeMillis, bool shown = false) {
  tr::Kept kept;
  kept.scheduledId = id;
  kept.pending = tr::Pending{id, fireTimeMillis, "Title " + id, "Body " + id, shown};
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
         a->body == b->body && a->shown == b->shown;
}

}  // namespace

// The switch is on by default, its default in code; the timer looks again at
// least every 15 minutes.
UR_TEST(trialReminderDefaults) {
  UR_EXPECT_TRUE(tr::kEnabledByDefault);
  UR_EXPECT_TRUE(std::string(tr::kEnabledPrefKey) == "trial_reminder");
  UR_EXPECT_EQ(15 * kMinute, tr::DefaultSettings().maxWaitMillis);
  UR_EXPECT_TRUE(std::string(tr::kActionNone) == "none" &&
                 std::string(tr::kActionSchedule) == "schedule" &&
                 std::string(tr::kActionCancel) == "cancel");
}

// A schedule keeps its reminder, not shown yet, and the id for the next plan;
// it withdraws the reminder it replaces, shown or not.
UR_TEST(trialReminderScheduleKeepsTheReminder) {
  const tr::Step first =
      tr::Apply(tr::Kept{}, PlanOf(tr::kActionSchedule, "", "trial-a", 5 * kDay), "Title", "Body");
  UR_EXPECT_TRUE(first.withdrawId.empty());
  UR_EXPECT_TRUE(first.kept.scheduledId == "trial-a");
  UR_EXPECT_TRUE(SamePending(first.kept.pending, tr::Pending{"trial-a", 5 * kDay, "Title", "Body", false}));

  const tr::Step next = tr::Apply(KeptWith("trial-a", 5 * kDay, /*shown=*/true),
                                  PlanOf(tr::kActionSchedule, "trial-a", "trial-b", 9 * kDay),
                                  "Title b", "Body b");
  UR_EXPECT_TRUE(next.withdrawId == "trial-a");
  UR_EXPECT_TRUE(next.kept.scheduledId == "trial-b");
  UR_EXPECT_TRUE(SamePending(next.kept.pending, tr::Pending{"trial-b", 9 * kDay, "Title b", "Body b", false}));
}

// A cancel withdraws its reminder and keeps none; none changes nothing; a
// schedule without a reminder changes nothing either.
UR_TEST(trialReminderCancelAndNone) {
  const tr::Kept kept = KeptWith("trial-a", 5 * kDay);
  const tr::Step cancel = tr::Apply(kept, PlanOf(tr::kActionCancel, "trial-a"), "", "");
  UR_EXPECT_TRUE(cancel.withdrawId == "trial-a");
  UR_EXPECT_TRUE(cancel.kept.scheduledId.empty() && !cancel.kept.pending);

  const tr::Step none = tr::Apply(kept, PlanOf(tr::kActionNone, ""), "", "");
  UR_EXPECT_TRUE(none.withdrawId.empty());
  UR_EXPECT_TRUE(none.kept.scheduledId == "trial-a" && SamePending(none.kept.pending, kept.pending));

  const tr::Step empty = tr::Apply(kept, PlanOf(tr::kActionSchedule, "trial-a"), "", "");
  UR_EXPECT_TRUE(empty.withdrawId.empty());
  UR_EXPECT_TRUE(empty.kept.scheduledId == "trial-a" && SamePending(empty.kept.pending, kept.pending));
}

// A kept reminder shows once its time has come, while the trial is known and
// the plan still names it (none for its id), once: not before its time, not
// before the trial is known (none says nothing then), not under another plan,
// not shown again, and not when it is not the one scheduled.
UR_TEST(trialReminderShowsOnceWhenDueAndStillPlanned) {
  const tr::Kept kept = KeptWith("trial-a", 5 * kDay);
  UR_EXPECT_FALSE(tr::ShowsNow(kept, tr::kActionNone, true, 5 * kDay - 1));
  UR_EXPECT_TRUE(tr::ShowsNow(kept, tr::kActionNone, true, 5 * kDay));
  UR_EXPECT_TRUE(tr::ShowsNow(kept, tr::kActionNone, true, 6 * kDay));
  UR_EXPECT_FALSE(tr::ShowsNow(kept, tr::kActionNone, /*trialKnown=*/false, 6 * kDay));
  UR_EXPECT_FALSE(tr::ShowsNow(kept, tr::kActionCancel, true, 6 * kDay));
  UR_EXPECT_FALSE(tr::ShowsNow(kept, tr::kActionSchedule, true, 6 * kDay));
  UR_EXPECT_FALSE(
      tr::ShowsNow(KeptWith("trial-a", 5 * kDay, /*shown=*/true), tr::kActionNone, true, 6 * kDay));
  tr::Kept other = kept;
  other.scheduledId = "trial-b";
  UR_EXPECT_FALSE(tr::ShowsNow(other, tr::kActionNone, true, 6 * kDay));
  UR_EXPECT_FALSE(tr::ShowsNow(tr::Kept{}, tr::kActionNone, true, 6 * kDay));
}

// At a start, a reminder whose time passed while the app was not running: the
// new tracker does not know the trial yet and plans none, which keeps the
// reminder but does not show it; it is due, so the window asks for a balance.
// Once the tracker knows the trial its plan is none for the id, and the
// reminder shows at once; had the trial ended meanwhile, the known state
// cancels it and nothing shows.
UR_TEST(trialReminderCatchesUpAtStart) {
  const tr::Kept kept = KeptWith("trial-a", 5 * kDay);
  const int64_t now = 6 * kDay;
  const tr::Step unknown = tr::Apply(kept, PlanOf(tr::kActionNone, ""), "", "");
  UR_EXPECT_TRUE(unknown.withdrawId.empty() && SamePending(unknown.kept.pending, kept.pending));
  UR_EXPECT_FALSE(tr::ShowsNow(kept, tr::kActionNone, /*trialKnown=*/false, now));
  UR_EXPECT_TRUE(tr::Due(kept, now));
  UR_EXPECT_FALSE(tr::WaitMillis(kept, now, tr::DefaultSettings()).has_value());
  UR_EXPECT_TRUE(tr::ShowsNow(kept, tr::kActionNone, /*trialKnown=*/true, now));
  const tr::Step gone = tr::Apply(kept, PlanOf(tr::kActionCancel, "trial-a"), "", "");
  UR_EXPECT_TRUE(gone.withdrawId == "trial-a");
  UR_EXPECT_FALSE(tr::Due(gone.kept, now));
}

// The timer waits until the kept reminder's time, at most 15 minutes, so a
// machine that slept is read again soon; nothing to wait for without one, or
// once it showed or is due.
UR_TEST(trialReminderWaitsAtMostFifteenMinutes) {
  const tr::Settings settings = tr::DefaultSettings();
  const int64_t now = 1000;
  UR_EXPECT_TRUE(tr::WaitMillis(KeptWith("trial-a", now + 2 * kDay), now, settings) ==
                 std::optional<int64_t>(15 * kMinute));
  UR_EXPECT_TRUE(tr::WaitMillis(KeptWith("trial-a", now + 5 * kMinute), now, settings) ==
                 std::optional<int64_t>(5 * kMinute));
  UR_EXPECT_FALSE(tr::WaitMillis(KeptWith("trial-a", now), now, settings).has_value());
  UR_EXPECT_FALSE(
      tr::WaitMillis(KeptWith("trial-a", now + kDay, /*shown=*/true), now, settings).has_value());
  UR_EXPECT_FALSE(tr::WaitMillis(tr::Kept{}, now, settings).has_value());
  tr::Settings whole = settings;
  whole.maxWaitMillis = 0;
  UR_EXPECT_TRUE(tr::WaitMillis(KeptWith("trial-a", now + 2 * kDay), now, whole) ==
                 std::optional<int64_t>(2 * kDay));
}

// What is kept survives a restart through the prefs object: the id scheduled
// last and the reminder with its words and whether it showed. A reminder of
// the wrong shape reads as none, and none is written as null.
UR_TEST(trialReminderKeptAcrossRuns) {
  const tr::Kept kept = KeptWith("trial-a", 5 * kDay, /*shown=*/true);
  const nlohmann::json prefs = tr::PrefsOf(kept);
  UR_EXPECT_TRUE(prefs[tr::kScheduledIdPrefKey] == "trial-a");
  const tr::Kept read = tr::KeptFrom(nlohmann::json::parse(prefs.dump()));
  UR_EXPECT_TRUE(read.scheduledId == "trial-a" && SamePending(read.pending, kept.pending));

  const nlohmann::json none = tr::PrefsOf(tr::Kept{});
  UR_EXPECT_TRUE(none[tr::kPendingPrefKey].is_null());
  UR_EXPECT_TRUE(none[tr::kScheduledIdPrefKey] == "");
  UR_EXPECT_FALSE(tr::KeptFrom(none).pending.has_value());

  nlohmann::json missing = prefs;
  missing[tr::kPendingPrefKey].erase("shown");
  UR_EXPECT_FALSE(tr::KeptFrom(missing).pending.has_value());
  UR_EXPECT_TRUE(tr::KeptFrom(missing).scheduledId == "trial-a");
  nlohmann::json wrong = prefs;
  wrong[tr::kPendingPrefKey]["fire_time_millis"] = "soon";
  UR_EXPECT_FALSE(tr::KeptFrom(wrong).pending.has_value());
  UR_EXPECT_FALSE(tr::KeptFrom(nlohmann::json::array()).pending.has_value());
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

// The plan is applied on every state change of the tracker, at a sign-in,
// from the timer and from the switch; a sign-out drops the departed network's
// reminder, and the window's end stops the timer.
UR_TEST(trialReminderAppliedOnEveryChange) {
  const std::string window = ReadCode("MainWindow.cpp");
  Has(window, "balance_.SetSubscriptionStateHandler([this] { ApplyTrialReminder(); });");
  const std::string auth = FunctionBody(window, "void MainWindow::ApplyAuthState(bool loggedIn) {");
  InOrder(auth, {"balance_.Start();", "ApplyTrialReminder();", "} else {", "balance_.Stop();",
                 "DropTrialReminder();"});
  InOrder(FunctionBody(window, "void MainWindow::DropTrialReminder() {"),
          {"trialReminderTimer_.disconnect();", "trial_reminder::KeptFrom(prefs::ReadAll())",
           "app->withdraw_notification(kept.scheduledId);",
           "prefs::SetAll(trial_reminder::PrefsOf(trial_reminder::Kept{}));"});
  Has(FunctionBody(window, "MainWindow::~MainWindow() {"), "trialReminderTimer_.disconnect();");
}

// What a reconcile does, in order: the plan for the switch and the id kept,
// applied when it is not none, with the words by the sdk's keys; else a due
// reminder the plan still names, the trial known, shows once; else a due one
// whose trial is not known asks for a balance read; then the timer waits for
// the next look. Nothing here disconnects or asks for a permission.
UR_TEST(trialReminderReconcile) {
  const std::string window = ReadCode("MainWindow.cpp");
  const std::string apply = FunctionBody(window, "void MainWindow::ApplyTrialReminder() {");
  InOrder(apply,
          {"trialReminderTimer_.disconnect();", "if (!host_.IsLoggedIn()) return;",
           "prefs::Get<bool>(trial_reminder::kEnabledPrefKey, trial_reminder::kEnabledByDefault)",
           "trial_reminder::KeptFrom(prefs::ReadAll())",
           "balance_.ReminderPlan(enabled, kept.scheduledId)", "if (!plan) return;",
           "const bool trialKnown = balance_.TrialKnown();",
           "if (plan->Action != trial_reminder::kActionNone) {", "step.reminderId = reminder.Id;",
           "step.fireTimeMillis = reminder.FireTimeMillis;",
           "subscription_state::kReminderTitle;",
           "subscription_state::ReminderBodyCopyFor(reminder.BodyKey);",
           "Format(T_(titleCopy.key, titleCopy.english), LocalDate(trial.EndTimeMillis / 1000));",
           "Format(T_(bodyCopy.key, bodyCopy.english),",
           "subscription_state::PriceText(trial.HasPrice, trial.PriceAmountMicros,",
           "trial_reminder::Apply(kept, step, title, body);",
           "app->withdraw_notification(applied.withdrawId);",
           "prefs::SetAll(trial_reminder::PrefsOf(kept));",
           "} else if (trial_reminder::ShowsNow(kept, plan->Action, trialKnown, nowMillis)) {",
           "if (PostTrialReminder(*kept.pending)) {", "kept.pending->shown = true;",
           "prefs::SetAll(trial_reminder::PrefsOf(kept));",
           "} else if (trial_reminder::Due(kept, nowMillis) && !trialKnown) {",
           "balance_.FetchNow();",
           "trial_reminder::WaitMillis(kept, nowMillis, trialReminderSettings_)",
           "trialReminderTimer_ = Glib::signal_timeout().connect_seconds(",
           "ApplyTrialReminder();"});
  UR_EXPECT_FALSE(Contains(apply, "Disconnect") || Contains(apply, "StopTunnel"));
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
