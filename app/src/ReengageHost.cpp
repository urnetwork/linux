// SPDX-License-Identifier: MPL-2.0
#include "ReengageHost.hpp"

#include <adwaita.h>
#include <glib.h>

#include <algorithm>
#include <ctime>
#include <exception>
#include <utility>

#include "ClientEvents.hpp"
#include "I18n.hpp"
#include "Ui.hpp"  // PostToMain

namespace urnw {
namespace {

// Linux asks no permission to notify (the sdk's notificationsPermitted).
constexpr bool kNotificationsPermitted = true;

// The wall clock in unix ms: the sdk's plan is on it.
int64_t WallClockMillis() { return g_get_real_time() / 1000; }

// This machine's offset from UTC now, in seconds: the sdk moves a reminder
// into the local daytime.
int64_t UtcOffsetSeconds() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
  if (localtime_r(&now, &local) == nullptr) return 0;
  return static_cast<int64_t>(local.tm_gmtoff);
}

// The reminder's words, by the change it names (urnet::ReengageHighlight*);
// the neutral line for none, and for one this app has no words for.
std::string ReminderBody(const std::string& highlight) {
  if (highlight == urnet::ReengageHighlightConnectionFixes) {
    // the platform's product name, never translated
    return Format(T_("reengage_reminder_connection_fixes",
                     "Connections on {} got more reliable since you last connected."),
                  "Linux");
  }
  if (highlight == urnet::ReengageHighlightConnectionRegion) {
    return T_("reengage_reminder_connection_region",
              "Trouble connecting before? Try the new Connection region setting in Custom DNS.");
  }
  if (highlight == urnet::ReengageHighlightPostQuantum) {
    return T_("reengage_reminder_post_quantum",
              "Post Quantum Encryption is on by default. Find it under Advanced in the connection "
              "options on the Connect screen.");
  }
  return T_("reengage_reminder_neutral",
            "URnetwork is ready when you need it. One tap connects you.");
}

// Every reminder's key (the notification ids), as the sdk lists them.
std::vector<std::string> ReminderKeys() {
  try {
    if (std::optional<urnet::StringList> keys = urnet::reengageReminderKeys()) {
      return std::move(*keys);
    }
  } catch (const std::exception& e) {
    g_warning("reengage: the reminder keys could not be read: %s", e.what());
  }
  return {};
}

// The reminder days, the later first, from the sdk's keys (its reminder kind,
// a dot and the day, "reengage.reminder.14"), so this app keeps no copy of
// the sdk's days.
std::vector<int64_t> ReminderDaysLaterFirst() {
  std::vector<int64_t> days;
  const std::string prefix = std::string(urnet::LocalNotificationKindReengageReminder) + ".";
  for (const std::string& key : ReminderKeys()) {
    if (key.size() <= prefix.size() || key.compare(0, prefix.size(), prefix) != 0) continue;
    const std::string digits = key.substr(prefix.size());
    gchar* end = nullptr;
    const gint64 day = g_ascii_strtoll(digits.c_str(), &end, 10);
    if (end == digits.c_str() || *end != '\0' || day <= 0) continue;
    days.push_back(day);
  }
  std::sort(days.begin(), days.end(), std::greater<int64_t>());
  return days;
}

}  // namespace

ReengageHost::ReengageHost(Gtk::Window& window, SdkHost& host, reengage::Settings settings)
    : window_(window), host_(host), settings_(std::move(settings)) {}

ReengageHost::~ReengageHost() {
  timer_.disconnect();
  welcomeBackDelay_.disconnect();
  ++*readEpoch_;  // a read in flight finds this host gone
  // the app's end reports neither answer
  if (welcomeBack_) welcomeBack_->CloseQuietly();
  CloseAutoConnectOffer();
  CloseProductUpdatesPrompt();
}

// ---- what the window tells it ----------------------------------------------

void ReengageHost::SignedIn() {
  signedIn_ = true;
  // a read made for another account or space is not this one's
  ++*readEpoch_;
  productUpdatesReading_ = false;
  const std::shared_ptr<urnet::ReengageInApp> reengage = host_.Reengage();
  if (!reengage) return;
  // the region the changes for one country read: this machine's locale,
  // again after each sign-in, since a sign-out clears it with the rest
  reengage->setDeviceRegion(DeviceRegion());
  // connected at a start or a sign-in: a connection now; else the plan as
  // the last connection left it
  if (connected_) {
    RecordConnected();
  } else {
    PlanReminders();
  }
  MaybeWelcomeBack();
}

