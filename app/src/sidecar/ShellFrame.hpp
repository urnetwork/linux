// The five-section shell (DESIGN-UI.md Tabs): the section tabs, the migration bar
// (ST1) above every section, and each section's screens. Burner, Bot and Account
// are a list beside the chosen row's screen where there is room, and one over the
// other where there isn't; Navigation.hpp keeps where the person is.
//
// It stands in HomeShell's place for a rail and pages while the sidecar's gate is
// open (HomeShell::OpenSections), and today's pages are screens in it: Connect the
// first section's, the rest under Account. It is made as the gate opens and
// destroyed as it closes, with every screen and controller in it.
//
// The screens come from Areas; a route nobody added shows that it isn't available.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <adwaita.h>
#include <gtkmm.h>

#include "sidecar/Area.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/Navigation.hpp"
#include "sidecar/SectionTabs.hpp"

namespace urnw::sidecar {

class ShellFrame {
 public:
  // `onAppPage` hears which of today's pages is in sight, or {} for none, so the
  // ones out of sight stop their reads.
  ShellFrame(Host& host, Areas areas, std::function<void(const Route&)> onAppPage);
  ~ShellFrame();

  ShellFrame(const ShellFrame&) = delete;
  ShellFrame& operator=(const ShellFrame&) = delete;

  // Its three places in the window.
  Gtk::Widget& side() { return sideTabs_; }
  Gtk::Widget& foot() { return footTabs_; }
  Gtk::Widget& content() { return content_; }
  // Where the page `tag` of today's app goes.
  Gtk::Stack& PlaceForAppPage(const std::string& tag);

  // A link: a page of today's app by its tag, or a section with screens over it.
  void OpenAppPage(const std::string& tag);
  void Follow(Section section, std::vector<Route> routes);
  // Whether the app has the route's page.
  bool HasScreen(const Route& route) const;
  // A notification's or the tray's name for a place, as "needs_you"; where it lands
  // is the sdk's to say.
  void Land(const std::string& link);

  void ApplyBreakpoint(int windowDip);
  // The window width a page of today's app should fold by, in the room it has.
  int AppPageDip() const;

#ifdef UR_DEVELOPER_SHELL
  // Shows a preview (Area.hpp) in place of its section's screens.
  bool ShowPreview(const std::string& name);
#endif

 private:
  class MigrationLine;

  // One section's part of the content.
  struct Place {
    Section section = Section::Connect;
    Gtk::Stack* screens = nullptr;           // the open ones, by RouteName
    AdwNavigationSplitView* split = nullptr;  // where the section has a list
    AdwNavigationPage* list = nullptr;
    AdwNavigationPage* detail = nullptr;
    Screen* first = nullptr;  // the list, once shown
  };

  Place& PlaceOf(Section section) { return places_[static_cast<size_t>(section)]; }
  void MakePlace(const SectionInfo& info);
  Screen* MakeScreen(const Route& route);
  ScreenContext ContextFor(const Route& route);
  void ShowIn(Place& place, const Route& route, bool canGoBack);
  // the open screen of the section on show, null for a page of today's
  Screen* ScreenInSight();
  void DropClosed(Place& place);
  void OpenFrom(const Route& from, Route route);
  void Back();
  void Show();
  void ShowState();

  Host& host_;
  const Areas areas_;
  const std::function<void(const Route&)> onAppPage_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  Navigator navigator_;
  ShellLayout layout_;
  int windowDip_ = 0;

  SectionTabs sideTabs_;
  SectionTabs footTabs_;
  Gtk::Box content_{Gtk::Orientation::VERTICAL, 0};
  std::unique_ptr<MigrationLine> migration_;
  Gtk::Stack sections_;
  std::array<Place, kSections.size()> places_;
  // Account's place for today's pages, with the way back they do not have
  Gtk::Box appPages_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box appBar_{Gtk::Orientation::HORIZONTAL, 0};
  Gtk::Stack appStack_;
  Route appPage_;        // the one in sight
  bool showing_ = false;  // Show is setting the widgets: what they say is its own
  sigc::connection stateConnection_;
  sigc::connection textConnection_;
  sigc::connection dropping_;
};

}  // namespace urnw::sidecar
