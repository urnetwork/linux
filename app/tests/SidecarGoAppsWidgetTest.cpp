// The pages of Go apps (sidecar/bot/goapps/) on a display, drawn by the app's own objects.
// The sdk's functions that they call are this program's own, so a case hears what was asked
// for, and with what. A runner with no display skips it (exit 77).
// SPDX-License-Identifier: MPL-2.0
#include <adwaita.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "DrawnFrames.hpp"
#include "SdkHost.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Notices.hpp"
#include "sidecar/bot/goapps/GoAppBuildScreen.hpp"
#include "sidecar/bot/goapps/GoAppNew.hpp"
#include "sidecar/bot/goapps/GoAppPage.hpp"
#include "sidecar/bot/goapps/GoAppSamples.hpp"
#include "sidecar/bot/goapps/GoAppsGroup.hpp"
#include "urnetwork_sdk.hpp"

namespace {
std::vector<std::string> asked;
}

// What the pages ask the core for. A program's own functions go before a library's.
extern "C" {
void urnet_sidecar_go_app_view_controller_answer(uint64_t, const char* question, const char* digest,
                                                 const char* access) {
  asked.push_back(std::string("answer ") + question + " " + digest + " " + access);
}
void urnet_sidecar_go_app_view_controller_publish(uint64_t, const char* question,
                                                  const char* digest, const char* audience,
                                                  int64_t millis) {
  asked.push_back(std::string("publish ") + question + " " + digest + " " + audience + " " +
                  std::to_string(millis));
}
void urnet_sidecar_go_app_view_controller_stop_go_app(uint64_t, const char* device) {
  asked.push_back(std::string("stop ") + device);
}
void urnet_sidecar_go_app_view_controller_withdraw(uint64_t, const char* permission) {
  asked.push_back(std::string("withdraw ") + permission);
}
void urnet_sidecar_go_app_view_controller_confirm_run(uint64_t, const char* digest) {
  asked.push_back(std::string("run ") + digest);
}
void urnet_sidecar_go_app_view_controller_cancel_run(uint64_t) { asked.push_back("cancel run"); }
void urnet_sidecar_go_app_view_controller_cancel_build(uint64_t) {
  asked.push_back("cancel build");
}
void urnet_sidecar_go_app_view_controller_run_on(uint64_t, const char* device,
                                                 const char* digest) {
  asked.push_back(std::string("run on ") + device + " " + digest);
}
void urnet_sidecar_go_app_view_controller_open_places(uint64_t, bool open) {
  asked.push_back(open ? "open places" : "close places");
}
void urnet_sidecar_go_app_view_controller_set_day_budget(uint64_t, const char* usd) {
  asked.push_back(std::string("budget ") + usd);
}
}

