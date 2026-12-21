// Settings -> Connections -> App split rules: the sdk's AppSplitViewController
// drawn (sdk SPLIT-TUNNEL.md). Its rows (the apps with a rule first, then the
// installed apps, each by name), each with the modes this platform offers for
// it (Default, Bypass VPN, Include in VPN), what include mode means while it
// is in force, and whether app rules can take effect here at all.
//
// On Linux an app's rule takes effect through its launcher: a bypassed app
// opened from its "(outside VPN)" launcher leaves outside the tunnel, and
// while an app is included, only apps opened from their "(VPN only)"
// launchers use the VPN. The launchers follow the rules (SdkHost's adapter,
// AppLaunchers.hpp); this sheet only draws the controller and sets a row's
// mode. The installed apps it offers are this host's (SdkHost::
// RefreshInstalledApps), scanned again at each open.
//
// Where urnetworkd reports that app rules cannot take effect here
// (AppSplit.hpp, the controller's Availability), the sheet says it is not
// available, and why; the controller then offers a row only its own mode, so
// a rule already made can be removed and no new one made. Before the first
// device of a run there is no controller, and the sheet says to connect once.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <map>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "SdkHost.hpp"

namespace urnw {

class AppSplitSheet : public Gtk::Window {
 public:
  AppSplitSheet(Gtk::Window& parent, SdkHost& host);

  // Scans the installed apps again, then presents the sheet.
  void Open();

  // The controller's snapshot changed: drawn again while the sheet shows.
  void Refresh();

 private:
  void Render();
  // one row, its mode choice bound to the row's app id
  void RenderRow(const urnet::SplitAppRow& row);
  // the notices over the list, from the snapshot
  void ApplyNotices();

  SdkHost& host_;
  urnet::AppSplitSnapshot snapshot_;
  // the icons the rows draw, by app id, from this host's scan
  std::map<std::string, std::string> icons_;

  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Box* rows_ = nullptr;
  Gtk::Label* status_ = nullptr;
  Gtk::Label* loadNote_ = nullptr;
  Gtk::Label* launcherNote_ = nullptr;
  Gtk::Label* includeNote_ = nullptr;
  Gtk::Label* unavailableTitle_ = nullptr;
  Gtk::Label* unavailableNote_ = nullptr;
};

}  // namespace urnw
