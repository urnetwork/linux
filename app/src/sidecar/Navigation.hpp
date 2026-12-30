// Where the person is in the five-section shell (DESIGN-UI.md Tabs), and how it
// is laid out for the window's width. Native navigation only: whether the shell
// is open, its badges and what a link opens are the sdk's to say.
//
// Each section has a first screen and the screens opened over it, and keeps them
// while another section shows. Burner, Bot and Account are a list with the
// chosen row's screen beside it where there is room for two readable panes and
// the screen fits its own; with less, one of the two shows, and Back returns to
// the list.
//
// The pages of today's app are screens too, by their HomeShell tag. All but
// Connect open under Account.
//
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sidecar/ShellState.hpp"
#include "sidecar/StateWords.hpp"

namespace urnw::sidecar {

enum class Section { Connect, Burner, Bot, Support, Account };

struct SectionInfo {
  Section section;
  const char* id;  // the sdk's
  Words title;
  const char* first;  // its first screen
  bool listDetail;
};

// in the order the shell shows them
inline constexpr std::array<SectionInfo, 5> kSections = {{
    {Section::Connect, "connect", {"connect", "Connect"}, "connect", false},
    {Section::Burner, "burner", {"tab_burner", "Burner"}, "B1", true},
    {Section::Bot, "bot", {"tab_bot", "Bot"}, "T1", false},
    {Section::Support, "support", {"support", "Support"}, "S1", false},
    {Section::Account, "account", {"account", "Account"}, "A1", true},
}};

inline constexpr const SectionInfo& InfoOf(Section section) {
  return kSections[static_cast<size_t>(section)];
}

inline std::optional<Section> SectionById(std::string_view id) {
  for (const SectionInfo& info : kSections) {
    if (id == info.id) return info.section;
  }
  return std::nullopt;
}

// A screen by its DESIGN-UI.md id, or a page of today's app by its tag, and what
// it is of, by its stable key: an address, an agent, a device.
struct Route {
  std::string screen;
  std::string argument = {};

  bool operator==(const Route& other) const {
    return screen == other.screen && argument == other.argument;
  }
  bool operator!=(const Route& other) const { return !(*this == other); }
};

inline bool IsAppPage(std::string_view screen) {
  constexpr std::array<std::string_view, 10> kTags = {
      "connect",  "network",   "earnings",  "account",  "support",
      "settings", "developer", "referrals", "sessions", "api_keys"};
  return std::find(kTags.begin(), kTags.end(), screen) != kTags.end();
}

// The page of today's app that leads to `tag`, or none for one on Account's list.
// Back from it goes there.
inline std::string_view AppPageParent(std::string_view tag) {
  if (tag == "referrals" || tag == "sessions" || tag == "api_keys") return "account";
  if (tag == "support") return "settings";
  return {};
}

// The route of a screen by the sdk's name for it (SidecarShellScreen*): a page of
// today's, a DESIGN-UI.md id, or the name itself where the design gives none. None
// for a section's own first screen.
inline std::optional<Route> RouteOfScreen(const std::string& id) {
  for (const char* own : {"connect", "burner", "bot", "support_conversation", ""}) {
    if (id == own) return std::nullopt;
  }
  if (id == "storage") return Route{"ST3"};
  if (id == "storage_move") return Route{"ST7"};
  if (id == "survey") return Route{"support"};
  if (id == "leaderboard") return Route{"earnings", "leaderboard"};
  if (id == "provider_locations") return Route{"network"};
  return Route{id};
}

// What the button of the line over every section opens. A plan's offer is no move yet: the move's
// page looks for it, as from Storage (storage::kMoveForPro).
inline std::optional<Route> RouteOfBar(const MigrationBar& bar) {
  if (bar.kind == "offer") return Route{"ST7", "pro"};
  return RouteOfScreen(bar.screen);
}

// What the shell shows now.
struct Panes {
  Section section = Section::Connect;
  bool showsFirst = true;
  // the open screen, beside the first or in its place
  std::optional<Route> detail = {};
  bool canGoBack = false;

