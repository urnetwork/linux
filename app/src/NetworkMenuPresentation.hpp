// The tray menu's network rows (owner, 2026-12-01: "can the desktop menu bar
// apps show the peer clients and active listeners on the network in the menu,
// similar to the tailscale menu bar apps?"; sidecar DESIGN-UI.md D1 to D4):
// this device, the Devices, Listeners and Programs submenus. The sdk's
// NetworkMenuViewController decides what is listed, in what order, what a row
// copies and when anything is read: SdkHost opens it on the account api and
// tells it when the menu opens and closes, and it reads the devices at most
// once a minute, only while the menu is open. This header holds only how a
// snapshot reads as menu rows and the store's words for them, as the windows
// app's NetworkMenuPresentation.h and the apple app's NetworkMenuSection say
// them.
//
// Pure, with no GTK, GLib or sdk header, so
// tests/NetworkMenuPresentationTest.cpp runs it anywhere; SdkHost copies the
// sdk's snapshot into the plain values below, and Tray serves the rows.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "RunCounts.hpp"

namespace urnw {
namespace networkmenu {

// The sdk's spellings (sdk network_menu_view_controller.go), here so this
// header needs no sdk header.
inline constexpr const char* kErrorSignInRequired = "sign_in_required";
inline constexpr const char* kListenersUnavailable = "unavailable";
inline constexpr const char* kListenersLoading = "loading";
inline constexpr const char* kListenersReviewInApp = "review_in_app";
inline constexpr const char* kListenersShown = "shown";
inline constexpr const char* kListenersFailed = "failed";
inline constexpr const char* kProgramsUnavailable = "unavailable";
inline constexpr const char* kProgramsSignedOut = "signed_out";
inline constexpr const char* kProgramsLoading = "loading";
inline constexpr const char* kProgramsShown = "shown";
inline constexpr const char* kProgramsEmpty = "empty";
inline constexpr const char* kProgramsFailed = "failed";
inline constexpr const char* kBadgeBlocked = "blocked";
inline constexpr const char* kBadgeSharedPort = "shared_port";
inline constexpr const char* kBadgeNotFromHere = "not_from_here";
inline constexpr const char* kBadgeNoAddress = "no_address";
inline constexpr const char* kBadgeWaiting = "waiting";
inline constexpr const char* kBadgeOffline = "offline";

// A line the menu shows: a store key and its English (the gettext msgid).
struct Text {
  const char* key;
  const char* english;
};

inline constexpr Text kThisDeviceText{"manage_devices_this_device", "This device"};
inline constexpr Text kDevicesText{"devices", "Devices"};
inline constexpr Text kLoadingText{"loading", "Loading..."};
inline constexpr Text kSignInRequiredText{"manage_devices_sign_in_required",
                                          "Sign in again to manage devices."};
inline constexpr Text kLoadFailedText{"manage_devices_load_failed", "Couldn't load your devices."};
inline constexpr Text kNoneText{"none", "None"};
inline constexpr Text kPairText{"network_menu_pair_device", "Pair a device…"};
inline constexpr Text kPairHelp{"network_menu_pair_in_app",
                                "Open pairing on both devices and confirm that the numbers match."};
inline constexpr Text kStorageText{"account_storage", "Storage"};
inline constexpr Text kBridgeText{"account_bridge", "Bridge"};
inline constexpr Text kOfflineText{"network_menu_offline", "Offline"};
inline constexpr Text kListenersText{"network_menu_listeners", "Listeners"};
inline constexpr Text kThreadTitle{"bot_thr_title", "Left open"};
inline constexpr Text kThreadZero{"bot_thr_zero", "Nothing left behind"};
inline constexpr Text kThreadKept{"kept_title", "Unsaved work"};
inline constexpr Text kThreadKeptUnread{"bot_thr_kept_unread", "Couldn’t check for unsaved work"};
inline constexpr Text kThreadUnavailable{"bot_thr_unavailable", "Unavailable"};
inline constexpr Text kProgramsText{"bot_programs_title", "Programs"};
inline constexpr Text kNoProgramsText{"network_menu_programs_empty", "No programs running"};
inline constexpr Text kProgramsFailedText{"programs_failed", "Couldn't load your programs."};
inline constexpr Text kReviewInAppText{"network_menu_review_in_app", "Review in app"};
inline constexpr Text kBlockedText{"blocked", "Blocked"};
inline constexpr Text kSharedPortText{"network_menu_badge_shared_port", "Shared port"};
inline constexpr Text kNotFromHereText{"network_menu_badge_not_from_here", "Not from here"};
inline constexpr Text kNoAddressText{"network_menu_badge_no_address", "No address"};
inline constexpr Text kWaitingText{"network_menu_badge_waiting", "Waiting"};

// The separator between a line's parts, the sessions screen's.
inline constexpr const char* kSeparator = " · ";

// One NetworkMenuDevice in plain values.
struct Device {
  // never empty: the sdk names an unnamed device by its spec or id
  std::string name;
  // "macOS", "Android", ...; empty when its spec names none
  std::string platform;
  bool online = false;
  // what a click copies
  std::string copyText;
  bool paired = false;
};

// One NetworkMenuListenerEntry in plain values.
struct ListenerEntry {
  // what a client dials: ip:port, a tls name:port, or a socket name
  std::string address;
  // the listing device's words for it; may be empty
  std::string description;
  // sidecar's badge for this device, "reachable" or one of the kBadge words
  std::string badge;
  // the rule the badge names; may be empty
  std::string rule;
  std::string copyText;
  std::string kind{};
};

// One NetworkMenuListenerGroup in plain values.
struct ListenerGroup {
  std::string deviceName;
  bool thisDevice = false;
  // the device's own badge; empty for none
  std::string badge;
  // this desktop's own list waits for the person to confirm it in the app
  bool reviewInApp = false;
  std::vector<ListenerEntry> entries;
};

// The sdk selects running programs and those waiting on the person, puts
// Needs you first, orders each group by name and limits the menu to twenty.
struct Program {
  std::string id;
  std::string name;
  std::string busy;
  int64_t needsYouCount = 0;
  std::string progressKind;
  int64_t finished = 0;
  int64_t failed = 0;
  int64_t open = 0;
  int64_t total = 0;
  std::string unit;
  int64_t done24h = 0;
  bool hasDone24h = false;
  int64_t timeLeftSeconds = 0;
  bool hasTimeLeft = false;
  std::string ended;
  // what its run did so far, for the kind "none"; none where its device doesn't say
  std::optional<RunCounts> counts;
};

// One NetworkMenuSnapshot in plain values; `active` is false with no
// controller (no one signed in).
struct Snapshot {
  bool active = false;
  bool hasThisDevice = false;
  Device thisDevice;
  // online ones first, as the sdk orders them
  std::vector<Device> peers;
  int64_t peerOverflowCount = 0;
  bool loaded = false;
  bool showPairDevice = false;
  bool showSyncStatus = false;
  bool syncOffline = false;
  std::string syncHolder;
  int32_t syncWaitingCount = 0;
  // a NetworkMenuError constant, "" after a success
  std::string errorId;
  // a NetworkMenuListeners constant
  std::string listenersState = kListenersUnavailable;
  std::vector<ListenerGroup> listenerGroups;
  int64_t listenerOverflowCount = 0;
  std::string programsState = kProgramsUnavailable;
  std::vector<Program> programs;
  int64_t programOverflowCount = 0;
  std::string threadsState;
  int64_t threadQuestions = 0;
  int64_t threadWork = 0;
  int64_t threadProblems = 0;
  bool threadAmber = false;
  int64_t threadVersion = 0;
  std::string threadKept;  // of folders with unsaved work: "kept", "unread", or neither
  bool threadNothingLeft = false;
};

// What the platform lends the words: the catalog (T_ at run time), and the
// last line of a long submenu, which the platform looks up with TN_
// ("network_menu_more", "{} more"), the count filled in.
struct Words {
  std::function<std::string(const Text&)> lookup;
  std::function<std::string(int64_t count)> more;
  std::function<std::string(int64_t count)> questions;
  std::function<std::string(int64_t count)> unmerged;
  std::function<std::string(int64_t count)> problems;
  std::function<std::string(const Snapshot&)> sync;
  std::function<std::string(const Program&)> progress;
  std::string paired = "paired";
  std::function<std::string(size_t)> pairedTitle;
  std::function<std::string(const std::string&)> store;
};

enum class RowKind {
  // says something; a click does nothing
  Label,
  // a click copies copyText
  Copy,
  // a click opens the window
  OpenApp,
  Separator,
};

// The app destination is typed. Never parse a label as a command or URL.
enum class Screen { Bridge, Storage, PairedDevices, Programs, Program, Threads };

struct Link {
  Screen screen = Screen::Bridge;
  std::string title;
  std::vector<std::string> lines;
  std::string programId{};
  int64_t threadVersion = 0;

