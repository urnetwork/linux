// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ProgramSamples.hpp"

#ifdef UR_DEVELOPER_SHELL

#include <utility>
#include <vector>

#include "sidecar/Page.hpp"
#include "sidecar/bot/BotSamples.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr int64_t kHourMillis = 60 * kMinuteMillis;
constexpr int64_t kDayMillis = 24 * kHourMillis;
// the same day and time of day in every picture
constexpr int64_t kLater = 1'925'344'800'000;

urnet::SidecarReadState Content() { return SampleRead<urnet::SidecarReadState>("content"); }

urnet::SidecarProgramPlace Here() {
  return {urnet::SidecarProgramPlaceThisDevice, "", 1};
}
urnet::SidecarProgramPlace Laptop() {
  return {urnet::SidecarProgramPlaceDevice, "studio-laptop", 1};
}

urnet::SidecarWorkStatus RunOf(const std::string& goal, int64_t finished, int64_t total,
                               const std::string& unit) {
  urnet::SidecarWorkStatus status;
  status.state = urnet::SidecarWorkRun;
  status.goal = goal;
  status.kind = urnet::SidecarWorkKindSteps;
  status.finished = finished;
  status.total = total;
  status.unit = unit;
  status.activity = urnet::SidecarWorkActivityWorking;
  status.last_active_at_millis = Now();
  status.running_count = 1;
  status.time_left_seconds = 2400;
  return status;
}

urnet::SidecarWorkStatus FixesRun() {
  auto status = RunOf("Make every flaky test in the limiter pass 100 times", 5, 9, "");
  status.bar = urnet::SidecarWorkBarSegments;
  status.segments = urnet::SidecarWorkSegmentList{{urnet::SidecarWorkStepDone, 1},
                                                  {urnet::SidecarWorkStepDone, 1},
                                                  {urnet::SidecarWorkStepDone, 1},
                                                  {urnet::SidecarWorkStepDoing, 0.4},
                                                  {urnet::SidecarWorkStepTodo, 0}};
  return status;
}

urnet::SidecarProgramRow Fixes() {
  urnet::SidecarProgramRow row;
  row.key = "limiter";
  row.version = 1;
  row.group = urnet::SidecarProgramSectionRunning;
  row.name = "Nightly fixes";
  row.kind = urnet::SidecarProgramKindPrompt;
  row.favorite = true;
  row.agents_running = 3;
  row.agents_total = 4;
  row.places = urnet::SidecarProgramPlaceList{Here(), Laptop()};
  row.has_spend_today = true;
  row.spend_today_nano_usd = 184 * kCent;
  row.next_run_at_millis = kLater;
  row.status = FixesRun();
  row.run_id = "run1";
  row.can_schedule = row.can_stop = true;
  return row;
}

urnet::SidecarProgramRow Digest() {
  urnet::SidecarProgramRow row;
  row.key = "digest";
  row.version = 1;
  row.group = urnet::SidecarProgramSectionRunning;
  row.name = "Weekly digest";
  row.kind = urnet::SidecarProgramKindTemplate;
  row.agents_running = row.agents_total = 1;
  row.places = urnet::SidecarProgramPlaceList{Here()};
  row.has_spend_today = true;
  row.spend_today_nano_usd = 21 * kCent;
  row.status = RunOf("Write the digest of what shipped", 41, 60, "pull requests");
  row.status->bar = urnet::SidecarWorkBarFilled;
  row.status->fraction = 0.68;
  row.status->failed_fraction = 0.05;
  row.status->failed = 3;
  row.status->activity = urnet::SidecarWorkActivityWaiting;
  row.status->needs_you = 1;
  row.status->waits =
      urnet::SidecarWorkWaitList{{"w1", "approval", "", Now() - 4 * kMinuteMillis}};
  row.run_id = "run2";
  row.can_stop = true;
  return row;
}

