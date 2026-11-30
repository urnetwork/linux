// The welcome-back sheet: the first start after 30 or more days without a
// connection on this device (sdk reengage_in_app.go GetWelcomeBack; shown by
// ReengageHost, which asks the sdk whether and tells it what happened). What
// changed since the last connection (the sdk's highlights, under the heading
// the lapsed email uses, one paragraph each) or, with none this app has words
// for, that the connection is ready; one-tap Connect; and the five "why did
// you stop" answers the R2 email asks, optional, in the sdk's order. A tap of
// an answer replaces the answers with a thanks; Something else leaves for the
// feedback form instead. The sheet decides nothing and records nothing: each
// gesture goes out through its callback.
//
// Main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include <urnetwork_sdk.hpp>

namespace urnw {

class WelcomeBackSheet : public Gtk::Window {
 public:
  explicit WelcomeBackSheet(Gtk::Window& parent);

  // Fills the sheet from the sdk's answer and the answers' ids
  // (urnet::reengageReasons, an id this app has no words for left out) and
  // presents it.
  void Open(const urnet::ReengageWelcomeBack& welcomeBack, const std::vector<std::string>& reasons);
  // Takes the sheet down with nothing reported (a sign-out).
  void CloseQuietly();
  bool IsOpen() const { return get_visible(); }

  // Connect: the sheet is down, and the window connects as its Connect does.
  std::function<void()> on_connect;
  // An answer was tapped, by its id (urnet::ReengageReason*).
  std::function<void(const std::string& reason)> on_reason;
  // Something else was tapped: its answer went out through on_reason and the
  // sheet is closing; the window opens its feedback form.
  std::function<void()> on_open_feedback;
  // The sheet closed without Connect: Not now, Escape, the window's close,
  // and Something else.
  std::function<void()> on_dismissed;

 private:
  void Answer(const std::string& reason);

  Gtk::Box* changes_ = nullptr;   // the heading and one paragraph per change
  Gtk::Label* ready_ = nullptr;   // in their place when none has words
  Gtk::Box* answers_ = nullptr;   // the answers' buttons
  Gtk::Label* thanks_ = nullptr;  // in their place once one was tapped
  // Connect or a quiet close settled this opening: its hide reports nothing.
  bool settled_ = true;
};

}  // namespace urnw
