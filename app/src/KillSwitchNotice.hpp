// The Connect page's kill switch notice (owner, 2026-12-07): "Kill switch is
// on" while the kill switch is on and the network is disconnected, which the
// page decides with the sdk's rule (ConnectPage::ApplyKillSwitchNotice,
// urnet::killSwitchNoticeVisible). It sits under the slow-internet pill at the
// right end of the rightmost pane's header, in one column with it, and takes
// the pill's place while the pill is not up (ConnectPage::topRight_).
//
// The pill's frame (SlowInternetPill.cpp): a black rectangle with square
// corners in a 1 px amber outline at 35%, 30 px tall, with the words in the
// pill label's amber, 10 px from each side; no icon. It asks for no more width
// than its words. It is a readout, not a button: nothing opens from it, and it
// reads as one element, named by its words.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

namespace urnw {

class KillSwitchNotice : public Gtk::Widget {
 public:
  KillSwitchNotice();
  ~KillSwitchNotice() override;
  // The system stop notice in the same place and frame (owner decision
  // 2026-12-18): "VPN turned off outside the app" after an administrator
  // stopped urnetworkd, instead of the kill switch's words.
  void SetSystemStop(bool systemStop);

 private:
  Gtk::Box* frame_ = nullptr;
  Gtk::Label* label_ = nullptr;
  bool systemStop_ = false;
};

}  // namespace urnw
