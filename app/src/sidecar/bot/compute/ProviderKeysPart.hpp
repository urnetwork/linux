// The person's own provider keys under their plans (A7): a row for each provider and for
// each address they added, with Connect or the way to the key's page. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>

#include "sidecar/bot/compute/ProviderKeySheet.hpp"

namespace urnw::sidecar::bot {

class ProviderKeysPart : public Column {
 public:
  // `act` reaches the controller, `open` the page of a key.
  ProviderKeysPart(ProviderKeysAct act, std::function<void(const std::string& key)> open);
  void Show(const urnet::SidecarProviderKeysSnapshot* snapshot);

 private:
  void DrawRow(Row& row, const urnet::SidecarProviderKeyRow& key, bool free);

  const ProviderKeysAct act_;
  const std::function<void(const std::string&)> open_;
  MessageCard removed_;
  KeyErrorView error_;
  HeadRead read_;
  KeyedGroup keys_;
  KeyedGroup another_;
  std::unique_ptr<ProviderKeySheet> sheet_;
};

// What removing can't do: the key works until its provider deletes it.
void ShowRemovedKey(MessageCard& card, const urnet::SidecarProviderKeysSnapshot* snapshot,
                    const ProviderKeysAct& act, std::function<void()> then = {});

}  // namespace urnw::sidecar::bot