urnet::SidecarProgramRow Notes() {
  urnet::SidecarProgramRow row;
  row.key = "notes";
  row.version = 1;
  row.group = urnet::SidecarProgramSectionScheduled;
  row.name = "Release notes";
  row.kind = urnet::SidecarProgramKindImport;
  row.source = "studio/releases";
  row.agents_total = 2;
  row.has_spend_today = true;
  row.next_run_at_millis = kLater;
  row.schedule_paused = true;
  row.status.emplace();
  row.status->state = urnet::SidecarWorkNoRuns;
  row.can_schedule = true;
  return row;
}

urnet::SidecarProgramNode NodeOf(const std::string& name, const std::string& role,
                                 const std::string& model, const std::string& activity,
                                 const urnet::SidecarProgramPlace& place) {
  urnet::SidecarProgramNode node;
  node.name = name;
  node.role = role;
  node.model = model;
  node.running = !activity.empty() && activity != urnet::SidecarWorkActivityIdle;
  node.activity = activity;
  node.place = place;
  return node;
}

urnet::SidecarProgramRun RunRow(const std::string& key, int64_t hours) {
  urnet::SidecarProgramRun run;
  run.key = key;
  run.version = 1;
  run.entry = "writer";
  run.started_at_millis = Now() - hours * kHourMillis;
  run.agent_count = 2;
  run.has_spend = true;
  run.spend_nano_usd = 96 * kCent;
  run.status = FixesRun();
  run.status->finished = 9;
  run.status->outcome = urnet::SidecarWorkOutcomeDone;
  run.status->bar = urnet::SidecarWorkBarNone;
  return run;
}

urnet::SidecarPlanStep StepOf(int64_t number, const std::string& title, const char* group,
                              const char* state) {
  urnet::SidecarPlanStep step;
  step.key = "s" + std::to_string(number);
  step.version = 1;
  step.number = number;
  step.title = title;
  step.group = group;
  step.state = state;
  return step;
}

}  // namespace

// ---- the list --------------------------------------------------------------------------

urnet::SidecarProgramsSnapshot ProgramsOf() {
  urnet::SidecarProgramsSnapshot list;
  list.version = 1;
  list.read = Content();
  list.count = list.found = 3;
  list.size = urnet::SidecarSizeSmall;
  list.grouping = urnet::SidecarProgramGroupingSection;
  list.groups = urnet::SidecarProgramGroupList{{urnet::SidecarProgramSectionRunning, 2, true},
                                               {urnet::SidecarProgramSectionScheduled, 1, false}};
  SampleRows(list.list, list.rows, urnet::SidecarProgramRowList{Digest(), Fixes(), Notes()});
  list.external =
      urnet::SidecarProgramExternalList{{"review-bot", "codex", "gpt-6", true, Laptop()}};
  return list;
}

urnet::SidecarProgramsSnapshot ManyProgramsOf(int count) {
  urnet::SidecarProgramsSnapshot list = ProgramsOf();
  list.count = list.found = count;
  list.size = urnet::SidecarSizeLarge;
  list.grouping = urnet::SidecarProgramGroupingActivity;
  list.can_search = true;
  const int waiting = 1;
  const int active = count / 10;
  list.groups =
      urnet::SidecarProgramGroupList{{urnet::SidecarProgramNeedsYou, waiting, true},
                                     {urnet::SidecarProgramActive, active, false},
                                     {urnet::SidecarProgramNotRunning, count - active - waiting,
                                      false}};
  urnet::SidecarProgramRowList rows;
  for (int i = 0; i < count; ++i) {
    urnet::SidecarProgramRow row = i < waiting ? Digest() : i <= active ? Fixes() : Notes();
    row.group = i < waiting    ? urnet::SidecarProgramNeedsYou
                : i <= active ? urnet::SidecarProgramActive
                              : urnet::SidecarProgramNotRunning;
    row.key += std::to_string(i);
    row.favorite = false;
    if (i > 0) row.name += " " + std::to_string(i);
    rows.push_back(std::move(row));
  }
  SampleRows(list.list, list.rows, std::move(rows));
  return list;
}

