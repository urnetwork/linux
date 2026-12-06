// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace urnw::tray_network_menu {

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

  bool Set(const Snapshot& snapshot) {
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

    const bool changed = state_ != snapshot.state || overflow_ != overflow ||
        thisDevice_.has_value() != own.has_value() ||
        (own && thisDevice_ && !own->SameLayout(*thisDevice_)) ||
        !std::equal(peers_.begin(), peers_.end(), peers.begin(), peers.end(),
                    [](const Row& old, const Row& now) { return old.SameLayout(now); });
    if (!changed) return false;
    state_ = snapshot.state;
    thisDevice_ = std::move(own);
    peers_ = std::move(peers);
    overflow_ = overflow;
    return true;
  }

  bool Clear() { return Set(Snapshot{}); }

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
    std::string label = device.name;
    if (!device.platform.empty()) label += " — " + device.platform;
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
