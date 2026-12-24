// The person's Go apps, under the programs with a heading of their own (T13, owner decision
// 1201), or on a page alone where a hundred programs stand over them. A Go app has no agents,
// so nothing of a program's row is on its row. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/programs/HeldRows.hpp"
#include "sidecar/bot/programs/ProgramRows.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// Whether there is anything to say of Go apps: who has none, or can have none here, sees no
// heading for them.
bool ShowsGoApps(const std::optional<urnet::SidecarGoAppsSnapshot>& snapshot);

class GoAppsGroup : public Column {
 public:
  using Snapshot = urnet::SidecarGoAppsSnapshot;
  struct Acts {
    std::function<void(std::function<void(const urnet::SidecarGoAppsViewController&)>)> ask;
    std::function<void(const std::string& key)> open;
  };
  // `titled`: under the programs. On a page of its own the page has the name.
  GoAppsGroup(Acts acts, bool titled);

  // Each snapshot once, or null where there is no controller to be had. `open` is the key of
  // the one whose page shows, "" for none.
  void Show(const Snapshot* snapshot, const std::string& open);
  void SetOpen(const std::string& open);
  // Without its rows; nothing before the first.
  const std::optional<Snapshot>& shown() const { return shown_; }
  // What it is called, before its page was read; "" for one that isn't in the list.
  std::string NameOf(const std::string& key) const;

 private:
  void DrawRows();

  const Acts acts_;
  const bool titled_;
  std::optional<Snapshot> shown_;
  HeldRows<urnet::SidecarGoAppRow> held_;
  std::string open_;
  Gtk::Label* title_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  HeadRead read_;
  Gtk::Label* none_ = nullptr;
  KeyedGroup rows_;
  RowSections sections_;
  KeyedGroup more_;
};

// Where more than a hundred programs stand, the way to the Go apps from over them.
class GoAppsLink : public KeyedGroup {
 public:
  explicit GoAppsLink(std::function<void()> open) : open_(std::move(open)) { set_visible(false); }
  void Show(const std::optional<urnet::SidecarGoAppsSnapshot>& snapshot);

 private:
  const std::function<void()> open_;
};

}  // namespace urnw::sidecar::bot
