// The five-section shell's places and layout (sidecar/Navigation.hpp, the cases
// of Android's TopLevelTabsTest a desktop shares), a windowed list's own part
// (sidecar/ListWindow.hpp) and the words of a read's state (sidecar/ReadState.hpp).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <optional>
#include <string>
#include <vector>

#include "DecimalComma.hpp"
#include "GlyphPath.hpp"
#include "sidecar/Icons.hpp"
#include "sidecar/ListWindow.hpp"
#include "sidecar/Navigation.hpp"
#include "sidecar/ReadState.hpp"
#include "sidecar/SectionPictures.hpp"
#include "sidecar/ShellState.hpp"

using namespace urnw::sidecar;

namespace {

namespace wiring = urnw::testing::wiring;

using wiring::NamesIn;
using wiring::ReadSdk;

Navigator TwoPanes() {
  Navigator nav;
  nav.SetTwoPanes(true);
  return nav;
}

struct Edit {
  int64_t start = 0;
  int64_t removed = 0;
  int64_t added = 0;
};

struct Read {
  std::string state;
  std::string stale = "none";
  bool can_retry = false;
  int64_t updated_at_millis = 0;
};

// the shell controller's snapshot, with the sdk's field names
struct SdkTab {
  std::string id;
  bool has_badge = false;
  int64_t badge_count = 0;
  bool badge_over = false;
  bool working = false;
  bool needs_you = false;
};
struct SdkRow {
  std::string id;
  std::string group_id;
  bool enabled = false;
};
struct SdkBar {
  std::string kind_id = "none";
  int64_t repo_count = 0;
  int64_t byte_count = 0;
  int64_t moved_byte_count = 0;
  std::string holder_name;
  std::string destination_name;
  std::optional<std::vector<std::string>> skipped_repo_names;
  int64_t days_left = 0;
  std::string action_id;
  std::string screen_id;
};
struct SdkShell {
  std::optional<std::vector<SdkTab>> tabs;
  std::optional<std::vector<SdkRow>> settings_rows;
  std::optional<SdkBar> bar;
  bool update_required = false;
  bool opens_storage_join = false;
  std::string warning_id;
};

}  // namespace

UR_TEST(TheShellShowsFiveSectionsInOrderEachWithATitle) {
  std::vector<std::string> ids;
  for (const SectionInfo& info : kSections) {
    ids.push_back(info.id);
    UR_EXPECT_TRUE(&InfoOf(info.section) == &info);
    UR_EXPECT_TRUE(SectionById(info.id) == info.section);
    UR_EXPECT_TRUE(*info.title.english != '\0');
  }
  UR_EXPECT_TRUE(ids == (std::vector<std::string>{"connect", "burner", "bot", "support", "account"}));
  UR_EXPECT_FALSE(SectionById("leaderboard").has_value());
}

UR_TEST(APressOnAnotherSectionComesBackToWhereItWasLeft) {
  Navigator nav;
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Connect, true, {}, false}));
  nav.Select(Section::Bot);
  nav.OpenFromFirst({"T8", "agent 1"});
  nav.Open({"T3"});
  nav.Select(Section::Burner);
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Burner, true, {}, false}));
  nav.Select(Section::Bot);
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Bot, false, Route{"T3"}, true}));
  // the section on show goes to its first screen
  nav.Select(Section::Bot);
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Bot, true, {}, false}));
}

UR_TEST(BackClosesOneScreenAndEndsAtTheList) {
  Navigator nav;
  nav.Select(Section::Burner);
  nav.OpenFromFirst({"B5", "m1"});
  nav.Open({"B9"});
  nav.Open({"B9"});  // twice is once
  nav.Back();
  UR_EXPECT_TRUE(nav.Current().detail == Route({"B5", "m1"}));
  nav.Back();
  nav.Back();
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Burner, true, {}, false}));
}

UR_TEST(TwoPanesKeepTheListAndResizingLosesNothing) {
  Navigator nav = TwoPanes();
  nav.Select(Section::Burner);
  nav.OpenFromFirst({"B5", "m1"});
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Burner, true, Route{"B5", "m1"}, false}));
  // another row takes the pane, and a screen from it can go back
  nav.OpenFromFirst({"B5", "m2"});
  nav.Open({"B9"});
  UR_EXPECT_TRUE(nav.Current().canGoBack);
  nav.SetTwoPanes(false);
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Burner, false, Route{"B9"}, true}));
  nav.SetTwoPanes(true);
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Burner, true, Route{"B9"}, true}));
}

