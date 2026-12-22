// The five-section shell's places and layout (sidecar/Navigation.hpp, the cases
// of Android's TopLevelTabsTest a desktop shares), and a windowed list's own part
// (sidecar/ListWindow.hpp).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>
#include <vector>

#include "sidecar/ListWindow.hpp"
#include "sidecar/Navigation.hpp"

using namespace urnw::sidecar;

UR_TEST(TheShellShowsFiveSectionsInOrderEachWithATitle) {
  std::vector<std::string> ids;
  for (const SectionInfo& info : kSections) {
    ids.push_back(info.id);
    UR_EXPECT_TRUE(&InfoOf(info.section) == &info);
    UR_EXPECT_TRUE(*info.title.english != '\0');
  }
  UR_EXPECT_TRUE(ids == (std::vector<std::string>{"connect", "burner", "bot", "support", "account"}));
}

UR_TEST(EveryPageOfTodaysAppHasASection) {
  UR_EXPECT_TRUE(SectionOfTag("connect") == Section::Connect);
  for (const char* tag : {"account", "network", "earnings", "settings", "developer", "referrals",
                          "sessions", "api_keys", "account_area"}) {
    UR_EXPECT_TRUE(SectionOfTag(tag) == Section::Account);
  }
  UR_EXPECT_TRUE(SectionOfTag("support") == Section::Support);
  UR_EXPECT_TRUE(SectionOfTag("support_area") == Section::Support);
  UR_EXPECT_TRUE(AreaSection("burner.message") == Section::Burner);
  UR_EXPECT_TRUE(AreaSection("bot.run") == Section::Bot);
  UR_EXPECT_TRUE(AreaSection("support.conversation") == Section::Support);
  for (const char* id : {"account.plans", "team.roles", "storage.cap", "bridge"}) {
    UR_EXPECT_TRUE(AreaSection(id) == Section::Account);
  }
}

UR_TEST(APressOnAnotherSectionComesBackToWhereItWasLeft) {
  Navigation nav;
  UR_EXPECT_TRUE(nav.place() == (Place{"connect", true}));
  UR_EXPECT_TRUE(nav.Press(Section::Account) == (Place{"account", false}));
  nav.Open("earnings");
  UR_EXPECT_TRUE(nav.Press(Section::Bot) == (Place{"bot", false}));
  UR_EXPECT_TRUE(nav.Press(Section::Account) == (Place{"earnings", true}));
  // the section in front goes to its first place, and stays there on return
  UR_EXPECT_TRUE(nav.Press(Section::Account) == (Place{"account", false}));
  nav.Press(Section::Connect);
  UR_EXPECT_TRUE(nav.Press(Section::Account) == (Place{"account", false}));
}

UR_TEST(APageOpensInItsSectionAndBackShowsTheList) {
  Navigation nav;
  // a link from Connect to a page of Account's
  UR_EXPECT_TRUE(nav.Open("sessions") == (Place{"sessions", true}));
  UR_EXPECT_TRUE(nav.section() == Section::Account);
  UR_EXPECT_TRUE(nav.ShowList() == (Place{"sessions", false}));
  UR_EXPECT_TRUE(nav.Press(Section::Connect) == (Place{"connect", true}));
  // a section with no list has nothing to go back to
  UR_EXPECT_TRUE(nav.ShowList() == (Place{"connect", true}));
}

UR_TEST(TheShellFoldsWithTheWindow) {
  struct Case {
    int width;
    SectionBar bar;
    bool twoPanes;
  };
  for (const Case& c : std::vector<Case>{{400, SectionBar::Bottom, false},
                                         {599, SectionBar::Bottom, false},
                                         {600, SectionBar::Rail, false},
                                         {927, SectionBar::Rail, false},
                                         {928, SectionBar::Rail, true},
                                         {1120, SectionBar::Rail, true},
                                         {1160, SectionBar::WideRail, true},
                                         {1920, SectionBar::WideRail, true}}) {
    UR_EXPECT_TRUE(ShellLayoutFor(c.width) == (ShellLayout{c.bar, c.twoPanes}));
  }
  // two panes never close as the window widens
  bool twoPanes = false;
  for (int width = 400; width < 2000; ++width) {
    UR_EXPECT_TRUE(ShellLayoutFor(width).twoPanes || !twoPanes);
    twoPanes = ShellLayoutFor(width).twoPanes;
  }
  // what is left for a page: 1120 - 88 - 300, and today's 48 it reckons with
  UR_EXPECT_EQ(PageFoldDip(1120, true), 780);
  UR_EXPECT_EQ(PageFoldDip(1120, false), 1080);
  UR_EXPECT_EQ(PageFoldDip(500, true), 548);
}

UR_TEST(AListAsksForEachEndOnceUntilItsWindowChanges) {
  ListWindow window;
  window.SetRows("b", "z", true, false);
  // at the newest end, far from the oldest
  UR_EXPECT_FALSE(window.OnScrolled({9000, 10000, 1000}, true).older);
  UR_EXPECT_TRUE(window.OnScrolled({900, 10000, 1000}, true).older);
  UR_EXPECT_FALSE(window.OnScrolled({0, 10000, 1000}, true).older);
  // rows at the other end are not the older ones it waits for
  window.SetRows("b", "zz", true, false);
  UR_EXPECT_FALSE(window.OnScrolled({0, 10000, 1000}, true).older);
  window.SetRows("a", "zz", true, false);
  UR_EXPECT_TRUE(window.OnScrolled({0, 10000, 1000}, true).older);
  window.AskAgain();
  UR_EXPECT_TRUE(window.OnScrolled({0, 10000, 1000}, true).older);
  window.SetRows("0", "zz", false, false);
  UR_EXPECT_FALSE(window.OnScrolled({0, 10000, 1000}, true).older);
}

UR_TEST(AListFollowsItsNewestRowOnlyWhileThePersonIsAtIt) {
  ListWindow window;
  window.SetRows("a", "m", false, false);
  UR_EXPECT_TRUE(window.follows());
  // rows arrived below: the list moved, the person did not
  window.OnScrolled({0, 3000, 1000}, false);
  UR_EXPECT_TRUE(window.follows());
  window.OnScrolled({500, 3000, 1000}, true);
  UR_EXPECT_FALSE(window.follows());
  window.OnScrolled({1980, 3000, 1000}, true);
  UR_EXPECT_TRUE(window.follows());
  // the end of a window with newer rows past it is not the newest row
  window.SetRows("a", "m", true, true);
  UR_EXPECT_FALSE(window.follows());
  UR_EXPECT_TRUE(window.OnScrolled({2000, 3000, 1000}, true).newer);
  window.SetRows("d", "z", true, false);
  UR_EXPECT_TRUE(window.follows());
}

UR_TEST(ANewestFirstListTurnsBothEndsAround) {
  ListWindow window(ListWindow::Newest::Top);
  window.SetRows("z", "b", true, false);
  UR_EXPECT_TRUE(window.OnScrolled({9000, 10000, 1000}, true).older);
  UR_EXPECT_FALSE(window.follows());
  // a new head is not the older rows it asked for
  window.SetRows("zz", "b", true, false);
  UR_EXPECT_FALSE(window.OnScrolled({9000, 10000, 1000}, true).older);
  window.SetRows("zz", "a", true, false);
  UR_EXPECT_TRUE(window.OnScrolled({9000, 10000, 1000}, true).older);
  window.OnScrolled({0, 10000, 1000}, true);
  UR_EXPECT_TRUE(window.follows());
}
