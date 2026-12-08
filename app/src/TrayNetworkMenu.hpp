// The network in the tray menu (sidecar DESIGN-UI.md D1 and D2): this device
// and the network's other devices, as the sdk's NetworkMenuViewController
// lists them, drawn as rows of the tray's dbusmenu (Tray.cpp). The sdk decides
// what is listed, in what order and what a row copies; this keeps each row's
// menu id stable while its device, label and copy text stay the same, and
// copies only what a host has shown. Plain data with no GTK, GLib or SDK
// dependency, so the portable unit runner tests it.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "DisplayText.hpp"

namespace urnw::tray_network_menu {

// The menu's tunables (connect/CODESTYLE.md "Tunables live in settings"). The
// tray reads openMs and closedClickMs, SdkHost controllerRetryMs.
struct Settings {
  // How long an opening counts as open with no close from its host, in ms, so
  // a host that misses a close does not keep the devices being read. 10
  // minutes is the sdk's own OpenMaxDuration (sidecar DESIGN-UI.md, "What it
  // reads, and when"): a menu is open for seconds. Non-positive keeps an
  // opening open until its host closes it.
  int openMs = 0;
  // How long after its host closes the menu a row that host has shown still
  // takes a click, in ms: some hosts close a popup before they send the click
  // that closed it. Non-positive takes no click after a close.
  int closedClickMs = 0;
  // How long SdkHost waits to try again to open the sdk's menu controller
  // while a connection command holds the Api, in ms; the menu reads Loading
  // meanwhile, and the GTK main loop never waits on the command. Non-positive
  // does not try again until the menu opens again.
  int controllerRetryMs = 0;
};

inline Settings DefaultSettings() {
  Settings settings;
  settings.openMs = 10 * 60 * 1000;
  settings.closedClickMs = 150;
  settings.controllerRetryMs = 100;
  return settings;
}

enum class State { Loading, Ready, SignInRequired, Failed };

struct Device {
  std::string clientId;
  std::string name;
  std::string platform;
  bool online = false;
  std::string copyText;
};

struct Snapshot {
  State state = State::Loading;
  std::optional<Device> thisDevice;
  std::vector<Device> peers;
  int64_t overflow = 0;
};

struct LayoutChanges {
  bool root = false;
  bool devices = false;

  explicit operator bool() const { return root || devices; }
};

inline std::string DeviceLabelField(std::string_view value) {
  const std::string sanitized = SanitizeExternalDisplayText(value);
  std::string_view text(sanitized);
  std::string line;
  line.reserve(text.size());
  bool afterSeparator = false;
  while (!text.empty()) {
    size_t separatorBytes = 0;
    if (std::string_view("\r\n\t\v\f").find(text.front()) != std::string_view::npos) {
      separatorBytes = 1;
    } else if (text.substr(0, 2) == "\xC2\x85") {  // U+0085 (next line)
      separatorBytes = 2;
    } else if (text.substr(0, 3) == u8"\u2028" || text.substr(0, 3) == u8"\u2029") {
      separatorBytes = 3;
    }
    if (separatorBytes) {
      if (!afterSeparator) line += ' ';
      text.remove_prefix(separatorBytes);
    } else {
      line += text.front();
      text.remove_prefix(1);
    }
    afterSeparator = separatorBytes != 0;
  }
  return line;
}

inline std::string EscapeMnemonics(const std::string& label) {
  std::string escaped;
  for (const char ch : label) {
    if (ch == '_') escaped += '_';
    escaped += ch;
  }
  return escaped;
}

struct Row {
  static constexpr int kFirstId = 100;
  int id;
  std::string clientId;
  std::string label;
  bool online;
  std::string copyText;
  bool displayed = false;

  bool Copyable() const { return id >= kFirstId && !clientId.empty() && !copyText.empty(); }
  bool SameLayout(const Row& other) const {
    return id == other.id && online == other.online;
  }
};

// Only the current rows can handle a click. Keep a row's id while its device,
// label and copy text stay the same so focus survives other rows changing.
class Rows {
 public:
  State state() const { return state_; }
  const std::optional<Row>& thisDevice() const { return thisDevice_; }
  const std::vector<Row>& peers() const { return peers_; }
  int64_t overflow() const { return overflow_; }

  LayoutChanges Set(const Snapshot& snapshot) {
    std::optional<Row> own;
    std::vector<Row> peers;
    int64_t overflow = 0;
    if (snapshot.state == State::Ready) {
      if (snapshot.thisDevice) {
        own = MakeRow(*snapshot.thisDevice, thisDevice_ ? &*thisDevice_ : nullptr);
      }
      peers.reserve(snapshot.peers.size());
      for (const auto& device : snapshot.peers) {
        const auto old = std::find_if(peers_.begin(), peers_.end(), [&](const Row& row) {
          return row.clientId == device.clientId;
        });
        peers.push_back(MakeRow(device, old == peers_.end() ? nullptr : &*old));
      }
      overflow = snapshot.overflow;
    }

    const bool stateChanged = state_ != snapshot.state;
    const bool rootChanged = stateChanged ||
        thisDevice_.has_value() != own.has_value() ||
        (own && thisDevice_ && own->id != thisDevice_->id);
    const bool devicesChanged = stateChanged || overflow_ != overflow ||
        !std::equal(peers_.begin(), peers_.end(), peers.begin(), peers.end(),
                    [](const Row& old, const Row& now) { return old.SameLayout(now); });
    const LayoutChanges changes{rootChanged, devicesChanged};
    if (!changes) return changes;
    state_ = snapshot.state;
    thisDevice_ = std::move(own);
    peers_ = std::move(peers);
    overflow_ = overflow;
    return changes;
  }

  void Clear() { Set(Snapshot{}); }

  void NoteDisplayed(int id) {
    if (Row* row = Find(id)) row->displayed = true;
  }

  std::optional<std::string> CopyText(int id) {
    Row* row = Find(id);
    if (!row || !row->displayed || !row->Copyable()) return std::nullopt;
    return row->copyText;
  }

 private:
  Row MakeRow(const Device& device, const Row* old) {
    std::string label = DeviceLabelField(device.name);
    if (!device.platform.empty()) label += " — " + DeviceLabelField(device.platform);
    if (old && old->clientId == device.clientId && old->label == label &&
        old->copyText == device.copyText) {
      Row row = *old;
      row.online = device.online;
      return row;
    }
    // Do not reuse an integer id that a host could still have cached.
    const int id = nextId_ <= std::numeric_limits<int>::max() ? static_cast<int>(nextId_++) : -1;
    return {id, device.clientId, std::move(label), device.online, device.copyText};
  }

  Row* Find(int id) {
    if (id < Row::kFirstId) return nullptr;
    if (thisDevice_ && thisDevice_->id == id) return &*thisDevice_;
    auto peer = std::find_if(peers_.begin(), peers_.end(),
                             [id](const Row& row) { return row.id == id; });
    return peer == peers_.end() ? nullptr : &*peer;
  }

  int64_t nextId_ = Row::kFirstId;
  State state_ = State::Loading;
  std::optional<Row> thisDevice_;
  std::vector<Row> peers_;
  int64_t overflow_ = 0;
};

}  // namespace urnw::tray_network_menu
