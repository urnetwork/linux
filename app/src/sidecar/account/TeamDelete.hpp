// Deleting the Team (TM1): what goes with it, its name as the person types it, and what
// became of it. The controller compares the name, checks that the person is the Owner, and
// sends it once.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

class TeamDeleteSheet {
 public:
  using Deletion = urnet::SidecarTeamDeletion;
  struct Acts {
    std::function<void(int64_t id, const std::string& name)> name;
    std::function<void(int64_t id)> confirm;
    std::function<void(int64_t id)> cancel;
    std::function<void()> backUpKey;
    std::function<void()> takeOut;
  };
  TeamDeleteSheet(Gtk::Widget& over, Acts acts);

  // `keyAtRisk`: this computer has a key of the Team's whose words aren't known to be saved.
  void Show(const std::optional<Deletion>& deletion, bool keyAtRisk);

 private:
  void Ask(const Deletion& deletion, bool keyAtRisk);

  Acts acts_;
  ActSheet sheet_;
  // the sheet's, while it asks
  LineField* name_ = nullptr;
  Gtk::Button* backUp_ = nullptr;
  Gtk::Button* takeOut_ = nullptr;
};

}  // namespace urnw::sidecar::account
