// Pages where a person agrees to something for good, as their previews draw them, on a
// display and by the app's own objects: a device's first set-up with its 12 words, one that
// waits to be let in, the Team's plan with its seats, what is left open, and the skills that
// agents find. Without a display it is skipped (exit 77).
// SPDX-License-Identifier: MPL-2.0
#include <adwaita.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "DrawnFrames.hpp"
#include "SdkHost.hpp"
#include "sidecar/Areas.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/Notices.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/SignOutAsk.hpp"
#include "sidecar/bot/BotPreviews.hpp"
#include "sidecar/bot/programs/ProgramsArea.hpp"
#include "sidecar/settings/Settings.hpp"
#include "sidecar/storage/Storage.hpp"

namespace {

using namespace urnw::sidecar;

int failures = 0;
void Expect(bool holds, const std::string& what) {
  std::printf("%s  %s\n", holds ? "ok  " : "FAIL", what.c_str());
  if (!holds) ++failures;
}

// Until the windows have been laid out and drawn, and what waited for that has run.
void Settle() {
  bool isOver = false;
  Glib::signal_timeout().connect_once([&isOver] { isOver = true; }, 300);
  while (!isOver) g_main_context_iteration(nullptr, TRUE);
  urnw::testing::DrawFrames(4);  // on a busy machine that time is over before the first
}

bool Walk(Gtk::Widget& from, const std::function<bool(Gtk::Widget&)>& is) {
  if (is(from)) return true;
  for (auto* child = from.get_first_child(); child; child = child->get_next_sibling()) {
    if (Walk(*child, is)) return true;
  }
  return false;
}
Gtk::Label* LabelOf(Gtk::Widget& from, const std::string& words, bool mapped = true) {
  Gtk::Label* found = nullptr;
  Walk(from, [&](Gtk::Widget& at) {
    auto* label = dynamic_cast<Gtk::Label*>(&at);
    if (label && (!mapped || label->get_mapped()) &&
        label->get_text().find(words) != Glib::ustring::npos)
      found = label;
    return found != nullptr;
  });
  return found;
}
bool Says(Gtk::Widget& from, const std::string& words) { return LabelOf(from, words) != nullptr; }
Gtk::Button* ButtonOf(Gtk::Widget& from, const std::string& label) {
  Gtk::Button* found = nullptr;
  Walk(from, [&](Gtk::Widget& at) {
    auto* button = dynamic_cast<Gtk::Button*>(&at);
    if (button && button->get_mapped() && button->get_label().raw() == label) found = button;
    return found != nullptr;
  });
  return found;
}
// The button that says `label` before its price.
Gtk::Button* Priced(Gtk::Widget& from, const std::string& label) {
  Gtk::Button* found = nullptr;
  Walk(from, [&](Gtk::Widget& at) {
    auto* button = dynamic_cast<Gtk::Button*>(&at);
    if (button && button->get_mapped() && button->get_label().raw().rfind(label, 0) == 0)
      found = button;
    return found != nullptr;
  });
  return found;
}
bool AnyWindowSays(const std::string& words) {
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (Says(*window, words)) return true;
  }
  return false;
}
bool Works(Gtk::Widget& from, const std::string& label) {
  auto* button = ButtonOf(from, label);
  return button && button->is_sensitive();
}

struct Shell {
  Shell() {
    account::AddSetUp(areas);
    account::AddWaiting(areas);
    account::AddTakeBack(areas);
    storage::AddStorageHome(areas);
    storage::AddStorageMove(areas);
    account::AddTeam(areas);
    account::AddTeamPlan(areas);
    account::AddSignOutPreviews(areas);
    bot::AddBotPreviews(areas);
    bot::AddProgramPreviews(areas);
    AddBurner(areas);
    settings::AddSkillLibrary(areas);
  }
  urnw::SdkHost sdk;
  Host host{sdk};
  Notices notices{host};
  Areas areas;
};

