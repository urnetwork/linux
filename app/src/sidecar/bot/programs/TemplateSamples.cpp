// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/TemplateSamples.hpp"

#ifdef UR_DEVELOPER_SHELL

#include <string>

#include "sidecar/Page.hpp"
#include "sidecar/bot/BotSamples.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr const char* kDigest = "3f1c9b0e3f1c9b0e3f1c9b0e3f1c9b0e3f1c9b0e3f1c9b0e3f1c9b0e3f1c9b0e";

urnet::SidecarProgramScheduleForm NightlyOf() {
  urnet::SidecarProgramScheduleForm when;
  when.every = urnet::SidecarScheduleWeekly;
  when.hour = 2;
  when.minute = 30;
  when.hours = 6;
  when.days = urnet::StringList{"mon", "wed", "fri"};
  when.hour_choices = urnet::Int64List{1, 2, 3, 4, 6, 8, 12, 24};
  when.zone = "Europe/Berlin";
  return when;
}

urnet::SidecarTemplate TemplateOf(const std::string& key, const std::string& name,
                                  const std::string& version, const std::string& summary) {
  urnet::SidecarTemplate each;
  each.key = key;
  each.name = name;
  each.version = version;
  each.summary = summary;
  each.sha256 = kDigest;
  each.when = NightlyOf();
  return each;
}

urnet::SidecarTemplate ChecksTemplate() {
  auto each = TemplateOf("checks", "Mechanical checks", "1.4",
                         "Runs the checks a repository should pass and fixes what they find, one "
                         "pull request at a time.");
  each.languages = urnet::StringList{"Go", "Python", "TypeScript"};
  each.installs = urnet::StringList{"staticcheck", "ruff", "eslint"};
  return each;
}

urnet::SidecarReview ReviewAt(const char* stage) {
  urnet::SidecarReview review;
  review.version = 1;
  review.stage = stage;
  review.can_review = true;
  review.can_act = true;
  return review;
}

urnet::SidecarProgramReviewAgent ReviewerOf(const std::string& name, const std::string& model,
                                            const std::string& label) {
  urnet::SidecarProgramReviewAgent agent;
  agent.name = name;
  agent.model = model;
  agent.label = label;
  agent.reviewer = urnet::SidecarReviewerAuto;
  agent.check_nano_usd = 2 * kCent;
  agent.hold_nano_usd = 4 * kCent;
  return agent;
}

}  // namespace

urnet::SidecarTemplatesSnapshot TemplatesOf() {
  urnet::SidecarTemplatesSnapshot shown;
  shown.version = 1;
  shown.read = SampleRead<urnet::SidecarReadState>("content");
  shown.templates = urnet::SidecarTemplateList{
      ChecksTemplate(),
      TemplateOf("evals", "Rule evaluation", "1.2",
                 "Measures whether the rules your agents read help them, and drafts better ones."),
      TemplateOf("tests", "Fast tests", "1.1",
                 "Keeps the tests under a time you set, and splits the slow ones."),
      TemplateOf("updates", "Dependency updates", "1.0",
                 "Opens one pull request for each update that passes your tests.")};
  shown.templates->at(1).can_draft = shown.templates->at(1).can_teach = true;
  return shown;
}

urnet::SidecarTemplatesSnapshot TemplateFormOf() {
  urnet::SidecarTemplatesSnapshot shown = TemplatesOf();
  auto& form = shown.form.emplace();
  form.template_ = ChecksTemplate();
  form.change = urnet::SidecarTemplateInstall;
  form.repository_name = "limiter";
  form.repositories_read = SampleRead<urnet::SidecarReadState>("content");
  auto& own = form.repositories.emplace();
  for (const char* name : {"limiter", "website (0192c1d4)"}) {
    own.emplace_back().key = name;
    own.back().name = name;
  }
  form.when = NightlyOf();
  form.whole = true;
  shown.review = ReviewAt(urnet::SidecarReviewStageForm);
  return shown;
}

