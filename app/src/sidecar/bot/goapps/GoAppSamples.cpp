// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppSamples.hpp"

#ifdef UR_DEVELOPER_SHELL

#include <algorithm>
#include <utility>

#include "sidecar/Page.hpp"
#include "sidecar/bot/BotSamples.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr int64_t kDay = 24 * 60 * kMinuteMillis;
constexpr int64_t kLater = 1'925'344'800'000;  // in January 2031
const char* const kHost = "api.home.ur.network";
const char* const kFolder = "home/notes-api/";

std::optional<urnet::SidecarGoAppArea> Area(const char* id) {
  urnet::SidecarGoAppArea area;
  area.id = id;
  return area;
}

urnet::SidecarGoAppRow RowOf(const std::string& name, const char* state) {
  urnet::SidecarGoAppRow row;
  row.key = "repo:" + name;
  row.name = name;
  row.state_id = state;
  return row;
}

urnet::SidecarGoAppFault FaultOf(int index, const std::string& path, int64_t line,
                                 const std::string& message) {
  urnet::SidecarGoAppFault fault;
  fault.key = "f" + std::to_string(index);
  fault.path = path;
  fault.address = kFolder + path;
  fault.line = line;
  fault.message = message;
  return fault;
}

urnet::SidecarGoAppAct ActOf(const std::string& key, const char* area, const std::string& call,
                             const std::string& thing, const char* outcome) {
  urnet::SidecarGoAppAct act;
  act.key = key;
  act.at_millis = Now() - kDay;
  act.area = Area(area);
  act.call = call;
  act.thing = thing;
  act.outcome_id = outcome;
  return act;
}

urnet::SidecarGoAppPermission AllowedOf(const std::string& key, const char* area,
                                        const std::string& thing, const char* access) {
  urnet::SidecarGoAppPermission permission;
  permission.key = key;
  permission.area = Area(area);
  permission.thing = thing;
  permission.access_id = access;
  return permission;
}

}  // namespace

urnet::SidecarGoAppsSnapshot GoAppsOf(int count) {
  urnet::SidecarGoAppsSnapshot list;
  list.version = 1;
  list.read = SampleRead<urnet::SidecarReadState>("content");
  list.count = list.found = count;
  list.can_make = true;
  urnet::SidecarGoAppRowList rows;
  if (count == 4) {
    list.needs_you_count = 1;
    auto asks = RowOf("notes-api", urnet::SidecarGoAppStateWaiting);
    asks.question_count = 1;
    asks.on_this_device = true;
    auto runs = RowOf("status-page", urnet::SidecarGoAppStateRunning);
    runs.on_this_device = true;
    runs.device_names = urnet::StringList{"nas"};
    runs.host = "status.home.ur.network";
    auto failed = RowOf("digest", urnet::SidecarGoAppStateFailed);
    failed.agent_name = "build-helper";
    rows = {asks, runs, failed, RowOf("probe", urnet::SidecarGoAppStateFinished)};
  } else {
    const int running = count * 3 / 10;
    for (int i = 0; i < count; ++i) {
      auto row = RowOf("app-" + std::to_string(i), i < running
                                                       ? urnet::SidecarGoAppStateRunning
                                                       : urnet::SidecarGoAppStateStopped);
      row.group_id = i < running ? urnet::SidecarGoAppGroupRunning
                                 : urnet::SidecarGoAppGroupNotRunning;
      row.on_this_device = i < running;
      rows.push_back(std::move(row));
    }
    urnet::SidecarGoAppGroup first;
    first.id = urnet::SidecarGoAppGroupRunning;
    first.count = running;
    urnet::SidecarGoAppGroup other;
    other.id = urnet::SidecarGoAppGroupNotRunning;
    other.count = count - running;
    list.groups = urnet::SidecarGoAppGroupList{first, other};
    list.can_search = count > 100;
  }
  SampleRows(list.list, list.rows, std::move(rows));
  return list;
}

