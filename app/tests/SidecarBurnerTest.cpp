// What Burner's screens work out for themselves (sidecar/burner/BurnerRules.hpp): a
// route's parts, the rows of a card between two snapshots, the days of a list of mail,
// the time on a row of it, and an id of the sdk's that the app does not know.
// SPDX-License-Identifier: MPL-2.0
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/burner/BurnerRules.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

using namespace urnw::sidecar;
using namespace urnw::sidecar::burner;
namespace wiring = urnw::testing::wiring;

namespace {

struct Edit {
  int64_t start = 0;
  int64_t removed = 0;
  int64_t added = 0;
};

struct List {
  bool reset = false;
  bool has_older = false;
  std::string older = "idle";
  std::optional<std::vector<Edit>> edits;
};

using Lines = std::vector<std::string>;

// the card after the steps, as KeyedRows makes them
Lines After(Lines held, const Lines& next) {
  for (const RowStep& step : RowSteps(held, next)) {
    const auto at = held.begin() + static_cast<std::ptrdiff_t>(step.at);
    if (step.kind == RowStep::Kind::Remove) {
      if (at == held.end() || *at != step.key) return {"wrong row"};
      held.erase(at);
    } else {
      held.insert(at, step.key);
    }
  }
  return held;
}

bool SameMark(const DayMarks::Edit& edit, const std::string& key, const std::string& text,
              bool drop) {
  return edit.key == key && edit.text == text && edit.drop == drop;
}

}  // namespace

UR_TEST(BurnerRouteArgumentKeepsItsPartsInOrder) {
  const std::string argument = JoinParts({"family@lee.ur.xyz", "", "repo-1"});
  UR_EXPECT_TRUE(PartOf(argument, 0) == "family@lee.ur.xyz");
  UR_EXPECT_TRUE(PartOf(argument, 1).empty());
  UR_EXPECT_TRUE(PartOf(argument, 2) == "repo-1");
  UR_EXPECT_TRUE(PartOf(argument, 3).empty());
  // the same place is the same route, with or without its empty parts
  UR_EXPECT_TRUE(JoinParts({"sam@lee.ur.xyz", ""}) == JoinParts({"sam@lee.ur.xyz"}));
  UR_EXPECT_TRUE(PartOf("", 0).empty());
}

UR_TEST(BurnerCardKeepsTheRowsThatStay) {
  // a row between two others: they are not touched, so neither loses the focus
  UR_EXPECT_TRUE(RowSteps({"a", "c"}, {"a", "b", "c"}) ==
                 (std::vector<RowStep>{{RowStep::Kind::Insert, 1, "b"}}));
  UR_EXPECT_TRUE(RowSteps({"a", "b", "c"}, {"a", "c"}) ==
                 (std::vector<RowStep>{{RowStep::Kind::Remove, 1, "b"}}));
  UR_EXPECT_TRUE(RowSteps({"a", "b"}, {"a", "b"}).empty());
}

UR_TEST(BurnerCardFollowsEveryOrder) {
  const std::vector<Lines> lists = {{},         {"a"},           {"a", "b", "c"}, {"c", "a", "b"},
                                    {"b", "d"}, {"d", "c", "b"}, {"x", "a", "y"}, {"b", "a"}};
  for (const Lines& held : lists) {
    for (const Lines& next : lists) UR_EXPECT_TRUE(After(held, next) == next);
  }
}

