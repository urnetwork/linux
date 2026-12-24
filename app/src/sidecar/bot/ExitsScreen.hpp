// Where calls to the models leave from (T24): for all of them, or for one provider with
// a way of its own. A way that is refused stays in sight with why, and what the company
// that runs the model sees of it is said whole. The row that opens it is the picker's
// (T4). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class ExitsScreen final : public BotScreen<urnet::SidecarModelSettingsViewController,
                                           urnet::SidecarModelSettingsSnapshot> {
 public:
  // The route: the provider, "" for all, and the way of its that is away, where a call
  // waits on that (ExitsRoute).
  ExitsScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarModelSettingsSnapshot* snapshot) override;

 private:
  bool opened_ = false;
  bool shownOnce_ = false;  // the ways were there to choose from
  Filters* providers_ = nullptr;
  Gtk::Label* tee_ = nullptr;
  MessageCard failed_;
  KeyedGroup rows_;
  HeadRead read_;
};

}  // namespace urnw::sidecar::bot
