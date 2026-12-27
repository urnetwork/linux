// The machines in a cloud account of the person's own that this device manages (CL10), and
// one of them beside the list or over it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/CloudParts.hpp"
#include "sidecar/bot/compute/CloudWords.hpp"
#include "sidecar/bot/compute/TiersPage.hpp"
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

// Takes a machine off the list that the person deleted in the cloud's own console. It deletes
// nothing, so it names the machine: nothing here shows one that still runs and costs money.
class CloudRemoved : public LiveSheet {
 public:
  CloudRemoved(Gtk::Widget& over, const urnet::SidecarCloudMachine& machine,
               std::function<void(bool withStore)> confirmed, std::function<void()> left);

 private:
  bool withStore_ = false;
  FactsCard facts_;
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

  void DrawUnfinished(const Snapshot* snapshot);
  void DrawList(const Snapshot* snapshot);
  void DrawMachine(const Snapshot& snapshot);
  void DrawSize(const Snapshot& snapshot);
  void DrawPick();
  void DrawFoot(const Snapshot* snapshot);
  void AskForget(const std::string& key);

  bool asked_ = false;
  std::optional<Snapshot> shown_;

  // each enclave whose making was cut off, with its Delete until it is gone
  Gtk::Box unfinished_{Gtk::Orientation::VERTICAL, 12};
  std::vector<std::pair<std::string, AttentionCard*>> cards_;
  std::string said_;  // what a card said last of the machine that is open

  MessageCard notice_;
  CloudPartsCard left_;  // of the machine that was deleted
  MessageCard leftIndexer_;
  HeadRead read_;
  KeyedGroup machines_;
  KeyedGroup new_;

  MessageCard openNotice_;
  MessageCard signIn_;
  CloudLink link_{[this](const std::string& link) {
    Act([link](const urnet::SidecarCloudMachinesViewController& c) { c.setConsoleLink(link); });
  }};
  KeyedGroup gone_;
  Gtk::Label* stoppedBy_ = nullptr;
  HeadRead machineRead_;
  MessageCard unchecked_;
  KeyedGroup state_;
  MessageCard emptied_;
  CloudPartsCard parts_;
  FactsCard facts_;
  Gtk::Label* label_ = nullptr;
  Gtk::Label* bills_ = nullptr;
  KeyedGroup size_;

  std::string picking_;
  std::unique_ptr<CloudPick> pick_;
  // the machine that is asked about, "" for none
  std::string deletes_;
  std::unique_ptr<CloudDelete> deleting_;
  std::string removes_;
  std::unique_ptr<CloudRemoved> removing_;
  // over the start of an enclave, until the page of the privacy tiers is accepted
  std::unique_ptr<TiersTask> tiers_;
  std::string menu_;
};

}  // namespace urnw::sidecar::bot