void ReengageHost::SignedOut() {
  signedIn_ = false;
  // what is pending, of both families, belongs to the account leaving; its
  // state goes with the space's settings, so nothing is planned again until a
  // sign-in
  pending_.clear();
  timer_.disconnect();
  WithdrawPosted();
  welcomeBackDelay_.disconnect();
  ++*readEpoch_;
  productUpdatesReading_ = false;
  if (welcomeBack_) welcomeBack_->CloseQuietly();
  CloseAutoConnectOffer();
  CloseProductUpdatesPrompt();
}

void ReengageHost::ObserveSession(bool connected, bool sessionActive) {
  const bool wasConnected = connected_;
  const bool wasSessionActive = sessionActive_;
  connected_ = connected;
  sessionActive_ = sessionActive;
  if (!signedIn_ || ending_) return;
  if (connected != wasConnected) {
    // the tunnel connected, or the connection ended: either way the device
    // was connected now
    RecordConnected();
    if (connected) {
      // a reminder still up has nothing left to say
      WithdrawPosted();
      MaybeOfferAutoConnect();
    }
    return;
  }
  // a session that ended without connecting: what came due meanwhile is
  // asked for now (OnTimer leaves it pending while a session is up)
  if (wasSessionActive && !sessionActive) OnTimer();
}

void ReengageHost::SetPresenting(bool presenting) {
  if (presenting == presenting_) return;
  presenting_ = presenting;
  if (!presenting) {
    // a welcome back still waiting on its beat is asked at the next showing
    welcomeBackDelay_.disconnect();
    return;
  }
  // the window in front while connected: a connection now, and the offer a
  // connection made with the window hidden could not show
  if (signedIn_ && connected_ && !ending_) {
    RecordConnected();
    MaybeOfferAutoConnect();
  }
  MaybeWelcomeBack();
}

void ReengageHost::AutostartLaunched() {
  // a login started the app: a reminder that came due while it was not
  // running, unless a session is up or on its way (connect on launch)
  if (!signedIn_ || ending_ || connected_ || sessionActive_) return;
  TakeDue(ReminderDaysLaterFirst());
}

void ReengageHost::ReminderOpened(const Glib::VariantBase& target) {
  GVariant* value = const_cast<GVariant*>(target.gobj());
  if (!value || !g_variant_is_of_type(value, G_VARIANT_TYPE(kReminderTargetType))) return;
  gint64 day = 0;
  const gchar* highlight = nullptr;
  g_variant_get(value, "(x&s)", &day, &highlight);
  g_message("reengage: the day %lld reminder was opened", static_cast<long long>(day));
  // a click on a reminder of the account that left records nothing
  if (!signedIn_) return;
  if (const auto reengage = host_.Reengage()) {
    reengage->recordReminderOpened(day, highlight ? highlight : "");
  }
}

void ReengageHost::RemindersChanged(bool enabled) {
  // off: a reminder up now goes too
  if (!enabled) WithdrawPosted();
  if (signedIn_ && !ending_) PlanReminders();
}

void ReengageHost::ApplyPlan(const std::optional<urnet::LocalNotificationPlan>& plan) {
  Schedule(plan);
}

void ReengageHost::Ending() {
  if (ending_) return;
  // the connection ends with the app
  if (signedIn_ && connected_) RecordConnected();
  ending_ = true;
  pending_.clear();
  timer_.disconnect();
  welcomeBackDelay_.disconnect();
  ++*readEpoch_;
  productUpdatesReading_ = false;
}

// ---- the reminder ------------------------------------------------------------

void ReengageHost::RecordConnected() {
  const std::shared_ptr<urnet::ReengageInApp> reengage = host_.Reengage();
  if (!reengage) return;
  std::optional<urnet::LocalNotificationPlan> plan;
  try {
    plan = reengage->recordConnected(kNotificationsPermitted, UtcOffsetSeconds());
  } catch (const std::exception& e) {
    g_warning("reengage: the connection could not be recorded: %s", e.what());
    return;
  }
  Schedule(plan);
}

void ReengageHost::PlanReminders() {
  const std::shared_ptr<urnet::ReengageInApp> reengage = host_.Reengage();
  if (!reengage) return;
  std::optional<urnet::LocalNotificationPlan> plan;
  try {
    plan = reengage->getReminderPlan(kNotificationsPermitted, UtcOffsetSeconds());
  } catch (const std::exception& e) {
    g_warning("reengage: the reminder plan could not be read: %s", e.what());
    return;
  }
  Schedule(plan);
}