UR_TEST(BurnerListHoldsWhatItsEditsSay) {
  HeldRows<std::string> rows;
  rows.Take(std::optional<List>({true, true, "idle", std::vector<Edit>{{0, 0, 3}}}),
            std::optional<Lines>({"a", "b", "c"}));
  UR_EXPECT_TRUE(rows.rows() == (Lines{"a", "b", "c"}));
  UR_EXPECT_TRUE(rows.end() == ListEnd::More);
  // nothing said of the list leaves it
  rows.Take(std::optional<List>(), std::optional<Lines>());
  UR_EXPECT_TRUE(rows.rows().size() == 3);
  rows.Take(std::optional<List>({false, false, "failed", std::vector<Edit>{{1, 1, 2}}}),
            std::optional<Lines>({"x", "y"}));
  UR_EXPECT_TRUE(rows.rows() == (Lines{"a", "x", "y", "c"}));
  UR_EXPECT_TRUE(rows.end() == ListEnd::Failed);
  // the edits of another list change nothing
  rows.Take(std::optional<List>({false, false, "idle", std::vector<Edit>{{9, 1, 0}}}),
            std::optional<Lines>());
  UR_EXPECT_TRUE(rows.rows().size() == 4);
  // a list that starts anew keeps nothing of the one before
  rows.Take(std::optional<List>({true, false, "idle", std::vector<Edit>{{0, 0, 1}}}),
            std::optional<Lines>({"z"}));
  UR_EXPECT_TRUE(rows.rows() == Lines{"z"});
}

UR_TEST(BurnerDaysMarkOnlyTheRowsThatChanged) {
  DayMarks marks;
  auto edits = marks.Take({"a", "b", "c"}, {{"today", 2}, {"yesterday", 1}}, true);
  UR_EXPECT_TRUE(edits.size() == 3);
  UR_EXPECT_TRUE(SameMark(edits[0], "a", "1today", false));
  UR_EXPECT_TRUE(SameMark(edits[1], "b", "0today", false));
  UR_EXPECT_TRUE(SameMark(edits[2], "c", "1yesterday", false));
  UR_EXPECT_TRUE(DayMarks::IsFirst(edits[0].text) && !DayMarks::IsFirst(edits[1].text));
  UR_EXPECT_TRUE(DayMarks::DayOf(edits[2].text) == "yesterday");
  // a new first row takes the day's name from the row under it, and no other row changes
  edits = marks.Take({"n", "a", "b", "c"}, {{"today", 3}, {"yesterday", 1}}, false);
  UR_EXPECT_TRUE(edits.size() == 2);
  UR_EXPECT_TRUE(SameMark(edits[0], "n", "1today", false));
  UR_EXPECT_TRUE(SameMark(edits[1], "a", "0today", false));
  // one that is gone is dropped
  edits = marks.Take({"n", "a", "b"}, {{"today", 3}}, false);
  UR_EXPECT_TRUE(edits.size() == 1);
  UR_EXPECT_TRUE(SameMark(edits[0], "c", "", true));
  UR_EXPECT_TRUE(marks.Take({"n", "a", "b"}, {{"today", 3}}, false).empty());
}

UR_TEST(BurnerUnknownIdsNeverReadAsDoneOrAsNothing) {
  // it may have gone out: never "Not sent", which would have it sent twice
  UR_EXPECT_TRUE(std::string(OutboxState("new_state").words.key) == "burner_state_maybe_sent");
  // it may have arrived, so nothing calls it a failure
  UR_EXPECT_TRUE(OutboxState("unconfirmed").say == Say::Caution);
  UR_EXPECT_TRUE(std::string(OutboxState("cancelled").words.key) == "burner_state_cancelled");
  UR_EXPECT_TRUE(std::string(AddressResult("refused", "MAIL_NOT_ALLOWED").words.key) ==
                 "burner_create_not_allowed");
  UR_EXPECT_TRUE(std::string(IndexerWords("new_state").key) == "burner_indexer_unknown");
  UR_EXPECT_TRUE(std::string(AddressResult("new_state", "").words.key) ==
                 "burner_create_unreadable");
  UR_EXPECT_TRUE(std::string(AddressCheck("new_state").words.key) == "burner_check_not_available");
  UR_EXPECT_TRUE(!LabelWords("new_state"));
}