urnet::SidecarTemplatesSnapshot TemplateRepositoryOf() {
  urnet::SidecarTemplatesSnapshot shown = TemplateFormOf();
  shown.form->repository = "acme/api";
  shown.form->repository_name.clear();
  auto& problem = shown.form->repository_problem.emplace();
  problem.id = urnet::SidecarTemplateRepositoryTwoConnections;
  problem.way_id = urnet::SidecarTemplateRepositoryWayConnections;
  problem.name = "GitHub";
  problem.other = "GitHub, work";
  shown.review->problem = urnet::SidecarReviewProblemRefused;
  return shown;
}

urnet::SidecarTemplatesSnapshot TemplateOwnOf() {
  urnet::SidecarTemplatesSnapshot shown = TemplateFormOf();
  auto& form = *shown.form;
  form.repository.clear();
  form.repository_name = "parser";
  form.repositories_read = SampleRead<urnet::SidecarReadState>("content");
  auto& own = form.repositories.emplace();
  for (const char* name : {"parser", "The website that two of us write\nand nobody else"}) {
    urnet::SidecarStorageRepository one;
    one.key = "0193f0a2-0000-7000-8000-00000000000" + std::to_string(own.size());
    one.name = name;
    own.push_back(std::move(one));
  }
  return shown;
}

urnet::SidecarTemplatesSnapshot TemplatePlanOf() {
  urnet::SidecarTemplatesSnapshot shown = TemplateFormOf();
  shown.review = ReviewAt(urnet::SidecarReviewStageReview);
  auto& plan = shown.plan.emplace();
  plan.template_ = ChecksTemplate();
  plan.repository_name = "limiter";
  plan.base = "main";
  plan.languages = urnet::StringList{"Go", "Python"};
  plan.unsupported = urnet::StringList{"Lua"};
  plan.checks = urnet::SidecarTemplateCheckList{
      {"staticcheck", "2026.1", "Go", "MIT", "staticcheck -checks all ./...", true, 95, kDigest},
      {"ruff", "0.14.2", "Python", "MIT", "ruff check --no-cache .", false, 4, kDigest}};
  plan.files = urnet::SidecarTemplateFileList{
      {"f1", "AGENTS.md", urnet::SidecarTemplateFileMerge},
      {"f2", ".ur/checks/staticcheck.toml", urnet::SidecarTemplateFileNew},
      {"f3", ".ur/checks/baseline.json", urnet::SidecarTemplateFileBaseline}};
  plan.instructions =
      "Run each check on the branch you were given.\nFix one rule at a time, and open a pull "
      "request for each.\nNever change what a check looks for.";
  plan.prefix = "ur/checks/";
  plan.when = NightlyOf();
  plan.runner_name = "Build room";
  plan.model = "qwen3.8-27b";
  plan.hosted = true;
  plan.create_nano_usd = 12 * kDollar;
  plan.agents = urnet::SidecarProgramReviewAgentList{ReviewerOf("fixer", "qwen3.8-27b", "A1")};
  plan.run_budget_nano_usd = 2 * kDollar;
  plan.month_budget_nano_usd = 40 * kDollar;
  plan.sha256 = kDigest;
  return shown;
}

urnet::SidecarTemplatesSnapshot TemplateBlockedOf() {
  urnet::SidecarTemplatesSnapshot shown = TemplatePlanOf();
  shown.plan->blocked = urnet::SidecarTemplateMissingPins;
  shown.plan->missing_pins = urnet::StringList{"ruff", "eslint"};
  shown.review->can_act = false;
  return shown;
}

urnet::SidecarTemplatesSnapshot TemplateFileOf() {
  urnet::SidecarTemplatesSnapshot shown = TemplatePlanOf();
  auto& file = shown.file.emplace();
  file.file = shown.plan->files->front();
  file.added_count = 2;
  file.removed_count = 1;
  file.lines = urnet::SidecarDiffLineList{
      {urnet::SidecarDiffSame, "# Working here", 1},
      {urnet::SidecarDiffFold, "", 38},
      {urnet::SidecarDiffRemoved, "- Run the tests before you push.", 1},
      {urnet::SidecarDiffAdded, "- Run the tests and `ur check` before you push.", 1},
      {urnet::SidecarDiffAdded, "- Fix what a check finds, one rule to a pull request.", 1}};
  return shown;
}