namespace {

using namespace urnw::sidecar;
using namespace urnw::sidecar::bot;
using App = urnet::SidecarGoAppSnapshot;
using Controller = urnet::SidecarGoAppViewController;

int failures = 0;
void Expect(bool holds, const std::string& what) {
  std::printf("%s  %s\n", holds ? "ok  " : "FAIL", what.c_str());
  if (!holds) ++failures;
}
void ExpectAsked(const std::vector<std::string>& wanted, const std::string& what) {
  Expect(asked == wanted, what);
  if (asked != wanted)
    for (const std::string& each : asked) std::printf("      asked: %s\n", each.c_str());
  asked.clear();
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

// A text without the marks that keep a value in its own direction.
std::string Plain(std::string text) {
  for (const char* mark : {"\u2068", "\u2069"}) {
    for (size_t at = text.find(mark); at != std::string::npos; at = text.find(mark))
      text.erase(at, 3);
  }
  return text;
}

// Whether the page, or one of its windows, shows a text with `words` in it.
bool Says(Gtk::Widget& from, const std::string& words) {
  return Walk(from, [&](Gtk::Widget& at) {
    auto* label = dynamic_cast<Gtk::Label*>(&at);
    return label && label->get_mapped() &&
           Plain(label->get_text()).find(words) != std::string::npos;
  });
}
bool AnyWindowSays(const std::string& words) {
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (Says(*window, words)) return true;
  }
  return false;
}

Gtk::Button* ButtonOf(Gtk::Widget& from, const std::string& label) {
  Gtk::Button* found = nullptr;
  Walk(from, [&](Gtk::Widget& at) {
    auto* button = dynamic_cast<Gtk::Button*>(&at);
    if (button && button->get_mapped() && Plain(button->get_label()) == label) found = button;
    return found != nullptr;
  });
  return found;
}
bool Works(Gtk::Widget& from, const std::string& label) {
  auto* button = ButtonOf(from, label);
  return button && button->is_sensitive();
}
void Press(Gtk::Widget& from, const std::string& label) {
  auto* button = ButtonOf(from, label);
  Expect(button != nullptr, "there is a button \"" + label + "\"");
  if (button) g_signal_emit_by_name(button->gobj(), "clicked");
  Settle();
}
Row* RowOf(Gtk::Widget& from, const std::string& words) {
  Row* found = nullptr;
  Walk(from, [&](Gtk::Widget& at) {
    auto* row = dynamic_cast<Row*>(&at);
    if (row && row->get_mapped() && Says(*row, words)) found = row;
    return found != nullptr;
  });
  return found;
}
void PressRow(Gtk::Widget& from, const std::string& words) {
  auto* row = RowOf(from, words);
  Expect(row != nullptr, "there is a row \"" + words + "\"");
  if (row) g_signal_emit_by_name(row->gobj(), "activate");
  Settle();
}
// The yes of the question that is open.
void Confirmed() {
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (!ADW_IS_MESSAGE_DIALOG(window->gobj())) continue;
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    adw_message_dialog_response(ADW_MESSAGE_DIALOG(window->gobj()), "act");
    G_GNUC_END_IGNORE_DEPRECATIONS
    break;
  }
  Settle();
}
void Dismissed() {
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (ADW_IS_MESSAGE_DIALOG(window->gobj())) window->close();
  }
  Settle();
}

struct Shell {
  urnw::SdkHost sdk;
  Host host{sdk};
  Notices notices{host};
  std::vector<std::string> opened;

  ScreenContext context(Route route = {}) {
    return {host, notices, std::move(route),
            [this](Route to) { opened.push_back(to.screen + " " + to.argument); }, {}, [] {}};
  }
};

struct Window : Gtk::Window {
  explicit Window(int width = 1100) { set_default_size(width, 900); }
  void Hold(Gtk::Widget& page) {
    set_child(page);
    present();
    Settle();
  }
};

// ---- the list and a new one ----------------------------------------------------------

void AListShowsOnlyWithSomethingToSay(Shell&) {
  Window window;
  std::vector<std::string> opened;
  GoAppsGroup group({[](auto) {}, [&](const std::string& key) { opened.push_back(key); }}, true);
  Gtk::Box page;
  page.append(group);
  window.Hold(page);
  Expect(!group.get_visible(), "nothing is said before the list was read");
  for (const char* state : {urnet::SidecarReadEmpty, urnet::SidecarReadUnavailable,
                            urnet::SidecarReadLoading}) {
    urnet::SidecarGoAppsSnapshot none;
    none.read = urnet::SidecarReadState{};
    none.read->state = state;
    group.Show(&none, {});
    Expect(!group.get_visible(), std::string("no heading for a list that is ") + state);
  }
  const auto list = GoAppsOf();
  group.Show(&list, {});
  Settle();
  Expect(Says(group, "Go apps"), "with Go apps the group has its heading");
  PressRow(group, "status-page");
  Expect(opened == std::vector<std::string>{"repo:status-page"}, "a row opens its Go app");
  Expect(group.NameOf("repo:digest") == "digest" && group.NameOf("repo:none").empty(),
         "and the list knows their names");
  group.Show(nullptr, {});
  Expect(!group.get_visible() && group.NameOf("repo:digest").empty(), "and forgets them");
}