UR_TEST(ADetailGoesBesideItsListWhereBothHaveRoom) {
  UR_EXPECT_TRUE(!DetailGoesBeside(kListDip + 399));
  UR_EXPECT_TRUE(DetailGoesBeside(kListDip + 400));
  // as text grows, so does the room both need
  UR_EXPECT_TRUE(!DetailGoesBeside(1300, 2));
  UR_EXPECT_TRUE(DetailGoesBeside(1360, 2));
}

UR_TEST(TodaysPagesOpenUnderAccount) {
  Navigator nav = TwoPanes();
  nav.Select(Section::Account);
  // nothing opens by itself beside the list
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Account, true, std::nullopt, false}));
  nav.Select(Section::Connect);
  nav.FollowAppPage("sessions");
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Account, true, Route{"sessions"}, true}));
  // from the page that leads to it
  nav.Back();
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Account, true, Route{"account"}, false}));
  nav.FollowAppPage("earnings");
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Account, true, Route{"earnings"}, false}));
  // the survey, not the Support section's conversation
  nav.FollowAppPage("support");
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Account, true, Route{"support"}, true}));
  nav.Back();
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Account, true, Route{"settings"}, false}));
  nav.FollowAppPage("connect");
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Connect, true, {}, false}));
  UR_EXPECT_TRUE(IsAppPage("api_keys"));
  UR_EXPECT_FALSE(IsAppPage("A1"));
  // one pane shows the list first
  nav.SetTwoPanes(false);
  nav.Select(Section::Account);
  nav.Select(Section::Account);
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Account, true, {}, false}));
  nav.Reset();
  UR_EXPECT_TRUE(nav.section() == Section::Connect);
  UR_EXPECT_TRUE(nav.screens(Section::Account).empty());
}

UR_TEST(ALinkToASectionsFirstScreenOpensNothingOverIt) {
  Navigator nav = TwoPanes();
  // beside the list it would be the list once more
  nav.Follow(Section::Burner, {{"B1"}});
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Burner, true, {}, false}));
  nav.Follow(Section::Burner, {{"B1"}, {"B5", "m1"}});
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Burner, true, Route{"B5", "m1"}, false}));
  // and with one pane, Back would lead from it to itself
  nav.SetTwoPanes(false);
  nav.Follow(Section::Bot, {{"T1"}});
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Bot, true, {}, false}));
  // one of its things is a screen of its own
  nav.Follow(Section::Bot, {{"T1", "run1"}});
  UR_EXPECT_TRUE(nav.Current() == (Panes{Section::Bot, false, Route{"T1", "run1"}, true}));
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
                                         {767, SectionBar::Rail, false},
                                         {768, SectionBar::Rail, true},
                                         {1007, SectionBar::Rail, true},
                                         {1008, SectionBar::WideRail, true},
                                         {1920, SectionBar::WideRail, true}}) {
    UR_EXPECT_TRUE(ShellLayoutFor(c.width) == (ShellLayout{c.bar, c.twoPanes}));
  }
  // two panes never close as the window widens
  bool twoPanes = false;
  for (int width = 400; width < 2000; ++width) {
    UR_EXPECT_TRUE(ShellLayoutFor(width).twoPanes || !twoPanes);
    twoPanes = ShellLayoutFor(width).twoPanes;
  }
}

UR_TEST(LargeTextFoldsTheShellAsANarrowerWindowDoes) {
  for (int width = 400; width < 2000; width += 50) {
    UR_EXPECT_TRUE(ShellLayoutFor(2 * width, 2) == ShellLayoutFor(width));
    UR_EXPECT_TRUE(ShellLayoutFor(width, 0.8) == ShellLayoutFor(width));
  }
}

// Today's Account page in a language: its least width, and the plan beside it from a
// fold of 900 (AccountPage::ApplyBreakpoint), as measured in the app.
struct AccountIn {
  int need;
  mutable std::vector<int> asked = {};

  int operator()(int fold) const {
    asked.push_back(fold);
    return need + (fold >= 900 ? 361 : 0);
  }
};
constexpr int kEnglish = 477;
constexpr int kGerman = 541;
constexpr int kRussian = 674;

PageRooms RoomsAt(int windowDip) {
  const ShellLayout layout = ShellLayoutFor(windowDip);
  const int alone = windowDip - SectionBarDip(layout.bar);
  return {layout.twoPanes ? alone - kListDip : 0, alone};
}

