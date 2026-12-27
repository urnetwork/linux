// In-app re-engagement on Linux (sdk reengage_in_app.go; the owner's go of
// 2026-11-30): the local reminder after 14 and 30 days without a connection,
// the welcome-back sheet on the first start after 30 quiet days, and the
// one-time offer to connect automatically after a successful connection.
// Every rule is the sdk's (urnet::ReengageInApp, one per network
// space, SdkHost::Reengage): this host schedules, posts and shows what it
// decides, and tells it what happened. Nothing here turns anything on without
// the user's tap, and nothing here disconnects.
//
// The reminder. No Linux notification server holds a notification for later,
// so the pending set the sdk plans (LocalNotificationPlan: cancel its keys,
// keep its notifications) is kept here, and a main-loop timer runs to the
// earliest one while the app runs, in the tray once it launches at sign-in.
// When one comes due the sdk is asked again (takeDueReminder re-checks every
// rule and names the change it knows by then) and what it hands out is posted
// through GApplication under the reminder's key, its words chosen by the
// change it names. glib's timeouts run on the monotonic clock, which stops
// while the machine sleeps, so no wait is longer than Settings::recheckMillis
// and the wall clock decides what is due. An autostart launch (a login, once
// Launch URnetwork on system startup is on) asks for a reminder that came due
// while the app was not running, the later day first. A reminder fires only
// while the app runs: one that comes due with the app not running waits for
// the next autostart launch, and a start by hand posts none (its window shows
// the welcome-back sheet after 30 days instead). Clicking the notification
// (app.reengage-reminder, registered in main.cpp) shows the window on Connect
// and tells the sdk which reminder it was. Linux asks no permission to
// notify, so the sdk is always told the app may.
//
// The same timer is the app's one scheduler of local notifications: it keeps
// the trial reminder too (TrialReminder.hpp), the sdk's other family, under
// its own key (ApplyPlan). A connection reminders' plan never cancels it, it
// is never asked of the re-engagement rules, its time hands it back to the
// window (on_trial_reminder_due), connected or not, and a sign-out drops both
// families.
//
// Connected. The window's reading, as the tray shows it (health::Proven of
// the tray's reading, so a session started while the window was hidden
// counts). The sdk records a connection, and plans the reminders from it,
// when the tunnel connects, when the app starts or the window comes to the
// front while connected, when a reminder would come due while connected, when
// the connection ends, and when the app ends connected. With no connection,
// the plan is asked for at each sign-in (a launch signed in, a sign-in,
// another network space) and after the Settings switch changes. A sign-out
// cancels what is pending and takes down a posted reminder: the sdk's state
// goes with the space's settings (LocalState.logout, later, on the command
// queue), and nothing is planned until the next sign-in.
//
// The welcome back. Asked once per run, when the window first shows signed in
// with no session up or being made, a beat after it shows (the sdk answers
// for 30 quiet days, at most once in 90).
//
// The offer. Linux connects automatically with two Settings switches on:
// Launch URnetwork on system startup, so a sign-in starts the app, and
// Connect automatically when the app starts, so that start connects. At a
// connection while the window shows, or when the window comes to the front
// connected, the sdk says whether to offer them (its kind is
// launch_at_startup): only where launch at startup can be set (the daemon
// package's template is there, so not in the Flatpak, where no sign-in launch
// exists to offer), while they are not both on, once per device. Turn on
// switches both on through Settings; Not now and a close leave them as they
// are.
//
// The product-updates prompt (the sdk's ProductUpdatesPrompt*), once per
// device after the first good week, for a network with no email login and no
// address on file. It only points to Settings' product-updates row, which has
// the email field; it collects nothing. It is asked after the same beat as
// the welcome back, at a start and at each later showing of the window, over
// Connect, while no other sheet shows, and never in a run that showed the
// welcome back. The sdk says whether it may be due from this device alone;
// only then are the preferences read, as Settings reads them (a failed read
// asks again at a later showing), and the sdk decides from them. Open Settings
// opens the row through the window; Not now, Escape and the close dismiss it.
// One sheet at a time: the welcome back, the offer and the prompt never open
// over each other or over the window's own sheets.
//
// Main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include <urnetwork_sdk.hpp>

