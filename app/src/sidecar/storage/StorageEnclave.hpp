// The network's storage in an enclave in the person's own cloud (owner decision 1620), as one
// card with the button that helps: over the storage, on Bot's first page, and under what the
// page of a move says. Its words are in StorageEnclaveRules.hpp.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>

#include "sidecar/Screen.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {

using EnclaveController = urnet::SidecarStorageEnclaveViewController;
using EnclaveSnapshot = urnet::SidecarStorageEnclaveSnapshot;

// Hidden where nothing is to be said, for a state that this version doesn't know, and where the
// sentence names a cloud that this computer doesn't.
class EnclaveCard : public bot::AttentionCard {
 public:
  struct Acts {
    // on the page's own controller
    std::function<void(std::function<void(const EnclaveController&)>)> act;
    // whether this computer's password can be asked for now (Screen::CanAskPassword)
    std::function<bool()> canAskPassword;
    std::function<void(const std::string& machine)> machines;
    // the storage's moves; none on that page itself
    std::function<void()> move;
  };
  explicit EnclaveCard(Acts acts);
  // `offersUnlock` is false on a page that has the button already.
  void Show(const EnclaveSnapshot* now, bool offersUnlock = true);

 private:
  const Acts acts_;
};

// The controller for a page's Hold.
EnclaveController OpenEnclave(const urnet::Sidecar& sidecar, const urnet::Api& api);

}  // namespace urnw::sidecar::storage