UR_TEST(APageStandsBesideItsListOnlyWhereItsWordsFit) {
  const Route account{"account"};
  // a window of 900 has 532 beside the list
  UR_EXPECT_TRUE(PageFit().Choose(account, RoomsAt(900), 1, true, AccountIn{kEnglish}).beside);
  UR_EXPECT_FALSE(PageFit().Choose(account, RoomsAt(900), 1, true, AccountIn{kGerman}).beside);
  UR_EXPECT_FALSE(PageFit().Choose(account, RoomsAt(900), 1, true, AccountIn{kRussian}).beside);
  UR_EXPECT_TRUE(PageFit().Choose(account, RoomsAt(1200), 1, true, AccountIn{kRussian}).beside);
  // one at a time there, whatever fits
  UR_EXPECT_FALSE(PageFit().Choose(account, RoomsAt(700), 1, true, AccountIn{200}).beside);
  // a screen of the sidecar's is asked the same, and folds nothing
  const PageForm screen = PageFit().Choose({"B5", "m1"}, RoomsAt(900), 1, false, AccountIn{533});
  UR_EXPECT_TRUE(screen == (PageForm{false, false}));
}

UR_TEST(OtherWordsInAnOpenPageMoveIt) {
  PageFit fit;
  const Route account{"account"};
  UR_EXPECT_TRUE(fit.Choose(account, RoomsAt(900), 1, true, AccountIn{kEnglish}).beside);
  fit.Forget();
  UR_EXPECT_FALSE(fit.Choose(account, RoomsAt(900), 1, true, AccountIn{kRussian}).beside);
  fit.Forget();
  UR_EXPECT_TRUE(fit.Choose(account, RoomsAt(900), 1, true, AccountIn{kEnglish}).beside);
}

UR_TEST(APageDoesNotFlipWhileTheWindowIsDragged) {
  PageFit fit;
  const Route account{"account"};
  const auto beside = [&](int width) {
    return fit.Choose(account, RoomsAt(width), 1, true, AccountIn{kGerman}).beside;
  };
  // it leaves the list where it no longer fits, at 909, and goes back 24 later
  UR_EXPECT_TRUE(beside(909));
  UR_EXPECT_FALSE(beside(908));
  UR_EXPECT_FALSE(beside(909));
  UR_EXPECT_FALSE(beside(932));
  UR_EXPECT_TRUE(beside(933));
  UR_EXPECT_TRUE(beside(909));
  // a page opened new goes where it fits
  UR_EXPECT_FALSE(beside(908));
  UR_EXPECT_TRUE(fit.Choose({"settings"}, RoomsAt(909), 1, true, AccountIn{kGerman}).beside);
}

UR_TEST(APageTooWideInMorePanesKeepsTheListAndFolds) {
  const Route account{"account"};
  // from a window of 1352 the page folds in two, and in German both do not fit at first
  PageFit fit;
  const auto at = [&](int width, const AccountIn& words) {
    return fit.Choose(account, RoomsAt(width), 1, true, words);
  };
  UR_EXPECT_TRUE(at(1351, {kGerman}) == (PageForm{true, false}));
  UR_EXPECT_TRUE(at(1352, {kGerman}) == (PageForm{true, true}));
  UR_EXPECT_TRUE(at(1425, {kGerman}) == (PageForm{true, true}));
  UR_EXPECT_TRUE(at(1426, {kGerman}) == (PageForm{true, false}));
  UR_EXPECT_TRUE(at(1402, {kGerman}) == (PageForm{true, false}));
  // English has the room at once
  UR_EXPECT_TRUE(PageFit().Choose(account, RoomsAt(1352), 1, true, AccountIn{kEnglish}) ==
                 (PageForm{true, false}));

  // while it is dragged the page is not asked for more panes at every step
  const AccountIn words{kGerman};
  PageFit dragged;
  for (int width = 1352; width < 1392; ++width) {
    UR_EXPECT_TRUE(dragged.Choose(account, RoomsAt(width), 1, true, words) ==
                   (PageForm{true, true}));
  }
  int more = 0;
  for (const int fold : words.asked) more += fold >= 900 ? 1 : 0;
  UR_EXPECT_EQ(more, 1);
  // and the fold asked last is the one it stands in
  UR_EXPECT_EQ(words.asked.back(), FoldDip(400));
}

