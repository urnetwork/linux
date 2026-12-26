// The settings that wait for the person since one of their devices was removed: it may have
// written them last, so each holds at its stricter value until they confirm it. Here are its
// words, for the page and for a run's question, and the way to the page from other ones.
// What waits, what holds and what may be chosen is the sdk's
// (sidecar_settings_to_confirm_view_controller.go).
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>

#include <sigc++/sigc++.h>

#include "sidecar/Following.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {

// The page's name as a route.
inline constexpr const char* kToConfirm = "settings_to_confirm";

// A setting by its own page's name, and one that this version doesn't know by its key.
std::string ToConfirmLabel(const std::string& key);
// What the setting of `key` is set to; one with several fields has a line for each.
std::string ToConfirmValue(const std::string& key,
                           const std::optional<urnet::SidecarSettingValue>& value);
// Whose the other value is.
std::string ToConfirmTheirs(const urnet::SidecarSettingToConfirm& setting);
// Why it waits, "" for a reason that this version doesn't know.
std::string ToConfirmReason(const urnet::SidecarSettingToConfirm& setting);
// What it holds, the other value where there is one, and why it waits, in lines.
std::string ToConfirmLines(const urnet::SidecarSettingToConfirm& setting);
// What the Bot can't do until the person answered, "" for nothing.
std::string ToConfirmModels(bool models, bool remoteModels);

// Tells the host what waits, for as long as the shell is open.
class ToConfirmFollower {
 public:
  explicit ToConfirmFollower(Host& host);
  ~ToConfirmFollower();

 private:
  Host& host_;
  sigc::connection attached_;
  Following<urnet::SidecarSettingsToConfirmViewController, urnet::SidecarSettingsToConfirmSnapshot>
      following_;
};

// The row on another page that opens this one, hidden while nothing waits. `forModels`: only
// while the Bot's models wait for it too.
class ToConfirmRow : public KeyedGroup {
 public:
  explicit ToConfirmRow(const ScreenContext& context, bool forModels = false);
  ~ToConfirmRow() override;

 private:
  void Draw();

  const ScreenContext context_;
  const bool forModels_;
  sigc::connection changed_;
};

}  // namespace urnw::sidecar::settings