UR_TEST(BurnerSaysWhoTurnedMailOffAndWhatTurnsItOnAgain) {
  UR_EXPECT_TRUE(std::string(MailOffWords(false).key) == "burner_mail_off");
  UR_EXPECT_TRUE(std::string(TurnOnMailWords(false).key) == "burner_records_enable");
  // for the whole network, by an Owner or Admin
  UR_EXPECT_TRUE(std::string(MailOffWords(true).key) == "burner_mail_turned_off");
  UR_EXPECT_TRUE(std::string(TurnOnMailWords(true).key) == "burner_mail_turn_on_again");
}

UR_TEST(BurnerNamesTheNetworksOwnDomainsAndHowManyMore) {
  UR_EXPECT_TRUE(DomainsText({}).empty());
  UR_EXPECT_TRUE(DomainsText({"shop.example", "team.example"}) ==
                 AddressText("shop.example") + ", " + AddressText("team.example"));
  const std::vector<std::string> many(11, "a.example");
  const std::string text = DomainsText(many);
  UR_EXPECT_TRUE(text.size() > 4 && text.substr(text.size() - 4) == ", +3");
}

UR_TEST(BurnerSaysWhatAMessageLeavesOut) {
  UR_EXPECT_TRUE(std::string(LeftOutWords("text").key) == "burner_left_out_text");
  UR_EXPECT_TRUE(std::string(LeftOutWords("end").key) == "burner_left_out_end");
  UR_EXPECT_TRUE(std::string(LeftOutWords("parts").key) == "burner_left_out_parts");
  UR_EXPECT_TRUE(LeftOutWords("").key == nullptr);
}

UR_TEST(BurnerImagesFromTheWebAreOfferedWithWhatTheirSenderLearns) {
  // the note stands as long as the button does, also while they load
  for (const char* state : {"offered", "loading"}) {
    UR_EXPECT_TRUE(std::string(WebPictureWords(state).words.key) == "burner_load_images_note");
    UR_EXPECT_TRUE(std::string(WebPictureWords(state).act.key) == "burner_load_images");
  }
  UR_EXPECT_TRUE(std::string(WebPictureWords("failed").act.key) == "retry");
  // a device with no way to load them offers none
  UR_EXPECT_TRUE(std::string(WebPictureWords("off").words.key) == "burner_load_images_off");
  UR_EXPECT_TRUE(WebPictureWords("off").act.key == nullptr);
  for (const char* state : {"", "loaded", "new_state"}) {
    UR_EXPECT_TRUE(WebPictureWords(state).words.key == nullptr);
    UR_EXPECT_TRUE(WebPictureWords(state).act.key == nullptr);
  }
}

// A message past its 30 days in Trash: why it is still there, and which device can help.
UR_TEST(TrashSaysWhyItKeepsAMessageLonger) {
  const auto key = [](const char* state, bool elsewhere, bool named) {
    const Words words = TrashWords(state, elsewhere, named);
    return std::string(words.key ? words.key : "");
  };
  UR_EXPECT_TRUE(key("", true, true).empty());
  UR_EXPECT_TRUE(key("clock", false, false) == "burner_trash_clock");
  UR_EXPECT_TRUE(key("clock", true, false) == "burner_trash_clock_other");
  UR_EXPECT_TRUE(key("offline", true, true) == "burner_trash_offline_device");
  UR_EXPECT_TRUE(key("busy", false, false) == "burner_trash_busy");
  // a reason that this app does not know is never silence
  UR_EXPECT_TRUE(key("something_new", false, false) == "burner_trash_failed");
}

UR_TEST(BurnerNamesTwoKindsOfAFileOnlyWhereBothHaveOne) {
  UR_EXPECT_TRUE(NamesBothKinds("EXE", "PDF"));
  UR_EXPECT_TRUE(!NamesBothKinds("", "PDF"));
  UR_EXPECT_TRUE(!NamesBothKinds("EXE", ""));
  UR_EXPECT_TRUE(!NamesBothKinds("PDF", "PDF"));
}