// A page as its preview draws it, in a window of this height.
struct Shown {
  Shown(Shell& shell, const std::string& name, int height) {
    const auto* preview = shell.areas.FindPreview(name);
    if (!preview) {
      std::printf("FAIL  there is a preview \"%s\"\n", name.c_str());
      std::exit(1);
    }
    const auto& make = preview->detail ? preview->detail : preview->first;
    page = make({shell.host, shell.notices, {}, [](Route) {}, {}, [] {}});
    window.set_default_size(700, height);
    window.set_child(*page);
    window.present();
    Settle();
  }
  void ScrollTo(double part) {
    Walk(*page, [&](Gtk::Widget& at) {
      auto* scroller = dynamic_cast<Gtk::ScrolledWindow*>(&at);
      if (!scroller || !scroller->get_mapped()) return false;
      const auto place = scroller->get_vadjustment();
      place->set_value(part * place->get_upper());
      return true;
    });
    Settle();
  }

  Screen* page = nullptr;
  Gtk::Window window;
};

constexpr const char* kWrote = "I wrote them down";

void TheWordsAreTakenAsWrittenOnceAllOfThemWereInView(Shell& shell) {
  Shown words(shell, "set-up-words", 380);
  Expect(Says(*words.page, "1  these") && Says(*words.page, "12  here"),
         "the 12 words stand in their order");
  Expect(!LabelOf(*words.page, "12  here")->get_selectable(),
         "nothing puts them on the clipboard");
  Expect(!Works(*words.page, kWrote), "the person's word waits while the last one is below");
  Expect(Works(*words.page, "Later"), "going on without them never waits");
  words.ScrollTo(1);
  Expect(Works(*words.page, kWrote), "and works once the last one was in view");
}

void TheWordsGoWhenThePageIsOutOfSight(Shell& shell) {
  Shown words(shell, "set-up-words", 380);
  words.ScrollTo(1);
  words.page->set_visible(false);
  Settle();
  Expect(!LabelOf(*words.page, "sample", false), "out of sight nothing holds a word");
  words.page->set_visible(true);
  Settle();
  Expect(Says(*words.page, "4  sample"), "back in sight they are there again");
  Expect(!Works(*words.page, kWrote), "and have to be in view to the last one again");
}

void AStoreOfItsOwnSaysWhatIsLostBeforeItIsMade(Shell& shell) {
  Shown own(shell, "set-up-left", 180);
  Expect(!Works(*own.page, "Set up"), "what is lost with this computer has to be seen first");
  own.ScrollTo(1);
  Expect(Works(*own.page, "Set up"), "and then it is set up");
  Shown team(shell, "set-up", 240);
  Expect(Works(*team.page, "Set up"), "where the words come next, nothing waits");
}

void ADeviceThatWaitsShowsItsWholeNumber(Shell& shell) {
  Shown waits(shell, "waiting", 900);
  auto* number = LabelOf(*waits.page, "48213");
  Expect(number && number->get_text().find("98276") != Glib::ustring::npos &&
             number->get_ellipsize() == Pango::EllipsizeMode::NONE,
         "all of the number stands there");
  Expect(Says(*waits.page, "ur devices approve"), "with the command for a computer with ur");
  Expect(ButtonOf(*waits.page, "Use your recovery code") && !ButtonOf(*waits.page, "Continue"),
         "the code's field opens once it is asked for");
  Shown nobody(shell, "waiting-nobody", 900);
  Expect(!LabelOf(*nobody.page, "48213") && Says(*nobody.page, "Nobody can let this device in"),
         "where nobody can compare it there is no number");
}

void ACodeIsAskedForWhereOnlyItHelps(Shell& shell) {
  Shown code(shell, "waiting-code", 900);
  Expect(Says(*code.page, "after 72 hours"), "what the code does is said before it is entered");
  Expect(ButtonOf(*code.page, "Continue") && !Works(*code.page, "Continue"),
         "an empty field sends nothing");
  Shown wrong(shell, "waiting-code-wrong", 900);
  Expect(Says(*wrong.page, "Word 7 isn’t on the list."), "a mistyped word is named by its place");
}