void ReengageHost::Schedule(const std::optional<urnet::LocalNotificationPlan>& plan) {
  if (!plan) return;
  const auto forget = [this](const std::string& key) {
    pending_.erase(std::remove_if(pending_.begin(), pending_.end(),
                                  [&key](const Pending& pending) { return pending.key == key; }),
                   pending_.end());
  };
  // every key of the plan is cancelled...
  if (plan->keys) {
    for (const std::string& key : *plan->keys) forget(key);
  }
  // ...and each of its notifications kept under its key: a connection
  // reminder, or the trial reminder (the other family)
  if (signedIn_ && !ending_ && plan->notifications) {
    for (const urnet::LocalNotification& notification : *plan->notifications) {
      if (notification.kind != urnet::LocalNotificationKindReengageReminder &&
          notification.kind != urnet::LocalNotificationKindTrialReminder) {
        continue;
      }
      forget(notification.key);
      Pending pending;
      pending.key = notification.key;
      pending.kind = notification.kind;
      pending.day = notification.day;
      pending.fireAtMillis = notification.fire_at_unix_millis;
      pending_.push_back(std::move(pending));
    }
  }
  ArmTimer();
}

void ReengageHost::ArmTimer() {
  timer_.disconnect();
  if (pending_.empty() || !signedIn_ || ending_) return;
  int64_t fireAtMillis = pending_.front().fireAtMillis;
  for (const Pending& pending : pending_) {
    fireAtMillis = std::min(fireAtMillis, pending.fireAtMillis);
  }
  int64_t waitMillis = std::max<int64_t>(0, fireAtMillis - WallClockMillis());
  if (0 < settings_.recheckMillis) waitMillis = std::min(waitMillis, settings_.recheckMillis);
  // whole seconds, rounded up (glib groups second timers to save wakeups); a
  // timer early by the grouping finds nothing due and waits again
  const int64_t seconds = std::max<int64_t>(1, (waitMillis + 999) / 1000);
  timer_ = Glib::signal_timeout().connect_seconds(
      [this]() -> bool {
        timer_ = sigc::connection();
        OnTimer();
        return false;
      },
      static_cast<unsigned int>(std::min<int64_t>(seconds, G_MAXUINT)));
}

void ReengageHost::OnTimer() {
  if (!signedIn_ || ending_) return;
  const int64_t nowMillis = WallClockMillis();
  // the trial reminder's time: the window shows it, connected or not
  const auto trialDue = [nowMillis](const Pending& pending) {
    return pending.kind == urnet::LocalNotificationKindTrialReminder &&
           pending.fireAtMillis <= nowMillis;
  };
  if (std::any_of(pending_.begin(), pending_.end(), trialDue)) {
    pending_.erase(std::remove_if(pending_.begin(), pending_.end(), trialDue), pending_.end());
    if (on_trial_reminder_due) on_trial_reminder_due();
  }
  // the connection reminders due
  const auto reminderDue = [nowMillis](const Pending& pending) {
    return pending.kind == urnet::LocalNotificationKindReengageReminder &&
           pending.fireAtMillis <= nowMillis;
  };
  std::vector<int64_t> dueDays;
  for (const Pending& pending : pending_) {
    if (reminderDue(pending)) dueDays.push_back(pending.day);
  }
  if (dueDays.empty()) {
    ArmTimer();
    return;
  }
  if (connected_) {
    // connected right now: no quiet stretch has come due, and the reminders
    // move with this connection
    RecordConnected();
    return;
  }
  // a session being made or taken down: what is due waits for it to end
  // (ObserveSession), with no timer meanwhile
  if (sessionActive_) {
    timer_.disconnect();
    return;
  }
  pending_.erase(std::remove_if(pending_.begin(), pending_.end(), reminderDue), pending_.end());
  // the later day first: the sdk hands out one reminder, never two
  std::sort(dueDays.begin(), dueDays.end(), std::greater<int64_t>());
  TakeDue(dueDays);
  ArmTimer();
}

void ReengageHost::TakeDue(const std::vector<int64_t>& days) {
  const std::shared_ptr<urnet::ReengageInApp> reengage = host_.Reengage();
  if (!reengage) return;
  for (const int64_t day : days) {
    std::optional<urnet::LocalNotification> reminder;
    try {
      reminder = reengage->takeDueReminder(day, kNotificationsPermitted);
    } catch (const std::exception& e) {
      g_warning("reengage: the day %lld reminder could not be read: %s",
                static_cast<long long>(day), e.what());
      return;
    }
    if (reminder) {
      Post(*reminder);
      return;
    }
  }
}

