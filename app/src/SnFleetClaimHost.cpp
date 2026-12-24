// SPDX-License-Identifier: MPL-2.0
#include "SnFleetClaimHost.hpp"

#include <glib.h>

#include <algorithm>
#include <utility>

#include "SnFleetClaimWords.hpp"
#include "SnFleetKeyStore.hpp"
#include "Ui.hpp"

namespace urnw {
namespace {

int64_t WallClockMillis() { return g_get_real_time() / 1000; }

}  // namespace

SnFleetClaimHost::SnFleetClaimHost(SdkHost& host) : host_(host) {}

// The app ends: the controller ends with it, and the notification stays for the
// next run, whose first snapshot says what becomes of it.
SnFleetClaimHost::~SnFleetClaimHost() {
  *alive_ = false;
  mayAskToUnlock_->store(false);
  reminderTimer_.disconnect();
  Retire();
}

// ---- the session -----------------------------------------------------------------

void SnFleetClaimHost::SignedIn(const std::string& networkId) {
  if (networkId.empty()) return;
  const uint64_t apiHandle = host_.api().handle();
  if (signedIn_ && networkId_ == networkId && apiHandle_ == apiHandle) return;
  // another network, or another network space, is another sign-in
  if (signedIn_) SignedOut();
  signedIn_ = true;
  networkId_ = networkId;
  apiHandle_ = apiHandle;
  const uint64_t opening = ++opening_;
  std::weak_ptr<bool> alive = alive_;
  std::shared_ptr<std::atomic<bool>> mayAsk = mayAskToUnlock_;
  SdkHost* host = &host_;
  host_.OpenFleetClaim(
      NewSnFleetClaimStore([mayAsk] { return mayAsk->load(); }),
      [this, alive, host, opening](std::shared_ptr<urnet::SnFleetClaimViewController> controller) {
        const std::shared_ptr<bool> live = alive.lock();
        if (!live || !*live || opening != opening_) {
          // signed out while it was opening
          host->CloseFleetClaim(controller);
          host->KeepClosed(std::move(controller));
          return;
        }
        if (!controller) {
          // the next visit of Earnings asks again
          signedIn_ = false;
          return;
        }
        Adopt(std::move(controller));
      });
}

void SnFleetClaimHost::Adopt(std::shared_ptr<urnet::SnFleetClaimViewController> controller) {
  auto box = std::make_shared<Box>();
  box->controller = std::move(controller);
  std::weak_ptr<bool> alive = alive_;
  std::weak_ptr<Box> weakBox = box;
  box->sub = box->controller->addListener(
      [this, alive, weakBox](std::optional<urnet::SnFleetClaimSnapshot>) {
        PostToMain([this, alive, weakBox] {
          const std::shared_ptr<bool> live = alive.lock();
          const std::shared_ptr<Box> current = weakBox.lock();
          if (!live || !*live || !current || current != box_) return;
          Refresh();
        });
      });
  box_ = std::move(box);
  if (screenShown_ || tileShown_) box_->controller->setScreenVisible(true);
  Refresh();
}

void SnFleetClaimHost::SignedOut() {
  ++opening_;
  signedIn_ = false;
  networkId_.clear();
  apiHandle_ = 0;
  Retire();
  snapshot_ = urnet::SnFleetClaimSnapshot{};
  ApplyReminder(reminder_.Drop());
  if (on_changed) on_changed();
}

void SnFleetClaimHost::Retire() {
  if (!box_) return;
  if (box_->sub) box_->sub->close();
  host_.CloseFleetClaim(box_->controller);
  host_.KeepClosed(std::move(box_));
  box_.reset();
}

void SnFleetClaimHost::Refresh() {
  if (!box_) return;
  // the controller's own copy, never older than the one the listener carried
  snapshot_ = box_->controller->getSnapshot().value_or(urnet::SnFleetClaimSnapshot{});
  ApplyReminder(
      reminder_.Observe(snapshot_.remind_known, snapshot_.remind_at_millis, WallClockMillis()));
  if (on_changed) on_changed();
}

// ---- what the app tells the controller ----------------------------------------------

void SnFleetClaimHost::SetScreenShown(bool shown) {
  if (screenShown_ == shown) return;
  screenShown_ = shown;
  mayAskToUnlock_->store(shown);
  ApplyVisible();
  // what a locked keyring hid from an earlier look is read again, now that it may
  // be unlocked
  if (shown) CheckNow();
}

void SnFleetClaimHost::SetTileShown(bool shown) {
  if (tileShown_ == shown) return;
  tileShown_ = shown;
  ApplyVisible();
}

void SnFleetClaimHost::ApplyVisible() {
  if (box_) box_->controller->setScreenVisible(screenShown_ || tileShown_);
}

void SnFleetClaimHost::CheckNow() {
  // the user is here, which is all the notification asks for
  ApplyReminder(reminder_.Seen());
  if (box_) box_->controller->checkNow();
}

// ---- the user's actions ---------------------------------------------------------------

void SnFleetClaimHost::Tap() {
  if (!box_) return;
  // a tap agrees to what was drawn when it was made. One that would start
  // something else by now does nothing: the listener has the new state on its way
  // to the screen.
  const auto now = box_->controller->getSnapshot();
  if (!now || now->screen != snapshot_.screen || now->sold_text != snapshot_.sold_text) return;
  box_->controller->tap();
}

void SnFleetClaimHost::Leave() {
  if (box_) box_->controller->leave();
}

void SnFleetClaimHost::Rejoin() {
  if (box_) box_->controller->rejoin();
}

void SnFleetClaimHost::SubmitWalletSignature(const std::string& signature) {
  if (box_) box_->controller->submitWalletSignature(signature);
}

// ---- the one notification ---------------------------------------------------------------

void SnFleetClaimHost::ApplyReminder(const fleet_claim::ReminderStep& step) {
  if (step.withdraw) {
    if (auto app = Gio::Application::get_default()) {
      app->withdraw_notification(fleet_claim::kReminderNoticeId);
    }
  }
  if (step.post) PostReminder();
  if (!step.rearm) return;
  reminderTimer_.disconnect();
  if (step.waitMillis <= 0) return;
  // whole seconds, rounded up; a timer early by glib's grouping waits again
  const int64_t seconds = std::max<int64_t>(1, (step.waitMillis + 999) / 1000);
  reminderTimer_ = Glib::signal_timeout().connect_seconds(
      [this]() -> bool {
        reminderTimer_ = sigc::connection();
        ApplyReminder(reminder_.Tick(WallClockMillis()));
        return false;
      },
      static_cast<unsigned int>(seconds));
}

void SnFleetClaimHost::PostReminder() {
  auto app = Gio::Application::get_default();
  if (!app) return;
  auto notification =
      Gio::Notification::create(FleetClaimLabel(urnet::SnFleetClaimReminderTitleId));
  notification->set_body(FleetClaimLabel(urnet::SnFleetClaimReminderBodyId));
  notification->set_default_action(std::string("app.") + kReminderAction);
  app->send_notification(fleet_claim::kReminderNoticeId, notification);
}

}  // namespace urnw
