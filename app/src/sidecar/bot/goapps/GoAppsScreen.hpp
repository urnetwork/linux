// The Go apps on a page of their own, which the Programs page leads to where more than a
// hundred programs stand on it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/goapps/GoAppHost.hpp"
#include "sidecar/bot/goapps/GoAppNew.hpp"
#include "sidecar/bot/goapps/GoAppsGroup.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class GoAppsScreen final
    : public GoAppHost<
          BotScreen<urnet::SidecarGoAppsViewController, urnet::SidecarGoAppsSnapshot>> {
 public:
  GoAppsScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarGoAppsSnapshot* snapshot) override;
  void DrawParts() override;
  void OnInner() override;

 private:
  void OpenOf(const std::string& key) { OpenGoApp(key, group_.NameOf(key)); }

  GoAppsGroup group_;
  GoAppNew new_;
  std::string parts_ = "none yet";
};

}  // namespace urnw::sidecar::bot