// Going back loses nothing, so the page says what stays, and asks for a code only where one
// opens the old device (owner decision 1245).
void GoingBackSaysWhatStaysAndAsksOnlyForWhatOpens(Shell& shell) {
  const std::string stays = "The two storages aren’t put together.";
  const char* use = "Use this storage";
  {
    Shown back(shell, "take-back", 900);
    Expect(Says(*back.page, stays) && Says(*back.page, "The old device then opens here again"),
           "what stays and what comes back is said");
    Expect(LabelOf(*back.page, "Recovery code") && !LabelOf(*back.page, "Old passphrase"),
           "it asks for the code, which opens it");
    Expect(ButtonOf(*back.page, use) && !Works(*back.page, use), "an empty field sends nothing");
  }
  {
    Shown pass(shell, "take-back-pass", 900);
    Expect(Says(*pass.page, "That isn’t the passphrase the old device had.") &&
               !Says(*pass.page, stays),
           "a wrong passphrase is said at its field, and nothing of a storage there isn't");
  }
  {
    Shown aside(shell, "take-back-aside", 900);
    Expect(Works(*aside.page, use) && !LabelOf(*aside.page, "Recovery code"),
           "one that was set aside asks for nothing but the press");
    Expect(!Says(*aside.page, "old device"), "and is no old device");
  }
  {
    Shown shared(shell, "take-back-shared", 900);
    Expect(Says(*shared.page, "Others use the storage on this device.") &&
               !LabelOf(*shared.page, "Recovery code") && !ButtonOf(*shared.page, use),
           "what stands in the way takes the fields' place");
    Expect(Works(*shared.page, "Try again"), "and can be looked at again");
  }
  {
    Shown late(shell, "take-back-admitted", 900);
    Expect(!ButtonOf(*late.page, "Try again"), "but not where it is too late for good");
  }
  Shown gone(shell, "take-back-gone", 900);
  Expect(Says(*gone.page, "The old device was removed from your network"),
         "a way back that went says why");
}

void AStorageKeptHereCanBeUsedAgain(Shell& shell) {
  Shown storage(shell, "storage-left", 1100);
  Expect(Says(*storage.page, "Storage of the old device") &&
             Says(*storage.page, "Storage this device used before") &&
             Says(*storage.page, "Storage from an earlier sign-in"),
         "each storage says whose it is");
  Expect(Says(*storage.page, "Others use it, so it stays here."),
         "and one that couldn't be deleted says why");
  const auto rowOf = [&](const char* words) {
    Gtk::Widget* at = LabelOf(*storage.page, words);
    while (at && !dynamic_cast<Row*>(at)) at = at->get_parent();
    return dynamic_cast<Row*>(at);
  };
  Row* old = rowOf("Storage of the old device");
  Expect(old && old->get_activatable(), "the old device's opens the page that goes back to it");
  Row* theirs = rowOf("Last used");
  Expect(theirs && !theirs->get_activatable() && !ButtonOf(*theirs, "Delete"),
         "another person's does nothing");
}

// ---- the Team's plan ---------------------------------------------------------------------

void ATeamIsBoughtOnceWhatItMeansWasInView(Shell& shell) {
  Shown plan(shell, "team-plan", 420);
  auto* buy = Priced(*plan.page, "Buy the Team plan");
  Expect(buy && buy->get_label().find("$55") != Glib::ustring::npos,
         "the button has the price of what it buys");
  Expect(buy && !buy->is_sensitive(), "and waits while a note is still below");
  plan.ScrollTo(1);
  Expect(Says(*plan.page, "The network stays a team for good, even when its plan ends."),
         "it is said that the network becomes a team for good");
  buy = Priced(*plan.page, "Buy the Team plan");
  Expect(buy && buy->is_sensitive(), "after the last note it can be bought");
  Shown soon(shell, "team-plan-soon", 700);
  Expect(Says(*soon.page, "Not available right now") && !Priced(*soon.page, "Buy") &&
             !Says(*soon.page, "$"),
         "what isn't for sale yet has neither a price nor a button");
}

// The sdk may name a row that this app has no page for.
void ATeamHasNoRowThatLeadsNowhere(Shell& shell) {
  Shown team(shell, "team", 900);
  Expect(Says(*team.page, "Auth keys"), "a Team's row with a page is shown");
  Expect(!Says(*team.page, "a_row_without_a_page"), "and one without is left out");
}

void SeatsAreAskedForBeforeTheyCost(Shell& shell) {
  Shown seats(shell, "team-seats", 800);
  Expect(Says(*seats.page, "4 of 6 seats used"), "the seats are counted");
  Expect(!Works(*seats.page, "Add seats"), "the seats as they are change nothing");
  const auto press = [&](const char* sign) {
    if (auto* button = ButtonOf(*seats.page, sign))
      g_signal_emit_by_name(button->gobj(), "clicked");
    Settle();
  };
  press("+");
  Expect(Works(*seats.page, "Add seats"), "one more can be asked for");
  press("−");
  press("−");
  Expect(Works(*seats.page, "Remove seats"), "and one fewer");
  Shown more(shell, "team-seats-more", 800);
  Expect(AnyWindowSays("Charged now: \u2068$21.45\u2069"),
         "a change says what it costs at once");
}

