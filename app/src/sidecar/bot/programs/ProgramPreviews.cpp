// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ProgramsArea.hpp"

#ifdef UR_DEVELOPER_SHELL

#include <functional>
#include <memory>
#include <utility>

#include "sidecar/Page.hpp"
#include "sidecar/bot/programs/ArchiveScreen.hpp"
#include "sidecar/bot/programs/FormSamples.hpp"
#include "sidecar/bot/programs/ImportScreen.hpp"
#include "sidecar/bot/programs/PlanScreen.hpp"
#include "sidecar/bot/programs/ProgramSamples.hpp"
#include "sidecar/bot/programs/ProgramsScreen.hpp"
#include "sidecar/bot/programs/ReviewerScreen.hpp"
#include "sidecar/bot/programs/ScheduleScreen.hpp"
#include "sidecar/bot/programs/SkillSamples.hpp"
#include "sidecar/bot/programs/SkillsScreen.hpp"
#include "sidecar/bot/programs/TemplateResultsScreen.hpp"
#include "sidecar/bot/programs/TemplateSamples.hpp"
#include "sidecar/bot/programs/TemplatesScreen.hpp"

namespace urnw::sidecar::bot {

void AddProgramPreviews(Areas& areas) {
  const auto add = [&areas](const char* name, Areas::Factory make) {
    areas.AddPreview(name, {Section::Bot, {}, std::move(make)});
  };

  const auto programs = [&add](const char* name,
                               std::function<void(ProgramsScreen& screen)> show) {
    add(name, [show = std::move(show)](ScreenContext context) -> Screen* {
      context.route = ProgramsRoute();
      auto* screen = Gtk::make_managed<ProgramsScreen>(context, std::make_shared<BotLink>());
      show(*screen);
      return screen;
    });
  };
  programs("bot-programs", [](ProgramsScreen& screen) { screen.ShowSample(ProgramsOf()); });
  programs("bot-programs-many",
           [](ProgramsScreen& screen) { screen.ShowSample(ManyProgramsOf(240)); });
  programs("bot-programs-empty", [](ProgramsScreen& screen) {
    urnet::SidecarProgramsSnapshot none;
    none.version = 1;
    none.read = SampleRead<urnet::SidecarReadState>("empty");
    screen.ShowSample(none);
  });
  programs("bot-programs-failed", [](ProgramsScreen& screen) {
    urnet::SidecarProgramsSnapshot failed;
    failed.version = 1;
    failed.read = SampleRead<urnet::SidecarReadState>("failed", "none", true);
    screen.ShowSample(failed);
  });
  programs("bot-program",
           [](ProgramsScreen& screen) { screen.ShowSample(ProgramsOf(), ProgramOf()); });
  programs("bot-program-agents",
           [](ProgramsScreen& screen) { screen.ShowSample(ProgramsOf(), ProgramOf(23)); });
  // what came of its schedule: paused until the person does something, and a time that failed
  programs("bot-program-paused", [](ProgramsScreen& screen) {
    auto program = ProgramOf();
    auto& times = *program.page->times;
    times.next_run_at_millis = 0;
    times.paused = true;
    times.paused_for = urnet::SidecarSchedulePausedBudget;
    screen.ShowSample(ProgramsOf(), program);
  });
  programs("bot-program-failed", [](ProgramsScreen& screen) {
    auto program = ProgramOf();
    auto& times = *program.page->times;
    times.failed = urnet::SidecarScheduleFailedProvider;
    times.failed_at_millis = times.next_run_at_millis - 48 * 3'600'000;
    screen.ShowSample(ProgramsOf(), program);
  });
  programs("bot-program-run", [](ProgramsScreen& screen) {
    screen.ShowSample(ProgramsOf(), ProgramSheetOf(urnet::SidecarProgramSheetRun));
  });
  programs("bot-program-run-refused", [](ProgramsScreen& screen) {
    auto program = ProgramSheetOf(urnet::SidecarProgramSheetRun);
    program.failed = urnet::SidecarProgramActRun;
    auto& refusal = program.refusal.emplace();
    refusal.reason_id = urnet::SidecarProgramRunRefusedModel;
    refusal.way_id = urnet::SidecarProgramRunWayModels;
    refusal.agent = "writer";
    refusal.model = "claude-opus-5";
    screen.ShowSample(ProgramsOf(), program);
  });
  programs("bot-program-trust", [](ProgramsScreen& screen) {
    screen.ShowSample(ProgramsOf(), ProgramSheetOf(urnet::SidecarProgramSheetTrust));
  });
  programs("bot-program-refine", [](ProgramsScreen& screen) {
    screen.ShowSample(ProgramsOf(), ProgramSheetOf(urnet::SidecarProgramSheetRefine));
  });

  const auto plan = [&add](const char* name, std::function<urnet::SidecarPlanSnapshot()> make) {
    add(name, [make = std::move(make)](ScreenContext context) -> Screen* {
      context.route = ProgramPlanRoute("limiter", "run1");
      auto* screen = Gtk::make_managed<PlanScreen>(context, std::make_shared<BotLink>());
      screen->ShowSample(make());
      return screen;
    });
  };
  plan("bot-plan", PlanOf);
  plan("bot-plan-items", PlanItemsOf);
  plan("bot-plan-none", [] {
    urnet::SidecarPlanSnapshot none;
    none.version = 1;
    none.read = SampleRead<urnet::SidecarReadState>("content");
    none.status.emplace();
    none.status->state = urnet::SidecarWorkRun;
    none.status->kind = urnet::SidecarWorkKindNoGoal;
    none.status->bar = urnet::SidecarWorkBarStriped;
    none.status->activity = urnet::SidecarWorkActivityWorking;
    auto& counts = none.status->counts.emplace();
    counts.has_files = true;
    counts.files_read = 12;
    counts.files_written = 3;
    counts.tool_calls = 41;
    counts.approvals_given = 2;
    return none;
  });

  const auto schedule = [&add](const char* name,
                               std::function<urnet::SidecarProgramScheduleSnapshot()> make) {
    add(name, [make = std::move(make)](ScreenContext context) -> Screen* {
      context.route = ProgramScheduleRoute("limiter");
      auto* screen = Gtk::make_managed<ScheduleScreen>(context, std::make_shared<BotLink>());
      screen->ShowSample(make());
      return screen;
    });
  };
  schedule("bot-program-schedule", ScheduleOf);
  schedule("bot-program-schedule-terms", ScheduleTermsOf);

  const auto archive = [&add](const char* name, bool shares,
                              std::function<urnet::SidecarProgramArchiveSnapshot()> make) {
    add(name, [shares, make = std::move(make)](ScreenContext context) -> Screen* {
      context.route = shares ? ProgramShareRoute("limiter") : ProgramExportRoute("limiter");
      auto* screen =
          Gtk::make_managed<ArchiveScreen>(context, std::make_shared<BotLink>(), shares);
      screen->ShowSample(make());
      return screen;
    });
  };
  archive("bot-program-export", false, ExportOf);
  archive("bot-program-export-proposal", false, ProposalOf);
  archive("bot-program-share", true, ShareOf);
  archive("bot-program-share-team", true, ShareTeamOf);
  archive("bot-program-share-unsaid", true, ShareUnsaidOf);
  archive("bot-program-shared", true, SharedOf);

  const auto import = [&add](const char* name,
                             std::function<urnet::SidecarProgramImportSnapshot()> make) {
    add(name, [make = std::move(make)](ScreenContext context) -> Screen* {
      context.route = ProgramImportRoute();
      auto* screen = Gtk::make_managed<ImportScreen>(context, std::make_shared<BotLink>());
      screen->ShowSample(make());
      return screen;
    });
  };
  import("bot-program-import", ImportOf);
  import("bot-program-import-unreadable", ImportUnreadableOf);

  const auto reviewer = [&add](const char* name,
                               std::function<urnet::SidecarReviewerSnapshot()> make) {
    add(name, [make = std::move(make)](ScreenContext context) -> Screen* {
      context.route = ProgramReviewerRoute("limiter");
      auto* screen = Gtk::make_managed<ReviewerScreen>(context, std::make_shared<BotLink>());
      screen->ShowSample(make());
      return screen;
    });
  };
  reviewer("bot-program-reviewer", ReviewerOf);
  reviewer("bot-program-reviewer-terms", ReviewerTermsOf);

  const auto templates = [&add](const char* name, Route route,
                                std::function<urnet::SidecarTemplatesSnapshot()> make) {
    add(name, [route = std::move(route), make = std::move(make)](ScreenContext context) -> Screen* {
      context.route = route;
      auto* screen = Gtk::make_managed<TemplatesScreen>(context, std::make_shared<BotLink>());
      screen->ShowSample(make());
      return screen;
    });
  };
  templates("bot-templates", TemplatesRoute(), TemplatesOf);
  templates("bot-template-choices", TemplatesRoute(), TemplateFormOf);
  templates("bot-template-repository", TemplatesRoute(), TemplateRepositoryOf);
  templates("bot-template-own", TemplatesRoute(), TemplateOwnOf);
  // its sheet opens over a window that is there
  add("bot-template-own-list", [](ScreenContext context) -> Screen* {
    context.route = TemplatesRoute();
    auto* screen = Gtk::make_managed<TemplatesScreen>(context, std::make_shared<BotLink>());
    screen->ShowSample(TemplateOwnOf());
    screen->signal_map().connect([screen] {
      Glib::signal_idle().connect_once([screen] { screen->PickRepository(); });
    });
    return screen;
  });
  templates("bot-template-plan", TemplatesRoute(), TemplatePlanOf);
  templates("bot-template-blocked", TemplatesRoute(), TemplateBlockedOf);
  // its sheet opens over a window that is there
  add("bot-template-file", [](ScreenContext context) -> Screen* {
    context.route = TemplatesRoute();
    auto* screen = Gtk::make_managed<TemplatesScreen>(context, std::make_shared<BotLink>());
    screen->ShowSample(TemplatePlanOf());
    screen->signal_map().connect([screen] {
      Glib::signal_idle().connect_once([screen] { screen->ShowSample(TemplateFileOf()); });
    });
    return screen;
  });
  templates("bot-template-installed", TemplatesRoute(), TemplateReceiptOf);
  templates("bot-template-drafts", TemplateDraftsRoute("limiter"), TemplateDraftsOf);
  templates("bot-template-teach", TemplatesRoute(), TemplateTeachOf);
  templates("bot-template-teach-plan", TemplatesRoute(), TemplateTeachPlanOf);
  templates("bot-template-teach-few", TemplatesRoute(), TemplateTeachFewOf);

  const auto results = [&add](const char* name, bool reports,
                              std::function<urnet::SidecarTemplateResultsSnapshot()> make) {
    add(name, [reports, make = std::move(make)](ScreenContext context) -> Screen* {
      context.route = reports ? TemplateReportRoute("limiter") : TemplateChecksRoute("limiter");
      auto* screen =
          Gtk::make_managed<TemplateResultsScreen>(context, std::make_shared<BotLink>(), reports);
      screen->ShowSample(make());
      return screen;
    });
  };
  results("bot-template-checks", false, TemplateChecksOf);
  results("bot-template-report", true, TemplateReportOf);
  results("bot-template-report-skill", true, TemplateSkillReportOf);
  results("bot-template-report-taught", true, TemplateTaughtOf);
  results("bot-template-report-not-needed", true, TemplateNotNeededOf);

  const auto skills = [&add](const char* name, std::function<void(SkillsScreen& screen)> show) {
    add(name, [show = std::move(show)](ScreenContext context) -> Screen* {
      context.route = SkillsRoute();
      auto* screen = Gtk::make_managed<SkillsScreen>(context, std::make_shared<BotLink>());
      show(*screen);
      return screen;
    });
  };
  skills("bot-skills", [](SkillsScreen& screen) { screen.ShowSample(SkillsOf()); });
  skills("bot-skills-library",
         [](SkillsScreen& screen) { screen.ShowSample(SkillsSearchOf("content")); });
  skills("bot-skills-library-none",
         [](SkillsScreen& screen) { screen.ShowSample(SkillsSearchOf("empty")); });
  skills("bot-skills-library-loading",
         [](SkillsScreen& screen) { screen.ShowSample(SkillsSearchOf("loading")); });
  skills("bot-skills-library-failed",
         [](SkillsScreen& screen) { screen.ShowSample(SkillsSearchOf("failed")); });
  skills("bot-skills-library-elsewhere",
         [](SkillsScreen& screen) { screen.ShowSample(SkillsSearchOf("unavailable")); });
  skills("bot-skill", [](SkillsScreen& screen) { screen.ShowSample(SkillsOf(), SkillOf()); });
  skills("bot-skill-review",
         [](SkillsScreen& screen) { screen.ShowSample(SkillsOf(), SkillReviewOf()); });
  skills("bot-skill-link", [](SkillsScreen& screen) {
    urnet::SidecarSkillGetSnapshot empty = SkillOf();
    empty.skill.reset();
    empty.can_link = true;
    empty.review->can_review = false;
    screen.ShowSample(SkillsOf(), empty);
  });
  skills("bot-skill-import",
         [](SkillsScreen& screen) { screen.ShowSample(SkillsOf(), {}, SkillImportOf()); });
  skills("bot-skill-withdrawn",
         [](SkillsScreen& screen) { screen.ShowSample(SkillsOf(), {}, SkillWithdrawnOf()); });
  skills("bot-skill-update",
         [](SkillsScreen& screen) { screen.ShowSample(SkillsOf(), {}, SkillUpdateOf()); });
  skills("bot-skill-pull", [](SkillsScreen& screen) {
    screen.ShowSample(SkillsOf(), {}, SkillActOf(urnet::SidecarSkillActPull));
  });
  skills("bot-skill-limit", [](SkillsScreen& screen) {
    screen.ShowSample(SkillsOf(), {}, SkillActOf(urnet::SidecarSkillActRaise));
  });
  skills("bot-skill-remove", [](SkillsScreen& screen) {
    screen.ShowSample(SkillsOf(), {}, SkillActOf(urnet::SidecarSkillActRemove));
  });
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
