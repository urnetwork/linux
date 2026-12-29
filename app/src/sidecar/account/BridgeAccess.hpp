// Asking for access at a blocked endpoint (BR4, Q-UI-30), for a person who may not add the
// rule: who decides, for how long, and where their request stands. Under the endpoint's
// reasons. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

class BridgeAccessPart : public Column {
 public:
  struct Calls {
    std::function<void(int64_t hours)> setHours;
    std::function<void(const std::string& reason)> ask;
    std::function<void()> cancel;
    std::function<void()> retry;
  };
  explicit BridgeAccessPart(Calls calls);
  // `endpoint` is the open one's key: what was typed for one is not sent for another.
  void Show(const std::optional<urnet::SidecarBridgeAccess>& access, const std::string& endpoint);

 private:
  void ShowDeciders(const urnet::SidecarBridgeAccess& access);
  void ShowHours(const urnet::SidecarBridgeAccess& access);

  const Calls calls_;
  HeadRead read_;
  Column body_;
  KeyedGroup deciders_;
  Gtk::Box hours_{Gtk::Orientation::VERTICAL, 8};
  Choice* choice_ = nullptr;
  std::string choices_ = "?";
  LineField* reason_ = nullptr;
  Gtk::Button* ask_ = nullptr;
  Gtk::Label* state_ = nullptr;
  Gtk::Label* step_ = nullptr;
  Gtk::Button* cancel_ = nullptr;
  std::string endpoint_;
};

}  // namespace urnw::sidecar::account
