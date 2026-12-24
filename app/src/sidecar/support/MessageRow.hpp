// One message of the conversation with support, and under the last of its item the
// item's number and status with what can be done.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Kit.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::support {

class MessageRow : public Gtk::Box {
 public:
  struct Foot {
    std::string number;
    std::string status;
    Tone tone = Tone::Neutral;
    bool busy = false;
    std::vector<Action> menu;
    std::string menuName;
  };

  MessageRow();
  // `sent` are the lines for what came with it.
  void Show(const urnet::SidecarSupportRow& message, const std::vector<std::string>& sent,
            const Foot& foot);

 private:
  void ShowFoot(const Foot& foot);

  Gtk::Label sender_;
  Gtk::Box bubble_{Gtk::Orientation::VERTICAL, 4};
  Gtk::Label text_;
  Gtk::Label sent_;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Label number_;
  Gtk::Box chipSlot_;
  Gtk::Spinner busy_;
  Gtk::Box menuSlot_;
};

}  // namespace urnw::sidecar::support
