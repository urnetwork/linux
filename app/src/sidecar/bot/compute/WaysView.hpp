// Where calls to the models leave from (T24): for all of them, or for one provider with
// a way of its own. The ways stand under what the company that runs the model would see,
// which is said once and read before one is chosen; a way that is refused stays in sight
// with why. Over the settings of models (T49) and by itself. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <array>
#include <functional>
#include <string>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

using ModelSettingsAct =
    std::function<void(std::function<void(const urnet::SidecarModelSettingsViewController&)>)>;

class WaysView : public Column {
 public:
  explicit WaysView(ModelSettingsAct act);
  // A snapshot, or null where there is no controller to be had.
  void Show(const urnet::SidecarModelSettingsSnapshot* snapshot);

 private:
  struct Seen {
    Gtk::Label* title = nullptr;
    KeyedGroup* ways = nullptr;
  };

  const ModelSettingsAct act_;
  Filters* providers_ = nullptr;
  Gtk::Label* tee_ = nullptr;
  HeadRead read_;
  std::array<Seen, 4> seen_;  // a place for each thing a company can see
};

}  // namespace urnw::sidecar::bot
