// How the sidecar's screens join the shell. Each area (Burner, Bot, Support, the
// team and the rest of Account, Storage) has a directory of its own under
// src/sidecar with one file that adds its screens here, and a meson.build that
// names its sources, so no two areas edit the same lines:
//
//   void AddBurner(Areas& areas) {
//     areas.AddScreen("B1", [](const ScreenContext& context) -> Screen* {
//       return Gtk::make_managed<BurnerHome>(context);
//     });
//   }
//
// A screen is named by its DESIGN-UI.md id, and made when it is first shown. A
// section's first screen is its list (Navigation.hpp): B1, T1, S1, A1. A route
// nobody added shows the kit's unavailable sentence.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "sidecar/Navigation.hpp"
#include "sidecar/ShellState.hpp"

namespace Gtk {
class Widget;
}

namespace urnw::sidecar {

class Host;
class Notices;
class Screen;

namespace bot {
struct BotLink;
}

struct ScreenContext {
  Host& host;
  Notices& notices;
  Route route;
  // Opens a screen over this one, or, from a section's list, in the pane beside
  // it. A page of today's app opens the same way, by its tag.
  std::function<void(Route)> open;
  // Follows a link into another section.
  std::function<void(Section, std::vector<Route>)> follow;
  std::function<void()> back;
  // Opens a screen in a window of its own over whatever is on show, where the person is
  // again once they close it: for a page that comes by itself. `title` is the window's.
  std::function<void(Route, const std::string& title)> over = {};
};

class Areas {
 public:
  // The screen belongs to the shell once made (Gtk::make_managed).
  using Factory = std::function<Screen*(const ScreenContext&)>;

  void AddScreen(const std::string& id, Factory make) { screens_[id] = std::move(make); }
  const Factory* Find(const std::string& id) const {
    const auto found = screens_.find(id);
    return found == screens_.end() ? nullptr : &found->second;
  }

  // What an area puts on another area's page, so that neither includes the other. It
  // hides itself where it has nothing to say. `over` is the page it stands on.
  using Part = std::function<Gtk::Widget*(Gtk::Widget& over, const ScreenContext&)>;

  void AddPart(const std::string& id, Part make) { parts_[id] = std::move(make); }
  // Empty for one that no area added before.
  Part FindPart(const std::string& id) const {
    const auto found = parts_.find(id);
    return found == parts_.end() ? Part{} : found->second;
  }

  // What an area follows for as long as the shell is open, whichever screen is in sight
  // and while the window is hidden: a controller (Following.hpp) whose news it tells the
  // desktop (Notices.hpp). Made as the shell opens, and gone with it.
  using Follower = std::function<std::shared_ptr<void>(Host&, Notices&)>;

  void AddFollower(Follower make) { followers_.push_back(std::move(make)); }
  const std::vector<Follower>& followers() const { return followers_; }

#ifdef UR_DEVELOPER_SHELL
  // Something to look at with no account and no network: screens drawn from values
  // written in the preview, for URNETWORK_PREVIEW_UI=sidecar.<name>. Only a
  // developer's build has them.
  struct Preview {
    Section section;
    Factory first;   // in the list's place; empty for the section's own
    Factory detail;  // open beside it, or over it; empty for none
    ShellState state = {};
    // What the detail is opened as, after the screens under it: the first screen marks
    // the row that leads there. Empty for a route that no area has.
    std::vector<Route> path = {};
  };
  void AddPreview(const std::string& name, Preview preview) {
    previews_[name] = std::move(preview);
  }
  const Preview* FindPreview(const std::string& name) const {
    const auto found = previews_.find(name);
    return found == previews_.end() ? nullptr : &found->second;
  }
#endif

  // What the Bot's screens share (bot/BotLink.hpp), for one of their parts on a page of
  // another area. MakeAreas makes it before any area is added.
  std::shared_ptr<bot::BotLink> bot;

 private:
  std::map<std::string, Factory> screens_;
  std::map<std::string, Part> parts_;
  std::vector<Follower> followers_;
#ifdef UR_DEVELOPER_SHELL
  std::map<std::string, Preview> previews_;
#endif
};

// Every area's own, in Areas.cpp.
Areas MakeAreas();

}  // namespace urnw::sidecar
