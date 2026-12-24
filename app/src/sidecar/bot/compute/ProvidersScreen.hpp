// The model providers (T60): who the network's calls go to, by what needs attention, and
// one of them beside the list or over it: its state, who decided it, what can be decided
// now, and each call that went past a budget. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "sidecar/WindowedList.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/ProviderParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class ProvidersScreen final : public BotScreen<urnet::SidecarModelProvidersViewController,
                                               urnet::SidecarModelProvidersSnapshot> {
 public:
  // The route's argument is the provider whose page opens, "" for the list.
  ProvidersScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarModelProvidersSnapshot* snapshot) override;

 private:
  struct State {
    std::string id;
    Gtk::Label* title = nullptr;
    KeyedGroup* rows = nullptr;
  };
  void DrawList(const urnet::SidecarModelProvidersSnapshot* snapshot);
  void DrawOpen(const urnet::SidecarModelProvidersSnapshot& snapshot);
  void DrawCall(Row& row, const urnet::SidecarModelOverrunRow& call);

  const ProviderAct act_;
  bool asked_ = false;
  std::string openName_;

  MessageCard failed_;
  HeadRead read_;
  Gtk::Label* none_ = nullptr;
  std::vector<State> states_;
  Gtk::Label* admins_ = nullptr;
  Gtk::Label* hardwareTitle_ = nullptr;
  KeyedGroup hardware_;
  Gtk::Label* never_ = nullptr;

  Column head_;
  MessageCard openFailed_;
  ProviderQuestion question_;
  KeyedGroup state_;
  Gtk::Label* note_ = nullptr;
  Foot answers_;
  Gtk::Label* total_ = nullptr;
  HeadRead callsRead_;
  WindowedList<urnet::SidecarModelOverrunRow> calls_;

  std::unique_ptr<ProviderAsk> ask_;
};

}  // namespace urnw::sidecar::bot