urnet::SidecarTemplatesSnapshot TemplateReceiptOf() {
  urnet::SidecarTemplatesSnapshot shown = TemplatePlanOf();
  shown.review = ReviewAt(urnet::SidecarReviewStageDone);
  auto& receipt = shown.receipt.emplace();
  receipt.program_id = "limiter";
  receipt.branch = "ur/checks/install";
  receipt.draft = true;
  receipt.finding_count = 37;
  return shown;
}

urnet::SidecarTemplatesSnapshot TemplateDraftsOf() {
  urnet::SidecarTemplatesSnapshot shown = TemplatesOf();
  auto& form = shown.form.emplace();
  form.template_ = shown.templates->at(1);
  form.change = urnet::SidecarTemplateDrafts;
  form.program_id = "limiter";
  form.program_name = "Limiter rules";
  form.repository_name = "limiter";
  form.draft_model = "claude-opus-5";
  form.whole = true;
  shown.review = ReviewAt(urnet::SidecarReviewStageForm);
  return shown;
}

urnet::SidecarTemplatesSnapshot TemplateTeachOf() {
  urnet::SidecarTemplatesSnapshot shown = TemplatesOf();
  auto& form = shown.form.emplace();
  form.template_ = shown.templates->at(1);
  form.change = urnet::SidecarTemplateInstall;
  form.repository_name = "limiter";
  form.when = NightlyOf();
  form.teach = true;
  form.library = "go.example/ratelimit";
  form.needs_draft_model = true;
  shown.review = ReviewAt(urnet::SidecarReviewStageForm);
  shown.review->can_review = false;
  return shown;
}

urnet::SidecarTemplatesSnapshot TemplateTeachPlanOf() {
  urnet::SidecarTemplatesSnapshot shown = TemplatePlanOf();
  shown.form = TemplateTeachOf().form;
  shown.form->draft_model = "claude-opus-5";
  shown.form->needs_draft_model = false;
  shown.form->whole = true;
  auto& plan = *shown.plan;
  plan.template_ = shown.form->template_;
  plan.unsupported.reset();
  plan.draft_model = "claude-opus-5";
  auto& teach = plan.teach.emplace();
  teach.library = shown.form->library;
  teach.skill_paths = urnet::StringList{".claude/skills/ratelimit/SKILL.md",
                                        ".agents/skills/ratelimit/SKILL.md"};
  teach.mined_count = 21;
  teach.own_count = 3;
  // a quarter of them, and three runs of each: once for those, twice for the others
  teach.drafted_from_count = 6;
  teach.measured_on_count = 18;
  teach.needed_count = 10;
  teach.run_count = 126;
  teach.cost_nano_usd = 6 * kDollar + 40 * kCent;
  teach.asks_over_nano_usd = plan.run_budget_nano_usd;
  teach.own_tasks_path = ".ur/evals/tasks/";
  return shown;
}

urnet::SidecarTemplatesSnapshot TemplateTeachFewOf() {
  urnet::SidecarTemplatesSnapshot shown = TemplateTeachPlanOf();
  shown.plan->blocked = urnet::SidecarTemplateTeachTooFew;
  auto& teach = *shown.plan->teach;
  teach.mined_count = 5;
  teach.own_count = 0;
  teach.drafted_from_count = 1;
  teach.measured_on_count = 4;
  teach.run_count = teach.cost_nano_usd = teach.asks_over_nano_usd = 0;
  shown.review->can_act = false;
  return shown;
}