#include "SdkHost.hpp"
#include "WelcomeBackSheet.hpp"

namespace urnw {

namespace reengage {

// The host's tunables (connect/CODESTYLE.md "Tunables live in settings").
struct Settings {
  // The longest single wait of the reminder timer, in ms: the timer's clock
  // stops while the machine sleeps, so a reminder due during a sleep is posted
  // at most this long after the resume. 15 minutes costs four wakeups an hour.
  // Non-positive waits the whole way to the reminder.
  int64_t recheckMillis = 0;
  // How long after the window shows signed in the welcome-back sheet, or else
  // the product-updates prompt, is asked for, in ms, so the window lays out
  // first, as the onboarding's opening waits
  // (MainWindow::OpenOnboardingIfPending). Non-positive asks at once.
  int welcomeBackDelayMillis = 0;
};

inline Settings DefaultSettings() {
  Settings settings;
  settings.recheckMillis = 15 * 60 * 1000;
  settings.welcomeBackDelayMillis = 600;
  return settings;
}

}  // namespace reengage

class ReengageHost {
 public:
  // The reminder notification's default action, registered on the
  // application (main.cpp), and its target's type: the reminder's day and the
  // change it named ("" for the neutral line).
  static constexpr const char* kReminderAction = "reengage-reminder";
  static constexpr const char* kReminderTargetType = "(xs)";

  ReengageHost(Gtk::Window& window, SdkHost& host,
               reengage::Settings settings = reengage::DefaultSettings());
  ~ReengageHost();
  ReengageHost(const ReengageHost&) = delete;
  ReengageHost& operator=(const ReengageHost&) = delete;

  // ---- what the window tells it ---------------------------------------------
  // Signed in: a launch signed in, a sign-in, another network space.
  void SignedIn();
  // Signed out (before the connect reading it brings).
  void SignedOut();
  // Every connect reading, signed out included: `connected` as the tray shows
  // it; `sessionActive` while a session is up, being made or being torn down.
  void ObserveSession(bool connected, bool sessionActive);
  // The window shows, or hides.
  void SetPresenting(bool presenting);
  // An autostart launch: a reminder that came due while the app was not
  // running is posted now.
  void AutostartLaunched();
  // The reminder's notification was clicked, with its target.
  void ReminderOpened(const Glib::VariantBase& target);
  // Settings' Connection reminders switch changed (the sdk has it already).
  void RemindersChanged(bool enabled);
  // The other family's plan (the trial reminder's, the sdk's
  // TrialReminderNotificationPlan): its keys cancelled, its notifications kept
  // pending beside the connection reminders, theirs untouched. No plan changes
  // nothing.
  void ApplyPlan(const std::optional<urnet::LocalNotificationPlan>& plan);
  // The app begins to end: a connection still up is recorded, and nothing is
  // posted from here on.
  void Ending();
  // The welcome back, the offer or the product-updates prompt is up.
  bool SheetOpen() const {
    return autoConnectOffer_ || productUpdatesPrompt_ || (welcomeBack_ && welcomeBack_->IsOpen());
  }

  // ---- what it asks of the window -------------------------------------------
  // The welcome-back sheet's Connect: the app's own one-tap connect.
  std::function<void()> on_connect;
  // Something else on the sheet: the feedback form.
  std::function<void()> on_open_feedback;
  // The offer's two switches (Settings): whether this install can offer them
  // (launch at startup can be set), whether both are on, and the Turn on that
  // switches both on.
  std::function<bool()> auto_connect_available;
  std::function<bool()> auto_connect_on;
  std::function<void()> on_turn_on_auto_connect;
  // The trial reminder's time came (the other family): the window shows it
  // while the sdk's plan still names it.
  std::function<void()> on_trial_reminder_due;
  // Another of the window's sheets is up (the onboarding, a page's sheet):
  // neither the welcome back, the offer nor the product-updates prompt opens
  // over it. The welcome back and the prompt are asked at the window's next
  // showing, the offer at the next connection.
  std::function<bool()> sheet_showing;
  // The window's main screen (Connect) shows: the only place the
  // product-updates prompt opens.
  std::function<bool()> main_screen_showing;
  // The product-updates prompt's Open Settings: the window opens Settings at
  // the product-updates row, for a visit in which a tick turned on records
  // the prompt (SettingsPage::ShowProductUpdatesFromPrompt).
  std::function<void()> on_open_product_updates;

