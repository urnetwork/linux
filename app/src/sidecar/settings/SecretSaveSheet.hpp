// A sheet that saves a private value for a service that the person connected, under a
// name that their agents ask for it by (Settings > Privacy, "Saved secrets"), as
// `ur secrets add` does. Which services, what is wrong with the name and what came of the
// save are the sdk's. The value goes from its field to the one call that saves it, and is
// wiped after. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>

#include <gtkmm.h>

#include "sidecar/Following.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {

class SecretSaveSheet : public LiveSheet {
 public:
  using Controller = urnet::SidecarSecretSaveViewController;
  using Snapshot = urnet::SidecarSecretSaveSnapshot;
  struct Acts {
    // the saved secrets are others now, or may be
    std::function<void()> changed;
    // it closed, and may be let go once this returned
    std::function<void()> closed;
    std::function<void()> connect;  // to the connected services
  };
  SecretSaveSheet(Gtk::Widget& over, Host& host, Acts acts);

  void Show(const Snapshot* snapshot);

 private:
  void ShowPlaces(const Snapshot& now);
  void ShowFoot();
  bool HasSecret() const;
  void Save();

  const Acts acts_;
  bool canSave_ = false;
  bool saving_ = false;
  bool done_ = false;
  std::string error_;

  Gtk::Box form_{Gtk::Orientation::VERTICAL, 16};
  ReadBox read_{form_, 3};
  KeyedGroup places_;
  account::LineField* name_ = nullptr;
  Gtk::Label* nameLine_ = nullptr;
  Gtk::PasswordEntry* secret_ = nullptr;
  MessageCard failed_;
  sidecar::Foot foot_;
  // the last: it draws into all of the above
  Following<Controller, Snapshot> following_;
};

}  // namespace urnw::sidecar::settings
