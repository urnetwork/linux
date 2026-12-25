// Pictures of the Go apps' pages, without a sidecar.
// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppsArea.hpp"

#ifdef UR_DEVELOPER_SHELL

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "sidecar/Page.hpp"
#include "sidecar/bot/goapps/GoAppBuildScreen.hpp"
#include "sidecar/bot/goapps/GoAppLog.hpp"
#include "sidecar/bot/goapps/GoAppSamples.hpp"
#include "sidecar/bot/goapps/GoAppsScreen.hpp"
#include "sidecar/bot/programs/ProgramSamples.hpp"
#include "sidecar/bot/programs/ProgramsScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

// Once the window that a sheet stands over is there.
void OnceShown(Gtk::Widget& screen, std::function<void()> then) {
  screen.signal_map().connect([then = std::move(then)] {
    Glib::signal_idle().connect_once(then);
  });
}

}  // namespace

void AddGoAppPreviews(Areas& areas) {
  const auto add = [&areas](const char* name, Areas::Factory make) {
    areas.AddPreview(name, {Section::Bot, {}, std::move(make)});
  };
  const auto programs = [&add](const char* name, std::function<void(ProgramsScreen&)> show) {
    add(name, [show = std::move(show)](ScreenContext context) -> Screen* {
      context.route = ProgramsRoute();
      auto* screen = Gtk::make_managed<ProgramsScreen>(context, std::make_shared<BotLink>());
      show(*screen);
      return screen;
    });
  };

  // T13's second group: under a few programs, by what they do, over many, and alone
  programs("bot-go-apps", [](ProgramsScreen& screen) {
    screen.ShowSample(ProgramsOf());
    screen.ShowGoApps(GoAppsOf());
  });
  programs("bot-go-apps-twenty", [](ProgramsScreen& screen) {
    screen.ShowSample(ProgramsOf());
    screen.ShowGoApps(GoAppsOf(20));
  });
  programs("bot-go-apps-link", [](ProgramsScreen& screen) {
    screen.ShowSample(ManyProgramsOf(240));
    screen.ShowGoApps(GoAppsOf());
  });
  add("bot-go-apps-page", [](ScreenContext context) -> Screen* {
    context.route = GoAppsRoute();
    auto* screen = Gtk::make_managed<GoAppsScreen>(context, std::make_shared<BotLink>());
    screen->ShowSample(GoAppsOf(140));
    return screen;
  });
  programs("bot-go-app-new", [](ProgramsScreen& screen) {
    screen.ShowSample(ProgramsOf());
    screen.ShowGoApps(GoAppsOf());
    OnceShown(screen, [&screen] {
      screen.newGoApp().Open();
      auto list = GoAppsOf();
      list.list.reset();
      list.rows.reset();
      urnet::SidecarGoAppMake make;
      make.name = "notes/api";
      make.error_id = urnet::SidecarGoAppErrorName;
      list.make = make;
      screen.newGoApp().sheet()->Type(make.name);
      screen.newGoApp().Show(make);
    });
  });

  // T76, and the sheets over it (T74, T75, T77, the budget)
  using App = urnet::SidecarGoAppSnapshot;
  using Log = std::optional<urnet::SidecarGoAppLogSnapshot>;
  const auto one = [&programs](const char* name, std::function<App()> make, Log log = {},
                               std::function<void(ProgramsScreen&)> then = {}) {
    programs(name, [make = std::move(make), log = std::move(log),
                    then = std::move(then)](ProgramsScreen& screen) {
      const App app = make();
      App under = app;
      under.review.reset();
      under.places.reset();
      screen.ShowSample(ProgramsOf());
      screen.ShowGoApps(GoAppsOf(), under, log);
      if (!then && !app.review && !app.places) return;
      OnceShown(screen, [&screen, app, then] {
        screen.goAppSheets().Show(app);
        if (then) then(screen);
      });
    });
  };
  one("bot-go-app", GoAppRunningOf, GoAppLogOfLines());
  one("bot-go-app-asks", GoAppAskingOf, GoAppLogOfLines());
  one("bot-go-app-two", GoAppOnTwoOf, GoAppLogOfLines(80));
  one("bot-go-app-building", GoAppBuildingOf, GoAppLogOfLines(0));
  one("bot-go-app-preparing", GoAppPreparingOf, GoAppLogOfLines(0));
  one("bot-go-app-slow", [] {
    auto app = GoAppOnTwoOf();
    app.runs->back().slow = true;
    return app;
  }, GoAppLogOfLines());
  one("bot-go-app-failed", [] {
    auto app = GoAppRunningOf();
    app.state_id = app.runs->front().state_id = urnet::SidecarGoAppStateFailed;
    app.runs->front().error_text = "exit status 2";
    app.runs->front().can_stop = false;
    app.primary_id = urnet::SidecarGoAppDoRun;
    app.failed_id = urnet::SidecarGoAppDoRun;
    app.error_id = urnet::SidecarGoAppErrorFailed;
    app.error_text = "exit status 2";
    return app;
  }, GoAppLogOfLines());
  one("bot-go-app-no-tools", [] { return GoAppNoToolsOf(true); }, GoAppLogOfLines());
  one("bot-go-app-review", GoAppReviewOf, GoAppLogOfLines());
  one("bot-go-app-publish", GoAppAskingOf, GoAppLogOfLines(),
      [](ProgramsScreen& screen) { screen.goAppSheets().OpenPublish("q2"); });
  one("bot-go-app-places", GoAppPlacesOf, GoAppLogOfLines());
  one("bot-go-app-budget", GoAppOnTwoOf, GoAppLogOfLines(),
      [](ProgramsScreen& screen) { screen.goAppSheets().OpenBudget(); });

  // T73
  const auto build = [&add](const char* name, std::function<App()> make) {
    add(name, [make = std::move(make)](ScreenContext context) -> Screen* {
      context.route = GoAppBuildRoute("repo:notes-api");
      auto* screen = Gtk::make_managed<GoAppBuildScreen>(context, std::make_shared<BotLink>());
      screen->ShowSample(make());
      return screen;
    });
  };
  build("bot-go-app-build", [] { return GoAppRunningOf(); });
  build("bot-go-app-build-runs", GoAppBuildingOf);
  build("bot-go-app-build-preparing", GoAppPreparingOf);
  build("bot-go-app-build-no-tools", [] { return GoAppNoToolsOf(false); });
  build("bot-go-app-errors", [] { return GoAppFaultyOf(); });
  build("bot-go-app-errors-many", [] { return GoAppFaultyOf(140); });
  build("bot-go-app-modules", [] {
    auto app = GoAppFaultyOf();
    app.faults.reset();
    app.build->missing_modules = urnet::StringList{"mod.example/router", "mod.example/store/v2"};
    return app;
  });

  const auto log = [&add](const char* name, const GoAppLogOf& of,
                          std::function<urnet::SidecarGoAppLogSnapshot()> make) {
    add(name, [of, make = std::move(make)](ScreenContext context) -> Screen* {
      context.route = GoAppLogRoute(of);
      auto* screen = Gtk::make_managed<GoAppLogScreen>(context, std::make_shared<BotLink>());
      screen->ShowSample(make());
      return screen;
    });
  };
  log("bot-go-app-log", {"repo:notes-api", {}, {}}, [] { return GoAppLogOfLines(80); });
  log("bot-go-app-log-elsewhere", {"repo:notes-api", "nas", "nas"}, [] {
    auto away = GoAppLogOfLines(0, "nas");
    away.read = SampleRead<urnet::SidecarReadState>(urnet::SidecarReadUnavailable);
    SampleRows(away.list, away.rows, urnet::SidecarGoAppLogRowList{});
    return away;
  });
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
