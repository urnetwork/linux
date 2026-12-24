// The Connect page's notice pill (owner, 2026-12-07): the kill switch's
// notice, "Kill switch is on", and in its place the system stop's (owner
// decision 2026-12-18), "VPN turned off outside the app". Both are pills of the
// pill stack (ConnectPillStack.hpp, Tone notice): the sdk decides when each
// shows (urnet::connectPillStackFor) and the stack gives the words and what a
// screen reader says. It sits under the slow-internet pill at the right end of
// the rightmost pane's header, in one column with it (ConnectPage::topRight_).
//
// The pill's frame (SlowInternetPill.cpp): a black rectangle with square
// corners in a 1 px amber outline at 35%, 30 px tall, with the words in the
// pill label's amber, 10 px from each side; no icon. It asks for no more width
// than its words. It is a readout, not a button: nothing opens from it, and it
// reads as one element.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

namespace urnw {

class KillSwitchNotice : public Gtk::Widget {
 public:
  KillSwitchNotice();
  ~KillSwitchNotice() override;
  // The words it shows, and the name it reads as.
  void SetWords(const Glib::ustring& words, const Glib::ustring& accessibleLabel);

 private:
  Gtk::Box* frame_ = nullptr;
  Gtk::Label* label_ = nullptr;
};

}  // namespace urnw