UR_TEST(BurnerAddressReadsLeftToRightAndMovesNothing) {
  UR_EXPECT_TRUE(AddressText("sam@lee") == "\u2066sam@\u200Blee\u2069");
  // an override in a name from a stranger does not reach the page
  UR_EXPECT_TRUE(AddressText("a\u202eb") == "\u2066ab\u2069");
  UR_EXPECT_TRUE(AddressText("").empty());
  UR_EXPECT_TRUE(NamesText({"shop.example", "market.example"}, 3) ==
                 "shop.example, market.example, +3");
  UR_EXPECT_TRUE(NamesText({}, 3).empty());
}

UR_TEST(BurnerAddressGoesOnAfterItsAtOrBeforeADot) {
  UR_EXPECT_TRUE(AddressText("a-b@c-d.ur.xyz") ==
                 "\u2066a-\u2060b@\u200Bc-\u2060d\u200B.ur\u200B.xyz\u2069");
  UR_EXPECT_TRUE(AddressText("@lee.ur") == "\u2066@lee\u200B.ur\u2069");
  UR_EXPECT_TRUE(AddressText("postmaster@") == "\u2066postmaster@\u2069");
  // so does an inbox that is called by it, and a name breaks between its words
  UR_EXPECT_TRUE(CalledText("a-b@c.xyz") == AddressText("a-b@c.xyz"));
  UR_EXPECT_TRUE(CalledText("Old-time mail") == "\u2068Old-time mail\u2069");
  UR_EXPECT_TRUE(CalledText("").empty());
  // the marks are the only thing it adds
  std::string drawn = AddressText("one-two+three@four/five.ur.xyz.");
  for (const char* mark : {"\u2066", "\u2069", "\u200B", "\u2060"}) {
    for (size_t at; (at = drawn.find(mark)) != std::string::npos;) drawn.erase(at, 3);
  }
  UR_EXPECT_TRUE(drawn == "one-two+three@four/five.ur.xyz.");
}

namespace {

// The Block Wizard's controller and the indexer's give their whole snapshot each time.
struct WholeSnapshot {
  int64_t version = 0;
};
struct WholeController {
  std::shared_ptr<WholeSnapshot> now;
  std::shared_ptr<std::function<void()>> changed;

  explicit operator bool() const { return true; }
  int addListener(std::function<void()> heard) const {
    *changed = std::move(heard);
    return 0;
  }
  std::optional<WholeSnapshot> getSnapshot() const { return *now; }
  void start() const {}
  void stop() const {}
  void close() const {}
};

}  // namespace

UR_TEST(BurnerSaysWhyTheComputerDidNotUnlock) {
  std::set<std::string> said;
  for (const char* id :
       {"CHANGED", "OTHER_ASKED", "STILL_OPEN", "TOO_MANY", "KEYS_LOST_OTHER", "NO_DISPLAY",
        "NO_AGENT", "NOT_SET_UP", "NOT_INSTALLED", "NEVER_ASKS", "UNSUPPORTED", "FAILED"}) {
    const Words why = UnlockWords(std::string("UNLOCK_") + id);
    UR_EXPECT_TRUE_MSG(id, why.key != nullptr);
    if (why.key) said.insert(why.key);
  }
  UR_EXPECT_EQ(said.size(), size_t{12});
  // any other refusal keeps its own words
  for (const char* id : {"", "MAIL_OFFLINE", "not_consented", "UNLOCK_DECLINED"}) {
    UR_EXPECT_TRUE_MSG(id, UnlockWords(id).key == nullptr);
  }
}

