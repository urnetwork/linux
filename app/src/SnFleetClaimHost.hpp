// The app's side of the SDK's one-tap Top 200 spot (sdk
// SnFleetClaimViewController): the controller of the signed-in network, mirrored
// onto the GTK main loop for the Earnings tile and the Top 200 screen, and what
// only this platform does for it: the Secret Service store (SnFleetKeyStore), the
// one notification, and saying when the screen shows and when the app is in
// front. Every decision is the controller's: the state, what each offers, when to
// sign, to register and to look again.
//
// One controller per sign-in, opened as soon as the app is signed in and kept
// while it runs, in the tray too: it keeps the spot renewed and signs this
// device's own binding. It is opened on the network space, because this app has a
// DeviceRemote only while the tunnel is up (SdkHost::OpenFleetClaim gives it the
// device as it comes and goes). A sign-out closes it (SdkHost::KeepClosed keeps
// what the SDK may still be in).
//
// Its listener fires on any thread; the mirror is read again on the main loop,
// and an answer for a controller that has ended is dropped.
//
// THE NOTIFICATION (SnFleetReminder.hpp). Its default action
// (app.top200-claim-reminder, main.cpp) opens the Top 200 screen.
//
// Main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include <urnetwork_sdk.hpp>

#include "SdkHost.hpp"
#include "SnFleetReminder.hpp"

namespace urnw {

class SnFleetClaimHost {
 public:
  // the notification's default action, registered on the application (main.cpp)
  static constexpr const char* kReminderAction = "top200-claim-reminder";

  explicit SnFleetClaimHost(SdkHost& host);
  ~SnFleetClaimHost();
  SnFleetClaimHost(const SnFleetClaimHost&) = delete;
  SnFleetClaimHost& operator=(const SnFleetClaimHost&) = delete;

  // ---- the session --------------------------------------------------------------
  // Signed in to `networkId`: that sign-in's controller, opened the first time.
  // Asked again for the same one, it does nothing.
  void SignedIn(const std::string& networkId);
  // Signed out: the controller ends, and the notification goes with it.
  void SignedOut();

  // ---- what the screens draw --------------------------------------------------------
  // The newest snapshot; one that is not loaded before the first.
  const urnet::SnFleetClaimSnapshot& Snapshot() const { return snapshot_; }
  // the mirror changed: draw again
  std::function<void()> on_changed;

  // ---- what the app tells the controller ---------------------------------------------
  // The Top 200 screen shows, or is gone. While it shows, a locked keyring may ask
  // the user to unlock it; never otherwise.
  void SetScreenShown(bool shown);
  // An Earnings tile that offers or shows a claim shows, or is gone.
  void SetTileShown(bool shown);
  // The app came to the front.
  void CheckNow();

  // ---- the user's actions --------------------------------------------------------------
  void Tap();
  // after the Leave dialog's confirmation
  void Leave();
  void Rejoin();
  void SubmitWalletSignature(const std::string& signature);

 private:
  // A controller and what keeps its callbacks alive.
  struct Box {
    std::shared_ptr<urnet::SnFleetClaimViewController> controller;
    std::optional<urnet::Sub> sub;
  };

  void Adopt(std::shared_ptr<urnet::SnFleetClaimViewController> controller);
  void Refresh();
  void Retire();
  void ApplyVisible();
  void ApplyReminder(const fleet_claim::ReminderStep& step);
  void PostReminder();

  SdkHost& host_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  // read by the store on the SDK's threads: whether a prompt would answer the user
  std::shared_ptr<std::atomic<bool>> mayAskToUnlock_ = std::make_shared<std::atomic<bool>>(false);

  // which sign-in the controller is for: the network, and the Api of its space
  bool signedIn_ = false;
  std::string networkId_;
  uint64_t apiHandle_ = 0;
  // bumped by each open and each end: a controller that arrives late is closed
  uint64_t opening_ = 0;

  std::shared_ptr<Box> box_;
  urnet::SnFleetClaimSnapshot snapshot_;
  bool screenShown_ = false;
  bool tileShown_ = false;

  fleet_claim::Reminder reminder_;
  sigc::connection reminderTimer_;
};

}  // namespace urnw