 private:
  // A notification kept pending: the sdk's key, its kind (a connection
  // reminder, or the trial reminder), a connection reminder's day, and when it
  // is due (unix ms).
  struct Pending {
    std::string key;
    std::string kind;
    int64_t day = 0;
    int64_t fireAtMillis = 0;
  };

  // A connection now: recorded, and the reminders planned from it.
  void RecordConnected();
  // The reminders to keep pending with no connection now.
  void PlanReminders();
  // Cancels the plan's keys and keeps its notifications, of either family
  // (none while signed out or ending), then waits for the earliest.
  void Schedule(const std::optional<urnet::LocalNotificationPlan>& plan);
  // The timer to the earliest pending reminder, at most recheckMillis away.
  void ArmTimer();
  // The timer: the trial reminder due by the wall clock handed to the window,
  // and the connection reminders due asked of the sdk.
  void OnTimer();
  // The sdk's reminder for each day in `days` in turn until one is handed
  // out, which is posted.
  void TakeDue(const std::vector<int64_t>& days);
  // Posts what the sdk handed out under its key, a later post replacing it.
  void Post(const urnet::LocalNotification& reminder);
  // Takes down every posted reminder.
  void WithdrawPosted();
  // The beat after the window shows signed in, in front of the user: the
  // welcome back (once per run), then the product-updates prompt.
  void MaybeWelcomeBack();
  // Asks the sdk and opens the sheet when it says so.
  void ShowWelcomeBack();
  // The prompt, when it may show now and the sdk says it may be due: the
  // network's preferences are read for the sdk's decision.
  void MaybeProductUpdatesPrompt();
  // Signed in, in front of the user over Connect, with no sheet up, in a run
  // that did not show the welcome back.
  bool ProductUpdatesPromptMayShow() const;
  // The read is in: the sdk decides from it, and the prompt opens when it
  // says so.
  void ShowProductUpdatesPrompt(const urnet::AccountPreferencesGetResult& preferences);
  // Takes the prompt down with neither answer reported (a sign-out, the end).
  void CloseProductUpdatesPrompt();
  // The prompt's answer: Open Settings, or Not now (its close and Escape too).
  void OnProductUpdatesPromptResponse(const std::string& response);
  // At a connection: the offer, when the sdk says so.
  void MaybeOfferAutoConnect();
  // Takes the offer down with neither answer reported (a sign-out, the end).
  void CloseAutoConnectOffer();
  // The offer's answer: Turn on, or Not now (its close and Escape too).
  void OnAutoConnectResponse(const std::string& response);

  Gtk::Window& window_;
  SdkHost& host_;
  const reengage::Settings settings_;

  bool signedIn_ = false;
  bool connected_ = false;
  bool sessionActive_ = false;
  bool presenting_ = false;
  bool ending_ = false;
  // The welcome back was asked about in this run (once per run).
  bool welcomeBackAsked_ = false;
  // ...and showed: no product-updates prompt in this run then.
  bool welcomeBackShown_ = false;
  // The preferences read for the prompt is in flight (one at a time).
  bool productUpdatesReading_ = false;
  // Bumped by a sign-in, a sign-out, the end and the teardown: a read in
  // flight across one is dropped, and a later showing asks again.
  std::shared_ptr<uint64_t> readEpoch_ = std::make_shared<uint64_t>(0);

  std::vector<Pending> pending_;
  sigc::connection timer_;
  sigc::connection welcomeBackDelay_;
  std::unique_ptr<WelcomeBackSheet> welcomeBack_;
  GtkWidget* autoConnectOffer_ = nullptr;  // the offer's AdwMessageDialog while it is up
  GtkWidget* productUpdatesPrompt_ = nullptr;  // the prompt's AdwMessageDialog while it is up
};

}  // namespace urnw