struct News {
  explicit News(Gtk::Widget& over)
      : made(over, {[this](const std::string& name) { told.push_back("make " + name); },
                    [this] { told.push_back("dismiss"); },
                    [this](const std::string& key) { told.push_back("open " + key); }}) {}
  void Tell(const std::string& name, bool making, const std::string& key,
            const std::string& error = {}, const std::string& text = {}) {
    urnet::SidecarGoAppMake make;
    make.name = name;
    make.making = making;
    make.key = key;
    make.error_id = error;
    make.error_text = text;
    made.Show(make);
    Settle();
  }
  std::vector<std::string> Told() { return std::exchange(told, {}); }

  std::vector<std::string> told;
  GoAppNew made;
};

void ANewOneOpensOnceItIsMadeAndOnlyForWhoWaitsForIt(Shell&) {
  Window window;
  Gtk::Box page;
  window.Hold(page);
  News news(page);
  news.made.Open();
  Settle();
  auto& sheet = *news.made.sheet();
  Expect(Says(sheet, "You get a folder with a main.go and a go.mod, ready to build."),
         "the sheet says what one gets");
  Expect(!Works(sheet, "Create"), "without a name there is nothing to create");
  sheet.Type("  board ");
  Press(sheet, "Create");
  Expect(news.Told() == std::vector<std::string>{"make   board "},
         "the name is asked for as typed");
  news.Tell("board", true, {});
  Expect(news.made.sheet() && news.Told().empty(), "while it is being made the sheet stays");
  news.Tell("board", false, "repo:board");
  Expect(news.Told() == std::vector<std::string>{"dismiss", "open repo:board"} &&
             !news.made.sheet(),
         "once it is made its page opens in the sheet's place");

  news.made.Open();
  Settle();
  news.Tell("notes", true, {});
  news.made.sheet()->close();
  Settle();
  news.Told();
  news.Tell("notes", false, "repo:notes");
  Expect(news.Told() == std::vector<std::string>{"dismiss"},
         "one that is made after the sheet was closed doesn't open");
}

void ANameThatWasRefusedIsSaidUntilItIsChanged(Shell&) {
  Window window;
  Gtk::Box page;
  window.Hold(page);
  News news(page);
  news.made.Open();
  auto& sheet = *news.made.sheet();
  sheet.Type("notes");
  news.Tell("notes", false, {}, urnet::SidecarGoAppErrorExists);
  Expect(Says(sheet, "There is already a folder with this name."), "a taken name is said");
  sheet.Type("notes-2");
  Settle();
  Expect(!Says(sheet, "There is already a folder with this name."),
         "and goes as soon as the name is another one");
  Expect(Works(sheet, "Create"), "which can be asked for");
  news.Tell("notes-2", false, {}, urnet::SidecarGoAppErrorFull);
  Expect(Says(sheet, "Your network’s storage is full."), "a full storage is said");
  news.Tell("notes-2", false, {}, urnet::SidecarGoAppErrorFailed, "evs: closed");
  Expect(Says(sheet, "That didn’t work.") && Says(sheet, "evs: closed"),
         "and what this app has no words for, in the core's");
  sheet.close();
  Settle();
  Expect(news.Told() == std::vector<std::string>{"dismiss"}, "a refusal that was seen is let go");
}

// ---- one Go app ----------------------------------------------------------------------

struct One {
  One(Shell& shell, const App& app)
      : page(column, {column, shell.context(),
                      [](std::function<void(const Controller&)> act) { act(Controller{}); },
                      [this](const std::string& device) { logs.push_back(device); }, [] {}}) {
    scroller.set_child(column);
    window.Hold(scroller);
    page.Enter(app.key, app.name);
    Show(app);
    asked.clear();
  }
  void Show(const App& app) {
    page.Draw(&app);
    Settle();
  }

  Window window;
  Gtk::ScrolledWindow scroller;
  Column column;
  std::vector<std::string> logs;
  GoAppPage page;
};

