// The network in the tray menu (sidecar DESIGN-UI.md D1 to D4): the rows
// NetworkMenuPresentation.hpp makes of the sdk's NetworkMenuViewController
// snapshot (this device, the Devices, Listeners and Programs submenus), held
// as the tray's dbusmenu items (Tray.cpp). The sdk decides what is listed, in
// what order and what a row copies, and the presentation how each row reads;
// this keeps each row's menu id stable while its kind, label and copy text
// stay the same, filters the other devices' words for display, and copies
// only what a host has shown. Plain data with no GTK, GLib or SDK dependency,
// so the portable unit runner tests it.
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
#include "NetworkMenuPresentation.hpp"

namespace urnw::tray_network_menu {

// The menu's tunables (connect/CODESTYLE.md "Tunables live in settings"). The
// tray reads openMs and closedClickMs, SdkHost controllerRetryMs.
struct Settings {
  // How long an opening counts as open with no close from its host, in ms, so
  // a host that misses a close does not keep the network being read. 10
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

// Which part of the menu a change touched: the root's own items, or the items
// of one network submenu. The tray tells the host to fetch each again.
struct LayoutChanges {
  bool root = false;
  bool devices = false;
  bool listeners = false;
  bool programs = false;

  explicit operator bool() const { return root || devices || listeners || programs; }
};

// Other devices' words on one line: filtered for display (DisplayText.hpp),
// with each run of line and paragraph separators read as one space.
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

// A network row's words as an item shows them: DeviceLabelField's line, with
// any control character still in it dropped, as the names are other devices'
// words.
inline std::string RowLabel(std::string_view value) {
  std::string label;
  for (const char c : DeviceLabelField(value)) {
    if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) continue;
    label += c;
  }
  return label;
}

// An underscore doubled, so it shows rather than marking the next letter as
// the item's access key.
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
  int id = -1;
  networkmenu::RowKind kind = networkmenu::RowKind::Label;
  std::string label;
  std::string copyText;
  networkmenu::Link link;
  bool displayed = false;

  bool Copyable() const {
    return kind == networkmenu::RowKind::Copy && id >= kFirstId && !copyText.empty();
  }
  bool OpensApp() const { return kind == networkmenu::RowKind::OpenApp && id >= kFirstId; }
  bool SameItem(const Row& other) const {
    return kind == other.kind && label == other.label && copyText == other.copyText && link == other.link;
  }
};

// The network rows a host may be shown. Only the current rows can handle a
// click. A row keeps its id while its kind, label and copy text stay the same,
// so focus survives other rows changing, and an id a host could still have
// cached is never given to another row.
class Rows {
 public:
  bool active() const { return active_; }
  const std::vector<Row>& top() const { return top_; }
  const std::string& devicesTitle() const { return devicesTitle_; }
  const std::vector<Row>& devices() const { return devices_; }
  bool showsListeners() const { return showsListeners_; }
  const std::string& listenersTitle() const { return listenersTitle_; }
  const std::vector<Row>& listeners() const { return listeners_; }

  const std::vector<Row>& leftOpen() const { return leftOpen_; }

  bool showsPrograms() const { return showsPrograms_; }
  const std::string& programsTitle() const { return programsTitle_; }
  const std::vector<Row>& programs() const { return programs_; }