// A click shows the window on Connect (app.reengage-reminder, main.cpp).
void ReengageHost::Post(const urnet::LocalNotification& reminder) {
  auto app = Gio::Application::get_default();
  if (!app) return;
  // the product name, never translated, as the app's other notices have it
  auto notification = Gio::Notification::create("URnetwork");
  notification->set_body(ReminderBody(reminder.highlight));
  // the reminder's day and change ride along, for recordReminderOpened (the
  // floating target is the notification's)
  g_notification_set_default_action_and_target_value(
      notification->gobj(), (std::string("app.") + kReminderAction).c_str(),
      g_variant_new(kReminderTargetType, static_cast<gint64>(reminder.day),
                    reminder.highlight.c_str()));
  app->send_notification(reminder.key, notification);
  g_message("reengage: the day %lld reminder was posted (%s)", static_cast<long long>(reminder.day),
            reminder.highlight.empty() ? "no change named" : reminder.highlight.c_str());
}

void ReengageHost::WithdrawPosted() {
  auto app = Gio::Application::get_default();
  if (!app) return;
  for (const std::string& key : ReminderKeys()) app->withdraw_notification(key);
}

// ---- the welcome back ----------------------------------------------------------

void ReengageHost::MaybeWelcomeBack() {
  // a run that showed the welcome back has nothing more to ask: no prompt in it
  if (welcomeBackShown_ || !signedIn_ || !presenting_ || ending_ ||
      welcomeBackDelay_.connected()) {
    return;
  }
  // the welcome back first, once per run; the prompt when it did not show
  const auto beat = [this] {
    if (!welcomeBackAsked_) ShowWelcomeBack();
    MaybeProductUpdatesPrompt();
  };
  if (settings_.welcomeBackDelayMillis <= 0) {
    beat();
    return;
  }
  welcomeBackDelay_ = Glib::signal_timeout().connect(
      [this, beat]() -> bool {
        welcomeBackDelay_ = sigc::connection();
        beat();
        return false;
      },
      static_cast<unsigned int>(settings_.welcomeBackDelayMillis));
}

void ReengageHost::ShowWelcomeBack() {
  if (welcomeBackAsked_ || !signedIn_ || !presenting_ || ending_) return;
  // one sheet at a time: asked again at the next showing
  if ((sheet_showing && sheet_showing()) || autoConnectOffer_ || productUpdatesPrompt_) return;
  welcomeBackAsked_ = true;
  // a session up or on its way is no quiet stretch to greet
  if (sessionActive_) return;
  const std::shared_ptr<urnet::ReengageInApp> reengage = host_.Reengage();
  if (!reengage) return;
  std::optional<urnet::ReengageWelcomeBack> welcomeBack;
  std::optional<urnet::StringList> reasons;
  try {
    welcomeBack = reengage->getWelcomeBack();
    if (welcomeBack) reasons = urnet::reengageReasons();
  } catch (const std::exception& e) {
    g_warning("reengage: the welcome back could not be read: %s", e.what());
    return;
  }
  if (!welcomeBack) return;
  if (!welcomeBack_) {
    welcomeBack_ = std::make_unique<WelcomeBackSheet>(window_);
    welcomeBack_->on_connect = [this] {
      if (const auto rules = host_.Reengage()) rules->welcomeBackConnect();
      if (on_connect) on_connect();
    };
    welcomeBack_->on_reason = [this](const std::string& reason) {
      const auto rules = host_.Reengage();
      if (rules && !rules->submitStopReason(reason)) {
        g_warning("reengage: the sdk refused the answer \"%s\"", reason.c_str());
      }
    };
    welcomeBack_->on_open_feedback = [this] {
      if (on_open_feedback) on_open_feedback();
    };
    welcomeBack_->on_dismissed = [this] {
      if (const auto rules = host_.Reengage()) rules->welcomeBackDismissed();
    };
  }
  welcomeBack_->Open(*welcomeBack, reasons ? *reasons : std::vector<std::string>());
  welcomeBackShown_ = true;
  reengage->welcomeBackShown();
  g_message("reengage: the welcome back shows after %lld quiet days",
            static_cast<long long>(welcomeBack->quiet_days));
}

// ---- the offer -------------------------------------------------------------------