// ---- one program -------------------------------------------------------------------------

urnet::SidecarProgramSnapshot ProgramOf(int agents) {
  urnet::SidecarProgramSnapshot program;
  program.version = 1;
  program.program_id = "limiter";
  program.read = Content();
  auto& page = program.page.emplace();
  page.row = Fixes();
  page.description = "Finds the tests that fail one time in fifty and fixes the cause.";
  page.is_owner = page.trusted = true;
  page.here_run_id = "run1";
  page.times.emplace();
  page.times->key = "t1";
  page.times->next_run_at_millis = kLater;
  page.times->month_saving_nano_usd = 420 * kCent;
  // one that the network's setting has closed since, and one whose audience isn't known here
  page.links = urnet::SidecarProgramLinkList{
      {"l1", "share.example.org", false, Now() - kDayMillis, urnet::SidecarShareAnyone,
       urnet::SidecarShareAnyone, urnet::SidecarShareNoneAlwaysOn},
      {"l2", "share.example.org", true, Now() - 3 * kDayMillis, urnet::SidecarShareAnyone,
       urnet::SidecarShareTeam, ""},
      {"l3", "share.example.org", false, Now() - 9 * kDayMillis, urnet::SidecarShareTeam, "", ""},
      {"l4", "share.example.org", false, Now() - 20 * kDayMillis, "", "", ""}};
  page.problems = urnet::SidecarProgramProblemList{
      {"p1", "The limiter’s clock is not injected", "Two tests read the wall clock", 3}};
  page.models.emplace();
  page.models->version = "v1";
  page.models->worker = page.models->pick = "qwen3.8-27b";
  page.models->mentor = "claude-opus-5";
  page.models->has_attempts = page.models->parallel_attempts = true;
  auto& reviewer = page.reviewer.emplace();
  reviewer.name = "writer";
  reviewer.model = "qwen3.8-27b";
  reviewer.reviewer = urnet::SidecarReviewerNamed;
  reviewer.reviewer_model = "claude-opus-5";
  reviewer.reviewer_label = "A1";
  reviewer.check_nano_usd = 24 * kCent / 10;
  reviewer.hold_nano_usd = 48 * kCent / 10;
  page.can_run = page.can_stop = page.can_export = page.can_share = true;
  page.can_schedule = page.can_unschedule = page.can_trust = page.can_refine = true;
  program.can_notify = program.notifies = true;

  auto& graph = program.graph.emplace();
  graph.version = 1;
  graph.box_width = 0.9;
  graph.box_height = 0.6;
  if (agents <= 2) {
    page.nodes = urnet::SidecarProgramNodeList{
        NodeOf("writer", "Fixes the cause", "qwen3.8-27b", urnet::SidecarWorkActivityWorking,
               Here()),
        NodeOf("tester", "Runs each test 100 times", "qwen3.8-27b",
               urnet::SidecarWorkActivityWorking, Laptop())};
    page.edges = urnet::SidecarProgramEdgeList{{"writer", "tester", true},
                                               {"tester", "writer", false}};
    // as the sdk lays it out, two cells side by side
    graph.width = 2;
    graph.height = 1.6;
    graph.boxes = urnet::SidecarProgramGraphBoxList{{"writer", 0, 0, 0.55, 0},
                                                    {"tester", 0, 0, 0.55, 1}};
    using Points = urnet::SidecarProgramGraphPointList;
    graph.lines = urnet::SidecarProgramGraphLineList{
        {true, Points{{1, 0.6}, {1, 1}}},
        {false, Points{{1.12, 1}, {1.12, 0.8667}, {0.88, 0.8667}, {0.88, 0.6}}}};
  } else {
    page.nodes = urnet::SidecarProgramNodeList{
        NodeOf("lead", "Splits the work", "claude-opus-5", urnet::SidecarWorkActivityWaiting,
               Here()),
        NodeOf("scan", "Researcher", "gemma-4-31b", urnet::SidecarWorkActivityWorking, Here()),
        NodeOf("format", "Writer", "qwen3.8-27b", urnet::SidecarWorkActivityIdle, Laptop())};
    page.edges = urnet::SidecarProgramEdgeList{
        {"lead", "scan", true}, {"lead", "format", true}, {"scan", "lead", false}};
    graph.width = 2.06;
    graph.height = 2.6;
    graph.boxes = urnet::SidecarProgramGraphBoxList{{"lead", 0, 0, 0.55, 0},
                                                    {"scan", 0, 0, 0.05, 1},
                                                    {"format", 0, 0, 1.05, 1},
                                                    {"lead", agents - 3, 3, 0.55, 2}};
    using Points = urnet::SidecarProgramGraphPointList;
    graph.lines = urnet::SidecarProgramGraphLineList{
        {true, Points{{1, 0.6}, {1, 0.7333}, {0.5, 0.7333}, {0.5, 1}}},
        {true, Points{{1, 0.6}, {1, 0.7333}, {1.5, 0.7333}, {1.5, 1}}},
        {true, Points{{1, 0.6}, {1, 0.7333}, {2.03, 0.7333}, {2.03, 1.8}, {1, 1.8}, {1, 2}}},
        {false, Points{{0.62, 1}, {0.62, 0.8667}, {0.88, 0.8667}, {0.88, 0.6}}}};
  }

  urnet::SidecarProgramRun running = RunRow("run1", 1);
  running.running = true;
  running.agent_count = 3;
  running.spend_nano_usd = 184 * kCent;
  running.status = FixesRun();
  program.run_count = 14;
  program.runs_size = urnet::SidecarSizeSmall;
  SampleRows(program.runs_list, program.runs,
             urnet::SidecarProgramRunList{running, RunRow("run0", 24), RunRow("run9", 48),
                                          RunRow("run8", 72)});
  return program;
}