UR_TEST(APageWiderThanTheWindowStandsAloneAndFolded) {
  UR_EXPECT_TRUE(PageFit().Choose({"account"}, RoomsAt(480), 1, true, AccountIn{kRussian}) ==
                 (PageForm{false, true}));
  UR_EXPECT_EQ(FoldDip(620), 668);
  UR_EXPECT_EQ(FoldDip(620, true), 448);
  UR_EXPECT_EQ(FoldDip(380, true), 428);
}

UR_TEST(ASnapshotsEditsAreSplicesOverTheRowsHeld) {
  using Splices = std::vector<RowSplice>;
  UR_EXPECT_TRUE(RowSplices(0, true, std::vector<Edit>{{0, 0, 3}}, 3) == (Splices{{0, 0, 0, 3}}));
  // a reset clears what is held first
  UR_EXPECT_TRUE(RowSplices(5, true, std::vector<Edit>{{0, 0, 2}}, 2) ==
                 (Splices{{0, 5, 0, 0}, {0, 0, 0, 2}}));
  // a page in front, one row changed, and the oldest gone, each after the last
  UR_EXPECT_TRUE(RowSplices(4, false, std::vector<Edit>{{0, 0, 2}, {3, 1, 1}, {5, 1, 0}}, 3) ==
                 (Splices{{0, 0, 0, 2}, {3, 1, 2, 1}, {5, 1, 3, 0}}));
  UR_EXPECT_TRUE(RowSplices(4, false, std::vector<Edit>{}, 0) == Splices{});
  // what does not fit is another snapshot's
  for (const Edit& bad : {Edit{5, 0, 1}, Edit{3, 2, 1}, Edit{-1, 0, 1}, Edit{0, 0, 2}, Edit{0, 0, 0}}) {
    UR_EXPECT_FALSE(RowSplices(4, false, std::vector<Edit>{bad}, 1).has_value());
  }
}

UR_TEST(AListAsksForAnEndOnceUntilTheNextSnapshot) {
  UR_EXPECT_TRUE(ListEndOf(true, "idle") == ListEnd::More);
  UR_EXPECT_TRUE(ListEndOf(false, "idle") == ListEnd::None);
  UR_EXPECT_TRUE(ListEndOf(true, "loading") == ListEnd::Loading);
  UR_EXPECT_TRUE(ListEndOf(true, "failed") == ListEnd::Failed);
  ListWindow window;
  window.SetEnds(ListEnd::More, ListEnd::None);
  UR_EXPECT_FALSE(window.OnScroll({9000, 10000, 1000}).older);
  UR_EXPECT_TRUE(window.OnScroll({900, 10000, 1000}).older);
  UR_EXPECT_FALSE(window.OnScroll({0, 10000, 1000}).older);
  window.SetEnds(ListEnd::Loading, ListEnd::None);
  UR_EXPECT_FALSE(window.OnScroll({0, 10000, 1000}).older);
  window.SetEnds(ListEnd::More, ListEnd::None);
  UR_EXPECT_TRUE(window.OnScroll({0, 10000, 1000}).older);
  // what failed is the person's to ask for again
  window.SetEnds(ListEnd::Failed, ListEnd::None);
  UR_EXPECT_FALSE(window.OnScroll({0, 10000, 1000}).older);
}

UR_TEST(AListFollowsItsNewestRowOnlyWhileThePersonIsAtIt) {
  ListWindow window;
  UR_EXPECT_TRUE(window.follows());
  window.OnScroll({2000, 3000, 1000});
  // rows arrived below, and a row grew: the end moved, the person did not
  window.OnScroll({2000, 3400, 1000});
  UR_EXPECT_TRUE(window.follows());
  window.OnScroll({1900, 3400, 1000});
  UR_EXPECT_FALSE(window.follows());
  // rows above were measured while the person reads
  window.OnScroll({1950, 3450, 1000});
  UR_EXPECT_FALSE(window.follows());
  window.OnScroll({2440, 3450, 1000});
  UR_EXPECT_TRUE(window.follows());
  // the end of a window with newer rows past it is not the newest row
  window.SetEnds(ListEnd::None, ListEnd::More);
  UR_EXPECT_FALSE(window.follows());
  UR_EXPECT_TRUE(window.OnScroll({2450, 3450, 1000}).newer);
  window.SetEnds(ListEnd::More, ListEnd::None);
  UR_EXPECT_TRUE(window.follows());
}