urnet::SidecarGoAppSnapshot GoAppRunningOf() {
  urnet::SidecarGoAppSnapshot app;
  app.version = 1;
  app.read = SampleRead<urnet::SidecarReadState>("content");
  app.key = "repo:notes-api";
  app.name = "notes-api";
  app.folder = "home/notes-api";
  app.state_id = urnet::SidecarGoAppStateRunning;
  urnet::SidecarGoAppRun run;
  run.device_id = "this";
  run.this_device = true;
  run.state_id = urnet::SidecarGoAppStateRunning;
  run.since_millis = Now() - kDay;
  run.can_stop = true;
  app.runs = urnet::SidecarGoAppRunList{run};
  urnet::SidecarGoAppAddress address;
  address.host = kHost;
  address.url = std::string("https://") + kHost;
  address.audience_id = urnet::SidecarBridgeAudienceMembers;
  address.expires_at_millis = kLater;
  app.addresses = urnet::SidecarGoAppAddressList{address};
  app.primary_id = urnet::SidecarGoAppDoStop;
  app.build_primary_id = urnet::SidecarGoAppDoRun;
  app.can_build = app.can_run = app.can_stop = app.can_run_on = true;
  app.build = urnet::SidecarGoAppBuild{};
  urnet::SidecarGoAppFile file;
  file.byte_count = 6'400'000;
  file.go_version = "go1.27.5";
  file.built_at_millis = Now() - 2 * kDay;
  app.file = file;
  urnet::SidecarGoAppSource module;
  module.path = "go.mod";
  module.address = kFolder + module.path;
  module.byte_count = 48;
  urnet::SidecarGoAppSource code;
  code.path = "main.go";
  code.address = kFolder + code.path;
  code.byte_count = 1'900;
  app.sources = urnet::SidecarGoAppSourceList{module, code};
  app.source_count = 2;
  auto publishes =
      AllowedOf("p1", urnet::SidecarGoAppAreaTls, kHost, urnet::SidecarGoAppAccessAllow);
  publishes.expires_at_millis = kLater;
  app.permissions = urnet::SidecarGoAppPermissionList{
      publishes,
      AllowedOf("p2", urnet::SidecarGoAppAreaEvs, "notes", urnet::SidecarGoAppAccessReadWrite)};
  app.withdraw_stops = true;
  app.acts = urnet::SidecarGoAppActList{
      ActOf("a2", urnet::SidecarGoAppAreaEvs, "ur.WriteFile", "notes/today.md",
            urnet::SidecarGoAppActDone),
      ActOf("a1", urnet::SidecarGoAppAreaEvs, "ur.ReadFile", "mail/keys.txt",
            urnet::SidecarGoAppActRefused),
      ActOf("a0", urnet::SidecarGoAppAreaMail, "mail.send", "sam@example.com",
            urnet::SidecarGoAppActUncertain)};
  return app;
}

urnet::SidecarGoAppSnapshot GoAppAskingOf() {
  auto app = GoAppRunningOf();
  app.state_id = urnet::SidecarGoAppStateWaiting;
  app.primary_id.clear();
  app.addresses.reset();
  app.permissions.reset();
  app.acts.reset();
  urnet::SidecarGoAppQuestion folder;
  folder.key = "q1";
  folder.digest = "d1";
  folder.kind_id = urnet::SidecarGoAppAskUse;
  folder.area = Area(urnet::SidecarGoAppAreaEvs);
  folder.thing = "notes";
  folder.access_ids =
      urnet::StringList{urnet::SidecarGoAppAccessReadWrite, urnet::SidecarGoAppAccessRead,
                        urnet::SidecarGoAppAccessDeny};
  folder.can_answer = true;
  urnet::SidecarGoAppQuestion host = folder;
  host.key = "q3";
  host.digest = "d3";
  host.area = urnet::SidecarGoAppArea{urnet::SidecarGoAppAreaOther, "internet"};
  host.thing = "api.example.com";
  host.access_ids =
      urnet::StringList{urnet::SidecarGoAppAccessAllow, urnet::SidecarGoAppAccessDeny};
  urnet::SidecarGoAppQuestion publish;
  publish.key = "q2";
  publish.digest = "d2";
  publish.kind_id = urnet::SidecarGoAppAskPublish;
  publish.area = Area(urnet::SidecarGoAppAreaTls);
  publish.host = kHost;
  publish.access_ids =
      urnet::StringList{urnet::SidecarGoAppAccessAllow, urnet::SidecarGoAppAccessDeny};
  publish.can_answer = true;
  publish.audience_ids = urnet::StringList{
      urnet::SidecarBridgeAudienceMembers,  urnet::SidecarBridgeAudienceDevices,
      urnet::SidecarBridgeAudienceAccounts, urnet::SidecarBridgeAudienceInvited,
      urnet::SidecarBridgeAudienceLink,     urnet::SidecarBridgeAudiencePublic};
  publish.audience_id = urnet::SidecarBridgeAudiencePublic;
  publish.durations_millis = urnet::Int64List{kDay / 24, kDay, 7 * kDay};
  publish.duration_millis = kDay;
  publish.strangers = publish.ends_with_app = publish.can_run_on = true;
  app.questions = urnet::SidecarGoAppQuestionList{folder, host, publish};
  return app;
}

