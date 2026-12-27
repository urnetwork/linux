// What Bridge shows of the network besides its endpoints: what is on each device, the
// enclave and the harnesses of the open one, and New enclave under the list. No rule is made
// here: each of them says what the snapshot says. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/Screen.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// What is on a device, the most used first: "Codex, api.example.net, 2 more".
std::string BridgeHolds(const urnet::SidecarBridgeDeviceRow& device);
// The Go apps that run there, a line of its own; "" for none.
std::string BridgeGoApps(const urnet::SidecarBridgeDeviceRow& device);
// An enclave's state at the end of its row, and nothing where it couldn't be asked. False
// for a device that is no enclave of this person's.
bool ShowEnclaveState(Row& row, const urnet::SidecarBridgeDeviceRow& device);
// Why one tap wasn't enough, for the form that opened in its place; "" where the form says
// it by itself.
std::string EnclaveFormWhy(const std::string& whyFormId);

// One harness of a device, or in `session` one session of such a harness, by its own text: the
// sheet that lists them bears the harness's name. `open` hears a press, where one opens something.
void ShowBridgeHarness(Row& row, const urnet::SidecarBridgeHarness& harness, bool session,
                       const std::function<void(const urnet::SidecarBridgeHarness&)>& open);

// The enclave and the harnesses of the open device (BR2), over its public names.
class DeviceNetwork {
 public:
  using Harness = urnet::SidecarBridgeHarness;
  using Enclave = urnet::SidecarBridgeEnclave;

  std::function<void(const Harness&)> onHarness;
  std::function<void(const Enclave&)> onStop;
  std::function<void(const Enclave&)> onDelete;
  // to choose how it reaches the internet
  std::function<void(const Enclave&)> onInternet;
  std::function<void(const Enclave&, bool on)> onProviderKeys;
  std::function<void()> onSupport;

  void Place(Column& page);
  // Null where no device is open.
  void Show(const urnet::SidecarBridgeSnapshot* snapshot);

 private:
  void ShowEnclave(const Enclave* enclave);
  void ShowInternet(Row& row, const Enclave& enclave);
  void ShowDelete(const Enclave* enclave);
  void ShowHarnesses(const std::vector<Harness>& harnesses);

  Gtk::Label* enclaveTitle_ = nullptr;
  KeyedGroup enclave_;
  Gtk::Label* holder_ = nullptr;
  KeyedGroup delete_;
  Gtk::Label* harnessTitle_ = nullptr;
  KeyedGroup harnesses_;
};

// The ways that an enclave can reach the internet, the chosen one marked. `choose` hears the
// key of the one that was pressed.
void ShowInternetWays(KeyedGroup& ways, const urnet::SidecarBridgeInternet& internet,
                      const std::function<void(const std::string& key)>& choose);
// The way that was asked for, and what follows from it.
std::vector<std::string> InternetQuestion(const urnet::SidecarBridgeInternet& internet);

// New enclave: the button, always the same, and under it all that one tap spends, where one
// tap is enough.
class NewEnclave : public Gtk::Box {
 public:
  NewEnclave(std::function<void(int64_t version)> make, std::function<void()> cancel);
  void Show(const urnet::SidecarBridgeNewEnclave& value);

 private:
  const std::function<void(int64_t version)> make_;
  int64_t version_ = 0;
  Gtk::Button* button_ = nullptr;
  Gtk::Label* said_ = nullptr;
  Gtk::Button* cancel_ = nullptr;
  WrapBox spends_;
  Gtk::Label* month_ = nullptr;
  Gtk::Label* holder_ = nullptr;
  std::string drawn_;
};

}  // namespace urnw::sidecar::account
