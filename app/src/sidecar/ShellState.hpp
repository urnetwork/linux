// What the five-section shell draws, as plain values: whether it is open, where
// the sidecar stands, the sections' badges and which of them are at work, the rows
// the sidecar adds to Settings and the migration bar (DESIGN-UI.md Tabs, ST1). The
// sdk's shell controller decides them (sdk/sidecar_shell_view_controller.go);
// TakeShell reads its snapshot into this form.
//
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "sidecar/KitRules.hpp"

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
  // none, waiting, moving, outside, skipped, countdown, ends, plan_end, offer
  std::string kind = "none";
  int64_t repoCount = 0;
  int64_t byteCount = 0;
  int64_t movedByteCount = 0;
  std::string holderName;  // the device or provider that has them
  std::string destinationName;
  std::vector<std::string> skippedRepoNames;
  int64_t daysLeft = 0;
  std::string action;  // move, open, review, or "" for no button
  std::string screen;  // what the button opens (Navigation.hpp RouteOfScreen)
  std::string text;    // a plan's end and an offer, as the sdk says them

  bool operator==(const MigrationBar& other) const {
    return kind == other.kind && repoCount == other.repoCount && byteCount == other.byteCount &&
           movedByteCount == other.movedByteCount && holderName == other.holderName &&
           destinationName == other.destinationName && skippedRepoNames == other.skippedRepoNames &&
           daysLeft == other.daysLeft && action == other.action && screen == other.screen &&
           text == other.text;
  }
};

// A row the sidecar adds to Settings.
struct ShellRow {
  std::string id;
  std::string group;     // approvals, privacy, devices, agents, or "" where it stands alone
  bool enabled = false;  // this build has its screen

  bool operator==(const ShellRow& other) const {
    return id == other.id && group == other.group && enabled == other.enabled;
  }
};

// Something else on this computer that keeps the account's sign-in where other programs read
// it (the daemon snapshot's readable_sign_ins).
struct ReadableSignIn {
  std::string kind;          // app, extension
  std::string browser;       // "" for not known
  std::string cleanVersion;  // "" while none is out
  bool off = false;          // the extension is turned off

  bool operator==(const ReadableSignIn& other) const {
    return kind == other.kind && browser == other.browser && cleanVersion == other.cleanVersion &&
           off == other.off;
  }
};

// Where a link lands: the tab to show, "" for the one shown, and the screens over it.
struct Landing {
  std::string tab;
  std::vector<std::string> screens;
};

// How locked keys stand (the daemon snapshot's fields): the store that holds the key, what
// keeps it away, whether only the person's passphrase opens them, and the seconds until
// one is taken.
struct KeyLock {
  std::string store;
  std::string wait;
  bool needsPass = false;
  int64_t retryAfterSeconds = 0;

  bool operator==(const KeyLock& other) const {
    return store == other.store && wait == other.wait && needsPass == other.needsPass &&
           retryAfterSeconds == other.retryAfterSeconds;
  }
};

struct ShellState {
  bool open = false;
  // the sidecar's state and reason ids (StateWords.hpp)
  std::string state = "off";
  std::string reason;
  // where there is no sidecar: the one thing that helps, what is being done about
  // it, and why the last try failed, as ids
  std::string action;
  std::string busy;
  std::string actionError;
  // the limit of the network behind actionError, in words, "" for another reason
  std::string actionLimit;
  // why the person signed in now has none, as Support's form names it; "" with one
  std::string helpReason;
  KeyLock lock;
  bool inApp = false;  // the daemon is this app's own, not the person's ur
  // this computer is out of the network and still keeps its storage: a row leads to its page
  bool signedOutStorage = false;
  std::vector<ReadableSignIn> readableSignIns;
  std::vector<Badge> badges;
  std::vector<std::string> working;  // the ids of the sections whose icon moves
  std::vector<std::string> needing;  // of those with a dot: an agent waits for the person
  std::vector<ShellRow> settingsRows;
  MigrationBar bar;
  // the network uses something that this version doesn't know (owner decision 1264)
  bool updateRequired = false;
  // the network has as many devices connected as its plan allows, so this one isn't: the
  // words of the line over every section, "" for none
  std::string deviceLimit;
  // what would be lost with this device alone (SidecarShellWarning*), "" for nothing
  std::string warning;
  // "Bring this device's files in" is to open by itself now
  bool opensStorageJoin = false;
  // Advanced Mode is on: Account's list has Developer
  bool developer = false;

  bool operator==(const ShellState& other) const {
    return open == other.open && state == other.state && reason == other.reason &&
           action == other.action && busy == other.busy && actionError == other.actionError &&
           actionLimit == other.actionLimit &&
           helpReason == other.helpReason && lock == other.lock && inApp == other.inApp &&
           signedOutStorage == other.signedOutStorage &&
           readableSignIns == other.readableSignIns &&
           badges == other.badges && working == other.working && needing == other.needing &&
           settingsRows == other.settingsRows && bar == other.bar &&
           updateRequired == other.updateRequired && deviceLimit == other.deviceLimit &&
           warning == other.warning && opensStorageJoin == other.opensStorageJoin &&
           developer == other.developer;
  }
  bool operator!=(const ShellState& other) const { return !(*this == other); }
};

// Whether that warning stands over the page in sight: on Storage each of them, and on Burner's
// own first page the one that a recovery code ends.
inline bool WarnsOver(const std::string& warning, const std::string& screen,
                      bool firstOfBurner) {
  if (warning.empty()) return false;
  return screen == "ST3" || (firstOfBurner && warning == "only_device");
}

// Whether the line about storage in a cloud computer that needs the person stands over the
// page in sight. Storage and the page of the move say it themselves.
inline bool SaysEnclaveOver(const std::string& screen) {
  return screen != "ST3" && screen != "ST7";
}

// Reads the shell controller's snapshot (any type with its fields) into `state`,
// all but `open`, which the host has from the controller itself.
template <typename Snapshot>
void TakeShell(ShellState& state, const Snapshot& shell) {
  state.badges.clear();
  state.working.clear();
  state.needing.clear();
  if (shell.tabs) {
    for (const auto& tab : *shell.tabs) {
      if (tab.has_badge) state.badges.push_back({tab.id, tab.badge_count, tab.badge_over});
      if (tab.working) state.working.push_back(tab.id);
      if (tab.needs_you) state.needing.push_back(tab.id);
    }
  }
  state.warning = shell.warning_id;
  state.updateRequired = shell.update_required;
  state.opensStorageJoin = shell.opens_storage_join;
  state.settingsRows.clear();
  if (shell.settings_rows) {
    for (const auto& row : *shell.settings_rows) {
      state.settingsRows.push_back({row.id, row.group_id, row.enabled});
    }
  }
  state.bar = {};
  if (shell.bar && shell.bar->kind_id != "none") {
    const auto& bar = *shell.bar;
    state.bar = {bar.kind_id,          bar.repo_count,  bar.byte_count,
                 bar.moved_byte_count, bar.holder_name, bar.destination_name,
                 bar.skipped_repo_names ? *bar.skipped_repo_names : std::vector<std::string>{},
                 bar.days_left, bar.action_id,   bar.screen_id,
                 {}};
  }
}

// What a badge shows: "7", "40+" where there are more, and "" for none.
inline std::string BadgeText(const Badge& badge) {
  if (badge.count <= 0) return "";
  return CountText(badge.count) + (badge.over ? "+" : "");
}

}  // namespace urnw::sidecar
