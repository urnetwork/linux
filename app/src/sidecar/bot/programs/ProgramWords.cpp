// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ProgramWords.hpp"

#include <algorithm>
#include <clocale>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/WorkLine.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }
std::string Within(const std::string& text) { return InSentence(Shown(text)); }

std::optional<std::string> After(const std::string& argument, const std::string& mark) {
  if (argument.compare(0, mark.size(), mark) != 0) return std::nullopt;
  return argument.substr(mark.size());
}

std::string JoinLines(const std::vector<std::string>& lines) {
  std::string joined;
  for (const std::string& line : lines) {
    if (line.empty()) continue;
    if (!joined.empty()) joined += "\n";
    joined += line;
  }
  return joined;
}

std::string Counted(const std::string& name, int64_t count) {
  return Format(T_("bot_sessions_group_count", "{0} ({1})"), name, CountText(count));
}

std::string ProgramGroupWords(const std::string& id) {
  if (id == urnet::SidecarProgramSectionRunning) return T_("programs_section_running", "Running");
  if (id == urnet::SidecarProgramSectionScheduled)
    return T_("programs_section_scheduled", "Scheduled");
  if (id == urnet::SidecarProgramSectionFavorites)
    return T_("programs_section_favorites", "Favorites");
  if (id == urnet::SidecarProgramSectionRecent) return T_("programs_section_recent", "Recent");
  if (id == urnet::SidecarProgramSectionOther)
    return T_("programs_section_other", "Other programs");
  if (id == urnet::SidecarProgramNeedsYou) return T_("programs_group_needs_you", "Needs you");
  if (id == urnet::SidecarProgramActive) return T_("program_status_working", "Working");
  if (id == urnet::SidecarProgramIdle) return T_("program_status_idle", "Idle");
  if (id == urnet::SidecarProgramOffline) return T_("program_status_offline", "Offline");
  if (id == urnet::SidecarProgramNotRunning)
    return T_("programs_group_not_running", "Not running");
  return T_("program_status_unavailable", "Program status unavailable");
}

std::string ProgramFromWords(const std::string& kind, const std::string& source) {
  std::string from;
  if (kind == urnet::SidecarProgramKindPrompt) from = T_("programs_prompt", "From a session");
  if (kind == urnet::SidecarProgramKindImport) from = T_("programs_imported", "Imported");
  if (kind == urnet::SidecarProgramKindDerived)
    from = T_("programs_derived", "From another program");
  return JoinFacts({from, Shown(source)});
}

std::string ProgramPlaceWords(const urnet::SidecarProgramPlace& place) {
  if (!place.name.empty()) return Shown(place.name);
  if (place.kind == urnet::SidecarProgramPlaceThisDevice)
    return T_("manage_devices_this_device", "This device");
  if (place.kind == urnet::SidecarProgramPlaceEnclave)
    return T_("programs_place_enclave", "Enclave");
  return T_("programs_place_device", "Another device");
}

std::string ProgramNextWords(bool paused, int64_t nextRunAtMillis) {
  if (paused) return T_("programs_row_schedule_paused", "Schedule paused");
  if (nextRunAtMillis == 0) return {};
  return Format(T_("programs_row_next_run", "Next run {}"), ClockText(nextRunAtMillis));
}