void ReengageHost::MaybeOfferAutoConnect() {
  // asked only in front of the user: a connection made with the window hidden
  // offers nothing, and the next one asks again
  if (!signedIn_ || !presenting_ || ending_ || autoConnectOffer_) return;
  if ((welcomeBack_ && welcomeBack_->IsOpen()) || productUpdatesPrompt_ ||
      (sheet_showing && sheet_showing())) {
    return;
  }
  const std::shared_ptr<urnet::ReengageInApp> reengage = host_.Reengage();
  if (!reengage) return;
  // a sign-in launch needs the daemon package's template (not in the
  // Flatpak); without one there is nothing to offer. On already: both
  // switches are.
  const bool available = auto_connect_available && auto_connect_available();
  const bool alreadyOn = available && auto_connect_on && auto_connect_on();
  if (!reengage->shouldOfferAutoConnect(available, alreadyOn)) return;

  // the app's AdwMessageDialog idiom, its deprecation warnings silenced here
  // only. Enter and Escape answer Not now: only Turn on turns anything on.
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  GtkWidget* dialog = adw_message_dialog_new(
      GTK_WINDOW(window_.gobj()), T_("reengage_auto_connect_title", "Connect automatically?"),
      T_("reengage_auto_connect_linux",
         "Start URnetwork when you sign in, and have it connect automatically when it "
         "starts."));
  adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "not_now", T_("not_now", "Not now"),
                                   "turn_on", T_("reengage_auto_connect_turn_on", "Turn on"),
                                   nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "turn_on",
                                             ADW_RESPONSE_SUGGESTED);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "not_now");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "not_now");
  G_GNUC_END_IGNORE_DEPRECATIONS
  g_signal_connect(dialog, "response",
                   G_CALLBACK(+[](GtkWidget*, const char* response, gpointer data) {
                     static_cast<ReengageHost*>(data)->OnAutoConnectResponse(response ? response
                                                                                       : "");
                   }),
                   this);
  // the dialog goes after its answer: nothing points at it from then on
  g_signal_connect(dialog, "destroy", G_CALLBACK(+[](GtkWidget* gone, gpointer data) {
                     auto* self = static_cast<ReengageHost*>(data);
                     if (self->autoConnectOffer_ == gone) self->autoConnectOffer_ = nullptr;
                   }),
                   this);
  autoConnectOffer_ = dialog;
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
  reengage->autoConnectOfferShown(urnet::ReengageAutoConnectLaunchAtStartup);
  g_message("reengage: connecting automatically is offered");
}

void ReengageHost::OnAutoConnectResponse(const std::string& response) {
  autoConnectOffer_ = nullptr;
  const std::shared_ptr<urnet::ReengageInApp> reengage = host_.Reengage();
  if (response == "turn_on") {
    g_message("reengage: launch at startup and connect on launch were turned on from the offer");
    if (reengage) reengage->autoConnectOfferAccepted(urnet::ReengageAutoConnectLaunchAtStartup);
    if (on_turn_on_auto_connect) on_turn_on_auto_connect();
    return;
  }
  if (reengage) reengage->autoConnectOfferDismissed(urnet::ReengageAutoConnectLaunchAtStartup);
}

void ReengageHost::CloseAutoConnectOffer() {
  if (!autoConnectOffer_) return;
  GtkWidget* dialog = autoConnectOffer_;
  autoConnectOffer_ = nullptr;
  // quietly: neither answer is reported
  g_signal_handlers_disconnect_by_data(dialog, this);
  gtk_window_destroy(GTK_WINDOW(dialog));
}

// ---- the product-updates prompt -------------------------------------------------

bool ReengageHost::ProductUpdatesPromptMayShow() const {
  if (!signedIn_ || !presenting_ || ending_ || welcomeBackShown_) return false;
  // one sheet at a time: this host's, then the window's
  if (productUpdatesPrompt_ || autoConnectOffer_ || (welcomeBack_ && welcomeBack_->IsOpen())) {
    return false;
  }
  if (sheet_showing && sheet_showing()) return false;
  return !main_screen_showing || main_screen_showing();
}

