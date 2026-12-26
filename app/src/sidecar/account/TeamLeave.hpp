// Leaving the Team (TM1): what the person gives up and what stays, and what became of it. The
// controller reads all that is decided on, and sends the leaving once.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

class TeamLeaveSheet {
 public:
  using Snapshot = urnet::SidecarTeamLeaveSnapshot;
  struct Acts {
    std::function<void(int64_t id)> confirm;
    std::function<void()> retry;
    // the person closed it, and nothing is being sent
    std::function<void()> left;
    std::function<void()> backUpKey;
    std::function<void()> signIn;
  };
  TeamLeaveSheet(Gtk::Widget& over, Acts acts);

  // Opens it for the Team called `team`. `keyAtRisk`: this computer has a key of the Team's
  // whose words aren't known to be saved.
  void Open(const std::string& team, bool keyAtRisk);
  // Without a snapshot it is still read.
  void Show(const Snapshot* snapshot);
  void Close();

 private:
  void Ask(const Snapshot& now);

  Acts acts_;
  ActSheet sheet_;
  int64_t opening_ = 0;
  bool open_ = false;
  std::string team_;
  bool keyAtRisk_ = false;
  bool lost_ = false;  // the answer was lost, and it is being looked up
  // the sheet's, while it asks
  Why* why_ = nullptr;
  Gtk::Button* backUp_ = nullptr;
};

}  // namespace urnw::sidecar::account