std::string ScheduleOutcomeWords(const urnet::SidecarProgramTimes& times) {
  if (times.paused) {
    const std::string& why = times.paused_for;
    if (why == urnet::SidecarSchedulePausedApproval)
      return T_("programs_schedule_paused_approval",
                "Paused: your approval no longer covers this program, for example because the "
                "program has changed. Open the schedule and confirm it again.");
    if (why == urnet::SidecarSchedulePausedModel)
      return T_("programs_schedule_paused_model",
                "Paused: this program’s AI model can’t be used. Check your access, your key or "
                "your plan, or choose another model. Then open the schedule and confirm it "
                "again.");
    if (why == urnet::SidecarSchedulePausedBudget)
      return T_("programs_schedule_paused_budget",
                "Paused: this schedule’s budget is used up. Open the schedule, raise the budget "
                "and confirm it again.");
    if (why == urnet::SidecarSchedulePausedBalance)
      return T_("programs_schedule_paused_balance",
                "Paused: there is no compute balance left. Add to it, then open the schedule and "
                "confirm it again.");
    if (why == urnet::SidecarSchedulePausedProgram)
      return T_("programs_schedule_paused_program",
                "Paused: this program can’t start as it is. Check its tools and what it asks for, "
                "then open the schedule and confirm it again.");
    return {};
  }
  if (!times.failed.empty()) {
    const std::string& why = times.failed;
    return Format(
        why == urnet::SidecarScheduleFailedProvider
            ? T_("programs_schedule_failed_provider",
                 "The run due {} failed: the AI model couldn’t be reached.")
        : why == urnet::SidecarScheduleFailedPlanLimit
            ? T_("programs_schedule_failed_plan_limit",
                 "The run due {} failed: your AI plan had reached its limit.")
        : why == urnet::SidecarScheduleFailedSpendLimit
            ? T_("programs_schedule_failed_spend_limit",
                 "The run due {} failed: it would have gone over your spending limit.")
        : why == urnet::SidecarScheduleFailedUnanswered
            ? T_("programs_schedule_failed_unanswered",
                 "The run due {} was stopped: it waited too long for your answer.")
            : T_("programs_schedule_failed_unfinished",
                 "The run due {} ended before it was done."),
        ClockText(times.failed_at_millis));
  }
  if (times.interrupted)
    return T_("programs_schedule_interrupted", "The last run stopped when the app closed.");
  const std::string due = ClockText(times.skipped_at_millis);
  if (times.skipped == urnet::SidecarScheduleSkippedLate)
    return Format(T_("programs_schedule_skipped_late",
                     "The run due {} was skipped: its device was off or offline, or URnetwork "
                     "wasn’t open on it."),
                  due);
  if (times.skipped == urnet::SidecarScheduleSkippedBusy)
    return Format(T_("programs_schedule_skipped_busy",
                     "The run due {} was skipped, because an earlier run was still going."),
                  due);
  if (times.skipped == urnet::SidecarScheduleSkippedLimit)
    return Format(T_("programs_schedule_skipped_limit",
                     "The run due {} was skipped, because this program had reached its limit of "
                     "scheduled runs for the day."),
                  due);
  return {};
}

bool ShowsWork(const urnet::SidecarWorkStatus& status) {
  return status.state == urnet::SidecarWorkRun && status.kind != urnet::SidecarWorkKindNoGoal;
}

std::string RemovedDevice(const std::string& name) {
  return name.empty() ? std::string(T_("programs_removed_device", "A device that was removed"))
                      : InSentence(name);
}

std::string ProgramRowWords(const urnet::SidecarProgramRow& row) {
  // it is off, which says more than what it did
  if (row.not_checked) {
    return JoinFacts(
        {row.failed.empty() ? "" : T_("connected_apps_unconfirmed", "Couldn’t confirm the change"),
         T_("programs_not_checked", "Off until you keep a text")});
  }
  const urnet::SidecarWorkStatus status = row.status.value_or(urnet::SidecarWorkStatus{});
  const bool running = row.agents_running > 0;
  std::vector<std::string> places;
  for (const auto& place : ValuesOf(row.places)) {
    const std::string words = ProgramPlaceWords(place);
    if (std::find(places.begin(), places.end(), words) == places.end()) places.push_back(words);
  }
  return JoinFacts(
      {row.failed.empty() ? "" : T_("connected_apps_unconfirmed", "Couldn’t confirm the change"),
       row.favorite && row.group != urnet::SidecarProgramSectionFavorites
           ? T_("programs_favorite", "Favorite")
           : "",
       // where any other came from is on its own page
       row.kind == urnet::SidecarProgramKindImport ? ProgramFromWords(row.kind, row.source)
                                                   : std::string(),
       // no agents and no spend say nothing of a program that isn't running
       running ? Format(TN_("programs_row_agents", "{0} of {1} agent running",
                            "{0} of {1} agents running",
                            static_cast<unsigned long>(row.agents_total)),
                        CountText(row.agents_running), CountText(row.agents_total))
               : std::string(),
       running ? NamesText(places) : std::string(),
       row.has_spend_today && (running || row.spend_today_nano_usd > 0)
           ? Format(T_("programs_row_spend_today", "{} today"),
                    MoneyText(row.spend_today_nano_usd, Money::Balance))
           : std::string(),
       ProgramNextWords(row.schedule_paused, row.next_run_at_millis),
       row.problem_count == 0
           ? std::string()
           : Counted(T_("programs_open_problems", "Open problems"), row.problem_count),
       ShowsWork(status) ? std::string() : WorkProgressWords(status),
       status.state == urnet::SidecarWorkRun && !ShowsWork(status) ? WorkActivityWords(status)
                                                                   : std::string()});
}

