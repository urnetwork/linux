// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/AgentAccessWords.hpp"

#include "I18n.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/account/RepoAccessWords.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

std::string OneLineOf(const std::string& text) {
  constexpr size_t kMostLetters = 120;
  Glib::ustring line = Outside(text);
  for (const char* space : {"\r", "\n", "\t"}) {
    for (size_t at; (at = line.find(space)) != Glib::ustring::npos;) line.replace(at, 1, " ");
  }
  if (line.size() > kMostLetters) line = line.substr(0, kMostLetters - 1) + "…";
  return line;
}

std::string AgentLevelText(const std::string& levelId) {
  if (levelId == urnet::SidecarAgentLevelLook)
    return T_("agent_access_look", "See whether it's working");
  if (levelId == urnet::SidecarAgentLevelPrompt)
    return T_("agent_access_prompt", "Give it tasks and stop it");
  return {};
}

std::string AgentWhere(const std::string& harness, const std::string& device) {
  if (harness.empty() || device.empty()) return OneLineOf(harness + device);
  return Format(T_("agent_access_on_device", "{0} on {1}"), InSentence(OneLineOf(harness)),
                InSentence(OneLineOf(device)));
}

std::string AgentPerson(const std::string& person, const std::string& device) {
  const std::string name = OneLineOf(person.empty() ? device : person);
  return name.empty() ? std::string(T_("agent_access_teammate", "your teammate"))
                      : std::string(InSentence(name));
}

std::string AgentUntil(int64_t untilMillis) {
  return untilMillis <= 0
             ? std::string()
             : Format(T_("bot_thr_until", "Until {}"), InSentence(DayAndTime(untilMillis)));
}

std::string AgentUpTo(const std::string& limit) {
  return limit.empty()
             ? std::string()
             : Format(T_("agent_access_up_to", "Up to {}"), InSentence(Outside(limit)));
}

std::string AgentCant(const std::string& person, const std::string& device) {
  return Format(T_("agent_access_cant",
                   "For you it can't run shell commands, open web pages, read mail or "
                   "calendars, use other sessions, or change what others in the team can "
                   "read. {} reads its answer first and decides whether you get it."),
                AgentPerson(person, device));
}

std::string AgentCantYours() {
  return T_("agent_access_cant_yours",
            "For them it can't run shell commands, open web pages, read your mail or "
            "calendar, use your other sessions, or change what others in the team can read. "
            "It can read and change the files it works with, also ones that you or your "
            "sessions run later. You read its answer first and decide whether they get it.");
}

std::string AgentBound(const urnet::SidecarTeamAgentWay& way) {
  if (way.bound_id == urnet::SidecarAgentBoundSpend)
    return T_("agent_access_bound_spend",
              "Limited in dollars, counted on this device: once the limit you approve is "
              "reached, nothing more is done.");
  if (way.bound_id == urnet::SidecarAgentBoundProgram)
    return Format(T_("agent_access_bound_program",
                     "Limited in dollars, as {0} counts them, and to {1} tasks of up to {2} "
                     "minutes. What it costs you there can differ."),
                  InSentence(OneLineOf(way.harness_name)), CountText(way.task_count),
                  CountText(way.task_minutes));
  if (way.bound_id == urnet::SidecarAgentBoundTime)
    return Format(T_("agent_access_bound_time",
                     "Limited to {0} tasks of up to {1} minutes. What they cost is not "
                     "measured."),
                  CountText(way.task_count), CountText(way.task_minutes));
  return {};
}

std::string AgentTasksYours(const urnet::SidecarTeamAgentWay& way) {
  if (way.bound_id != urnet::SidecarAgentBoundProgram &&
      way.bound_id != urnet::SidecarAgentBoundTime)
    return {};
  return Format(T_("agent_access_tasks_yours", "Up to {0} tasks of up to {1} minutes"),
                CountText(way.task_count), CountText(way.task_minutes));
}

std::string AgentProgramTerms(const std::string& harness) {
  return Format(T_("agent_access_way_program_terms",
                   "You agree that {} works for teammates with your sign-in there. The terms "
                   "of a personal plan may not allow work for other people: check them first."),
                InSentence(OneLineOf(harness)));
}

std::string AgentOnlyOn(const std::string& device) {
  return device.empty() ? std::string(T_("bot_run_request_elsewhere",
                                         "This can be answered on another device"))
                        : Format(T_("repo_access_error_elsewhere", "This can only be done on {}."),
                                 InSentence(OneLineOf(device)));
}

std::string AgentAccessError(const std::string& errorId, const std::string& answeredOn) {
  if (errorId == urnet::SidecarTeamAgentErrorRules)
    return T_("agent_access_rules_closed",
              "Your team's rules don't allow asking for sessions yet. An administrator has "
              "to allow it first.");
  if (errorId == urnet::SidecarTeamAgentErrorBusy)
    return T_("agent_access_error_busy", "It can't take another task now. Try again later.");
  if (errorId == urnet::SidecarTeamAgentErrorLevel)
    return T_("agent_access_error_level",
              "You can only see whether it's working. To give it tasks, ask for more access.");
  // the repositories' own sentence names a repository
  if (errorId == urnet::SidecarTeamProjectErrorClosed)
    return RepoAccessError(urnet::SidecarTeamProjectErrorGone, {});
  return RepoAccessError(errorId, answeredOn);
}

std::string AgentAccessNotice(const urnet::SidecarTeamAgentNotice& notice) {
  if (!notice.error_id.empty()) return AgentAccessError(notice.error_id, notice.answered_on_name);
  const std::string& act = notice.act_id;
  const std::string person = AgentPerson(notice.person_name, {});
  if (act == urnet::SidecarTeamAgentActAsk)
    return T_("repo_access_asked", "Your request was sent.");
  if (act == urnet::SidecarTeamAgentActTakeBack)
    return T_("repo_access_taken_back", "You took back your request.");
  if (act == urnet::SidecarTeamAgentActShow)
    return T_("agent_access_shown", "Your team sees this session now");
  if (act == urnet::SidecarTeamAgentActHide)
    return T_("agent_access_hidden", "Your team doesn't see this session any more");
  if (act == urnet::SidecarTeamAgentActEnd)
    return Format(T_("agent_access_end_done", "{} can't use this session any more"), person);
  if (act == urnet::SidecarTeamAgentActGiveUp)
    return T_("agent_access_given_up", "You gave up your access");
  if (act == urnet::SidecarTeamAgentActAnswerSend)
    return Format(T_("agent_access_answer_sent_done", "Answer sent to {}"), person);
  if (act == urnet::SidecarTeamAgentActAnswerKeep)
    return T_("agent_access_answer_kept", "The answer wasn't sent");
  return {};
}

}  // namespace urnw::sidecar::account