// A touchpad moves a list by a few pixels at a time.
UR_TEST(ASlowScrollLeavesTheNewestRow) {
  ListWindow window;
  window.OnScroll({2000, 3000, 1000});
  for (double value : {1996.0, 1991.0, 1987.0}) {
    window.OnScroll({value, 3000, 1000});
    UR_EXPECT_FALSE(window.follows());
  }
  // rows arrive: the person still reads
  window.OnScroll({1987, 3400, 1000});
  UR_EXPECT_FALSE(window.follows());
  window.OnScroll({2385, 3400, 1000});
  UR_EXPECT_TRUE(window.follows());
}

// The rows at the end are measured as they come into view, and may be as long together as was
// guessed: the place then moves with them, and nobody scrolled.
UR_TEST(AListOnItsWayToTheNewestRowKeepsFollowing) {
  ListWindow window;
  window.OnScroll({0, 3000, 1000});
  window.Settle(true);
  window.OnScroll({2000, 3000, 1000});
  window.OnScroll({1910, 3000, 1000});
  UR_EXPECT_TRUE(window.follows());
  window.OnScroll({2000, 3000, 1000});
  window.Settle(false);
  window.OnScroll({1910, 3000, 1000});
  UR_EXPECT_FALSE(window.follows());
  // and another row that the person asks for ends it
  window.Follow();
  window.Settle(true);
  window.Leave();
  window.OnScroll({1500, 3000, 1000});
  UR_EXPECT_FALSE(window.follows());
}

UR_TEST(ANewestFirstListTurnsBothEndsAround) {
  ListWindow window(ListWindow::Newest::Top);
  window.SetEnds(ListEnd::More, ListEnd::None);
  window.OnScroll({0, 10000, 1000});
  UR_EXPECT_TRUE(window.follows());
  UR_EXPECT_TRUE(window.OnScroll({9000, 10000, 1000}).older);
  UR_EXPECT_FALSE(window.follows());
  window.Follow();
  UR_EXPECT_TRUE(window.follows());
}

// The kit's "shown" cases (Android's kit-vectors.json), from the state on: which
// state a read is in is decided and tested in the sdk.
UR_TEST(AListIsGoneThroughAtItsFootOrHundredsOfRowsOn) {
  ListWindow window(ListWindow::Newest::Top);
  window.SetEnds(ListEnd::None, ListEnd::None);
  UR_EXPECT_FALSE(window.isThrough(false));
  UR_EXPECT_TRUE(window.isThrough(true));
  // more rows are still to come under the last one
  for (const ListEnd below : {ListEnd::More, ListEnd::Loading, ListEnd::Failed}) {
    window.SetEnds(below, ListEnd::None);
    UR_EXPECT_FALSE(window.isThrough(true));
  }
  // so far on that its first rows are no longer held
  window.SetEnds(ListEnd::More, ListEnd::More);
  UR_EXPECT_TRUE(window.isThrough(false));
}

UR_TEST(EachStateOfAReadHasItsOwnWords) {
  const ReadWords words{"No sessions yet", "Sessions couldn't be read", "", "Only an admin can see this", ""};
  const auto view = [&words](const Read& read) {
    return ReadViewOf(read, words, "Not available right now", "Unlock this device to use this");
  };
  UR_EXPECT_TRUE(view({"loading"}).body == ReadBody::Loading);
  const ReadView kept = view({"content", "offline", false, 1700});
  UR_EXPECT_TRUE(kept.body == ReadBody::Content && kept.stale == Staleness::Offline);
  UR_EXPECT_EQ(kept.updatedAtMillis, 1700);
  UR_EXPECT_TRUE(view({"content", "refresh_failed", true}).retry);
  UR_EXPECT_TRUE(view({"empty"}).message == "No sessions yet");
  UR_EXPECT_TRUE(view({"failed", "none", true}).message == "Sessions couldn't be read");
  UR_EXPECT_TRUE(view({"not_allowed"}).message == "Only an admin can see this");
  UR_EXPECT_TRUE(view({"locked"}).message == "Unlock this device to use this");
  // "Nothing waits for you" is said by a read that worked, and no older one
  ReadWords waiting{"Nothing waits", "Couldn't load"};
  waiting.emptyMustBeNew = true;
  const auto asked = [&waiting](const Read& read) { return ReadViewOf(read, waiting, "", ""); };
  UR_EXPECT_TRUE(asked({"empty"}).message == "Nothing waits");
  for (const char* stale : {"offline", "refresh_failed"}) {
    const ReadView old = asked({"empty", stale});
    UR_EXPECT_TRUE(old.message == "Couldn't load" && old.retry);
    UR_EXPECT_TRUE(old.stale != Staleness::None);
    UR_EXPECT_TRUE(view({"empty", stale}).message == "No sessions yet");
  }
  // what is wrong with the person's storage says more than the page's own words, but not
  // than who may see it
  const std::string storage = WordsForStorage("storage_switching")->english;
  const auto moving = [&](const char* state) {
    return ReadViewOf(Read{state}, words, "Not available right now", "Unlock this device", storage);
  };
  UR_EXPECT_TRUE(moving("failed").message == storage && moving("unavailable").message == storage);
  UR_EXPECT_TRUE(moving("not_allowed").message == "Only an admin can see this");
  UR_EXPECT_TRUE(moving("locked").message == "Unlock this device");
  UR_EXPECT_TRUE(moving("empty").message == "No sessions yet");
  UR_EXPECT_FALSE(WordsForStorage("something_new").has_value());
  // a state this app does not know is never drawn as empty
  for (const char* state : {"unavailable", "", "something_new"}) {
    UR_EXPECT_TRUE(view({state}).message == "Not available right now");
    UR_EXPECT_TRUE(view({state}).body == ReadBody::Message);
  }
}

