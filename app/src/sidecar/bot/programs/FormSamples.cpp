// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/FormSamples.hpp"

#ifdef UR_DEVELOPER_SHELL

#include <string>

#include "sidecar/Page.hpp"
#include "sidecar/bot/BotSamples.hpp"

namespace urnw::sidecar::bot {
namespace {

urnet::SidecarReview ReviewOf(const char* stage, bool canAct) {
  urnet::SidecarReview review;
  review.version = 1;
  review.stage = stage;
  review.can_act = canAct;
  return review;
}

urnet::SidecarProgramScheduleForm TimesOf() {
  urnet::SidecarProgramScheduleForm form;
  form.every = urnet::SidecarScheduleDaily;
  form.hour = 9;
  form.hours = 6;
  form.days = urnet::StringList{"mon"};
  form.hour_choices = urnet::Int64List{1, 2, 3, 4, 6, 8, 12, 24};
  form.has_due = true;
  form.due_hour = 11;
  form.due_minutes = 60;
  form.due_choices = urnet::Int64List{15, 30, 60, 180};
  form.zone = "Europe/Berlin";
  return form;
}

urnet::SidecarProgramArchiveSnapshot ArchiveOf(const char* act) {
  urnet::SidecarProgramArchiveSnapshot archive;
  archive.version = 1;
  archive.act = act;
  archive.program_id = "limiter";
  archive.review = ReviewOf(urnet::SidecarReviewStageReview, true);
  auto& contents = archive.contents.emplace();
  contents.name = "Limiter fixes";
  contents.description = "Finds the tests that fail one time in fifty, and what each one shares.";
  contents.agents = urnet::SidecarProgramFileAgentList{{"writer", "claude-opus-5"},
                                                       {"tester", "qwen3.8-27b"}};
  contents.counts = urnet::SidecarProgramCountList{{"agents", 2}, {"edges", 2}, {"inputs", 3}};
  contents.binary = urnet::SidecarProgramBinaryList{{"5f1c0a9be2d4", "image/png", 48'200, false}};
  contents.removed = urnet::SidecarProgramCountList{{"api-key", 1}};
  contents.removed_count = 1;
  contents.byte_count = 18'432;
  return archive;
}

}  // namespace

urnet::SidecarDisclosureText ProviderTextOf() {
  urnet::SidecarDisclosureText text;
  text.version = 1;
  text.id = "anthropic-messages";
  text.text_version = 3;
  text.text_revision = 1;
  text.locale = "en";
  text.label_text = "Anthropic";
  text.summary = "Anthropic runs this model and receives what the agent sends it.";
  text.exposed = urnet::StringList{"The instructions, files and tool results in the run",
                                   "Your account at Anthropic, when you use your own key"};
  text.private_ =
      urnet::StringList{"Your device's network address, which leaves through the network"};
  text.asks = true;
  text.asks_text = "Use this model for the runs of this schedule?";
  return text;
}

urnet::SidecarProgramScheduleSnapshot ScheduleOf() {
  urnet::SidecarProgramScheduleSnapshot schedule;
  schedule.version = 1;
  schedule.program_id = "limiter";
  schedule.program_name = "Limiter fixes";
  schedule.read = SampleRead<urnet::SidecarReadState>("content");
  auto& form = schedule.form.emplace(TimesOf());
  form.runner = "d1";
  form.runners = urnet::SidecarProgramRunnerList{
      {"d1", "studio-laptop", urnet::SidecarRunnerFits},
      {"d2", "Workshop server", urnet::SidecarRunnerNotLive},
      {"d3", "This computer", urnet::SidecarRunnerThisDevice}};
  form.catch_up_minutes = 720;
  form.catch_up_choices = urnet::Int64List{0, 60, 720, 1440};
  form.pause_minutes = 10'080;
  form.pause_choices = urnet::Int64List{60, 1440, 10'080};
  form.tools = urnet::StringList{"Terminal", "Git"};
  form.sites = urnet::StringList{"git.example.org"};
  form.allows_finish = true;
  form.finishes = urnet::SidecarProgramFinishList{
      {"f1", "/work/limiter", "limiter-fixes", "main", "origin",
       "https://git.example.org/limiter.git", urnet::SidecarFinishPullRequest}};
  form.run_budget = "2";
  form.month_budget = "1";
  form.problems = urnet::StringList{urnet::SidecarScheduleMonthUnderRun};
  auto& review = schedule.review.emplace();
  review.version = 1;
  review.stage = urnet::SidecarReviewStageForm;
  return schedule;
}

urnet::SidecarProgramScheduleSnapshot ScheduleTermsOf() {
  urnet::SidecarProgramScheduleSnapshot schedule = ScheduleOf();
  schedule.form->month_budget = "40";
  schedule.form->problems.reset();
  schedule.review = ReviewOf(urnet::SidecarReviewStageReview, false);
  urnet::SidecarReviewAsk ask;
  ask.key = "a1";
  ask.kind = urnet::SidecarReviewAskProvider;
  ask.agents = urnet::StringList{"writer"};
  ask.disclosure = ProviderTextOf();
  schedule.review->asks = urnet::SidecarReviewAskList{ask};
  auto& terms = schedule.terms.emplace();
  terms.widens = urnet::StringList{"Pushes to git.example.org without asking"};
  terms.when = TimesOf();
  terms.zone = "Europe/Berlin";
  terms.runner_name = "studio-laptop";
  terms.catch_up_minutes = 720;
  terms.pause_minutes = 10'080;
  terms.tools = schedule.form->tools;
  terms.sites = schedule.form->sites;
  terms.finishes = schedule.form->finishes;
  terms.run_budget_nano_usd = 2 * kDollar;
  terms.month_budget_nano_usd = 40 * kDollar;
  terms.has_cheapest = true;
  terms.cheapest_seconds = 5'400;
  terms.cheapest_saves_nano_usd = 31 * kCent;
  urnet::SidecarProgramReviewAgent writer;
  writer.name = "writer";
  writer.model = "claude-opus-5";
  writer.label = "none";
  writer.reviewer = "auto";
  writer.check_nano_usd = 2 * kCent;
  writer.hold_nano_usd = 4 * kCent;
  urnet::SidecarProgramReviewAgent tester = writer;
  tester.name = "tester";
  tester.model = "qwen3.8-27b";
  tester.label = "A1";
  terms.agents = urnet::SidecarProgramReviewAgentList{writer, tester};
  return schedule;
}

urnet::SidecarProgramArchiveSnapshot ExportOf() {
  return ArchiveOf(urnet::SidecarProgramExport);
}

urnet::SidecarProgramArchiveSnapshot ProposalOf() {
  urnet::SidecarProgramArchiveSnapshot archive = ArchiveOf(urnet::SidecarProgramExport);
  archive.for_goal = true;
  archive.goal = "Only find the flaky tests";
  archive.contents.reset();
  archive.review.reset();
  auto& proposal = archive.proposal.emplace();
  proposal.version = 1;
  proposal.name = "Flaky test finder";
  proposal.description = "Runs each test 100 times and reports the ones that fail.";
  proposal.goal = archive.goal;
  proposal.model = "claude-opus-5";
  proposal.untrusted = true;
  proposal.can_accept = true;
  urnet::SidecarProposalAgent tester;
  tester.name = "tester";
  tester.role = "Runs each test 100 times";
  tester.model = "qwen3.8-27b";
  tester.instructions =
      "Run each test 100 times with the race detector on.\nReport each failure with its seed.\n"
      "Change nothing.";
  tester.diff = urnet::SidecarDiffLineList{
      {urnet::SidecarDiffSame, "Run each test 100 times with the race detector on.", 1},
      {urnet::SidecarDiffRemoved, "Send each failure to the writer.", 1},
      {urnet::SidecarDiffAdded, "Report each failure with its seed.", 1},
      {urnet::SidecarDiffAdded, "Change nothing.", 1}};
  urnet::SidecarProposalAgent writer;
  writer.name = "writer";
  writer.role = "Fixes the cause";
  writer.model = "claude-opus-5";
  writer.left_out = true;
  proposal.agents = urnet::SidecarProposalAgentList{tester, writer};
  return archive;
}

urnet::SidecarProgramArchiveSnapshot ShareOf() {
  urnet::SidecarProgramArchiveSnapshot archive = ArchiveOf(urnet::SidecarProgramShare);
  archive.contents->audience = archive.audience = urnet::SidecarShareAnyone;
  archive.contents->audiences = archive.audiences =
      urnet::StringList{urnet::SidecarShareTeam, urnet::SidecarShareAnyone};
  archive.contents->warning = urnet::SidecarShareNoneAlwaysOn;
  archive.contents->until_indexer = true;
  archive.contents->servers =
      urnet::SidecarProgramServerList{{"d1", "studio-laptop", false}, {"e1", "Build room", true}};
  return archive;
}

urnet::SidecarProgramArchiveSnapshot ShareTeamOf() {
  urnet::SidecarProgramArchiveSnapshot archive = ShareOf();
  // the network's setting leaves no other
  archive.contents->audience = archive.audience = urnet::SidecarShareTeam;
  archive.contents->audiences = archive.audiences = urnet::StringList{urnet::SidecarShareTeam};
  return archive;
}

urnet::SidecarProgramArchiveSnapshot ShareUnsaidOf() {
  urnet::SidecarProgramArchiveSnapshot archive = ShareOf();
  archive.contents->audience.clear();
  archive.audience.clear();
  archive.contents->audiences = archive.audiences = urnet::StringList{};
  return archive;
}

urnet::SidecarProgramArchiveSnapshot SharedOf() {
  urnet::SidecarProgramArchiveSnapshot archive = ShareOf();
  archive.review = ReviewOf(urnet::SidecarReviewStageDone, false);
  archive.contents->link = "https://example.org/p/7Kq2vR";
  return archive;
}

urnet::SidecarProgramImportSnapshot ImportOf() {
  urnet::SidecarProgramImportSnapshot shown;
  shown.version = 1;
  shown.review = ReviewOf(urnet::SidecarReviewStageReview, false);
  auto& file = shown.import.emplace();
  file.name = "Dependency watch";
  file.description = "Reads each new release of what the project uses, and says what breaks.";
  for (int part = 0; part < 16; part++) file.sha256 += "3f1c";
  file.has_schedule = true;
  file.trigger = "daily 07:30";
  file.has_history = true;
  file.history_byte_count = 2'310'000;
  file.models = urnet::StringList{"qwen3.8-27b", "gemma-4-31b"};
  urnet::SidecarProgramImportAgent reader;
  reader.name = "reader";
  reader.role = "Reads release notes";
  reader.model = "qwen3.8-27b";
  reader.profile = "research";
  reader.tools = urnet::StringList{"Web"};
  reader.dropped_tools = urnet::StringList{"Terminal"};
  reader.file_budget = urnet::SidecarProgramBudget{5 * kDollar, 0, 0};
  reader.budget = urnet::SidecarProgramBudget{2 * kDollar, 0, 40 * kDollar};
  reader.budget_lowered = true;
  urnet::SidecarProgramImportAgent writer;
  writer.name = "writer";
  writer.role = "Opens an issue for each";
  writer.model = "claude-opus-5";
  writer.needs_model = true;
  writer.needs_plan = true;
  writer.profile_tools = true;
  writer.tools = urnet::StringList{"Git"};
  writer.budget = urnet::SidecarProgramBudget{2 * kDollar, 0, 0};
  file.agents = urnet::SidecarProgramImportAgentList{reader, writer};
  return shown;
}

urnet::SidecarProgramImportSnapshot ImportUnreadableOf() {
  urnet::SidecarProgramImportSnapshot shown;
  shown.version = 1;
  auto& review = shown.review.emplace();
  review.version = 1;
  review.stage = urnet::SidecarReviewStageForm;
  review.problem = urnet::SidecarReviewProblemRefused;
  return shown;
}

urnet::SidecarReviewerSnapshot ReviewerOf() {
  urnet::SidecarReviewerSnapshot shown;
  shown.version = 1;
  shown.read = SampleRead<urnet::SidecarReadState>("content");
  shown.choice = urnet::SidecarReviewerChoice{true, "gemma-4-31b"};
  auto& review = shown.review.emplace();
  review.version = 1;
  review.stage = urnet::SidecarReviewStageForm;
  review.can_review = true;
  return shown;
}

urnet::SidecarReviewerSnapshot ReviewerTermsOf() {
  urnet::SidecarReviewerSnapshot shown = ReviewerOf();
  auto& terms = shown.terms.emplace();
  terms.choice = urnet::SidecarReviewerChoice{true, "claude-opus-5"};
  terms.summary =
      "claude-opus-5 reads the task, the result and the evidence of each unattended run before "
      "it is sent.";
  terms.check_nano_usd = 24 * kCent / 10;
  terms.label = "A1";
  shown.review->stage = urnet::SidecarReviewStageReview;
  shown.review->can_review = false;
  urnet::SidecarReviewAsk ask;
  ask.key = "a1";
  ask.kind = urnet::SidecarReviewAskProvider;
  ask.disclosure = ProviderTextOf();
  shown.review->asks = urnet::SidecarReviewAskList{ask};
  return shown;
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
