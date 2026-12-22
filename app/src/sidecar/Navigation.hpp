// Where the person is in the five-section shell (DESIGN-UI.md Tabs), and how it
// is laid out for the window's width. Native navigation only: which sections
// show, their badges and what a link opens are the sdk's to say.
//
// A place is a page tag, HomeShell's own ("connect", "earnings", "settings"),
// or a section's own screens under its tag ("burner", "bot", "support_area",
// "account_area"), and whether the section's list or that page is in front where
// the window has room for one of them.
//
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <array>
#include <string>
#include <string_view>

#include "sidecar/StateWords.hpp"

namespace urnw::sidecar {

enum class Section { Connect, Burner, Bot, Support, Account };

struct SectionInfo {
  Section section;
  // the sdk's id and the rail item's tag
  const char* id;
  Words title;
  bool hasList;            // a list of places beside the page
  const char* rootTag;     // the page a press on the section opens first
  const char* screensTag;  // where the section's own screens show; "" for none
};

// in the order the shell shows them
inline constexpr std::array<SectionInfo, 5> kSections = {{
    {Section::Connect, "connect", {"connect", "Connect"}, false, "connect", ""},
    {Section::Burner, "burner", {"tab_burner", "Burner"}, true, "burner", "burner"},
    {Section::Bot, "bot", {"tab_bot", "Bot"}, true, "bot", "bot"},
    {Section::Support, "support", {"support", "Support"}, false, "support_area", "support_area"},
    {Section::Account, "account", {"account", "Account"}, true, "account", "account_area"},
}};

inline constexpr const SectionInfo& InfoOf(Section section) {
  return kSections[static_cast<size_t>(section)];
}

// The section a page belongs to. Every page of today's app that is not Connect
// is reached from Account.
inline Section SectionOfTag(std::string_view tag) {
  for (const SectionInfo& info : kSections) {
    if (tag == info.id || tag == info.rootTag || tag == info.screensTag) return info.section;
  }
  return Section::Account;
}

// A screen of an area: "<area>.<screen>", and the thing it shows where it shows
// one, by its stable key. The part before the dot names who builds it, and the
// section it shows in (AreaSection).
struct Route {
  std::string id;
  std::string item;

  bool operator==(const Route& other) const { return id == other.id && item == other.item; }
};

// Account, Team, Bridge, Storage and Cloud all show under Account.
inline Section AreaSection(std::string_view routeId) {
  const std::string_view area = routeId.substr(0, routeId.find('.'));
  if (area == "burner") return Section::Burner;
  if (area == "bot") return Section::Bot;
  if (area == "support") return Section::Support;
  return Section::Account;
}

struct Place {
  std::string tag = "connect";
  bool pageInFront = true;  // over the section's list, in a window with room for one

  bool operator==(const Place& other) const {
    return tag == other.tag && pageInFront == other.pageInFront;
  }
};

class Navigation {
 public:
  const Place& place() const { return place_; }
  Section section() const { return SectionOfTag(place_.tag); }

  // A press on a section. Another section comes back to where it was left; the
  // one already in front goes to its first place.
  const Place& Press(Section section) {
    const Place root = RootOf(section);
    if (section == this->section()) {
      left_[static_cast<size_t>(section)] = root;
      place_ = root;
      return place_;
    }
    left_[static_cast<size_t>(this->section())] = place_;
    const Place& last = left_[static_cast<size_t>(section)];
    place_ = last.tag.empty() ? root : last;
    return place_;
  }

  // A page is opened, by a row, a link or another page.
  const Place& Open(std::string tag) {
    const Section opened = SectionOfTag(tag);
    if (opened != section()) left_[static_cast<size_t>(section())] = place_;
    place_ = Place{std::move(tag), true};
    return place_;
  }

  // Back from a section's page to its list.
  const Place& ShowList() {
    if (InfoOf(section()).hasList) place_.pageInFront = false;
    return place_;
  }

  static Place RootOf(Section section) {
    const SectionInfo& info = InfoOf(section);
    return Place{info.rootTag, !info.hasList};
  }

 private:
  Place place_;
  // where each section was left; an empty tag before its first visit
  std::array<Place, kSections.size()> left_ = {Place{"", true}, Place{"", true}, Place{"", true},
                                               Place{"", true}, Place{"", true}};
};

// How the five sections take the window (DESIGN-UI.md's size classes: compact
// under 600, two panes from 840 of the width left to them).
enum class SectionBar {
  Bottom,    // an icon over its title, along the window's foot
  Rail,      // the same down its side
  WideRail,  // an icon beside its title
};

inline constexpr int kCompactMaxDip = 600;
inline constexpr int kTwoPanesMinDip = 840;
inline constexpr int kRailDip = 88;
inline constexpr int kWideRailDip = 220;
inline constexpr int kListDip = 300;
// the wide rail waits until it still leaves the two panes their room
inline constexpr int kWideRailMinDip = 1160;

struct ShellLayout {
  SectionBar bar = SectionBar::Rail;
  bool twoPanes = true;  // a section's list beside its page

  bool operator==(const ShellLayout& other) const {
    return bar == other.bar && twoPanes == other.twoPanes;
  }
};

inline constexpr int SectionBarDip(SectionBar bar) {
  return bar == SectionBar::Bottom ? 0 : bar == SectionBar::Rail ? kRailDip : kWideRailDip;
}

inline constexpr ShellLayout ShellLayoutFor(int windowDip) {
  ShellLayout layout;
  layout.bar = windowDip < kCompactMaxDip    ? SectionBar::Bottom
               : windowDip < kWideRailMinDip ? SectionBar::Rail
                                             : SectionBar::WideRail;
  layout.twoPanes = windowDip - SectionBarDip(layout.bar) >= kTwoPanesMinDip;
  return layout;
}

// The window width at which today's pages, which fold on it with today's compact
// rail (48) taken out, get the room this layout leaves them.
inline constexpr int PageFoldDip(int windowDip, bool listShows) {
  constexpr int kTodaysCompactRailDip = 48;
  const ShellLayout layout = ShellLayoutFor(windowDip);
  const int list = listShows && layout.twoPanes ? kListDip : 0;
  return windowDip - SectionBarDip(layout.bar) - list + kTodaysCompactRailDip;
}

}  // namespace urnw::sidecar