urnet::SidecarGoAppSnapshot GoAppOnTwoOf() {
  auto app = GoAppRunningOf();
  auto run = app.runs->front();
  run.device_id = run.device_name = "nas";
  run.this_device = false;
  run.idle = true;
  app.runs->push_back(run);
  app.goes_on_without = app.data_here = app.spends = true;
  app.other_names = urnet::StringList{"nas"};
  app.file->is_older_go = true;
  app.day_budget_nano_usd = 5 * kDollar / 2;
  app.day_budget_usd = "2.50";
  app.spent_today_nano_usd = 31 * kCent;
  return app;
}

urnet::SidecarGoAppSnapshot GoAppFaultyOf(int errors) {
  auto app = GoAppRunningOf();
  app.state_id = urnet::SidecarGoAppStateStopped;
  app.runs.reset();
  app.addresses.reset();
  app.primary_id = app.build_primary_id = urnet::SidecarGoAppDoBuild;
  app.build->faulty = true;
  app.file->source_moved = true;
  urnet::SidecarGoAppSource store;
  store.path = "store/store.go";
  store.address = kFolder + store.path;
  store.byte_count = 5'200;
  app.sources->push_back(store);
  app.source_count = 3;
  urnet::SidecarGoAppFaults faults;
  faults.count = faults.found = errors;
  urnet::SidecarGoAppFaultList rows;
  if (errors == 3) {
    app.build->missing_imports = urnet::StringList{"mod.example/router"};
    auto missing =
        FaultOf(2, "main.go", 22, "no required module provides package mod.example/router");
    missing.missing_import = "mod.example/router";
    rows = {FaultOf(1, "main.go", 14, "undefined: ur.ListenTSL"), missing,
            FaultOf(3, "store/store.go", 7, "\"os\" imported and not used")};
  } else {
    const std::vector<std::string> paths = {"main.go", "store/index.go", "store/store.go"};
    urnet::SidecarGoAppFaultGroupList groups;
    for (size_t at = 0; at < paths.size(); ++at) {
      urnet::SidecarGoAppFaultGroup group;
      group.path = paths[at];
      for (int i = static_cast<int>(at); i < errors; i += static_cast<int>(paths.size())) {
        rows.push_back(FaultOf(i, paths[at], i + 1, "undefined: value" + std::to_string(i)));
        ++group.count;
      }
      groups.push_back(group);
    }
    faults.groups = std::move(groups);
    faults.can_search = errors > 100;
  }
  SampleRows(faults.list, faults.rows, std::move(rows));
  app.faults = std::move(faults);
  return app;
}

urnet::SidecarGoAppSnapshot GoAppBuildingOf() {
  auto app = GoAppRunningOf();
  app.state_id = urnet::SidecarGoAppStateNotBuilt;
  app.runs.reset();
  app.addresses.reset();
  app.file.reset();
  app.primary_id.clear();
  app.build_primary_id.clear();
  app.build->phase_id = urnet::SidecarGoAppPhaseModules;
  app.build->done_count = 1;
  app.build->total_count = 3;
  app.can_build = false;
  app.can_cancel_build = true;
  return app;
}

urnet::SidecarGoAppSnapshot GoAppPreparingOf() {
  auto app = GoAppFaultyOf();
  app.build->phase_id = urnet::SidecarGoAppPhasePrepare;
  app.build->preparing = true;
  app.build->done_count = 2;
  app.build->total_count = 5;
  app.can_build = app.can_cancel_build = true;
  return app;
}

urnet::SidecarGoAppSnapshot GoAppNoToolsOf(bool built) {
  auto app = GoAppRunningOf();
  app.runs.reset();
  app.addresses.reset();
  app.build->cannot_build_id = urnet::SidecarGoAppCannotBuildTools;
  app.can_build = app.can_stop = app.can_run_on = false;
  app.can_run = built;
  app.state_id = built ? urnet::SidecarGoAppStateStopped : urnet::SidecarGoAppStateNotBuilt;
  app.primary_id = app.build_primary_id = built ? urnet::SidecarGoAppDoRun : "";
  if (built) {
    app.file->has_hole = true;
  } else {
    app.file.reset();
  }
  return app;
}