urnet::SidecarProgramSnapshot ProgramSheetOf(const std::string& sheet) {
  urnet::SidecarProgramSnapshot program = ProgramOf();
  program.sheet = sheet;
  auto& review = program.review.emplace();
  review.version = 1;
  review.stage = urnet::SidecarReviewStageReview;
  review.can_act = true;
  if (sheet == urnet::SidecarProgramSheetRun) {
    program.review.reset();
    auto& form = program.form.emplace();
    form.untrusted = true;
    form.due_fits = true;
    form.can_run_by = true;
    form.places = urnet::SidecarProgramRunPlaceList{{"", "", true},
                                                    {"enclave:builds", "builds", false}};
    form.inputs = urnet::SidecarProgramInputList{
        {"folder", "Which folder holds the tests?", urnet::SidecarProgramInputFile,
         "services/limiter", true},
        {"since", "Tests that failed since", urnet::SidecarProgramInputDate, "2026-12-1", false},
        {"note", "Anything else the agents should know?", urnet::SidecarProgramInputText, "",
         true}};
  } else if (sheet == urnet::SidecarProgramSheetTrust) {
    program.trust = urnet::SidecarProgramTrustAgentList{
        {"writer", "Fixes the cause", "qwen3.8-27b",
         "You fix flaky tests in the limiter.\n\n1. Read what the tester found.\n2. Find what "
         "the failing runs share, and say it before you change anything.\n3. Change the cause, "
         "never the test's timeout.\n4. Push to a branch of its own and open a pull request.",
         0},
        {"tester", "Runs each test 100 times", "qwen3.8-27b",
         "Run each test 100 times with the race detector on. Report each failure with its seed.",
         2}};
  } else {
    auto& refine = program.refine.emplace();
    refine.on = true;
    refine.model = "claude-opus-5";
    refine.label = "none";
    refine.terms = urnet::SidecarRefineTermsEstimate;
    refine.disclosure =
        "Each run’s files and answers are sent to Anthropic, which keeps them for 30 days.";
  }
  return program;
}

// ---- its plan -----------------------------------------------------------------------------