  LayoutChanges Set(const networkmenu::Menu& menu) {
    std::vector<Row> top, devices, listeners, programs, leftOpen;
    std::string devicesTitle, listenersTitle, programsTitle;
    bool showsListeners = false;
    bool showsPrograms = false;
    if (menu.active) {
      top = MakeRows(menu.top, top_);
      leftOpen = MakeRows(menu.leftOpen, leftOpen_);
      devicesTitle = RowLabel(menu.devicesTitle);
      devices = MakeRows(menu.devices, devices_);
      showsListeners = menu.showsListeners;
      if (showsListeners) {
        listenersTitle = RowLabel(menu.listenersTitle);
        listeners = MakeRows(menu.listeners, listeners_);
      }
      showsPrograms = menu.showsPrograms;
      if (showsPrograms) {
        programsTitle = RowLabel(menu.programsTitle);
        programs = MakeRows(menu.programs, programs_);
      }
    }
    const auto sameIds = [](const std::vector<Row>& a, const std::vector<Row>& b) {
      return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                        [](const Row& x, const Row& y) { return x.id == y.id; });
    };
    LayoutChanges changes;
    changes.root = active_ != menu.active || showsListeners_ != showsListeners ||
                   devicesTitle_ != devicesTitle || listenersTitle_ != listenersTitle ||
                   showsPrograms_ != showsPrograms || programsTitle_ != programsTitle ||
                   !sameIds(top_, top) || !sameIds(leftOpen_, leftOpen);
    changes.devices = !sameIds(devices_, devices);
    changes.listeners = !sameIds(listeners_, listeners);
    changes.programs = !sameIds(programs_, programs);
    if (!changes) return changes;
    active_ = menu.active;
    top_ = std::move(top);
    leftOpen_ = std::move(leftOpen);
    devicesTitle_ = std::move(devicesTitle);
    devices_ = std::move(devices);
    showsListeners_ = showsListeners;
    listenersTitle_ = std::move(listenersTitle);
    listeners_ = std::move(listeners);
    showsPrograms_ = showsPrograms;
    programsTitle_ = std::move(programsTitle);
    programs_ = std::move(programs);
    return changes;
  }

  void Clear() { Set(networkmenu::Menu{}); }

  void NoteDisplayed(int id) {
    if (Row* row = Find(id)) row->displayed = true;
  }

  // Whether `id` is one of the rows held now; a close keeps them for the click
  // that closed the menu (Settings::closedClickMs).
  bool Holds(int id) { return Find(id) != nullptr; }

  // What a click on `id` copies: only a copy row its host has shown.
  std::optional<std::string> CopyText(int id) {
    Row* row = Find(id);
    if (!row || !row->displayed || !row->Copyable()) return std::nullopt;
    return row->copyText;
  }

  // Only a row displayed to the opener can navigate. A queued click after
  // close still holds those exact words for the same signed-in session.
  std::optional<networkmenu::Link> Destination(int id) {
    const Row* row = Find(id);
    if (!row || !row->displayed || !row->OpensApp()) return std::nullopt;
    return row->link;
  }

  // Whether a click on `id` opens the app ("Review in app").
  bool OpensApp(int id) {
    const Row* row = Find(id);
    return row && row->OpensApp();
  }

 private:
  // The rows of one list, each keeping the id of the first unused row of the
  // same list that reads the same, else taking a new one.
  std::vector<Row> MakeRows(const std::vector<networkmenu::Row>& rows, const std::vector<Row>& old) {
    std::vector<Row> made;
    made.reserve(rows.size());
    std::vector<bool> used(old.size(), false);
    for (const networkmenu::Row& source : rows) {
      Row row;
      row.kind = source.kind;
      if (source.kind != networkmenu::RowKind::Separator) row.label = RowLabel(source.label);
      if (source.kind == networkmenu::RowKind::Copy) row.copyText = source.copyText;
      if (source.kind == networkmenu::RowKind::OpenApp) {
        row.link = source.link;
        row.link.title = RowLabel(row.link.title);
        for (auto& line : row.link.lines) line = RowLabel(line);
      }
      size_t match = old.size();
      for (size_t i = 0; i < old.size(); ++i) {
        if (!used[i] && old[i].id >= Row::kFirstId && old[i].SameItem(row)) {
          match = i;
          break;
        }
      }
      if (match < old.size()) {
        used[match] = true;
        made.push_back(old[match]);
        continue;
      }
      // Do not reuse an integer id that a host could still have cached.
      row.id = nextId_ <= std::numeric_limits<int>::max() ? static_cast<int>(nextId_++) : -1;
      made.push_back(std::move(row));
    }
    return made;
  }

  Row* Find(int id) {
    if (id < Row::kFirstId) return nullptr;
    for (std::vector<Row>* rows : {&top_, &devices_, &listeners_, &programs_, &leftOpen_}) {
      auto row = std::find_if(rows->begin(), rows->end(), [id](const Row& r) { return r.id == id; });
      if (row != rows->end()) return &*row;
    }
    return nullptr;
  }

  int64_t nextId_ = Row::kFirstId;
  bool active_ = false;
  std::vector<Row> top_;
  std::vector<Row> leftOpen_;
  std::string devicesTitle_;
  std::vector<Row> devices_;
  bool showsListeners_ = false;
  std::string listenersTitle_;
  std::vector<Row> listeners_;
  bool showsPrograms_ = false;
  std::string programsTitle_;
  std::vector<Row> programs_;
};

}  // namespace urnw::tray_network_menu