void WhatIsLeftOpenIsFinishedOnceAllOfItWasInView(Shell& shell) {
  Shown review(shell, "bot-left-open-finish", 420);
  Expect(!Works(*review.page, "Finish"), "a command below the edge keeps Finish waiting");
  // it has an icon beside its words
  Gtk::Button* more = nullptr;
  Walk(*review.page, [&](Gtk::Widget& at) {
    auto* button = dynamic_cast<Gtk::Button*>(&at);
    if (button && button->get_mapped() && Says(*button, "More below")) more = button;
    return more != nullptr;
  });
  Expect(more != nullptr, "and it is said that more follows");
  if (more) g_signal_emit_by_name(more->gobj(), "clicked");
  Settle();
  Expect(Works(*review.page, "Finish"), "at the end of the rows it can be pressed");
  Shown whole(shell, "bot-left-open-drop", 1400);
  Expect(Works(*whole.page, "Drop"), "what fits never waits");
  Shown list(shell, "bot-left-open", 1400);
  Expect(Says(*list.page, "workstation\nThe action had already started."),
         "what became of an action that was dropped stands under it");
}

// A second try can cost a second time, which is said with the question and not beside it.
void ASecondTrySaysThatItMayCostAgain(Shell& shell) {
  Shown run(shell, "bot-charged", 1100);
  Expect(Says(*run.page, "The first try may have been charged. Trying again may cost you a second "
                         "time."),
         "a call that may have been paid for says so");
  Expect(Says(*run.page, "Retry") && Says(*run.page, "Stop"), "over its answers");
  Expect(Says(*run.page, "couldn’t answer") && Says(*run.page, "can add credit.") &&
             Says(*run.page, "Another model") && Says(*run.page, "Raise the budget"),
         "what failed, who can help and each answer are in the person's language");
  Expect(!Says(*run.page, "The model call failed") && !Says(*run.page, "Pick another model"),
         "and not in the core's words");
  Shown remote(shell, "bot-session-charged", 1100);
  Expect(Says(*remote.page, "The first try may have been charged. Trying again may cost you a "
                            "second time."),
         "and so does one of a run on another device");
  Shown limit(shell, "bot-limit", 1100);
  Expect(!Says(*limit.page, "The first try may have been charged"), "and no other question does");
}

// ---- mail on this computer ---------------------------------------------------------------

Gtk::Switch* SwitchIn(Gtk::Widget& from) {
  Gtk::Switch* found = nullptr;
  Walk(from, [&](Gtk::Widget& at) {
    auto* it = dynamic_cast<Gtk::Switch*>(&at);
    if (it && it->get_mapped()) found = it;
    return found != nullptr;
  });
  return found;
}

void MailGoesOffHereOnlyWithAYes(Shell& shell) {
  {
    Shown records(shell, "burner.records", 900);
    auto* here = SwitchIn(*records.page);
    Expect(here && here->get_active() && here->is_sensitive(), "mail is on for this computer");
    // the row is the control, and its switch only shows
    Gtk::Widget* row = here;
    while (row && !dynamic_cast<Row*>(row)) row = row->get_parent();
    if (row) dynamic_cast<Row*>(row)->Press();
    Settle();
    auto* asked = here ? SwitchIn(*records.page) : nullptr;
    Expect(asked && asked->get_active(), "turning it off asks first, and it stays on until then");
    Expect(AnyWindowSays("Turn off mail on this device?") &&
               AnyWindowSays("Nobody receives your mail then."),
           "the question says that nobody receives the mail then");
  }
  Shown off(shell, "burner.records-off-here", 900);
  auto* here = SwitchIn(*off.page);
  Expect(here && !here->get_active() && here->is_sensitive(), "and it can be turned on again");
  Expect(Says(*off.page, "Nobody receives your mail now."), "with what it means that it is off");
}