  bool operator==(const Panes& other) const {
    return section == other.section && showsFirst == other.showsFirst && detail == other.detail &&
           canGoBack == other.canGoBack;
  }
};

class Navigator {
 public:
  Section section() const { return section_; }
  // the screens open over a section's first, the last on show
  const std::vector<Route>& screens(Section section) const {
    return screens_[static_cast<size_t>(section)];
  }

  void SetTwoPanes(bool twoPanes) { twoPanes_ = twoPanes; }

  // A press on a section. Another one shows as it was left; the one on show
  // returns to its first screen.
  void Select(Section section) {
    if (section == section_) Of(section).clear();
    section_ = section;
  }

  // A row of the section's list: its screen takes the place of whatever was open.
  void OpenFromFirst(Route route) { Of(section_) = {std::move(route)}; }

  // A screen opened from another, in the same section.
  void Open(Route route) {
    std::vector<Route>& screens = Of(section_);
    if (!screens.empty() && screens.back() == route) return;
    screens.push_back(std::move(route));
  }

  // A link from outside the section: the tray, a notification, another section.
  // Back leads to the section's first screen, which is there without being opened: a link
  // to it would show it twice.
  void Follow(Section section, std::vector<Route> routes) {
    section_ = section;
    const Route first{InfoOf(section).first};
    routes.erase(std::remove(routes.begin(), routes.end(), first), routes.end());
    Of(section) = std::move(routes);
  }

  // A page of today's app, opened by today's code.
  void FollowAppPage(const std::string& tag) {
    if (tag == "connect") {
      Follow(Section::Connect, {});
      return;
    }
    std::vector<Route> routes;
    const std::string parent(AppPageParent(tag));
    if (!parent.empty()) routes.push_back(Route{parent});
    routes.push_back(Route{tag});
    Follow(Section::Account, std::move(routes));
  }

  void Back() {
    if (Current().canGoBack) Of(section_).pop_back();
  }

  // Another person, or nobody: every section starts at its first screen.
  void Reset() {
    for (std::vector<Route>& screens : screens_) screens.clear();
    section_ = Section::Connect;
  }

  Panes Current() const {
    const SectionInfo& info = InfoOf(section_);
    const std::vector<Route>& screens = this->screens(section_);
    Panes panes;
    panes.section = section_;
    if (!screens.empty()) panes.detail = screens.back();
    if (info.listDetail && twoPanes_) {
      // the row beside it is the way back from the first of them
      panes.canGoBack = screens.size() > 1;
      return panes;
    }
    panes.showsFirst = screens.empty();
    panes.canGoBack = !screens.empty();
    return panes;
  }

 private:
  std::vector<Route>& Of(Section section) { return screens_[static_cast<size_t>(section)]; }

  Section section_ = Section::Connect;
  bool twoPanes_ = false;
  std::array<std::vector<Route>, kSections.size()> screens_;
};

// How the five sections take the window.
enum class SectionBar {
  Bottom,    // an icon over its title, along the window's foot
  Rail,      // the same down its side
  WideRail,  // an icon beside its title, as today's
};

inline constexpr int kRailMinDip = 600;       // DESIGN-UI.md's medium width
inline constexpr int kWideRailMinDip = 1008;  // today's rail (ShellLayout.hpp)
inline constexpr int kRailDip = 88;
inline constexpr int kWideRailDip = 220;
inline constexpr int kListDip = 280;
// a list, and the narrowest window a page of this app is made for
inline constexpr int kTwoPanesMinDip = kListDip + 400;

struct ShellLayout {
  SectionBar bar = SectionBar::Rail;
  bool twoPanes = true;

