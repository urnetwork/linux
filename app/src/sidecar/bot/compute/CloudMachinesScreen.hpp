// The machines in a cloud account of the person's own that this device manages (CL10), and
// one of them beside the list or over it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/CloudWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// Asks before a machine is deleted. One that holds the network's storage says so, offers
// to move it, and takes a second yes.
class CloudDelete : public LiveSheet {
 public:
  CloudDelete(Gtk::Widget& over, const urnet::SidecarCloudMachine& machine,
              std::function<void()> move, std::function<void(bool withStore)> confirmed,
              std::function<void()> left);

 private:
  bool withStore_ = false;
  KeyedGroup store_;
};

class CloudMachinesScreen final : public BotScreen<urnet::SidecarCloudMachinesViewController,
                                                   urnet::SidecarCloudMachinesSnapshot> {
 public:
  // The route's argument is the machine whose page opens, "" for the list.
  CloudMachinesScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarCloudMachinesSnapshot* snapshot) override;

 private:
  using Snapshot = urnet::SidecarCloudMachinesSnapshot;

  void DrawList(const Snapshot* snapshot);
  void DrawMachine(const Snapshot& snapshot);
  void DrawSize(const Snapshot& snapshot);
  void DrawPick();
  void DrawFoot(const Snapshot* snapshot);

  bool asked_ = false;
  std::optional<Snapshot> shown_;

  MessageCard notice_;
  HeadRead read_;
  KeyedGroup machines_;
  KeyedGroup new_;

  MessageCard openNotice_;
  MessageCard signIn_;
  Gtk::Label* stoppedBy_ = nullptr;
  HeadRead machineRead_;
  KeyedGroup state_;
  FactsCard facts_;
  Gtk::Label* label_ = nullptr;
  Gtk::Label* bills_ = nullptr;
  KeyedGroup size_;

  std::string picking_;
  std::unique_ptr<CloudPick> pick_;
  std::unique_ptr<CloudDelete> deleting_;
  bool asksDelete_ = false;
  std::string menu_;
};

}  // namespace urnw::sidecar::bot