void AnUnfinishedTurnOnIsStartedAgainHere(Shell& shell) {
  {
    Shown left(shell, "burner.records-unfinished", 900);
    Expect(Says(*left.page, "dana-laptop") && Says(*left.page, "didn’t finish"),
           "the device that didn't finish is named");
    Expect(!SwitchIn(*left.page), "mail that is on nowhere has no switch for this computer");
    auto* again = ButtonOf(*left.page, "Start again here");
    Expect(again && again->is_sensitive(), "it can be started again here");
    if (again) g_signal_emit_by_name(again->gobj(), "clicked");
    Settle();
    Expect(AnyWindowSays("No mail was kept there"), "and that asks first");
  }
  Shown member(shell, "burner.records-unfinished-member", 900);
  Expect(Says(*member.page, "Turn on mail again on that device"), "one who can't is told who can");
  Expect(!ButtonOf(*member.page, "Start again here") && !ButtonOf(*member.page, "Turn on mail"),
         "and has no button for it");
}

// ---- what came of a schedule -------------------------------------------------------------

void AScheduleSaysWhatPausedIt(Shell& shell) {
  {
    Shown paused(shell, "bot-program-paused", 1600);
    // the list beside it has another program, which says only that
    const auto* why = LabelOf(*paused.page, "this schedule’s budget is used up");
    Expect(why != nullptr, "what paused it stands there");
    Expect(why && why->get_text().raw().find("Schedule paused") == std::string::npos,
           "and the plain word doesn't stand beside it");
  }
  Shown failed(shell, "bot-program-failed", 1600);
  Expect(Says(*failed.page, "failed: the AI model couldn’t be reached.") &&
             Says(*failed.page, "Next run"),
         "a time that failed is said, with the next one");
}

// ---- a sign-out --------------------------------------------------------------------------

// The sheet that asks, over any window.
Gtk::Window* SheetThatSays(const std::string& words) {
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (window->get_visible() && Says(*window, words)) return window;
  }
  return nullptr;
}
void Press(Gtk::Widget& from, const std::string& label) {
  auto* button = ButtonOf(from, label);
  Expect(button != nullptr, "there is " + label);
  if (button) g_signal_emit_by_name(button->gobj(), "clicked");
  Settle();
}

void NobodyIsSignedOutWhileNothingAnswers(Shell& shell) {
  Gtk::Window window;
  window.set_default_size(700, 700);
  window.present();
  account::SignOutAsk ask(window, shell.host);
  int out = 0, stayed = 0;
  const account::SignOutStart start{false, [&] { ++out; }, [&] { ++stayed; }};
  ask.Begin(start);
  Settle();
  auto* sheet = SheetThatSays("Burner and Bot aren’t answering on this computer.");
  Expect(sheet && out == 0, "where no service is there it says so, and nobody is signed out");
  ask.Begin(start);
  Expect(stayed == 1 && out == 0, "a second press begins nothing beside the first");
  if (sheet) Press(*sheet, "Cancel");
  Expect(stayed == 2 && out == 0 && !SheetThatSays("aren’t answering"),
         "Cancel leaves all as it is");
  ask.Begin(start);
  Settle();
  sheet = SheetThatSays("aren’t answering");
  if (sheet) Press(*sheet, "Sign out and leave it here");
  Expect(out == 1 && stayed == 2, "who wants to leave all the same is signed out, once");
}

void AStorageGoesOnlyWithItsOwnYes(Shell& shell) {
  Shown storage(shell, "sign-out-storage", 700);
  auto* sheet = SheetThatSays("Delete this network’s storage?");
  Expect(sheet && Says(*sheet, "12 folders") && Says(*sheet, "URnetwork has no copy."),
         "it says what the storage is and that nobody has a copy");
  Expect(sheet && Works(*sheet, "Delete storage and sign out") && Works(*sheet, "Cancel"),
         "and the button names both");
}

void WhatIsOnItsWayCantBeLeft(Shell& shell) {
  Shown leaving(shell, "sign-out-leaving", 700);
  auto* sheet = SheetThatSays("Sign out?");
  Expect(sheet != nullptr, "a sign-out on its way shows");
  if (!sheet) return;
  sheet->close();
  Settle();
  Expect(sheet->get_visible(), "and closing it stops nothing");
}