  bool operator==(const Link& other) const {
    return screen == other.screen && title == other.title && lines == other.lines &&
           programId == other.programId && threadVersion == other.threadVersion;
  }
};

struct Row {
  RowKind kind = RowKind::Label;
  std::string label;
  std::string copyText;
  Link link{};
};

// The menu's network rows: the rows above the submenus, then the three
// submenus.
struct Menu {
  // shown at all: someone is signed in
  bool active = false;
  // "This device", then its row, which copies; empty before the first read
  std::vector<Row> top;
  std::string devicesTitle;
  std::vector<Row> devices;
  // the Listeners submenu, only where sidecar's listeners are
  bool showsListeners = false;
  std::string listenersTitle;
  std::vector<Row> listeners;
  bool showsPrograms = false;
  std::string programsTitle;
  std::vector<Row> programs;
  std::vector<Row> leftOpen;
};

// A badge's words; empty for plainly reachable and for a badge this build
// doesn't know.
inline std::string BadgeText(const std::string& badge, const Words& words) {
  if (badge == kBadgeBlocked) return words.lookup(kBlockedText);
  if (badge == kBadgeSharedPort) return words.lookup(kSharedPortText);
  if (badge == kBadgeNotFromHere) return words.lookup(kNotFromHereText);
  if (badge == kBadgeNoAddress) return words.lookup(kNoAddressText);
  if (badge == kBadgeWaiting) return words.lookup(kWaitingText);
  if (badge == kBadgeOffline) return words.lookup(kOfflineText);
  return std::string();
}

// "Laptop — macOS", or the name alone.
inline std::string DeviceLabel(const Device& device) {
  if (device.platform.empty()) return device.name;
  return device.name + " — " + device.platform;
}

// "192.0.2.20:5432 (postgres)", then the badge when the entry is not plainly
// reachable: " · Blocked · <rule>".
inline std::string ListenerLabel(const ListenerEntry& entry, const Words& words) {
  std::string label = entry.address;
  if (entry.kind != "sock" && entry.kind != "tls" && !entry.description.empty()) {
    label += " (" + entry.description + ")";
  }
  const std::string badge = BadgeText(entry.badge, words);
  if (!badge.empty()) {
    label += kSeparator + badge;
    if (entry.badge == kBadgeBlocked && !entry.rule.empty()) label += kSeparator + entry.rule;
  }
  return label;
}

// The device's name, "This device" for this one, with its own badge.
inline std::string GroupHeader(const ListenerGroup& group, const Words& words) {
  std::string header = group.thisDevice ? words.lookup(kThisDeviceText) : group.deviceName;
  const std::string badge = BadgeText(group.badge, words);
  if (!badge.empty()) header += kSeparator + badge;
  return header;
}

inline Row LabelRow(std::string label) { return Row{RowKind::Label, std::move(label), std::string()}; }
inline Row SeparatorRow() { return Row{RowKind::Separator, std::string(), std::string()}; }

inline void AddListeners(Menu& menu, const Snapshot& snapshot, const Words& words) {
  // the listeners are sidecar's: no section where there are none, and until
  // the person acknowledges listeners:publish, "Review in app" in the list's
  // place, never an empty list
  if (snapshot.listenersState == kListenersUnavailable) return;
  menu.showsListeners = true;
  menu.listenersTitle = words.lookup(kListenersText);
  if (snapshot.listenersState == kListenersLoading) {
    menu.listeners.push_back(LabelRow(words.lookup(kLoadingText)));
    return;
  }
  if (snapshot.listenersState != kListenersShown) {
    // review_in_app, or a list that could not be read: the app's Bridge says why
    menu.listeners.push_back(Row{RowKind::OpenApp, words.lookup(kReviewInAppText), {},
                                 Link{Screen::Bridge, words.lookup(kBridgeText), {menu.listenersTitle}}});
    return;
  }
  if (snapshot.listenerGroups.empty()) menu.listeners.push_back(LabelRow(words.lookup(kNoneText)));
  for (const ListenerGroup& group : snapshot.listenerGroups) {
    if (!menu.listeners.empty()) menu.listeners.push_back(SeparatorRow());
    menu.listeners.push_back(LabelRow(GroupHeader(group, words)));
    if (group.reviewInApp) {
      menu.listeners.push_back(Row{RowKind::OpenApp, words.lookup(kReviewInAppText), {},
                                 Link{Screen::Bridge, words.lookup(kBridgeText), {menu.listenersTitle}}});
    }
    for (const ListenerEntry& entry : group.entries) {
      menu.listeners.push_back(Row{RowKind::Copy, ListenerLabel(entry, words), entry.copyText});
    }
  }
  if (0 < snapshot.listenerOverflowCount) {
    menu.listeners.push_back(SeparatorRow());
    menu.listeners.push_back(LabelRow(words.more(snapshot.listenerOverflowCount)));
  }
}

// A text-only menu can distinguish the dot's states without color.
inline std::string BusyDot(const Program& program) {
  if (program.busy == "working") return "●";
  if (program.busy == "waiting") return "◐";
  if (program.busy == "idle") return "○";
  return "◌";
}

// Preserve the sdk's selection and order. The click target includes the
// program id, so a replacement with the same visible words retires the row.
inline void AddPrograms(Menu& menu, const Snapshot& snapshot, const Words& words) {
  const auto& state = snapshot.programsState;
  if (state == kProgramsUnavailable || state == kProgramsSignedOut) return;
  menu.showsPrograms = true;
  menu.programsTitle = words.lookup(kProgramsText);
  if (state != kProgramsShown || snapshot.programs.empty()) {
    const Text& text = state == kProgramsLoading ? kLoadingText
                       : state == kProgramsEmpty ? kNoProgramsText
                                                 : kProgramsFailedText;
    menu.programs.push_back(LabelRow(words.lookup(text)));
    return;
  }
  Link list{Screen::Programs, menu.programsTitle, {}};
  for (const auto& program : snapshot.programs) {
    const std::string progress = words.progress(program);
    const std::string label = BusyDot(program) + " " + program.name + " — " + progress;
    list.lines.push_back(label);
    Link detail{Screen::Program, program.name, {progress}, program.id};
    menu.programs.push_back(Row{RowKind::OpenApp, label, {}, std::move(detail)});
  }
  if (snapshot.programOverflowCount > 0) {
    auto more = words.more(snapshot.programOverflowCount);
    list.lines.push_back(more);
    menu.programs.push_back(SeparatorRow());
    menu.programs.push_back(Row{RowKind::OpenApp, more, {}, std::move(list)});
  }
}

// The SDK has already checked every row in the sealed review and ruled
// out duplicates. A failed read is different from a measured zero.
inline std::string ThreadIndicator(const Snapshot& s, const Words& words) {
  if (s.threadsState == "loading") return words.lookup(kLoadingText);
  if (s.threadsState != "ready" || s.threadQuestions < 0 || s.threadWork < 0 ||
      s.threadProblems < 0 || !words.questions || !words.unmerged || !words.problems) {
    return words.lookup(kThreadUnavailable);
  }
  std::string label;
  const auto add = [&](const std::string& text) {
    if (!label.empty()) label += " · ";
    label += text;
  };
  if (s.threadQuestions) add(words.questions(s.threadQuestions));
  if (s.threadWork) add(words.unmerged(s.threadWork));
  if (s.threadProblems) add(words.problems(s.threadProblems));
  if (label.empty()) {
    // Three counts of zero don't say that nothing is left behind: somebody may wipe the
    // computer on that word, so only the sdk says so (decision 1273).
    if (s.threadNothingLeft) return words.lookup(kThreadZero);
    if (s.threadKept == "kept") return words.lookup(kThreadKept);
    if (s.threadKept == "unread") return words.lookup(kThreadKeptUnread);
    return words.lookup(kThreadTitle);
  }
  // dbusmenu hosts render plain labels and may disable menu icons.
  return s.threadAmber ? "🟠 " + label : label;
}

// Only the displayed version can open a new T35 page. The link carries
// no title from a thread, operation, policy or approval.
inline void AddLeftOpen(Menu& menu, const Snapshot& s, const Words& words) {
  if (s.threadsState.empty()) return;
  const auto label = ThreadIndicator(s, words);
  const auto title = words.lookup(kThreadTitle);
  if (s.threadsState != "ready" || s.threadVersion <= 0 || s.threadQuestions < 0 ||
      s.threadWork < 0 || s.threadProblems < 0) {
    menu.leftOpen.push_back(LabelRow(title + " · " + label));
    return;
  }
  Link open{Screen::Threads, title, {}};
  open.threadVersion = s.threadVersion;
  menu.leftOpen.push_back(Row{RowKind::OpenApp, label, {}, std::move(open)});
}

inline Menu MenuOf(const Snapshot& snapshot, const Words& words) {
  Menu menu;
  menu.active = snapshot.active;
  if (!snapshot.active) return menu;

  if (snapshot.showSyncStatus) {
    const std::string line = words.sync(snapshot);
    Link storage{Screen::Storage, words.lookup(kStorageText), {words.store(snapshot.syncHolder), line}};
    menu.top.push_back(Row{RowKind::OpenApp, line, {}, std::move(storage)});
  }
  if (snapshot.hasThisDevice) {
    menu.top.push_back(LabelRow(words.lookup(kThisDeviceText)));
    menu.top.push_back(Row{RowKind::Copy, DeviceLabel(snapshot.thisDevice), snapshot.thisDevice.copyText});
  }

  menu.devicesTitle = words.lookup(kDevicesText);
  if (!snapshot.loaded) {
    const Text& text = snapshot.errorId == kErrorSignInRequired ? kSignInRequiredText
                       : !snapshot.errorId.empty()             ? kLoadFailedText
                                                               : kLoadingText;
    menu.devices.push_back(LabelRow(words.lookup(text)));
  } else if (snapshot.peers.empty()) {
    menu.devices.push_back(LabelRow(words.lookup(kNoneText)));
  } else {
    bool offlineHeader = false;
    for (const Device& peer : snapshot.peers) {
      if (!peer.online && !offlineHeader) {
        offlineHeader = true;
        if (!menu.devices.empty()) menu.devices.push_back(SeparatorRow());
        menu.devices.push_back(LabelRow(words.lookup(kOfflineText)));
      }
      std::string label = DeviceLabel(peer);
      if (peer.paired) label += kSeparator + words.paired;
      menu.devices.push_back(Row{RowKind::Copy, label, peer.copyText});
    }
    if (0 < snapshot.peerOverflowCount) {
      menu.devices.push_back(SeparatorRow());
      menu.devices.push_back(LabelRow(words.more(snapshot.peerOverflowCount)));
    }
  }

  if (snapshot.showPairDevice) {
    std::vector<std::string> lines;
    for (const auto& peer : snapshot.peers) {
      if (peer.paired) lines.push_back(DeviceLabel(peer));
    }
    const auto title = words.pairedTitle(lines.size());
    lines.push_back(words.lookup(kPairHelp));
    menu.devices.push_back(SeparatorRow());
    menu.devices.push_back(Row{RowKind::OpenApp, words.lookup(kPairText), {},
                               Link{Screen::PairedDevices, title, std::move(lines)}});
  }

  AddListeners(menu, snapshot, words);
  AddPrograms(menu, snapshot, words);
  AddLeftOpen(menu, snapshot, words);
  return menu;
}

}  // namespace networkmenu
}  // namespace urnw