void AQuestionNamesWhoAsksAndEachAnswerIsForWhatWasShown(Shell& shell) {
  One one(shell, GoAppAskingOf());
  Expect(Says(one.column, "notes-api wants to read and write the folder notes."),
         "a question names the Go app and the folder");
  PressRow(one.column, "Read only");
  ExpectAsked({"answer q1 d1 read"}, "an answer carries the digest of what was shown");
  auto app = GoAppAskingOf();
  app.questions->resize(1);
  app.questions->front().access_ids =
      urnet::StringList{urnet::SidecarGoAppAccessAllow, urnet::SidecarGoAppAccessDeny};
  one.Show(app);
  Expect(RowOf(one.column, "Allow") == nullptr, "two answers are a decision, and no rows");
  Press(one.column, "Don’t allow");
  ExpectAsked({"answer q1 d1 deny"}, "a no is one press");
  Press(one.column, "Allow");
  ExpectAsked({"answer q1 d1 allow"}, "and so is a yes that is whole on the screen");
  app.questions->front().can_answer = false;
  one.Show(app);
  Expect(!Works(one.column, "Allow") && !Works(one.column, "Don’t allow"),
         "what can't be answered now is off");
}

void APublishWaitsForTheEndOfItsWords(Shell& shell) {
  One one(shell, GoAppAskingOf());
  one.page.sheets().OpenPublish("q2");
  Settle();
  auto* sheet = one.page.sheets().open();
  Expect(sheet != nullptr, "Review opens who may open the address");
  if (!sheet) return;
  sheet->set_default_size(420, 420);
  auto app = GoAppAskingOf();
  app.questions->back().digest = "d3";
  one.Show(app);
  Expect(!Works(*sheet, "Publish"), "Publish waits until all of it was on the screen");
  Expect(Works(*sheet, "Don’t publish"), "a no needs no reading");
  Walk(*sheet, [](Gtk::Widget& at) {
    auto* scroller = dynamic_cast<Gtk::ScrolledWindow*>(&at);
    if (!scroller) return false;
    const auto place = scroller->get_vadjustment();
    place->set_value(place->get_upper());
    return true;
  });
  Settle();
  Expect(Says(*sheet, "Strangers can reach it"), "its end says who can reach it");
  Press(*sheet, "Publish");
  ExpectAsked({"publish q2 d3 public 86400000"}, "Publish is for what was shown last");

  app.questions->back().approval_id = "a1";
  one.Show(app);
  Expect(one.page.sheets().open() == nullptr, "a request that was sent asks nothing more here");
  Press(one.column, "Review");
  Expect(shell.opened == std::vector<std::string>{"pending_approvals "},
         "and leads to where it is approved");
}

void StopAsksNothingFirst(Shell& shell) {
  One one(shell, GoAppRunningOf());
  auto foot = one.page.foot();
  Expect(foot.size() == 1 && foot.front().action.label == "Stop", "one that runs has Stop");
  foot.front().action.run();
  ExpectAsked({"stop "}, "which works at once, on every device");
  Expect(ButtonOf(one.column, "Stop") == nullptr, "on one device its row has none of its own");

  one.Show(GoAppOnTwoOf());
  Press(*RowOf(one.column, "This device"), "Stop");
  ExpectAsked({"stop this"}, "on two each row stops its own");
  Expect(Says(one.column, "Still needed?"), "and it asks whether it is still needed");
}

void AWithdrawalSaysThatItStopsAndAsksFirst(Shell& shell) {
  One one(shell, GoAppRunningOf());
  Press(one.column, "Withdraw");
  ExpectAsked({}, "Withdraw asks first");
  Expect(AnyWindowSays("notes-api stops now. It asks again the next time it needs this."),
         "and says that the Go app stops");
  Confirmed();
  ExpectAsked({"withdraw p1"}, "then it withdraws that one");
}

void ARunIsForTheFileThatWasShown(Shell& shell) {
  One one(shell, GoAppReviewOf());
  auto* sheet = one.page.sheets().open();
  Expect(sheet != nullptr, "what a file may do is asked before it runs");
  if (!sheet) return;
  sheet->close();
  Settle();
  ExpectAsked({"cancel run"}, "a review that is closed runs nothing");
}

