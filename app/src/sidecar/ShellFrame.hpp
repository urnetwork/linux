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

#include <gtkmm.h>

#include "sidecar/Area.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/ListBesidePage.hpp"
#include "sidecar/Navigation.hpp"
#include "sidecar/Notices.hpp"
#include "sidecar/ScreenWindow.hpp"
#include "sidecar/SectionTabs.hpp"
#include "sidecar/Unlock.hpp"

namespace urnw::sidecar {

class ShellFrame {
 public:
  // `onAppPage` hears which of today's pages is in sight, or {} for none, so the
  // ones out of sight stop their reads. `foldAppPages` folds them all for a window of
  // that width, at once. `update` leads to this app's own update.
  ShellFrame(Host& host, Areas areas, std::function<void(const Route&)> onAppPage,
             std::function<void(int)> foldAppPages, std::function<void()> update);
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
  // The parts of this shell, for a window of its own over another (ScreenWindow.hpp).
  const Areas& areas() const { return areas_; }
  // A notification's or the tray's name for a place, as "needs_you"; where it lands
  // is the sdk's to say.
  void Land(const std::string& link);

  void ApplyBreakpoint(int windowDip);

#ifdef UR_DEVELOPER_SHELL
  // Shows a preview (Area.hpp) in place of its section's screens.
  bool ShowPreview(const std::string& name);
#endif

 private:
  class ShellLine;
  class UpdateLine;
  class LimitLine;
  class MigrationLine;
  class WarningLine;
  class SignInLines;
  class EnclaveLine;

  // One section's part of the content.
  struct Place {
    Section section = Section::Connect;
    Gtk::Stack* screens = nullptr;          // the open ones, by RouteName
    std::unique_ptr<ListBesidePage> split;  // where the section has a list
    Screen* first = nullptr;                // the list, once shown
  };

  Place& PlaceOf(Section section) { return places_[static_cast<size_t>(section)]; }
  void MakePlace(const SectionInfo& info);
  Screen* MakeScreen(const Route& route);
  ScreenContext ContextFor(const Route& route);
  void ShowIn(Place& place, const Route& route);
  void SetCanGoBack(Place& place, const Route& route, bool can);
  // the open page itself, null for one that has none yet
  Gtk::Widget* PageOf(Place& place, const Route& route);
  // the room beside the section's list, and without it
  PageRooms RoomsOf(const Place& place) const;
  // beside the list or alone, as the page fits
  PageForm FitIn(Place& place, const Route& route);
  // the open screen of the section on show, null for a page of today's
  Screen* ScreenInSight();
  void DropClosed(Place& place);
  void OpenFrom(const Route& from, Route route);
  void OpenStorageJoin();
  void Back();
  void Show();
  void ShowState();
  void ShowOfPage();

  Host& host_;
  Notices notices_{host_};
  const Areas areas_;
  const std::function<void(const Route&)> onAppPage_;
  const std::function<void(int)> foldAppPages_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  Navigator navigator_;
  ShellLayout layout_;
  int windowDip_ = 0;

  SectionTabs sideTabs_;
  SectionTabs footTabs_;
  Gtk::Box content_{Gtk::Orientation::VERTICAL, 0};
  std::unique_ptr<UpdateLine> update_;
  std::unique_ptr<LimitLine> limit_;
  std::unique_ptr<MigrationLine> migration_;
  std::unique_ptr<SignInLines> signIns_;
  std::unique_ptr<WarningLine> warning_;
  std::unique_ptr<EnclaveLine> enclave_;
  UnlockAsk unlock_{host_};
  Gtk::Stack sections_;
  std::array<Place, kSections.size()> places_;
  // Account's place for today's pages, with the way back they do not have
  Gtk::Box appPages_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box appBar_{Gtk::Orientation::HORIZONTAL, 0};
  Gtk::Label appName_;
  Gtk::Stack appStack_;
  Route appPage_;        // the one in sight
  std::string inSight_;  // the screen in sight, whichever it is
  bool firstOfBurner_ = false;
  sigc::connection stateConnection_;
  sigc::connection textConnection_;
  sigc::connection dropping_;
  std::vector<std::shared_ptr<void>> followers_;
  std::unique_ptr<ScreenWindow> over_;  // a page that came by itself
};

}  // namespace urnw::sidecar
