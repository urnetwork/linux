// One of the person's own provider keys (A8): what it asks of them first, then its month,
// its models, the programs that may use it, and what it was used for. The route's argument is
// the key. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <string>

#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/ProviderKeySheet.hpp"

namespace urnw::sidecar::bot {

class ProviderKeyScreen final : public BotScreen<urnet::SidecarProviderKeysViewController,
                                                 urnet::SidecarProviderKeysSnapshot> {
 public:
  ProviderKeyScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarProviderKeysSnapshot* snapshot) override;

 private:
  using Snapshot = urnet::SidecarProviderKeysSnapshot;
  using KeyRow = urnet::SidecarProviderKeyRow;

  void DrawAbsent(const Snapshot& snapshot);
  void DrawPage(const Snapshot& snapshot);
  void DrawNotices(const KeyRow& key, bool free);
  Gtk::Widget* MakeNotice(const std::string& notice, const KeyRow& key, bool free);
  void DrawUsage(const urnet::SidecarProviderKeyPage& page);

  bool asked_ = false;    // for the route's key, once the keys were read
  bool allTime_ = false;  // the usage's window
  std::string notices_;   // what the notices were made of
  std::optional<Snapshot> shown_;

  ProviderKeysAct act_;
  HeadRead read_;
  MessageCard removed_;
  KeyErrorView error_;
  KeyedGroup absent_;
  Column page_;
  Gtk::Box noticesBox_{Gtk::Orientation::VERTICAL, 12};
  Row spent_;
  Row limit_;
  Gtk::Label* unsettled_ = nullptr;
  Gtk::Label* limitNote_ = nullptr;
  Gtk::Label* modelsTitle_ = nullptr;
  KeyedGroup models_;
  Gtk::Label* programsTitle_ = nullptr;
  KeyedGroup programs_;
  Gtk::Label* programsNote_ = nullptr;
  HeadRead usageRead_;
  Choice* window_ = nullptr;
  KeyedGroup usage_;
  Row* sees_ = nullptr;
  std::unique_ptr<ProviderKeySheet> sheet_;
};

}  // namespace urnw::sidecar::bot