void WhereElseItRunsIsForThePickedDevice(Shell& shell) {
  One one(shell, GoAppPlacesOf());
  auto* sheet = one.page.sheets().open();
  Expect(sheet != nullptr, "where else to keep it running is a sheet");
  if (!sheet) return;
  Expect(Says(*sheet, "This also lets it publish api.home.ur.network from there."),
         "which says what it also publishes from there");
  Expect(!RowOf(*sheet, "dana-laptop")->is_sensitive() && RowOf(*sheet, "nas")->is_sensitive(),
         "a device that is off can't be picked");
  if (auto* more = ButtonOf(*sheet, "Move storage"))
    Expect(more->is_sensitive(), "and leads to where its data is stored");
  Press(*sheet, "Run on nas");
  ExpectAsked({"run on nas l1"}, "the start names the device, for what was shown");
  sheet->close();
  Settle();
  ExpectAsked({"close places"}, "and closing it closes the devices");
}

void ABudgetStaysUntilItIsSaved(Shell& shell) {
  One one(shell, GoAppOnTwoOf());
  one.page.sheets().OpenBudget();
  Settle();
  auto* sheet = one.page.sheets().open();
  Expect(sheet != nullptr, "the budget is a sheet");
  if (!sheet) return;
  Press(*sheet, "Save");
  ExpectAsked({"budget 2.50"}, "Save sends what stands in the field");
  auto app = GoAppOnTwoOf();
  app.failed_id = urnet::SidecarGoAppDoBudget;
  app.error_id = urnet::SidecarGoAppErrorAmount;
  one.Show(app);
  Expect(one.page.sheets().open() && Says(*sheet, "Enter an amount, such as 2.50."),
         "an amount that isn't one keeps it open, with the reason");
  Press(*sheet, "Save");
  asked.clear();
  app = GoAppOnTwoOf();
  app.making_id = urnet::SidecarGoAppDoBudget;
  one.Show(app);
  Expect(one.page.sheets().open() != nullptr, "while it is saved it stays");
  one.Show(GoAppOnTwoOf());
  Expect(one.page.sheets().open() == nullptr, "and goes once it is");
}

void TheAppsOwnLinesAreNoneOfTheGoApps(Shell& shell) {
  One one(shell, GoAppRunningOf());
  const auto log = GoAppLogOfLines();
  one.page.DrawLog(&log);
  Settle();
  const auto isCode = [&](const std::string& words) {
    return Walk(one.column, [&](Gtk::Widget& at) {
      auto* label = dynamic_cast<Gtk::Label*>(&at);
      return label && label->get_mapped() && label->has_css_class("ur-sc-code") &&
             label->get_text().find(words) != Glib::ustring::npos;
    });
  };
  Expect(Says(one.column, "started") && !isCode("started"),
         "what the app says of it isn't in the log's own face");
  Expect(isCode("notes-api listening\nGET /notes/today 200 3ms"),
         "and what it printed is one text to select");
  auto away = GoAppRunningOf();
  away.log_device_id = "nas";
  away.log_device_name = "nas";
  one.Show(away);
  Expect(one.logs == std::vector<std::string>{"nas"}, "the log of another device is asked for");
  one.page.DrawLog(&log);
  Expect(!Says(one.column, "started"), "and the lines of the one before don't stand for it");
}

void WhatNoCoreHasYetSaysSo(Shell& shell) {
  App none;
  none.key = "repo:notes-api";
  none.read = urnet::SidecarReadState{};
  none.read->state = urnet::SidecarReadUnavailable;
  none.read->error_id = urnet::SidecarViewNotBuilt;
  One one(shell, none);
  Expect(Says(one.column, "This device can’t build or run Go apps. Use a computer of yours."),
         "what this device has no part for says so");
  Expect(one.page.foot().empty() && one.page.menu().empty(), "and offers nothing");
}