// Somebody may wipe the computer on "Nothing left behind", so it is said only where the sdk
// says that nothing is, and never because a count is 0 (decision 1273).
void NothingIsLeftOnlyWhereThatIsKnown(Shell& shell) {
  const std::string none = "Nothing left behind";
  const std::string work = "Unsaved work";
  const std::string unread = "Couldn’t check for unsaved work";
  {
    Shown fresh(shell, "bot-new", 700);
    Expect(Says(*fresh.page, none), "where nothing is left it says so");
  }
  {
    Shown run(shell, "bot-kept", 700);
    // by name, or as a number where the line is too short for the names
    const bool counts = Says(*run.page, "2 questions") || Says(*run.page, "2 to check");
    Expect(Says(*run.page, work) && counts && !Says(*run.page, none),
           "unsaved work stands beside the counts");
  }
  {
    Shown run(shell, "bot-kept-unread", 700);
    Expect(Says(*run.page, unread) && !Says(*run.page, none), "what wasn't read isn't none");
  }
  {
    Shown run(shell, "bot-kept-unknown", 700);
    Expect(!Says(*run.page, none) && !Says(*run.page, work) && !Says(*run.page, unread),
           "and what isn't known yet is left out");
  }
  {
    Shown list(shell, "bot-left-open-empty", 700);
    Expect(Says(*list.page, none), "the list's page says it too");
  }
  Shown list(shell, "bot-left-open-kept", 700);
  Expect(Says(*list.page, work) && !Says(*list.page, none),
         "but an empty list with unsaved work has a row for that work");
}

// Nothing is given up while a device that may still have its keys could be turned on.
void ALostDeviceNamesWhatHasToBeOnBeforeWhatIsLost(Shell& shell) {
  const std::string first = "Turn these on first";
  {
    Shown move(shell, "storage-team-lost-turn-on", 1100);
    Expect(Says(*move.page, first) && Says(*move.page, "sam-tablet") &&
               Says(*move.page, "Open URnetwork on it"),
           "the devices to turn on are named, and what a phone needs");
    Expect(!Says(*move.page, "can’t be kept"), "and nothing is lost yet");
    Expect(Works(*move.page, "Continue without it") && Works(*move.page, "Other devices"),
           "the same press asks again, and one that won't come back can be removed");
  }
  Shown left(shell, "storage-team-lost-left", 1100);
  Expect(!Says(*left.page, first) && Says(*left.page, "can’t be kept") &&
             !ButtonOf(*left.page, "Other devices"),
         "then the page names what can't be kept");
}

void ACodeThatNobodyApprovedYetRests(Shell& shell) {
  {
    Shown waits(shell, "recovery-code-waits", 900);
    Expect(Says(*waits.page, "An Owner or admin must approve your code first.") &&
               Says(*waits.page, "the one that waits never becomes active"),
           "a code that waits says for whom, and what another one does to it");
  }
  Shown restore(shell, "recovery-code-restore", 900);
  Expect(Says(*restore.page, "one step is left") && Works(*restore.page, "Create a new code"),
         "where a restore waits for a new code, the code's page says so though the old one counts");
}

// ---- skills ------------------------------------------------------------------------------

// The row that says `words`, or null.
Row* RowThatSays(Gtk::Widget& from, const std::string& words) {
  Gtk::Widget* at = LabelOf(from, words);
  while (at && !dynamic_cast<Row*>(at)) at = at->get_parent();
  return dynamic_cast<Row*>(at);
}
bool IsOn(Gtk::Widget* row) {
  auto* control = row ? SwitchIn(*row) : nullptr;
  return control && control->get_active();
}
bool HasFilledButton(Gtk::Widget& from) {
  return Walk(from, [](Gtk::Widget& at) {
    return dynamic_cast<Gtk::Button*>(&at) && at.get_mapped() && at.has_css_class("primary");
  });
}

constexpr const char* kLibrary = "Skill library";

