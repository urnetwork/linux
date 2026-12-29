// Going on with a session on this device (T10): where it last ran and where it will,
// the model it goes on with, and everything that comes over with it, before the person
// agrees to exactly that plan. Over the sessions (T9), and over an agent's card (T8)
// that opens a run. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"

namespace urnet {
struct SidecarSessionSwitch;
}

namespace urnw::sidecar::bot {

// A session's name, or as much of its id as tells two apart.
std::string SessionName(const std::string& label, const std::string& key);
// A refusal's sentence, by its SidecarSessionError* id; `other` for any other.
std::string SessionErrorWords(const std::string& errorId, const std::string& other);

class SwitchSheet : public LiveSheet {
 public:
  struct Actions {
    std::function<void()> chooseModel;
    std::function<void(int64_t plan)> confirm;
    // plans a new session from the last part that was checked: the person's press alone
    std::function<void()> fromLastChecked;
  };
  SwitchSheet(Gtk::Widget& over, const urnet::SidecarSessionSwitch& switching, Actions actions,
              std::function<void()> left);
  void Show(const urnet::SidecarSessionSwitch& switching);

 private:
  void Build(const urnet::SidecarSessionSwitch& switching);
  void BuildNotChecked(const urnet::SidecarSessionSwitch& switching);

  const Actions actions_;
  Gtk::Box parts_{Gtk::Orientation::VERTICAL, 8};
  std::string digest_;
  int64_t plan_ = 0;
};

}  // namespace urnw::sidecar::bot