UR_TEST(ABadgeSaysWhenThereAreMoreThanItsCount) {
  UR_EXPECT_TRUE(BadgeText({"burner", 7}) == std::string("7"));
  UR_EXPECT_TRUE(BadgeText({"bot", 99, true}) == std::string("99+"));
  UR_EXPECT_TRUE(BadgeText({"bot", 0}) == std::string());
  UR_EXPECT_TRUE(BadgeText({"bot", 0, true}) == std::string());
}

// The shell is closed until the sdk opens it, with no badge and no bar.
UR_TEST(AShellStateStartsClosed) {
  const ShellState state;
  UR_EXPECT_TRUE(!state.open);
  UR_EXPECT_TRUE(state.badges.empty() && state.bar.kind == "none");
}

UR_TEST(TheShellTakesTheSdksSnapshot) {
  SdkShell shell;
  shell.tabs = std::vector<SdkTab>{{"connect"},
                                   {"burner", true, 7},
                                   {"bot", false, 0, false, true},
                                   {"support", true, 99, true}};
  shell.settings_rows =
      std::vector<SdkRow>{{"pending_approvals", "approvals", true}, {"survey", "", true}};
  shell.bar = SdkBar{"skipped", 1, 2048, 0, "sam-phone", "nas",
                     std::vector<std::string>{"notes", "photos"}, 0, "review", "storage_move"};
  ShellState state;
  state.state = "online";
  state.developer = true;
  TakeShell(state, shell);
  UR_EXPECT_TRUE(state.badges == (std::vector<Badge>{{"burner", 7}, {"support", 99, true}}));
  UR_EXPECT_TRUE(state.working == std::vector<std::string>{"bot"});
  // a section at work waits for nobody
  UR_EXPECT_TRUE(state.needing.empty());
  UR_EXPECT_TRUE(state.settingsRows == (std::vector<ShellRow>{
                                           {"pending_approvals", "approvals", true},
                                           {"survey", "", true}}));
  UR_EXPECT_TRUE(state.bar.skippedRepoNames == (std::vector<std::string>{"notes", "photos"}));
  UR_EXPECT_TRUE(state.bar.action == "review" && state.bar.screen == "storage_move");
  // that the network needs a newer version is said until the sdk says otherwise (1264)
  UR_EXPECT_FALSE(state.updateRequired);
  shell.update_required = true;
  const ShellState before = state;
  TakeShell(state, shell);
  UR_EXPECT_TRUE(state.updateRequired && state != before);
  shell.update_required = false;
  TakeShell(state, shell);
  UR_EXPECT_TRUE(state == before);
  // and a page that is to open by itself, until it did
  shell.opens_storage_join = true;
  TakeShell(state, shell);
  UR_EXPECT_TRUE(state.opensStorageJoin && state != before);
  shell.opens_storage_join = false;
  TakeShell(state, shell);
  UR_EXPECT_TRUE(state == before);
  shell.warning_id = "only_enclave";
  TakeShell(state, shell);
  UR_EXPECT_TRUE(state.warning == "only_enclave" && state != before);
  shell.warning_id.clear();
  TakeShell(state, shell);
  UR_EXPECT_TRUE(state == before);
  // the dot comes beside the work, and is a change of its own
  shell.tabs->at(2).needs_you = true;
  TakeShell(state, shell);
  UR_EXPECT_TRUE(state.needing == std::vector<std::string>{"bot"} &&
                 state.working == before.working && state != before);
  // what the snapshot has no word on stays
  UR_EXPECT_TRUE(state.state == "online" && state.developer);
  // the bar goes when the sdk says none, with all that was in it
  shell.bar = SdkBar{};
  shell.tabs.reset();
  TakeShell(state, shell);
  UR_EXPECT_TRUE(state.bar == MigrationBar{} && state.badges.empty() && state.working.empty() &&
                 state.needing.empty());
}