void TheSkillLibrarySaysWhereItIs(Shell& shell) {
  {
    // the usual first one: it is off, and nothing was downloaded
    Shown first(shell, "skills-first", 900);
    Row* row = RowThatSays(*first.page, kLibrary);
    Expect(row && row->is_sensitive() && !IsOn(row), "the library starts off, to be turned on");
    Expect(Says(*first.page, "New sessions can use guides from SkillHub") &&
               Says(*first.page, "Not on this device"),
           "without a count, and it says that it isn't here");
    Expect(Works(*first.page, "Download") && !ButtonOf(*first.page, "Delete"),
           "it can be downloaded, and there is nothing to delete");
    Expect(Says(*first.page, "No skills of your own yet"), "having none of one's own is said");
    Expect(!HasFilledButton(*first.page), "no button is filled");
  }
  {
    Shown here(shell, "skills", 1100);
    Expect(IsOn(RowThatSays(*here.page, kLibrary)) &&
               Says(*here.page, " guides from SkillHub, which agents open") &&
               Says(*here.page, "52.4\u00a0MB"),
           "one that is here says how many there are and its size");
    Expect(!HasFilledButton(*here.page), "and no button is filled there either");
    Press(*here.page, "Delete");
    Expect(AnyWindowSays("Delete the skill library?") && AnyWindowSays("Your own skills stay"),
           "Delete asks first, and says what stays");
  }
  {
    Shown coming(shell, "skills-coming", 900);
    Expect(Says(*coming.page, "Downloading") && !ButtonOf(*coming.page, "Download now"),
           "one on its way needs no press");
  }
  {
    Shown waits(shell, "skills-waiting", 900);
    Expect(Says(*waits.page, "Waiting for Wi-Fi") && Works(*waits.page, "Download now"),
           "one that waits can be had now");
  }
  {
    Shown failed(shell, "skills-held-up", 900);
    Row* row = RowThatSays(*failed.page, "Couldn’t download");
    Expect(row && Says(*row, "the answer ended early") && Works(*row, "Download now") &&
               !Says(*failed.page, "Downloading"),
           "one that failed says so, with why, and can be had now");
  }
  {
    Shown again(shell, "skills-trying-again", 900);
    Expect(Says(*again.page, "Downloading") && !Says(*again.page, "Couldn’t download") &&
               !Says(*again.page, "the answer ended early") &&
               !ButtonOf(*again.page, "Download now"),
           "while it is tried again it is on its way, and why it failed before is gone");
  }
  {
    Shown waited(shell, "skills-waited", 900);
    Expect(Says(*waited.page, "Downloading") && !Says(*waited.page, "Waiting for Wi-Fi"),
           "and so is one that waited, once it was asked for");
  }
  Shown none(shell, "skills-no-library", 900);
  Expect(!Says(*none.page, kLibrary) && Says(*none.page, "Your skills") &&
             Says(*none.page, "Missing commands"),
         "a device that keeps none has the other two cards");
}

void OneSkillCardThatFailsLeavesTheOthers(Shell& shell) {
  {
    Shown own(shell, "skills-own-unread", 1100);
    Expect(Says(*own.page, "the repository is still on its way") &&
               !Says(*own.page, "No skills of your own yet"),
           "skills that weren't read aren't none");
    Expect(Says(*own.page, kLibrary) && Says(*own.page, "Waiting to be sent"),
           "and the other cards stay");
  }
  {
    Shown report(shell, "skills-report-unread", 1100);
    Expect(Says(*report.page, "The report of missing commands couldn’t be read.") &&
               Works(*report.page, "Retry") && Says(*report.page, "tide-tables"),
           "a report that wasn't read says so on its own card");
  }
  Shown older(shell, "skills-older", 900);
  Expect(Says(*older.page, "Update ur to use this.") && !Says(*older.page, "Your skills"),
         "a ur that is too old for all of it is said once");
}

void AnOwnSkillIsRemovedOnlyWithAYes(Shell& shell) {
  Shown skills(shell, "skills-unremoved", 1100);
  Row* row = RowThatSays(*skills.page, "tide-tables");
  Row* other = RowThatSays(*skills.page, "seed-order");
  Expect(row && Says(*row, "the repository is <b>locked</b>"),
         "why it stayed stands by it, as the text it is");
  Expect(other && !Says(*other, "wasn’t removed"), "and by no other");
  if (row) Press(*row, "Remove");
  Expect(AnyWindowSays("tide-tables\u2069?") && AnyWindowSays("It goes from all your devices"),
         "Remove asks first, by its name");
}

void WhatIsReportedStandsNameByName(Shell& shell) {
  {
    Shown skills(shell, "skills", 1100);
    Row* row = RowThatSays(*skills.page, "Waiting to be sent");
    Expect(row && Says(*row, "xmllint") && Says(*row, "Others, without their names (2)"),
           "all that goes out is there, and what stays");
    Expect(Says(*skills.page, "units"), "and what was sent");
  }
  Shown first(shell, "skills-first", 900);
  Row* off = RowThatSays(*first.page, "Missing commands");
  Expect(off && off->is_sensitive() && !IsOn(off) && !Says(*first.page, "Waiting to be sent"),
         "it starts off, with nothing waiting");
}