constexpr const char* kNoTools =
    "This app came without the Go compiler. You can build this in URnetwork on another device of "
    "yours.";

void AComputerWithoutTheCompilerStillRunsWhatAnotherBuilt(Shell& shell) {
  auto app = GoAppNoToolsOf(true);
  One one(shell, app);
  Expect(Says(one.column, kNoTools), "the page says where it can be built");
  Expect(Says(one.column, "Built with a Go version that has a known security hole.") &&
             !ButtonOf(one.column, "Rebuild"),
         "a known hole is said, with no Rebuild that couldn't work");
  Expect(one.page.foot().size() == 1 && one.page.foot().front().action.label == "Run" &&
             one.page.foot().front().action.enabled,
         "Run stays");
  Expect(one.page.menu().empty(), "and nothing else offers a build");
  app.build->cannot_build_id.clear();
  app.can_build = true;
  one.Show(app);
  Expect(!Says(one.column, kNoTools) && Works(one.column, "Rebuild"),
         "with the compiler it is Rebuild that stands there");
}

// ---- its source and build ------------------------------------------------------------

struct Build {
  Build(Shell& shell, const App& app, int width = 1100)
      : screen(Gtk::make_managed<GoAppBuildScreen>(shell.context(GoAppBuildRoute(app.key)),
                                                   std::make_shared<BotLink>())),
        window(width) {
    screen->ShowSample(app);
    window.Hold(*screen);
  }

  GoAppBuildScreen* screen;
  Window window;
};

void AnErrorOpensItsLineBesideTheErrors(Shell& shell) {
  Build build(shell, GoAppFaultyOf());
  Expect(Says(*build.screen, "Errors (3)"), "the errors are counted");
  Expect(build.screen->editor() == nullptr, "no file is open");
  PressRow(*build.screen, "main.go:14");
  Expect(build.screen->editor() != nullptr, "an error opens its file");
  Expect(RowOf(*build.screen, "store/store.go:7") != nullptr,
         "beside the errors, where the window has room");
  Expect(build.screen->GoBack(), "Back is the editor's first");
  Settle();
  Expect(build.screen->editor() == nullptr && !build.screen->GoBack(),
         "and then the page's own");
  Expect(RowOf(*build.screen, "main.go:14") != nullptr, "the errors stand as they stood");
}

void AMissingPackageIsAddedOnceThePersonSaysSo(Shell& shell) {
  Build one(shell, GoAppFaultyOf());
  Press(*one.screen, "Add module");
  Expect(AnyWindowSays("This adds the module that has mod.example/router to go.mod, and "
                       "builds again."),
         "Add module names the package");
  Dismissed();
  auto app = GoAppFaultyOf();
  app.build->missing_imports = urnet::StringList{"mod.example/router", "mod.example/markdown"};
  Build several(shell, app);
  Press(*several.screen, "Add module");
  Expect(AnyWindowSays("mod.example/router, mod.example/markdown"),
         "and every package that one yes adds");
  Dismissed();
}

void AFileWithNoAddressOpensNothing(Shell& shell) {
  auto app = GoAppFaultyOf();
  app.faults.reset();
  for (auto& source : *app.sources) source.address.clear();
  Build build(shell, app);
  PressRow(*build.screen, "go.mod");
  Expect(build.screen->editor() == nullptr, "a file without an address is only named");
}

void WithoutTheCompilerTheSourceStaysOpen(Shell& shell) {
  Build build(shell, GoAppNoToolsOf(false));
  Expect(Says(*build.screen, kNoTools), "the build's page says where it can be built");
  Expect(!ButtonOf(*build.screen, "Build"), "and has no Build");
  PressRow(*build.screen, "main.go");
  Expect(build.screen->editor() != nullptr, "the source opens all the same");
}