// What is lost with this device alone stands over Storage, and over Burner where a recovery
// code ends it.
UR_TEST(AWarningStandsOverStorageAndOneOverBurner) {
  for (const char* warning : {"only_device", "only_store", "only_enclave"}) {
    UR_EXPECT_TRUE(WarnsOver(warning, "ST3", false));
    UR_EXPECT_FALSE(WarnsOver(warning, "T1", false));
    UR_EXPECT_TRUE(WarnsOver(warning, "B1", true) == (std::string(warning) == "only_device"));
  }
  UR_EXPECT_FALSE(WarnsOver("", "ST3", true));
  // the two pages that have the whole line leave the shell's out
  UR_EXPECT_FALSE(SaysEnclaveOver("ST3") || SaysEnclaveOver("ST7"));
  UR_EXPECT_TRUE(SaysEnclaveOver("T1") && SaysEnclaveOver("connect") && SaysEnclaveOver(""));
}

// The bar has one sentence for each kind that the sdk has, with the days as it counts them.
UR_TEST(EachKindOfTheBarHasASentence) {
  const std::string line =
      wiring::FunctionBody(wiring::ReadCode("sidecar/ShellFrame.cpp"), "static std::string Line(");
  for (const char* kind : {"waiting", "moving", "outside", "skipped", "countdown", "ends"})
    UR_EXPECT_TRUE_MSG(kind, wiring::Contains(line, std::string("migration_bar_") + kind));
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(line, "InDaysText(bar.daysLeft)"));
  // a plan's end is the sdk's own lines
  UR_EXPECT_TRUE(wiring::Contains(line, "if (bar.kind == \"plan_end\") return bar.text;"));
  // so is the offer of a plan's storage
  UR_EXPECT_TRUE(wiring::Contains(line, "if (bar.kind == \"offer\") return bar.text;"));
}

// The bar's kinds, buttons and screens and the storage's sentences are the sdk's, which has no list
// of them that this app is compiled against: one that isn't known here shows nothing.
UR_TEST(TheBarKnowsEachNameOfTheSdk) {
  const std::string rules = ReadSdk("sidecar_shell_rules.go");
  if (rules.empty()) UR_SKIP("no sdk beside this repository (set URNETWORK_SDK_SOURCE)");
  const std::string frame = wiring::ReadCode("sidecar/ShellFrame.cpp");
  const std::string line = wiring::FunctionBody(frame, "static std::string Line(");
  std::vector<std::string> kinds =
      NamesIn(ReadSdk("sidecar_storage_bar.go"), R"re(sidecarStorageBar\w+\s*=\s*"(\w+)")re");
  UR_EXPECT_TRUE(!kinds.empty());
  // a kind whose names aren't known is said as another
  for (const std::string& kind :
       NamesIn(wiring::FunctionBody(rules, "saidKindId() string"), R"re(return "(\w+)")re")) {
    kinds.push_back(kind);
  }
  for (const std::string& kind : kinds) {
    // no bar, and where one comes from
    if (kind == "none" || kind == "provider") continue;
    UR_EXPECT_TRUE_MSG("the bar's kind " + kind,
                       wiring::Contains(line, "if (bar.kind == \"" + kind + "\")"));
  }

  const std::string titles = wiring::FunctionBody(frame, "static const char* ActionTitle(");
  const std::vector<std::string> actions =
      NamesIn(rules, R"re(SidecarShellBarAction\w+\s*=\s*"(\w*)")re");
  UR_EXPECT_TRUE(!actions.empty());
  for (const std::string& action : actions) {
    UR_EXPECT_TRUE_MSG("the bar's button " + action,
                       wiring::Contains(titles, "\"migration_bar_" + action + "\""));
  }

  const std::string words = wiring::ReadCode("sidecar/storage/StorageLines.cpp");
  // what only a browser or a phone gets
  const std::vector<std::string> elsewhere = {
      "storage_home_offer_browser", "storage_move_blocked_reload", "storage_move_blocked_session",
      "storage_move_load",          "storage_move_load_failed",    "storage_move_use_mobile_data",
      "storage_move_wait_unmetered"};
  for (const char* file : {"sidecar_storage_home.go", "sidecar_storage_move_words.go",
                           "sidecar_storage_stays.go"}) {
    const std::string source = ReadSdk(file);
    std::vector<std::string> ids =
        NamesIn(source, R"re("((?:account_compute|other_device|storage|takeout)_[a-z_]+)")re");
    UR_EXPECT_TRUE_MSG(file, !ids.empty());
    // what the sdk puts together itself: for a person on Pro, for who has no name, and where
    // the storage comes from or goes to
    for (const std::string& id : NamesIn(source, R"re(\bword\("(\w+)"\))re")) ids.push_back(id + "_pro");
    for (const std::string& id : NamesIn(source, R"re(\bsay\("(\w+)", \w+, )re")) {
      for (const char* end : {"_unnamed", "_device", "_unnamed_device"}) ids.push_back(id + end);
    }
    for (const std::string& id : NamesIn(source, R"re(\bsay\("(\w+)", \w+\))re"))
      ids.push_back(id + "_urnetwork");
    for (const std::string& id : ids) {
      if (std::find(elsewhere.begin(), elsewhere.end(), id) != elsewhere.end()) continue;
      UR_EXPECT_TRUE_MSG("the words of " + id, wiring::Contains(words, "\"" + id + "\""));
    }
  }
}

