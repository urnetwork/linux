// Fix (B22), one step at a time: each key that DNS has another of is put back by itself,
// or left as it is, and then the other changes together. Each step waits until the end of
// its own records was on screen. Made in RecordsScreen.cpp. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>

#include <gtkmm.h>

#include "sidecar/Kit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"

namespace urnet {
struct SidecarMailFix;
struct SidecarMailRecordsSnapshot;
}

namespace urnw::sidecar::burner {

class FixSheet : public Sheet {
 public:
  struct Does {
    std::function<void()> again;
    std::function<void(const std::string& fixId)> apply;
    std::function<void(const std::string& fixId, const std::string& key)> replace;
    std::function<void(const std::string& fixId, const std::string& key)> skip;
  };

  FixSheet(Gtk::Widget& over, Does does);
  void Show(const urnet::SidecarMailFix& fix, const urnet::SidecarMailRecordsSnapshot& records);

 private:
  const Does does_;
  std::string id_;
  std::string key_;
  Gtk::Label* said_ = nullptr;
  Gtk::Box* body_ = nullptr;
  ReadBox* read_ = nullptr;
  Gtk::Button* later_ = nullptr;
  Drawn<std::string> drawn_;
};

}  // namespace urnw::sidecar::burner