std::string WaitedWords(const urnet::SidecarWorkWait& wait) {
  const int64_t now = g_get_real_time() / 1000;
  const std::string time = WaitText(std::max<int64_t>(now - wait.started_at_millis, 60'000));
  const std::string& cause = wait.cause;
  if (cause == "person") return Format(T_("bot_waited_person", "Waited {} for you"), time);
  if (cause == "approval")
    return Format(T_("bot_waited_approval", "Waited {} for an approval"), time);
  if (cause == "job") return Format(T_("bot_waited_job", "Waited {} for a command"), time);
  if (cause == "agent") return Format(T_("bot_waited_agent", "Waited {} for another agent"), time);
  if (cause == "provider")
    return Format(T_("bot_waited_provider", "Waited {} for a model or service"), time);
  if (cause == "store") return Format(T_("bot_waited_store", "Waited {} for storage"), time);
  if (cause == "session")
    return Format(T_("bot_waited_session", "Waited {} for another session"), time);
  if (cause == "device") return Format(T_("bot_waited_device", "Waited {} for a device"), time);
  if (cause == "key") return Format(T_("bot_waited_key", "Waited {} for other work"), time);
  if (cause == "host") return Format(T_("bot_waited_host", "Waited {} for a busy computer"), time);
  return Format(T_("bot_waited_other", "Waited {}"), time);
}

std::string EdgeWords(const std::vector<urnet::SidecarProgramEdge>& edges,
                      const std::string& from) {
  std::vector<std::string> facts;
  for (const auto& edge : edges) {
    if (edge.from != from) continue;
    facts.push_back(edge.launches
                        ? Format(T_("programs_node_launches", "launches {}"), Within(edge.to))
                        : Format(T_("programs_node_messages", "messages {}"), Within(edge.to)));
  }
  return JoinFacts(facts);
}

std::string NodeWords(const urnet::SidecarProgramNode& node) {
  return JoinFacts({Shown(node.role), Shown(node.model),
                    node.place ? ProgramPlaceWords(*node.place) : std::string()});
}

std::string ReviewerWords(const urnet::SidecarProgramReviewAgent& reviewer) {
  if (reviewer.reviewer == urnet::SidecarReviewerNone) return T_("off", "Off");
  if (reviewer.reviewer == urnet::SidecarReviewerAuto) {
    return JoinFacts({T_("dev_ip_family_auto", "Automatic"), Shown(reviewer.reviewer_model)});
  }
  return Shown(reviewer.reviewer_model);
}

std::string ReviewerPriceWords(const urnet::SidecarProgramReviewAgent& reviewer) {
  return JoinFacts({reviewer.hold_nano_usd == 0
                        ? std::string()
                        : Format(T_("programs_review_hold", "Two checks reserve {}"),
                                 MoneyText(reviewer.hold_nano_usd, Money::Exact)),
                    reviewer.same_family
                        ? T_("programs_review_same_family",
                             "Same family as the worker: no other is allowed here")
                        : ""});
}

std::string MeasuredText(int64_t millis) {
  if (millis >= 60'000) return WaitText(millis);
  const int64_t tenths = (std::max<int64_t>(0, millis) + 50) / 100;
  std::string number = std::to_string(tenths / 10);
  if (tenths % 10 != 0) {
    const lconv* locale = std::localeconv();
    number += locale && *locale->decimal_point ? locale->decimal_point : ".";
    number += std::to_string(tenths % 10);
  }
  return Format(T_("bot_run_duration", "{} s"), InOwnDigits(number));
}

std::string LinkForWords(LinkFor audience) {
  if (audience == LinkFor::Team) return T_("your_network", "Your network");
  if (audience == LinkFor::AnyAccount)
    return T_("bridge_visitor_accounts", "Anyone with a URnetwork account");
  return {};
}

std::string ShareWarningWords(const std::string& warning) {
  if (warning.empty()) return {};
  if (warning == urnet::SidecarShareNoneAlwaysOn)
    return T_("programs_share_not_always",
              "The link answers only while one of these devices is online.");
  if (warning == urnet::SidecarShareNone)
    return T_("programs_share_none", "No device can serve the link now, so it doesn’t answer yet.");
  return T_("programs_share_unproved",
            "The name of the device that serves the link isn’t proved yet.");
}

std::string TemplateCheckWords(const std::string& state) {
  if (state == urnet::SidecarTemplateCheckPaused) return T_("burner_paused", "Paused");
  if (state == urnet::SidecarTemplateCheckFindings) return T_("templates_findings", "Findings");
  if (state == urnet::SidecarTemplateCheckPassing) return T_("templates_passing", "Passing");
  if (state == urnet::SidecarTemplateCheckUnavailable)
    return T_("templates_unavailable", "Unavailable");
  return {};
}

std::string PullWords(const std::string& ci) {
  return ci == "passing" ? std::string(T_("templates_passing", "Passing")) : Shown(ci);
}

void ShowStepState(Row& row, const std::string& state) {
  const std::string word =
      state == urnet::SidecarWorkStepUnknown ? T_("plan_other", "Other") : StepWord(state);
  if (state == urnet::SidecarWorkStepDoing) {
    row.SetStatus(Dot::Working, word);
  } else if (state == urnet::SidecarWorkStepBlocked) {
    row.SetStatus(Dot::Waiting, word);
  } else if (state == urnet::SidecarWorkStepDone) {
    row.SetStatus(Dot::Good, word);
  } else if (state == urnet::SidecarWorkStepFailed) {
    row.SetStatus(Dot::Failed, word);
  } else {
    row.SetValue(word);
  }
}

std::string RunRefusedWords(const urnet::SidecarProgramRunRefusal& refusal) {
  const std::string& id = refusal.reason_id;
  const std::string agent = InSentence(Shown(refusal.agent));
  const std::string input = InSentence(Shown(refusal.input));
  const std::string model = InSentence(Shown(refusal.model));
  const std::string place = InSentence(Shown(refusal.place));
  if (id == urnet::SidecarProgramRunRefusedInput)
    return Format(T_("programs_run_refused_input",
                     "Check “{}”: the program can’t use what stands there."), input);
  if (id == urnet::SidecarProgramRunRefusedNothing)
    return T_("programs_run_refused_nothing",
              "This program doesn’t say what its agents should do, so there is nothing to run.");
  if (id == urnet::SidecarProgramRunRefusedProfile)
    return Format(T_("programs_run_refused_profile",
                     "{} runs only in an enclave, not on this device."), agent);
  if (id == urnet::SidecarProgramRunRefusedProfileHere)
    return Format(T_("programs_run_refused_profile_here",
                     "{} runs only on one of your own devices, not in an enclave."), agent);
  if (id == urnet::SidecarProgramRunRefusedModel)
    return Format(T_("programs_run_refused_model",
                     "Your rules or your plan don’t let {0} use {1}."), agent, model);
  if (id == urnet::SidecarProgramRunRefusedDisclosure)
    return T_("programs_run_refused_disclosure",
              "First read who can see what this run sends, and accept it.");
  if (id == urnet::SidecarProgramRunRefusedTools)
    return Format(T_("programs_run_refused_tools",
                     "{0} asks for tools that it can’t have here, or for more than {1} can "
                     "take."), agent, model);
  if (id == urnet::SidecarProgramRunRefusedImport)
    return T_("programs_run_refused_import",
              "This program is a skill that runs apart from your others. You talk to it on its "
              "own page.");
  if (id == urnet::SidecarProgramRunRefusedDue)
    return T_("programs_run_refused_due",
              "The time that it must end by has passed. Choose a later one.");
  if (id == urnet::SidecarProgramRunRefusedPlace)
    return Format(T_("programs_run_refused_place",
                     "{} can’t be reached now, so nothing was started. Choose another place, "
                     "or start that enclave."), place);
  if (id == urnet::SidecarProgramRunRefusedPlaceOfSkill)
    return Format(T_("programs_run_refused_place_of_skill",
                     "{} belongs to a skill and runs nothing else. Choose another place."), place);
  if (id == urnet::SidecarProgramRunRefusedTier)
    return Format(T_("programs_run_refused_tier",
                     "You turned off the kind of computer that {} runs on. Choose another "
                     "place."), place);
  if (id == urnet::SidecarProgramRunRefusedChanged)
    return T_("programs_run_refused_changed",
              "The program was changed meanwhile. Look at it again, then start it.");
  if (id == urnet::SidecarProgramRunRefusedUnsure)
    return T_("programs_run_refused_unsure",
              "The answer didn’t come. It may have started, so look at its runs before you "
              "start it again.");
  return T_("programs_run_refused_failed", "The run didn’t start. Try again.");
}

std::string RunWayWords(const std::string& wayId) {
  if (wayId == urnet::SidecarProgramRunWayDisclosure)
    return T_("programs_run_way_disclosure", "Read it");
  if (wayId == urnet::SidecarProgramRunWayEnclave)
    return T_("programs_run_way_enclave", "Create an enclave");
  if (wayId == urnet::SidecarProgramRunWayImport)
    return T_("programs_run_way_import", "Open its page");
  if (wayId == urnet::SidecarProgramRunWayModel)
    return T_("programs_run_way_model", "Choose another model");
  if (wayId == urnet::SidecarProgramRunWayModels)
    return T_("programs_run_way_models", "See your rules for models");
  return {};
}

std::string RepositoryProblemWords(const urnet::SidecarTemplateRepositoryProblem& problem) {
  const std::string& id = problem.id;
  const std::string name = Within(problem.name);
  if (id == urnet::SidecarTemplateRepositoryConnect)
    return T_("templates_repository_connect",
              "None of your connections reads this repository. Connect its git host, then try "
              "again.");
  if (id == urnet::SidecarTemplateRepositoryTwoConnections)
    return Format(T_("templates_repository_two_connections",
                     "{0} and {1} both read this repository. Turn one of them off for service "
                     "calls first."),
                  name, Within(problem.other));
  if (id == urnet::SidecarTemplateRepositoryModels)
    return Format(T_("templates_repository_models",
                     "{} lets only some models read what it answers, so a template can’t work on "
                     "its repositories."),
                  name);
  if (id == urnet::SidecarTemplateRepositoryWrite)
    return Format(T_("templates_repository_write",
                     "{} can’t write to this repository. Allow it to write first."),
                  name);
  if (id == urnet::SidecarTemplateRepositoryRead)
    return Format(T_("templates_repository_read", "{} can’t read this repository’s files."), name);
  if (id == urnet::SidecarTemplateRepositoryHost)
    return T_("templates_repository_host",
              "A template opens draft pull requests, and this repository’s host can’t take one "
              "from here.");
  if (id == urnet::SidecarTemplateRepositoryRenamed)
    return Format(
        T_("templates_repository_renamed", "Its host calls this repository {} now."), name);
  if (id == urnet::SidecarTemplateRepositoryEnclave)
    return Format(T_("templates_repository_enclave",
                     "{} can’t write to this repository. Give it access as a writer first."),
                  name);
  if (id == urnet::SidecarTemplateRepositoryEmpty)
    return T_("templates_repository_empty",
              "This repository has no files on its main branch. Add some first.");
  if (id == urnet::SidecarTemplateRepositoryLarge)
    return T_("templates_repository_large",
              "This repository is larger than a template can read.");
  if (id == urnet::SidecarTemplateRepositoryName)
    return T_("templates_repository_name",
              "Pick a repository of yours, or type the owner and name of one on your git host, as "
              "in acme/api.");
  if (id == urnet::SidecarTemplateRepositoryBrowser)
    return T_("templates_repository_browser",
              "A repository on a git host needs the app or ur. Here you can pick one in your "
              "storage.");
  return {};
}

std::string RepositoryWayWords(const std::string& wayId) {
  if (wayId == urnet::SidecarTemplateRepositoryWayConnections)
    return T_("templates_repository_connections", "Open Connections");
  if (wayId == urnet::SidecarTemplateRepositoryWayAccess)
    return T_("templates_repository_access", "Change who can write");
  return {};
}

}  // namespace urnw::sidecar::bot