void ACompilerThatGetsReadyIsNoBuild(Shell& shell) {
  constexpr const char* kReady = "Getting ready to build, once after an update";
  auto app = GoAppPreparingOf();
  {
    One one(shell, app);
    Expect(Says(one.column, kReady) && Works(one.column, "Stop"),
           "the page says what gets ready, with a Stop");
    Expect(one.page.foot().size() == 1 && one.page.foot().front().action.enabled,
           "and its button stays");
    Press(one.column, "Stop");
    ExpectAsked({"cancel build"}, "Stop ends what gets ready");
  }
  Build build(shell, app);
  Expect(Says(*build.screen, kReady) && Works(*build.screen, "Stop"),
         "the build's page says it too");
  Expect(Says(*build.screen, "Errors (3)") && RowOf(*build.screen, "main.go:14"),
         "the last build's errors stay");
  Expect(Works(*build.screen, "Build again") && !ButtonOf(*build.screen, "Cancel"),
         "Build stays, and there is no build to cancel");
  // somebody builds, and waits for the same compiler
  app.build->preparing = false;
  app.can_build = false;
  build.screen->ShowSample(app);
  Expect(Says(*build.screen, kReady) && !Says(*build.screen, "Errors (3)"),
         "of a build it is a phase like the others");
  Expect(ButtonOf(*build.screen, "Cancel") && !ButtonOf(*build.screen, "Stop"),
         "which Cancel ends");
}

void ASlowRunSaysWhyUnderTheDevices(Shell& shell) {
  auto app = GoAppOnTwoOf();
  One one(shell, app);
  Expect(!Says(one.column, "where ur interprets Go apps"), "a run says nothing of its speed");
  for (auto& run : *app.runs) run.slow = true;
  one.Show(app);
  Expect(Says(one.column, "It runs slowly on this device, where ur interprets Go apps and doesn’t "
                          "compile them."),
         "a slow one here says why");
  Expect(Says(one.column, "It runs slowly on nas, where ur interprets Go apps and doesn’t "
                          "compile them."),
         "and one elsewhere names its device");
}

void ManyErrorsStandByFileWithASearch(Shell& shell) {
  Build build(shell, GoAppFaultyOf(140));
  Expect(Says(*build.screen, "Errors (140)"), "all of them are counted");
  Expect(RowOf(*build.screen, "main.go:1") && RowOf(*build.screen, "store/store.go:3"),
         "where there is room, every file's are open");
  Expect(ButtonOf(*build.screen, "store/store.go 46") != nullptr,
         "each file has a filter with its count");
  Build narrow(shell, GoAppFaultyOf(140), 500);
  // they fold with an animation, which takes as long as the machine needs for its frames
  for (int i = 0; i < 30 && RowOf(*narrow.screen, "store/store.go:3"); ++i) Settle();
  Expect(RowOf(*narrow.screen, "main.go:1") && !RowOf(*narrow.screen, "store/store.go:3"),
         "in a narrow window the first file's are open, and the others' folded");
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
       {AListShowsOnlyWithSomethingToSay, ANewOneOpensOnceItIsMadeAndOnlyForWhoWaitsForIt,
        ANameThatWasRefusedIsSaidUntilItIsChanged,
        AQuestionNamesWhoAsksAndEachAnswerIsForWhatWasShown, APublishWaitsForTheEndOfItsWords,
        StopAsksNothingFirst, AWithdrawalSaysThatItStopsAndAsksFirst,
        ARunIsForTheFileThatWasShown, WhereElseItRunsIsForThePickedDevice,
        ABudgetStaysUntilItIsSaved, TheAppsOwnLinesAreNoneOfTheGoApps, WhatNoCoreHasYetSaysSo,
        AComputerWithoutTheCompilerStillRunsWhatAnotherBuilt, WithoutTheCompilerTheSourceStaysOpen,
        AnErrorOpensItsLineBesideTheErrors, AMissingPackageIsAddedOnceThePersonSaysSo,
        AFileWithNoAddressOpensNothing, ACompilerThatGetsReadyIsNoBuild,
        ASlowRunSaysWhyUnderTheDevices, ManyErrorsStandByFileWithASearch}) {
    each(shell);
    asked.clear();
    shell.opened.clear();
  }
  std::printf("\n%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