void ReengageHost::MaybeProductUpdatesPrompt() {
  if (productUpdatesReading_ || !ProductUpdatesPromptMayShow()) return;
  const std::shared_ptr<urnet::ReengageInApp> reengage = host_.Reengage();
  if (!reengage) return;
  // from this device alone: the week is reached and the prompt is not settled
  bool due = false;
  try {
    due = reengage->productUpdatesPromptDue();
  } catch (const std::exception& e) {
    g_warning("reengage: whether the product-updates prompt is due could not be read: %s",
              e.what());
    return;
  }
  if (!due) return;

  // whether the network has nowhere to send product updates: its
  // preferences, read as Settings reads them
  productUpdatesReading_ = true;
  auto epoch = readEpoch_;
  const uint64_t seen = *readEpoch_;
  try {
    host_.api().accountPreferencesGet(
        [this, epoch, seen](std::optional<urnet::AccountPreferencesGetResult> result,
                            std::optional<std::string> err) {
          PostToMain([this, epoch, seen, result = std::move(result), err = std::move(err)] {
            // a sign-in or -out, the end or this host's teardown came first
            if (*epoch != seen) return;
            productUpdatesReading_ = false;
            if (!result || err) {
              // a later showing asks again
              g_message("reengage: the preferences for the product-updates prompt could not be "
                        "read: %s",
                        err ? err->c_str() : "(no result)");
              return;
            }
            ShowProductUpdatesPrompt(*result);
          });
        });
  } catch (const std::exception& e) {
    productUpdatesReading_ = false;
    g_warning("reengage: the preferences for the product-updates prompt could not be asked for: %s",
              e.what());
  }
}

void ReengageHost::ShowProductUpdatesPrompt(const urnet::AccountPreferencesGetResult& preferences) {
  // the window moved on while the read was out: a later showing asks again
  if (!ProductUpdatesPromptMayShow()) return;
  const std::shared_ptr<urnet::ReengageInApp> reengage = host_.Reengage();
  if (!reengage) return;
  try {
    // the sdk's decision; it settles the prompt for good for a network that
    // signs in with an email or has an address on file
    const std::optional<urnet::ProductUpdatesView> view = urnet::newProductUpdatesView(preferences);
    if (!view || !reengage->shouldShowProductUpdatesPrompt(view->PromptEligible)) return;
  } catch (const std::exception& e) {
    g_warning("reengage: the product-updates prompt could not be decided: %s", e.what());
    return;
  }

  // the offer's AdwMessageDialog idiom, its deprecation warnings silenced
  // here only. Open Settings only opens the row, so it is the default; Escape
  // and the close answer Not now.
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  GtkWidget* dialog = adw_message_dialog_new(
      GTK_WINDOW(window_.gobj()), T_("product_updates_prompt_title", "Get product news by email?"),
      T_("product_updates_prompt_body",
         "Your account has no email address. Add one in Settings to get product news and tips. "
         "Nothing turns on unless you choose it."));
  adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "not_now", T_("not_now", "Not now"),
                                   "open", T_("product_updates_prompt_open", "Open Settings"),
                                   nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "open",
                                             ADW_RESPONSE_SUGGESTED);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "open");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "not_now");
  G_GNUC_END_IGNORE_DEPRECATIONS
  g_signal_connect(dialog, "response",
                   G_CALLBACK(+[](GtkWidget*, const char* response, gpointer data) {
                     static_cast<ReengageHost*>(data)->OnProductUpdatesPromptResponse(
                         response ? response : "");
                   }),
                   this);
  // the dialog goes after its answer: nothing points at it from then on
  g_signal_connect(dialog, "destroy", G_CALLBACK(+[](GtkWidget* gone, gpointer data) {
                     auto* self = static_cast<ReengageHost*>(data);
                     if (self->productUpdatesPrompt_ == gone) self->productUpdatesPrompt_ = nullptr;
                   }),
                   this);
  productUpdatesPrompt_ = dialog;
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
  // it never shows again, whatever the answer
  reengage->productUpdatesPromptShown();
  g_message("reengage: the product-updates prompt shows");
}

void ReengageHost::OnProductUpdatesPromptResponse(const std::string& response) {
  productUpdatesPrompt_ = nullptr;
  const std::shared_ptr<urnet::ReengageInApp> reengage = host_.Reengage();
  if (response == "open") {
    g_message("reengage: Settings was opened from the product-updates prompt");
    if (reengage) reengage->productUpdatesPromptOpened();
    if (on_open_product_updates) on_open_product_updates();
    return;
  }
  if (reengage) reengage->productUpdatesPromptDismissed();
}

void ReengageHost::CloseProductUpdatesPrompt() {
  if (!productUpdatesPrompt_) return;
  GtkWidget* dialog = productUpdatesPrompt_;
  productUpdatesPrompt_ = nullptr;
  // quietly: neither answer is reported
  g_signal_handlers_disconnect_by_data(dialog, this);
  gtk_window_destroy(GTK_WINDOW(dialog));
}

}  // namespace urnw
