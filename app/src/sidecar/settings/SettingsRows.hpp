// The rows the sidecar adds to Settings, in titled groups (UI-86). Which rows, in what
// order and under which group is the sdk's (ShellState::settingsRows); here are their
// names, and which have a page in this app. The page they stand on is today's
// (SettingsPage::ShowSidecarRows).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/Navigation.hpp"
#include "sidecar/ShellState.hpp"

namespace urnw::sidecar {

struct SettingsRow {
  std::string title;
  Route route;

  bool operator==(const SettingsRow& other) const {
    return title == other.title && route == other.route;
  }
};
struct SettingsGroup {
  std::string title;
  std::vector<SettingsRow> rows;

  bool operator==(const SettingsGroup& other) const {
    return title == other.title && rows == other.rows;
  }
};

// The groups of `rows`, each row that opens a page of this app. A row of a group
// that has no title stays where today's app has it, and isn't among these. `toConfirm`: the
// way to the settings that wait since a device was removed stands first, with the approvals
// and how many they are. 0: none waits, and its page only says what isn't used any more.
std::vector<SettingsGroup> SettingsGroupsOf(const std::vector<ShellRow>& rows,
                                            const std::function<bool(const Route&)>& hasScreen,
                                            std::optional<int64_t> toConfirm = {});

}  // namespace urnw::sidecar
