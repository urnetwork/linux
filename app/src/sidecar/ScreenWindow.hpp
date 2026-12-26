// A page of the sidecar's shell in a window of its own, over a window that has no place for
// it: the first introduction. What the page opens comes over it here, and Back, Escape or
// the mouse's back button leads through it and then closes the window, so the person is
// where they were. It goes when the shell closes.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <vector>

#include <gtkmm.h>
#include <sigc++/sigc++.h>

#include "sidecar/Area.hpp"
#include "sidecar/Navigation.hpp"
#include "sidecar/Notices.hpp"

namespace urnw::sidecar {

class ScreenWindow : public Gtk::Window {
 public:
  // Goes where this window can't: to a page of today's app. It outlives the window: what
  // the screens share keeps the way on that a screen here gave it (bot::Plans::Use).
  using Leave = std::function<void(Section, std::vector<Route>)>;

  // `areas` is the shell's own, so that what its screens share is one with this one's.
  ScreenWindow(Gtk::Window& over, Host& host, Areas areas, const Glib::ustring& title, Route first,
               Leave leave);
  ~ScreenWindow() override;

  // The screens open here, the last on show.
  const std::vector<Route>& routes() const { return routes_; }
  void GoBack();

 private:
  void Open(const Route& route);
  void Follow(Section section, std::vector<Route> routes);
  ScreenContext ContextFor(const Route& route);

  Host& host_;
  Notices notices_;
  const Areas areas_;
  const Leave leave_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::vector<Route> routes_;
  std::vector<Screen*> screens_;
  std::vector<Screen*> closed_;  // each goes after the press that closed it
  Gtk::Stack stack_;
  sigc::connection dropping_;
};

}  // namespace urnw::sidecar
