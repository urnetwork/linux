// The extender panel (connect/EXTENDER.md K4): on the connect page's activity
// pane, directly under the ip family status row, as on Windows. One line:
//
//   Extenders
//   ◯ ◯   2 of 9              ● Connected   4 events/min
//
// left to right -- one HOLLOW ring per active extender in the SDK's color for
// its ip (active = carrying at least one live connection right now), the count
// of active extenders over every usable directory entry, then the gossip
// network's status dot (green connected, yellow connecting, red disconnected)
// with its state label and the number of records and revocations applied from
// the feed or the mesh in the trailing 60 seconds.
//
// DECORATIVE. K4 is explicit that tapping does nothing and there is no details
// panel, so the rows are inert, a plain row like the status row above it and
// unlike the transport bar above that. The rings are hidden from the
// accessibility tree and the panel names itself with its numbers, since a row
// of identical circles says nothing to a screen reader.
//
// Under the rows, the one control: the always use extenders switch (sdk
// EXTENDER-ALWAYS.md) with its help line, and while no extender is reachable
// with it on, a line that says so. Its rules are AlwaysUseExtendersToggle's; a
// switch flip goes to on_always_use_extenders_toggled, which the page writes
// through SdkHost.
//
// The reading -- which extenders ring, which color the dot is, what the two
// figures are -- is the pure function in ExtenderStatusPresentation.hpp; this
// widget only draws it, and drops a push that changes nothing.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>
#include <string>

#include <gtkmm.h>

#include <urnetwork_sdk.hpp>

#include "ExtenderStatusPresentation.hpp"
#include "TransportBar.hpp"

namespace urnw {

class ExtenderPanel : public Gtk::Box {
 public:
  ExtenderPanel();

  // Feed the device's ExtenderStatus (SdkHost::GetExtenderStatus), on the
  // DrawerEvent::ExtenderStatus tick. nullopt is "no session", which reads as
  // the disconnected network (a red dot, 0 of 0, no rings), as on Windows.
  void SetStatus(const std::optional<urnet::ExtenderStatus>& status);

  // The device's always use extenders setting (SdkHost::GetAlwaysUseExtenders),
  // on a forced refresh: a device arriving or leaving, a re-show, the build.
  // nullopt with no device, which turns the switch off and makes it
  // insensitive.
  void SeedAlwaysUseExtenders(const std::optional<bool>& deviceValue);

  // A flip of the switch by the user, which the page writes through SdkHost.
  std::function<void(bool)> on_always_use_extenders_toggled;

 private:
  void BuildUi();
  void Render();
  void ApplyAlwaysUseExtenders();
  void OnAlwaysUseExtendersToggled();

  WrapRow* rings_ = nullptr;
  Gtk::Label* count_ = nullptr;
  Gtk::Label* dot_ = nullptr;
  Gtk::Label* state_ = nullptr;
  Gtk::Label* events_ = nullptr;

  Gtk::Switch* alwaysSwitch_ = nullptr;
  Gtk::Label* unreachable_ = nullptr;

  extender::Panel panel_;
  bool rendered_ = false;  // forces the first paint even against a default panel
  extender::AlwaysUseExtendersToggle alwaysUseExtenders_;
  // writing the switch's state fires its change signal; only the user's own
  // flip is a write
  bool applyingAlwaysUseExtenders_ = false;
};

}  // namespace urnw