// What a plan offers is in no list of moves: the move's page has to look for it, as from Storage.
UR_TEST(TheBarsButtonOpensItsPage) {
  MigrationBar bar;
  bar.kind = "waiting";
  bar.screen = "storage_move";
  UR_EXPECT_TRUE(RouteOfBar(bar) == Route{"ST7"});
  bar.kind = "offer";
  UR_EXPECT_TRUE(RouteOfBar(bar) == (Route{"ST7", "pro"}));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/storage/Storage.hpp"),
                                  "kMoveForPro = \"pro\";"));
  bar.kind = "plan_end";
  bar.screen = "storage";
  UR_EXPECT_TRUE(RouteOfBar(bar) == Route{"ST3"});
}

UR_TEST(TheSdksScreenNamesHaveTheirRoutes) {
  UR_EXPECT_TRUE(*RouteOfScreen("storage_move") == Route{"ST7"});
  UR_EXPECT_TRUE(*RouteOfScreen("survey") == Route{"support"});
  UR_EXPECT_TRUE(*RouteOfScreen("needs_you") == Route{"needs_you"});
  // a tab's own first screen is the tab
  UR_EXPECT_TRUE(!RouteOfScreen("support_conversation") && !RouteOfScreen("bot"));
}

// Sizes and screens of the design (DESIGN-ICON.md section 1).
UR_TEST(AFewPixelsTakeTheTinyPicture) {
  UR_EXPECT_TRUE(icons::DrawsTiny(20, 1) && icons::DrawsTiny(20, 1.25));
  UR_EXPECT_TRUE(!icons::DrawsTiny(20, 1.5) && !icons::DrawsTiny(20, 2));
  UR_EXPECT_TRUE(icons::DrawsTiny(16, 1.75) && !icons::DrawsTiny(16, 2));
  UR_EXPECT_TRUE(!icons::DrawsTiny(48, 1));
}

// One that did not read would be a blank space.
UR_TEST(EveryShellIconReadsAndIsTheSameWithADecimalComma) {
  const bool comma = urnw::test::DecimalComma().here();
  std::vector<const char*> paths;
  for (const Icon& icon : {icons::kLeaderboard, icons::kComputeBalance, icons::kTeam, icons::kBridge,
                           icons::kConnectedApps, icons::kPlans, icons::kStorage}) {
    UR_EXPECT_TRUE(!icon.empty());
    for (const IconPath& path : icon) paths.push_back(path.data);
  }
  for (const char* path : {icons::kBot, icons::kBotTiny, icons::kRing, icons::kDot}) {
    paths.push_back(path);
  }
  paths.insert(paths.end(), icons::kPeople.begin(), icons::kPeople.end());
  for (const char* path : paths) {
    const auto segments = urnw::glyph::ParsePath(path);
    UR_EXPECT_TRUE_MSG(path, segments && !segments->empty());
    const std::string problem = comma ? urnw::test::ProblemWithAComma(path) : "";
    UR_EXPECT_TRUE_MSG(std::string(path) + " " + problem, problem.empty());
  }
  if (!comma) UR_SKIP(urnw::test::kNoDecimalComma);
}
