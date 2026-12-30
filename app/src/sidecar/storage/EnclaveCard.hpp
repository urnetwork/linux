// The network's storage in a secure cloud computer that restarted, or that has to be left by
// a day: one line with what helps, at the top of Storage and under the lines of a move. It
// has no way to be closed, and goes once the sdk says that nothing is left to do. GTK main
// loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>
#include <string>

#include "sidecar/storage/OtherHolderAsk.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {

// What it says, "" for nothing: the line of its state, and under it that the storage has to
// be moved out, where both hold.
std::string EnclaveText(const urnet::SidecarStorageEnclaveSnapshot& enclave);

class EnclaveCard : public Group {
 public:
  using Controller = urnet::SidecarStorageEnclaveViewController;
  using Snapshot = urnet::SidecarStorageEnclaveSnapshot;
  struct Acts {
    std::function<void(std::function<void(const Controller&)>)> act;
    // false where a dialog came in the place of this computer's password
    std::function<bool()> canAsk;
    std::function<void(const Route&)> open;
  };
  explicit EnclaveCard(Acts acts);
  // Hidden for null and where nothing is to say. `move` is what "Move" opens, none on the
  // page that moves it. `offersUnlock` is false where the page has the button for it already.
  void Show(const Snapshot* snapshot, const std::optional<Route>& move, bool offersUnlock = true);

 private:
  void AddButton(const Action& action, bool busy = false);

  const Acts acts_;
  OtherHolderAsk otherHolder_;
  Gtk::Box content_{Gtk::Orientation::VERTICAL, 8};
  Gtk::Box lines_{Gtk::Orientation::VERTICAL, 8};
  WrapBox buttons_;
  std::string shown_;
  std::string said_;
};

#ifdef UR_DEVELOPER_SHELL
urnet::SidecarStorageEnclaveSnapshot SampleEnclave(const std::string& state);
#endif

}  // namespace urnw::sidecar::storage
