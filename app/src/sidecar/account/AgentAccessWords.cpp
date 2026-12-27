// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/AgentAccessWords.hpp"

#include "I18n.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/RepoAccessWords.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

std::string OneLineOf(const std::string& text) {
  constexpr size_t kMostLetters = 120;
  Glib::ustring line = Outside(text);
  // each ends a line, or a paragraph
  for (const char* space : {"\r", "\n", "\t", "\v", "\f", "\u0085", "\u2028", "\u2029"}) {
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

std::string HarnessIn(const std::string& harness) {
  const std::string name = OneLineOf(harness);
  return name.empty() ? T_("agent_access_other_harness", "another program") : InSentence(name);
}

std::string AgentCopyTheirs(const std::string& person, const std::string& device,
                            const std::string& harness) {
  return Format(T_("agent_access_copy_theirs",
                   "What you ask for is worked on by URnetwork's harness, on a copy of this "
                   "session. It doesn't know what {0} did in {1} after the copy was made."),
                AgentPerson(person, device), HarnessIn(harness));
}

std::string AgentCopyAsked(const std::string& harness) {
  return Format(T_("agent_access_copy_asked",
                   "Their tasks are worked on by URnetwork's harness, on a copy of your session "
                   "in {}. Your session and your files stay as they are."),
                HarnessIn(harness));
}

std::string AgentCopyYours(const std::string& harness, const std::string& folder, bool shown) {
  std::string copy =
      Format(T_("agent_access_copy_yours",
                "What teammates ask for is worked on by URnetwork's harness, on a copy that "
                "is made when you show this session: the conversation so far, which it can "
                "quote in an answer. It doesn't use {}, and your session and your files stay "
                "as they are."),
             HarnessIn(harness));
  if (!folder.empty())
    copy += "\n" + Format(T_("agent_access_copy_folder",
                             "The files that git tracks in {} are copied too."),
                          InSentence(Outside(folder)));
  else if (!shown)
    copy += std::string("\n") +
            T_("agent_access_copy_no_folder",
               "No files are copied: this device knows no folder of the session.");
  return copy;
}

std::string AgentCantYours() {
  return T_("agent_access_cant_yours",
            "For them it can't run shell commands, open web pages, read your mail or "
            "calendar, use your other sessions, or change what others in the team can read. "
            "It can read and change the files it works with, also ones that you or your "
            "sessions run later. You read its answer first and decide whether they get it.");
}

std::string AgentOnlyOn(const std::string& device) {
  return device.empty() ? std::string(T_("bot_run_request_elsewhere",
                                         "This can be answered on another device"))
                        : Format(T_("repo_access_error_elsewhere", "This can only be done on {}."),
                                 InSentence(OneLineOf(device)));
}

std::string AgentAccessError(const std::string& errorId, const std::string& answeredOn) {
  if (errorId == urnet::SidecarViewUpdateRequired) return OlderProgramLine();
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
