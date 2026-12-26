// The repair of a Team's sign-in by an Owner whom its provider keeps out (the sdk's
// team_repair_view_controller.go): the part of TM8 about the provider alone, over the sign-in
// page or over Switch network. The person isn't signed in to the Team, so nothing leads from
// here into the rest of it. The server gives the repair with its answer to that person's own
// sign-in or switch, for a few minutes, and it ends with this window.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>

#include <gtkmm.h>

#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/TeamProvider.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

class TeamRepairWindow : public Gtk::Window {
 public:
  using Controller = urnet::TeamRepairViewController;
  using Snapshot = urnet::TeamRepairSnapshot;

  // `closed` runs as the person leaves it, and may end the window only later.
  TeamRepairWindow(Gtk::Window& over, const Loops& loops, Controller controller,
                   std::function<void()> closed);
#ifdef UR_DEVELOPER_SHELL
  // Draws a snapshot written in a preview, with no controller behind it.
  TeamRepairWindow(Gtk::Window& over, const Loops& loops, const Snapshot& sample);
#endif
  ~TeamRepairWindow() override;

 private:
  void Build(Gtk::Window& over);
  void Draw(const Snapshot* snapshot);

  std::function<void()> closed_;
  ControllerHolder<Controller, Snapshot> holder_;
  Column column_;
  Gtk::Label* why_ = nullptr;
  MessageCard next_;
  ProviderActs acts_;
  KeyedGroup providers_;
  KeyedGroup require_;
  MessageCard refused_;
  Gtk::Button* again_ = nullptr;
  Gtk::Button* signIn_ = nullptr;
  ProviderChangeSheet change_;
};

}  // namespace urnw::sidecar::account