// A change that was refused is not mail that can't be reached. Every page that asks for one
// takes these words, and none keeps a sentence of its own for it.
UR_TEST(BurnerSaysThatAChangeDidNotGoThrough) {
  UR_EXPECT_TRUE(std::string(ChangeRefusalWords("MAIL_REFUSED").key) == "storage_act_refused");
  for (const char* id : {"MAIL_UNAVAILABLE", "MAIL_OFFLINE", ""}) {
    UR_EXPECT_TRUE_MSG(id, std::string(ChangeRefusalWords(id).key) == "burner_unavailable");
  }
  for (const char* file : {"CategoryScreen.cpp", "NewCategoryScreen.cpp", "GroupScreen.cpp",
                           "BlockedScreen.cpp", "CleanupScreen.cpp", "LoginEnd.cpp"}) {
    std::ifstream in(std::string(UR_SRC_DIR) + "/sidecar/burner/" + file, std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    const std::string text = buffer.str();
    UR_EXPECT_TRUE_MSG(file, text.find("ChangeRefusalWords") != std::string::npos);
    UR_EXPECT_TRUE_MSG(file, text.find("burner_unavailable") == std::string::npos);
  }
}

UR_TEST(BurnerWritesCountsInThePagesDigitsAndLeavesCodesAlone) {
  OwnZero() = "\u0660";
  UR_EXPECT_TRUE(NamesText({"shop.example", "market.example"}, 3) ==
                 "shop.example\u060C market.example\u060C +\u0663");
  // a person types a code and an address as they are
  UR_EXPECT_TRUE(AddressText("418 302").find("418 302") != std::string::npos);
  UR_EXPECT_TRUE(AddressText("sam2@lee").find("sam2@") != std::string::npos);
  OwnZero() = "";
  UR_EXPECT_TRUE(NamesText({"shop.example"}, 3) == "shop.example, +3");
}

// Sidecar's own Format puts a mark before a sentence in Arabic, Persian and Hebrew. The words
// that go out with a reply, and those that stay in a login's notes, are kept without it.
UR_TEST(BurnerTextThatLeavesTheScreenHasNoMarks) {
  for (const auto& [file, key] : std::vector<std::pair<std::string, std::string>>{
           {"ComposeScreen.cpp", "burner_quote_line"},
           {"CategoryScreen.cpp", "burner_rotate_password_note"}}) {
    std::ifstream in(std::string(UR_SRC_DIR) + "/sidecar/burner/" + file, std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    const std::string source = buffer.str();
    const size_t at = source.find("T_(\"" + key + "\"");
    UR_EXPECT_TRUE_MSG(file, at != std::string::npos);
    if (at == std::string::npos) continue;
    const std::string call = "urnw::Format(";
    const size_t from = source.rfind(call, at);
    UR_EXPECT_TRUE_MSG(key, from != std::string::npos &&
                                source.find_first_not_of(" \n", from + call.size()) == at);
  }
}

UR_TEST(BurnerLoginIsCalledByItsSiteElseByWhoSignsIn) {
  UR_EXPECT_TRUE(LoginTitle("Bank", "sam", "bank@lee.ur.xyz") == TheirText("Bank"));
  UR_EXPECT_TRUE(LoginTitle("", "sam@example.com", "bank@lee.ur.xyz") ==
                 AddressText("sam@example.com"));
  UR_EXPECT_TRUE(LoginTitle("", "", "bank@lee.ur.xyz") == AddressText("bank@lee.ur.xyz"));
}

UR_TEST(BurnerDigitsAloneReadFromTheLeft) {
  // in an app or a mail read from the right these would stand as "302 418"
  for (const char* digits :
       {"418 302", "418-302", "+1 555 010", "12\u20ac 50", "9\u00d7 3 \U0001f600"}) {
    UR_EXPECT_TRUE(OnlyDigits(digits));
    UR_EXPECT_TRUE(TheirText(digits) == "\u2066" + std::string(digits) + "\u2069");
  }
  // one letter gives a text its side, and digits written from the right keep theirs
  for (const char* words : {"418 302 is your code", "Dana", "\u0631\u0645\u0632 418", "caf\u00e9 7",
                            "\u0664\u0661\u0668 \u0663\u0660\u0662", "7 \u65e5", "", "\u2026"}) {
    UR_EXPECT_FALSE(OnlyDigits(words));
    UR_EXPECT_TRUE(TheirText(words) == words);
  }
}

UR_TEST(BurnerLinesOfDigitsAreDrawnApartFromTheWords) {
  using Pieces = std::vector<std::pair<size_t, std::string>>;
  // of two parts, the second a link; every line and break is still there, once
  const auto runs = RunsOf({"Code:\n\n418 302\n+1 555\n\nor ", "this page", "\nBye"});
  UR_EXPECT_EQ(runs.size(), size_t{3});
  UR_EXPECT_FALSE(runs[0].digits);
  UR_EXPECT_TRUE(runs[0].pieces == (Pieces{{0, "Code:\n"}}));
  UR_EXPECT_TRUE(runs[1].digits);
  UR_EXPECT_TRUE(runs[1].pieces == (Pieces{{0, "418 302\n"}, {0, "+1 555\n"}}));
  UR_EXPECT_FALSE(runs[2].digits);
  UR_EXPECT_TRUE(runs[2].pieces == (Pieces{{0, "or "}, {1, "this page\n"}, {2, "Bye"}}));
  // digits with words on their line are words
  UR_EXPECT_EQ(RunsOf({"call ", "+1 555"}).size(), size_t{1});
  UR_EXPECT_FALSE(RunsOf({"call ", "+1 555"})[0].digits);
  UR_EXPECT_EQ(RunsOf({""}).size(), size_t{1});
  // blank lines at the start stay
  UR_EXPECT_TRUE(RunsOf({"\nHello"})[0].pieces == (Pieces{{0, "\n"}, {0, "Hello"}}));
}

UR_TEST(BurnerLinesStandOnTheReadingSideWhicheverWayEachReads) {
  UR_EXPECT_TRUE(WrittenText("") == "");
  UR_EXPECT_TRUE(WrittenText("Hi") == "\u2068Hi\u2069");
  UR_EXPECT_TRUE(LinesText({}, true) == "");
  UR_EXPECT_TRUE(LinesText({"a", "", "b"}, false) == "\u200ea\n\u200eb");
  UR_EXPECT_TRUE(LinesText({"", "a", "b"}, true) == "\u200fa\n\u200fb");
  // a line break of a sender's own makes no line of its own
  UR_EXPECT_TRUE(WrittenText("a\nb").find('\n') == std::string::npos);
}

UR_TEST(BurnerControllerWithOneWholeSnapshotIsReadOncePerVersion) {
  std::vector<int64_t> drawn;
  const auto now = [](std::function<void()> block) { block(); };
  ControllerHolder<WholeController, WholeSnapshot> holder(
      Loops{now, now}, [&drawn](const auto& snapshot) { drawn.push_back(snapshot->version); });
  const WholeController controller{std::make_shared<WholeSnapshot>(WholeSnapshot{1}),
                                   std::make_shared<std::function<void()>>()};
  holder.Open([controller] { return controller; });
  UR_EXPECT_TRUE(drawn == std::vector<int64_t>{1});
  // heard, and nothing in it moved
  (*controller.changed)();
  UR_EXPECT_TRUE(drawn == std::vector<int64_t>{1});
  controller.now->version = 2;
  (*controller.changed)();
  UR_EXPECT_TRUE((drawn == std::vector<int64_t>{1, 2}));
}

// The table every app has (plan/inventory/burner.md M0.5, "Time on a mail row").
UR_TEST(BurnerMailSaysItsTimeItsWeekdayOrItsDate) {
  const char* const was = std::getenv("TZ");
  const std::optional<std::string> zone = was ? std::optional<std::string>(was) : std::nullopt;
  // each zone by its rule, so the machine needs no table of them
  const char* const utc = "UTC0";
  const char* const tokyo = "JST-9";
  const char* const newYork = "EST5EDT,M3.2.0,M11.1.0";
  struct Case {
    const char* zone;
    int64_t now;
    int64_t mail;
    const char* heading;
    MailTimeForm says;
  };
  constexpr auto kTime = MailTimeForm::Time;
  constexpr auto kWeekday = MailTimeForm::Weekday;
  constexpr auto kDate = MailTimeForm::Date;
  for (const Case& each : std::vector<Case>{
           {utc, 1798023600000, 1798022460000, "", kTime},
           {utc, 1798023600000, 1797984000000, "", kTime},
           {utc, 1798023600000, 1798077600000, "", kTime},
           {utc, 1798023600000, 1797983940000, "", kWeekday},
           {utc, 1798023600000, 1797465600000, "", kWeekday},
           {utc, 1798023600000, 1797465540000, "", kDate},
           {utc, 1798023600000, 1766486460000, "", kDate},
           {utc, 1797980400000, 1797949800000, "", kTime},
           {tokyo, 1797980400000, 1797949800000, "", kWeekday},
           {newYork, 1772985600000, 1772427600000, "", kWeekday},
           {newYork, 1772985600000, 1772425800000, "", kDate},
           {utc, 1798023600000, 1798022460000, "today", kTime},
           {utc, 1798023600000, 1797930000000, "yesterday", kTime},
           {utc, 1798023600000, 1797757200000, "week", kWeekday},
           {utc, 1798023600000, 1796202000000, "2026-12", kDate},
           {utc, 1798023600000, 1762074000000, "2025-11", kDate},
       }) {
    setenv("TZ", each.zone, 1);
    tzset();
    UR_EXPECT_TRUE(MailTimeFormOf(each.mail, each.now, each.heading) == each.says);
  }
  if (zone) {
    setenv("TZ", zone->c_str(), 1);
  } else {
    unsetenv("TZ");
  }
  tzset();
}

// Mail that is off for the whole network is said over a mailbox too: its addresses stay, so
// it is never the empty home that alone said it.
UR_TEST(BurnerSaysThatMailIsOffOverTheListsAsWellAsInTheirPlace) {
  const std::string home = wiring::ReadCode("sidecar/burner/HomeScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      home, "const bool offOverMail = mail_->get_visible() && held_.turned_off;"));
  UR_EXPECT_TRUE(wiring::Contains(home, "} else if ((off || offOverMail) && off_->get_visible()) {"));
  const size_t card = home.find("page_->AddCard(*off_);");
  UR_EXPECT_TRUE(card != std::string::npos && card < home.find("page_->AddBlock(*mail_);"));
  UR_EXPECT_TRUE(std::string(MailOffWords(true).key) == "burner_mail_turned_off");
  UR_EXPECT_TRUE(std::string(TurnOnMailWords(true).key) == "burner_mail_turn_on_again");
}

// The question before it says what becomes of everybody's waiting messages, always.
UR_TEST(BurnerTurnOffForTheNetworkSaysWhatWaits) {
  std::vector<std::string> keys;
  for (const Words& words : kTurnOffNetworkWords) keys.push_back(words.key);
  UR_EXPECT_TRUE(keys == (std::vector<std::string>{"burner_mail_turn_off_network_note",
                                                   "burner_mail_turn_off_network_waiting"}));
  const std::string records = wiring::ReadCode("sidecar/burner/RecordsScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(records, "WithDomains(TurnOffNetworkText(),"));
  UR_EXPECT_TRUE(wiring::Contains(records, "errorId == urnet::SidecarTeamErrorSignInAgain"));
}

// A chip's press ends before its address is taken away, and by then the page may be closed.
UR_TEST(BurnerAddressIsTakenAwayOnlyWhileItsPageIsThere) {
  const std::string compose = wiring::ReadCode("sidecar/burner/ComposeScreen.cpp");
  const size_t from = compose.find("field->onRemove = [");
  const size_t to = compose.find("compose.removeRecipient(", from);
  UR_EXPECT_TRUE(from != std::string::npos && to != std::string::npos);
  if (from == std::string::npos || to == std::string::npos) return;
  const std::string remove = compose.substr(from, to - from);
  UR_EXPECT_TRUE(wiring::Contains(remove, "std::weak_ptr<bool>(alive_)"));
  UR_EXPECT_TRUE(wiring::Contains(remove, "if (alive.expired()) return;"));
}

// What lets mail go where somebody in between could read it: the person sees until when before
// they can agree, and only the sdk says for which domain it is offered at all.
UR_TEST(BurnerAllowsADomainForSomeDaysAndSaysUntilWhen) {
  using namespace urnw::testing::wiring;
  const std::string parts = ReadCode("sidecar/burner/AllowedDomains.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(parts, "void AllowDomainSheet::Draw("),
                          "set_sensitive(can_ && end != ends_.end() && end->second != 0)"));
  UR_EXPECT_EQ(size_t{1}, CountOf(parts, "allowed.allow("));
  // after the approval the same days are asked for again, in a new sheet too
  const std::string press = FunctionBody(parts, "void AllowDomain::Press(");
  UR_EXPECT_TRUE(Contains(press, "std::make_unique<AllowDomainSheet>(*this, domain_, days_,"));
  UR_EXPECT_TRUE(Before(press, "days_ = days;", "allowed.allow(domain, days)"));
  const std::string compose = ReadCode("sidecar/burner/ComposeScreen.cpp");
  UR_EXPECT_EQ(size_t{1}, CountOf(compose, "AllowFor(domain.domain)"));
  UR_EXPECT_TRUE(Contains(compose, "if (domain.can_allow) outcome->append("));
  // a list that couldn't be read never looks like an empty one
  UR_EXPECT_TRUE(Contains(FunctionBody(parts, "void AllowedDomains::Show("),
                          "words.failed = words.unavailable"));
}

// Taking the mail over is offered by the sdk alone, and asked first.
UR_TEST(BurnerReceivesHereOnlyAfterTheQuestion) {
  using namespace urnw::testing::wiring;
  const std::string records = ReadCode("sidecar/burner/RecordsScreen.cpp");
  UR_EXPECT_EQ(size_t{1}, CountOf(records, "mail.receiveHere()"));
  UR_EXPECT_TRUE(
      Before(FunctionBody(records, "void AskToReceiveHere("), "Confirm(*this", "receiveHere()"));
}

UR_TEST(SidecarBurner_MailThatWaitsIsTextAlone) {
  const std::string row = wiring::ReadCode("sidecar/burner/MailRow.cpp");
  const std::string waits = wiring::FunctionBody(row, "void WaitingMail::Show(");
  UR_EXPECT_TRUE(wiring::Contains(waits, "row.SetOff("));
  // the core has no such message until it was let in
  for (const char* no : {"OnPress", "onOpen", "SetGo", "SetMenu", "SetAction", "snippet", "unread"}) {
    UR_EXPECT_FALSE(wiring::Contains(waits, no));
  }
  UR_EXPECT_TRUE(wiring::Contains(waits, "set_visible(more || !rows.empty())"));
  const std::string list = wiring::ReadCode("sidecar/burner/MailListScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(list, "waits_->Show(waiting, snapshot->waiting_more)"));
  // it is no part of the list's rows
  UR_EXPECT_FALSE(
      wiring::Contains(wiring::FunctionBody(list, "void DrawRows("), "waiting"));
}

// The same message sent before: its time in place of the refusal's words, and the one button
// that sends it all the same.
UR_TEST(SidecarBurner_AMessageSentBeforeCanGoAgain) {
  namespace wiring = urnw::testing::wiring;
  const std::string compose = wiring::ReadCode("sidecar/burner/ComposeScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(compose, "snapshot.refused && snapshot.sent_before_ms != 0"));
  UR_EXPECT_TRUE(wiring::Contains(compose, "\"mail_sent_before\""));
  UR_EXPECT_TRUE(wiring::Contains(compose, "\"mail_send_again_anyway\""));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(compose, "compose.sendAnyway();"));
}