void ASessionHasItsOwnSwitchForTheLibrary(Shell& shell) {
  {
    Shown agent(shell, "bot-agent-skills", 1100);
    Expect(IsOn(RowThatSays(*agent.page, kLibrary)), "a session's switch is on its agent's page");
  }
  {
    Shown unsaved(shell, "bot-agent-skills-unsaved", 1100);
    Row* row = RowThatSays(*unsaved.page, kLibrary);
    Expect(row && !IsOn(row) && Says(*row, "This is no longer available"),
           "one that wasn't saved went back and says why");
  }
  Shown child(shell, "bot-agent", 1100);
  Expect(!Says(*child.page, kLibrary), "an agent that leads no session here has none");
}

void TheSearchFindsTheLibrarysSkills(Shell& shell) {
  const std::string from = "From SkillHub, not read by URnetwork";
  {
    Shown found(shell, "bot-skills-library", 1300);
    Expect(Says(*found.page, from) && Says(*found.page, "No featured skill matches"),
           "SkillHub's stand apart from the release's");
    Row* free = RowThatSays(*found.page, "tide-tables");
    Expect(free && Works(*free, "Get") &&
               Says(*free, "https://git.example.org/harbour/skills · Apache-2.0"),
           "one says where it is from and its license, and can be had");
    Row* owned = RowThatSays(*found.page, "tide-pools");
    Expect(owned && Says(*owned, "Yours") && !ButtonOf(*owned, "Get"),
           "one that the person has is theirs");
    Row* failed = RowThatSays(*found.page, "tide-<b>charts</b>");
    Expect(failed && Says(*failed, "<a href=") && Says(*failed, "the repository is locked"),
           "an author's words are text, and a copy that failed says why");
  }
  {
    Shown none(shell, "bot-skills-library-none", 900);
    Expect(Says(*none.page, from) && Says(*none.page, "Nothing matches"), "none found is said");
  }
  {
    Shown failed(shell, "bot-skills-library-failed", 900);
    Expect(Says(*failed.page, "The skill library couldn’t be read.") &&
               Works(*failed.page, "Retry"),
           "a search that failed can be asked again");
  }
  for (const char* without : {"bot-skills", "bot-skills-library-elsewhere"}) {
    Shown list(shell, without, 900);
    Expect(!Says(*list.page, from),
           std::string(without) + ": without a search, or a library, there is no such part");
  }
}

}  // namespace

extern "C" int __wrap_main(int, char**) {
  gtk_disable_setlocale();
  if (!gtk_init_check()) {
    std::printf("no display: skipped\n");
    return 77;
  }
  adw_init();
  Gtk::init_gtkmm_internals();
  EnsureKitCss();
  Shell shell;
  for (const auto each :
       {TheWordsAreTakenAsWrittenOnceAllOfThemWereInView, TheWordsGoWhenThePageIsOutOfSight,
        AStoreOfItsOwnSaysWhatIsLostBeforeItIsMade, ADeviceThatWaitsShowsItsWholeNumber,
        ACodeIsAskedForWhereOnlyItHelps, GoingBackSaysWhatStaysAndAsksOnlyForWhatOpens,
        AStorageKeptHereCanBeUsedAgain, ATeamIsBoughtOnceWhatItMeansWasInView,
        SeatsAreAskedForBeforeTheyCost, WhatIsLeftOpenIsFinishedOnceAllOfItWasInView,
        ASecondTrySaysThatItMayCostAgain, MailGoesOffHereOnlyWithAYes,
        AnUnfinishedTurnOnIsStartedAgainHere, AScheduleSaysWhatPausedIt,
        NobodyIsSignedOutWhileNothingAnswers,
        AStorageGoesOnlyWithItsOwnYes, WhatIsOnItsWayCantBeLeft,
        NothingIsLeftOnlyWhereThatIsKnown, ATeamHasNoRowThatLeadsNowhere,
        ALostDeviceNamesWhatHasToBeOnBeforeWhatIsLost, ACodeThatNobodyApprovedYetRests,
        TheSkillLibrarySaysWhereItIs, OneSkillCardThatFailsLeavesTheOthers,
        AnOwnSkillIsRemovedOnlyWithAYes, WhatIsReportedStandsNameByName,
        ASessionHasItsOwnSwitchForTheLibrary, TheSearchFindsTheLibrarysSkills})
    each(shell);
  std::printf("\n%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
