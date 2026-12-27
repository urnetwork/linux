// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/RepoAccessWords.hpp"

#include "I18n.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/goapps/GoAppWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

std::string RepoAccessText(const std::string& accessId) {
  if (accessId == urnet::SidecarAccessReader) return T_("team_rule_way_read", "Read");
  if (accessId == urnet::SidecarAccessWriter) return T_("team_rule_way_write", "Read and write");
  if (accessId == urnet::SidecarAccessDeposit) return T_("repo_access_add_only", "Add files only");
  return {};
}

std::string RepoAccessEnd(int64_t untilMillis) {
  return untilMillis == 0
             ? std::string(T_("approvals_lasting_no_end", "Until you take it back"))
             : Format(T_("bot_thr_until", "Until {}"), InSentence(DayAndTime(untilMillis)));
}

std::string RepoAccessHours(int64_t hours) {
  if (hours == 1) return T_("filelink_hour", "1 hour");
  if (hours == 24) return T_("filelink_day", "24 hours");
  if (hours == 7 * 24) return T_("filelink_week", "7 days");
  if (hours == 30 * 24) return T_("filelink_month", "30 days");
  return bot::GoAppLengthWords(hours * 3'600'000);
}

std::string RepoAnsweredOn(const std::string& device) {
  if (device.empty()) return {};
  return Format(T_("repo_access_answered_on", "Requests for this repository are answered on {}."),
                InSentence(Outside(device)));
}

std::string RepoAccessError(const std::string& errorId, const std::string& answeredOn) {
  if (errorId.empty()) return {};
  if (errorId == urnet::SidecarViewUpdateRequired) return OlderProgramLine();
  if (errorId == urnet::SidecarTeamProjectErrorLimit)
    return T_("repo_access_error_limit",
              "You have too many open requests. Take one back, or wait for an answer.");
  if (errorId == urnet::SidecarTeamProjectErrorClosed)
    return T_("repo_access_error_closed", "This repository takes no requests any more.");
  if (errorId == urnet::SidecarTeamProjectErrorElsewhere && !answeredOn.empty())
    return Format(T_("repo_access_error_elsewhere", "This can only be done on {}."),
                  InSentence(Outside(answeredOn)));
  if (errorId == urnet::SidecarTeamProjectErrorGone ||
      errorId == urnet::SidecarTeamProjectErrorElsewhere)
    return T_("repo_access_error_gone", "This has changed in the meantime. Nothing was done.");
  if (errorId == urnet::SidecarTeamProjectErrorOff)
    return T_("repo_access_error_off", "Your team can’t use this yet.");
  if (errorId == urnet::SidecarTeamProjectErrorUnsure)
    return T_("repo_access_error_unsure",
              "It isn’t known yet whether this was done. The list shows it once it is.");
  if (errorId == urnet::SidecarTeamProjectErrorNotConfirmed)
    return T_("repo_access_error_not_confirmed",
              "Your key didn’t confirm this. Nothing was done.");
  if (errorId == urnet::SidecarTeamProjectErrorOffline)
    return T_("bot_thr_offline", "You’re offline. Nothing was done.");
  return T_("filelink_error_failed", "That didn’t work. Try again.");
}

std::string RepoAccessNotice(const urnet::SidecarTeamProjectNotice& notice) {
  if (!notice.error_id.empty()) return RepoAccessError(notice.error_id, notice.answered_on_name);
  if (notice.act_id == urnet::SidecarTeamProjectActAsk) {
    const std::string answered = RepoAnsweredOn(notice.answered_on_name);
    const std::string asked = T_("repo_access_asked", "Your request was sent.");
    return answered.empty() ? asked : asked + "\n" + answered;
  }
  if (notice.act_id == urnet::SidecarTeamProjectActTakeBack)
    return T_("repo_access_taken_back", "You took back your request.");
  if (notice.act_id == urnet::SidecarTeamProjectActShow)
    return T_("storage_repository_shown", "Shown to your team");
  if (notice.act_id == urnet::SidecarTeamProjectActHide)
    return T_("repo_access_hidden", "Your team no longer sees it. Whoever has access keeps it.");
  return Format(T_("repo_access_end_done", "{} no longer has access."),
                InSentence(PersonName(notice.person_name)));
}

}  // namespace urnw::sidecar::account