  bool operator==(const ShellLayout& other) const {
    return bar == other.bar && twoPanes == other.twoPanes;
  }
};

inline constexpr int SectionBarDip(SectionBar bar) {
  return bar == SectionBar::Bottom ? 0 : bar == SectionBar::Rail ? kRailDip : kWideRailDip;
}

// The sizes above are for text at its usual size and grow with larger text, as
// libadwaita's list pane does: a window has room for as much as one that much
// narrower.
inline constexpr double ScaleOfSizes(double textScale) { return textScale < 1 ? 1 : textScale; }

inline constexpr int ScaledDip(int dip, double textScale) {
  return static_cast<int>(dip * ScaleOfSizes(textScale));
}

// Whether a page this wide has room for what its list opened beside the list
// (UI-KIT.md, "List beside detail"). Whether that fits there is PageFits.
inline constexpr bool DetailGoesBeside(int width, double textScale = 1) {
  return width >= ScaledDip(kTwoPanesMinDip, textScale);
}

inline constexpr ShellLayout ShellLayoutFor(int windowDip, double textScale = 1) {
  const int width = static_cast<int>(windowDip / ScaleOfSizes(textScale));
  ShellLayout layout;
  layout.bar = width < kRailMinDip       ? SectionBar::Bottom
               : width < kWideRailMinDip ? SectionBar::Rail
                                         : SectionBar::WideRail;
  layout.twoPanes = width - SectionBarDip(layout.bar) >= kTwoPanesMinDip;
  return layout;
}

// A page goes beside its list only while the least width it asks for, in the
// language and text size it is read in, fits there too. One that left the list, or
// folded, needs this much more room to go back, so that nothing flips while the
// window's edge is dragged.
inline constexpr int kFitGapDip = 24;

inline constexpr bool PageFits(int room, int need, bool goesBack, double textScale = 1) {
  return room >= need + (goesBack ? ScaledDip(kFitGapDip, textScale) : 0);
}

// The width of the window by which a page of today's app folds in `room`: it reckons
// with today's compact rail beside it. Folded, it is as in the narrowest pane.
inline constexpr int FoldDip(int room, bool folded = false) {
  constexpr int kTodaysRailDip = 48;
  constexpr int kNarrowestDip = kTwoPanesMinDip - kListDip;
  return (folded && kNarrowestDip < room ? kNarrowestDip : room) + kTodaysRailDip;
}

// The room for the page open from a list: beside it, 0 where a window that wide
// shows one at a time, and alone.
struct PageRooms {
  int beside = 0;
  int alone = 0;
};

// How that page stands.
struct PageForm {
  bool beside = true;   // the list; or alone, with the way back to it
  bool folded = false;  // a page of today's in fewer panes than its room would give it

  bool operator==(const PageForm& other) const {
    return beside == other.beside && folded == other.folded;
  }
};

// Chooses the form for the page on show, and keeps to it while the window is dragged.
class PageFit {
 public:
  // `needAt` is the page's least width where it folds by a width, asked last for the
  // form chosen; `folds` for a page of today's.
  template <typename NeedAt>
  PageForm Choose(const Route& page, const PageRooms& rooms, double textScale, bool folds,
                  const NeedAt& needAt) {
    if (page_ != page || textScale_ != textScale) {
      page_ = page;
      textScale_ = textScale;
      now_ = 0;
      Forget();
    }
    int chosen = folds ? 3 : 2;  // wider than the window even so: it scrolls sideways
    for (int form = rooms.beside > 0 ? 0 : 2; form < 4; ++form) {
      const PageForm each = FormOf(form);
      if (each.folded && !folds) continue;
      const int room = each.beside ? rooms.beside : rooms.alone;
      const int fold = FoldDip(room, each.folded);
      std::optional<Refused>& refused = refused_[each.beside ? 0 : 1];
      const bool goesBack = form < now_;
      // to ask is to move the page's panes about, so not at every step of a drag
      if (!each.folded && goesBack && refused && std::abs(refused->fold - fold) < kAskAgainDip &&
          !PageFits(room, refused->need, goesBack, textScale)) {
        continue;
      }
      const int need = needAt(fold);
      if (PageFits(room, need, goesBack, textScale)) {
        chosen = form;
        break;
      }
      if (!each.folded) refused = Refused{fold, need};
    }
    now_ = chosen;
    return FormOf(chosen);
  }

  // What the page shows changed, and with it what it needs.
  void Forget() { refused_ = {}; }

 private:
  struct Refused {
    int fold;
    int need;
  };
  static constexpr int kAskAgainDip = 64;

  // the one with most in sight first
  static PageForm FormOf(int form) { return {form < 2, form % 2 == 1}; }

  Route page_;
  double textScale_ = 1;
  int now_ = 0;
  std::array<std::optional<Refused>, 2> refused_;
};

}  // namespace urnw::sidecar