urnet::SidecarPlanSnapshot PlanOf() {
  urnet::SidecarPlanSnapshot plan;
  plan.version = 1;
  plan.read = Content();
  plan.status = FixesRun();
  plan.size = urnet::SidecarSizeSmall;
  plan.has_plan = true;
  auto fix = StepOf(4, "Fix the cause in each", urnet::SidecarPlanNow, urnet::SidecarWorkStepDoing);
  fix.has_count = fix.has_items = true;
  fix.finished = 5;
  fix.total = 12;
  fix.unit = "tests";
  fix.items = urnet::SidecarPlanCounts{6, 1, 0, 5, 0, 0};
  fix.critical = true;
  fix.estimate_minutes = 40;
  fix.note = "The clock is injected in 5 of 12";
  auto run =
      StepOf(5, "Run each test 100 times", urnet::SidecarPlanTodo, urnet::SidecarWorkStepTodo);
  run.after = urnet::IntList{4};
  auto open = StepOf(6, "Open a pull request", urnet::SidecarPlanTodo, urnet::SidecarWorkStepTodo);
  open.after = urnet::IntList{5};
  auto list = StepOf(1, "List the tests that fail now and then", urnet::SidecarPlanDone,
                     urnet::SidecarWorkStepDone);
  list.has_count = true;
  list.finished = list.total = 12;
  list.unit = "tests";
  plan.steps = urnet::SidecarPlanStepList{
      fix, run, open, list,
      StepOf(2, "Find what each one shares", urnet::SidecarPlanDone, urnet::SidecarWorkStepDone),
      StepOf(3, "Write a test that fails every time", urnet::SidecarPlanDone,
             urnet::SidecarWorkStepDone)};
  plan.holds = urnet::SidecarPlanHoldList{{"h1", true, "git push", "origin"}};
  plan.earlier_goals = urnet::SidecarPlanGoalList{
      {"g1", "Find which tests of the limiter fail now and then", Now() - kDayMillis,
       urnet::SidecarPlanCounts{0, 0, 0, 7, 1, 2}}};
  plan.has_earlier = true;
  return plan;
}

urnet::SidecarPlanSnapshot PlanItemsOf() {
  urnet::SidecarPlanSnapshot plan = PlanOf();
  auto& items = plan.items.emplace();
  items.step_key = "s4";
  items.read = Content();
  items.cell = -1;
  items.cells = urnet::SidecarPlanCellList{{urnet::SidecarWorkStepDone, 3},
                                           {urnet::SidecarWorkStepDone, 2},
                                           {urnet::SidecarWorkStepDoing, 3},
                                           {urnet::SidecarWorkStepTodo, 4}};
  const std::vector<std::pair<const char*, const char*>> tests = {
      {"TestRestart", urnet::SidecarWorkStepDone},
      {"TestRestartBurst", urnet::SidecarWorkStepDone},
      {"TestRestartTwice", urnet::SidecarWorkStepDone},
      {"TestWindowEdge", urnet::SidecarWorkStepDone},
      {"TestWindowRestored", urnet::SidecarWorkStepDone},
      {"TestTwoClientsThatShareOneLimitAcrossARestartInTheMiddleOfABurst",
       urnet::SidecarWorkStepDoing},
      {"TestClockJumpsBack", urnet::SidecarWorkStepTodo},
      {"TestClockJumpsForward", urnet::SidecarWorkStepTodo},
      {"TestFlushFails", urnet::SidecarWorkStepTodo},
      {"TestFlushLate", urnet::SidecarWorkStepTodo},
      {"TestStoreGone", urnet::SidecarWorkStepTodo},
      {"TestStoreSlow", urnet::SidecarWorkStepTodo}};
  urnet::SidecarPlanItemList rows;
  for (const auto& [name, state] : tests) {
    rows.push_back({"item" + std::to_string(rows.size()), 1, state, name, ""});
  }
  rows[0].note = "Reads the wall clock through the window";
  SampleRows(items.list, items.rows, std::move(rows));
  return plan;
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