urnet::SidecarGoAppSnapshot GoAppReviewOf() {
  auto app = GoAppRunningOf();
  app.state_id = urnet::SidecarGoAppStateStopped;
  app.runs.reset();
  app.addresses.reset();
  app.primary_id = urnet::SidecarGoAppDoRun;
  urnet::SidecarGoAppReview review;
  review.digest = "r1";
  review.areas = urnet::SidecarGoAppAreaList{*Area(urnet::SidecarGoAppAreaTls),
                                             *Area(urnet::SidecarGoAppAreaEvs),
                                             *Area(urnet::SidecarGoAppAreaModels)};
  review.needs_budget = review.rebuilt = true;
  review.agent_name = "build-helper";
  urnet::SidecarGoAppChange changed;
  changed.path = "main.go";
  changed.kind_id = urnet::SidecarGoAppChangeChanged;
  changed.added_count = changed.removed_count = 1;
  const auto line = [](const char* kind, const char* text) {
    urnet::SidecarDiffLine one;
    one.kind = kind;
    one.text = text;
    return one;
  };
  changed.lines = urnet::SidecarDiffLineList{
      line(urnet::SidecarDiffSame, "\tmux := http.NewServeMux()"),
      line(urnet::SidecarDiffRemoved, "\tln, err := ur.Listen(\"tcp/8080/api\")"),
      line(urnet::SidecarDiffAdded, "\tln, err := ur.ListenTls(\"tls/443/api\")")};
  urnet::SidecarGoAppChange added;
  added.path = "store/index.go";
  added.kind_id = urnet::SidecarGoAppChangeAdded;
  added.added_count = 40;
  review.changes = urnet::SidecarGoAppChangeList{changed, added};
  review.permissions = urnet::SidecarGoAppPermissionList{AllowedOf(
      "p2", urnet::SidecarGoAppAreaEvs, "notes", urnet::SidecarGoAppAccessReadWrite)};
  app.review = std::move(review);
  return app;
}

urnet::SidecarGoAppSnapshot GoAppPlacesOf() {
  auto app = GoAppRunningOf();
  urnet::SidecarGoAppPlaces places;
  places.read = SampleRead<urnet::SidecarReadState>("content");
  places.digest = "l1";
  const auto place = [](const char* id, const char* name) {
    urnet::SidecarGoAppPlace one;
    one.device_id = id;
    one.device_name = name;
    one.place_id = urnet::SidecarGoAppPlaceDevice;
    one.online = one.can_pick = true;
    return one;
  };
  auto nas = place("nas", "nas");
  nas.picked = true;
  auto laptop = place("laptop", "dana-laptop");
  laptop.online = laptop.can_pick = false;
  auto box = place("box", "indexer");
  box.place_id = urnet::SidecarGoAppPlaceEnclave;
  box.running = true;
  box.can_pick = false;
  places.places = urnet::SidecarGoAppPlaceList{nas, laptop, box};
  places.hosts = urnet::StringList{kHost};
  places.can_run_on = places.data_here = places.can_move_data = true;
  app.places = std::move(places);
  return app;
}

urnet::SidecarGoAppLogSnapshot GoAppLogOfLines(int count, const std::string& device) {
  static const std::vector<std::string> kPrinted = {
      "notes-api listening", "GET /notes/today 200 3ms", "GET /notes/today 200 2ms",
      "PUT /notes/today 204 11ms"};
  urnet::SidecarGoAppLogSnapshot log;
  log.version = 1;
  log.read = SampleRead<urnet::SidecarReadState>("content");
  log.device_id = device;
  log.tail_count = 12;
  log.can_search = log.has_more = count > 12;
  urnet::SidecarGoAppLogRowList rows;
  for (int i = 0; i <= count; ++i) {
    urnet::SidecarGoAppLogRow row;
    row.key = "l" + std::to_string(i);
    row.number = i + 1;
    row.stream_id = i == 0 ? urnet::SidecarGoAppLogApp : urnet::SidecarGoAppLogOut;
    row.text = i == 0 ? std::string("started")
                      : kPrinted[static_cast<size_t>(i - 1) % kPrinted.size()];
    rows.push_back(std::move(row));
  }
  SampleRows(log.list, log.rows, std::move(rows));
  return log;
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
