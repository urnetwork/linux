// Find a login: a small window over any program, that a shortcut, the tray or Burner
// settings opens. The person types a few letters and copies a user name, a password or a
// one-time code. A password and a code take this computer's unlock each time, whose prompt
// is ur's own (DESIGN.md §15.8).
//
// It copies and doesn't type: no program on Linux can tell which window is in front of the
// others, so a password could end in another one than the person means.
//
// What is copied carries the mark that keeps it out of the clipboard's history, and goes
// off the clipboard when its time is over or the app ends, if it is still there. Nothing
// here is logged.
//
// One for as long as the shell is open (Areas::AddFollower). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <string>

#include <sigc++/sigc++.h>

#include "sidecar/burner/QuickShortcut.hpp"

namespace urnw::sidecar {
class Host;
}

namespace urnw::sidecar::burner {

class QuickLogin {
 public:
  explicit QuickLogin(Host& host);
  ~QuickLogin();
  QuickLogin(const QuickLogin&) = delete;
  QuickLogin& operator=(const QuickLogin&) = delete;

  // The one of the shell that is open, null for none, and that it came or went: the tray
  // has its item while there is one.
  static QuickLogin* Current();
  static sigc::signal<void()>& signal_current();

  // `token` lets the window come to the front, "" for none.
  void Open(const std::string& token = {});
  QuickShortcut& shortcut() { return shortcut_; }

 private:
  class Window;
  class Clipboard;

  Host& host_;
  std::unique_ptr<Clipboard> clipboard_;
  std::unique_ptr<Window> window_;
  QuickShortcut shortcut_;
};

}  // namespace urnw::sidecar::burner
