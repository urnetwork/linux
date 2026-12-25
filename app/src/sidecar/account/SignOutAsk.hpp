// The sign-out that the person chose on this computer, from its question to its end (owner
// decisions 1187, 1250 and 1276). The window has it, over whatever page is open: once the
// person said yes, the app is signed out as soon as this computer is out of its network,
// also where that page is gone.
//
// What would be lost, what can't be found out and who may leave are the sdk's
// (SidecarSignOutViewController). Where the services don't answer it says so, and signs
// nobody out by itself. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/Area.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/KitControls.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// One sign-out, by the page that the person chose it on.
struct SignOutStart {
  // They said yes there already, as on Sessions or before a switch of networks: they are
  // asked only about what would be lost or left here.
  bool confirmed = false;
  // Signs the app itself out. Once, and last.
  std::function<void()> signedOut;
  // They kept everything as it is.
  std::function<void()> stayed;
};

class SignOutAsk {
 public:
  SignOutAsk(Gtk::Widget& over, Host& host);
  ~SignOutAsk();
  SignOutAsk(const SignOutAsk&) = delete;
  SignOutAsk& operator=(const SignOutAsk&) = delete;

  // While one is asked already, that one goes on, and this person stayed.
  void Begin(SignOutStart start);

  using Controller = urnet::SidecarSignOutViewController;
  using Snapshot = urnet::SidecarSignOutSnapshot;
#ifdef UR_DEVELOPER_SHELL
  void ShowSample(const Snapshot& sample);
#endif

 private:
  void Open();
  void Draw(const Snapshot& now);
  void DrawUnanswered();
  void Act(std::function<void(const Controller&)> act) { holder_.Act(std::move(act)); }
  void Stay();
  void SignedOut();
  // Closes what was opened for it, and gives back what began it.
  SignOutStart End();

  Gtk::Widget& over_;
  Host& host_;
  std::optional<SignOutStart> start_;
  ControllerHolder<Controller, Snapshot> holder_;
  std::unique_ptr<LiveSheet> sheet_;
  std::string shown_;  // what the sheet says now
  sigc::connection state_;
};

#ifdef UR_DEVELOPER_SHELL
void AddSignOutPreviews(Areas& areas);
#endif

}  // namespace urnw::sidecar::account
