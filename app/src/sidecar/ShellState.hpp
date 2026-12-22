// What the five-section shell draws, as plain values: whether it is open, where
// the sidecar stands, the sections' badges, Account's rows and the migration bar
// (DESIGN-UI.md ST1). All of it is the sdk's shell controller's to decide; this is
// the form its snapshot takes on the main loop.
//
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace urnw::sidecar {

struct Badge {
  std::string section;  // its id
  int64_t count = 0;    // 0 shows none
  bool over = false;    // more than the count: "40+"

  bool operator==(const Badge& other) const {
    return section == other.section && count == other.count && over == other.over;
  }
};

struct MigrationBar {
  // none, waiting, moving, skipped, outside; a kind this app has no words for
  // shows nothing
  std::string kind = "none";
  int64_t repoCount = 0;
  int64_t byteCount = 0;
  int64_t movedByteCount = 0;
  std::string repoName;    // of a skipped one
  std::string holderName;  // the device that has them
  std::string destinationName;

  bool operator==(const MigrationBar& other) const {
    return kind == other.kind && repoCount == other.repoCount && byteCount == other.byteCount &&
           movedByteCount == other.movedByteCount && repoName == other.repoName && holderName == other.holderName &&
           destinationName == other.destinationName;
  }
};

struct ShellState {
  bool open = false;
  // the sidecar's state and reason ids (StateWords.hpp)
  std::string state = "off";
  std::string reason;
  std::vector<Badge> badges;
  MigrationBar bar;
  // Advanced Mode is on: Account's list has Developer
  bool developer = false;

  bool operator==(const ShellState& other) const {
    return open == other.open && state == other.state && reason == other.reason &&
           badges == other.badges && bar == other.bar &&
           developer == other.developer;
  }
  bool operator!=(const ShellState& other) const { return !(*this == other); }
};

// What a badge shows: "7", "99+", "40+" where there are more, and "" for none.
inline std::string BadgeText(const Badge& badge) {
  constexpr int64_t kMost = 99;
  if (badge.count <= 0) return "";
  if (badge.count > kMost) return std::to_string(kMost) + "+";
  return std::to_string(badge.count) + (badge.over ? "+" : "");
}

}  // namespace urnw::sidecar