urnet::SidecarTemplateResultsSnapshot TemplateChecksOf() {
  urnet::SidecarTemplateResultsSnapshot shown;
  shown.version = 1;
  shown.program_id = "limiter";
  shown.read = SampleRead<urnet::SidecarReadState>("content");
  shown.checks_version = 1;
  auto& checks = shown.checks.emplace();
  checks.open = urnet::SidecarTemplatePull{"#42", "passing"};
  checks.changes = urnet::SidecarTemplatePull{"#43", "pending"};
  urnet::SidecarTemplateCheckRow paused;
  paused.key = "c1";
  paused.tool = "eslint";
  paused.language = "TypeScript";
  paused.state = urnet::SidecarTemplateCheckPaused;
  paused.reported_count = 50;
  paused.acted_on_count = 6;
  paused.not_useful_count = 31;
  paused.can_resume = true;
  urnet::SidecarTemplateCheckRow findings;
  findings.key = "c2";
  findings.tool = "staticcheck";
  findings.language = "Go";
  findings.state = urnet::SidecarTemplateCheckFindings;
  findings.has_counts = true;
  findings.fixed_count = 4;
  findings.left_count = 2;
  findings.nano_usd_per_fix = 3 * kCent;
  findings.millis_per_fix = 41'600;
  findings.holds = true;
  findings.findings = urnet::SidecarTemplateFindingList{
      {"i1", "SA4006", "limiter/window.go:118",
       "This value of err is never used, so a failed read counts as an empty window.",
       "Return the error, or say why it can be ignored.", false, true},
      {"i2", "SA9003", "limiter/window_test.go:44", "Empty branch.", "Remove it.", true, true}};
  urnet::SidecarTemplateCheckRow passing;
  passing.key = "c3";
  passing.tool = "ruff";
  passing.language = "Python";
  passing.state = urnet::SidecarTemplateCheckPassing;
  passing.has_counts = true;
  passing.fixed_count = 9;
  checks.rows = urnet::SidecarTemplateCheckRowList{paused, findings, passing};
  auto& fast = checks.fast.emplace();
  fast.p90_millis = 12'400;
  fast.budget_millis = 10'000;
  fast.slowest = urnet::SidecarTemplateSlowTestList{{"TestWindowUnderLoad", 4'100},
                                                    {"TestLimiterRace", 1'840}};
  return shown;
}

urnet::SidecarTemplateResultsSnapshot TemplateReportOf() {
  urnet::SidecarTemplateResultsSnapshot shown;
  shown.version = 1;
  shown.program_id = "limiter";
  shown.read = SampleRead<urnet::SidecarReadState>("content");
  auto& report = shown.report.emplace();
  report.path = "AGENTS.md";
  report.always_read = true;
  report.sha256 = kDigest;
  auto& effect = report.effect.emplace();
  effect.verdict = urnet::SidecarTemplateHelps;
  effect.gain = 0.14;
  effect.low = 0.05;
  effect.high = 0.23;
  effect.gain_points = 14;
  effect.up_to_points = 23;
  effect.wording_spread = 0.03;
  effect.margin = 0.09;
  effect.minimum_points = 9;
  urnet::SidecarTemplateScore without;
  without.pass = 0.61;
  without.pass_all = 0.38;
  without.has_per_pass = true;
  without.nano_usd_per_pass = 9 * kCent;
  without.minutes_per_pass = 3.4;
  urnet::SidecarTemplateScore with = without;
  with.text = "Run the tests before you push, and read what failed before you change anything.";
  with.pass = 0.75;
  with.pass_all = 0.56;
  with.nano_usd_per_pass = 7 * kCent;
  with.minutes_per_pass = 0.7;
  report.scores = urnet::SidecarTemplateScoreList{without, with};
  report.model = "claude-opus-5";
  report.cli = "2.4.1";
  report.tasks = urnet::StringList{"Fix a race", "Add a flag", "Split a slow test"};
  report.run_count = 3;
  report.total_run_count = 27;
  urnet::SidecarTemplateDraft draft;
  draft.kind_id = urnet::SidecarTemplateDraftRepository;
  draft.model = "claude-opus-5";
  draft.effect = effect;
  draft.effect->verdict = urnet::SidecarTemplateNoDifference;
  draft.effect->up_to_points = 9;
  draft.before = with;
  draft.after = with;
  draft.after->pass = 0.77;
  draft.lines = urnet::SidecarDiffLineList{
      {urnet::SidecarDiffRemoved, "Run the tests before you push.", 1},
      {urnet::SidecarDiffAdded, "Run the tests of the package you changed before you push.", 1}};
  draft.drafted_from = urnet::StringList{"Fix a race", "Add a flag"};
  draft.measured_on = urnet::StringList{"Split a slow test"};
  report.drafts = urnet::SidecarTemplateDraftList{draft};
  return shown;
}

urnet::SidecarTemplateResultsSnapshot TemplateSkillReportOf() {
  urnet::SidecarTemplateResultsSnapshot shown = TemplateReportOf();
  auto& report = *shown.report;
  report.path = ".claude/skills/ratelimit/SKILL.md";
  report.skill = "ratelimit";
  report.always_read = false;
  report.effect->verdict = urnet::SidecarTemplateRarelyOpened;
  urnet::SidecarTemplateScore with = report.scores->at(1);
  with.text =
      "---\nname: ratelimit\ndescription: Notes on the limiter.\n---\n\nOpen one window for each "
      "client, and close it in a defer.";
  auto& openings = with.openings.emplace();
  openings.opened_count = 5;
  openings.known_count = 35;
  openings.not_known_count = 1;
  openings.rare = openings.has_gain = true;
  openings.gain_points = 14;
  // and the same skill in other words, whose texts are whole files too
  report.scores = urnet::SidecarTemplateScoreList{report.scores->front(), with, with, with};
  report.scores->at(2).pass = 0.66;
  report.scores->at(3).pass = 0.7;
  auto& draft = report.drafts->front();
  draft.kind_id = urnet::SidecarTemplateDraftDescription;
  draft.effect->verdict = urnet::SidecarTemplateHelps;
  draft.effect->clearer_description = false;
  draft.before = with;
  draft.after->openings = with.openings;
  draft.after->openings->opened_count = 31;
  draft.after->openings->known_count = 36;
  draft.after->openings->not_known_count = 0;
  draft.lines = urnet::SidecarDiffLineList{
      {urnet::SidecarDiffRemoved, "description: Notes on the limiter.", 1},
      {urnet::SidecarDiffAdded,
       "description: Use when a change touches a request limit or its window.", 1}};
  report.dropped_draft_count = 1;
  return shown;
}

urnet::SidecarTemplateResultsSnapshot TemplateTaughtOf() {
  urnet::SidecarTemplateResultsSnapshot shown = TemplateSkillReportOf();
  auto& report = *shown.report;
  report.effect->verdict = urnet::SidecarTemplateHelps;
  report.effect->clearer_description = true;
  report.library = "go.example/ratelimit";
  report.teach_state_id = urnet::SidecarTemplateTeachMeasured;
  // no other wording of it is measured
  report.scores->resize(2);
  report.scores->at(1).openings->opened_count = 14;
  report.drafts.reset();
  report.dropped_draft_count = 0;
  report.drafted_from = urnet::StringList{"Limit a route", "Raise a window"};
  report.skill_lines = urnet::SidecarDiffLineList{
      {urnet::SidecarDiffAdded, "# ratelimit", 1},
      {urnet::SidecarDiffAdded, "Open one window for each client, and close it in a defer.", 1}};
  report.addition = urnet::SidecarTemplatePull{"#51", "passing"};
  return shown;
}

urnet::SidecarTemplateResultsSnapshot TemplateNotNeededOf() {
  urnet::SidecarTemplateResultsSnapshot shown = TemplateTaughtOf();
  auto& report = *shown.report;
  report.sha256.clear();
  report.effect.reset();
  report.teach_state_id = urnet::SidecarTemplateTeachNotNeeded;
  report.scores->resize(1);
  report.skill_lines.reset();
  report.addition.reset();
  return shown;
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
