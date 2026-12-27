// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamGroupParts.hpp"

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {

std::string GroupPersonReason(const std::string& id) {
  if (id == urnet::SidecarTeamGroupNoDevice)
    return T_("team_groups_reason_no_device", "None of their devices is in the team.");
  if (id == urnet::SidecarTeamGroupWaits)
    return T_("team_groups_reason_waits", "Another change waits for its signatures.");
  if (id == urnet::SidecarTeamGroupSignatures)
    return T_("team_groups_reason_signatures",
              "Without them, changes would need fewer signatures.");
  if (id == urnet::SidecarTeamGroupOwner)
    return T_("team_groups_reason_owner", "They are an Owner.");
  if (id == urnet::SidecarTeamGroupOtherRole)
    return T_("team_groups_reason_other_role",
              "Another of their groups has a role that comes first.");
  return TeamReason(id);
}

std::string GroupPersonLines(const urnet::SidecarTeamGroupPerson& person) {
  std::string lines = JoinFacts(
      {person.role ? ChoiceTitle(*person.role) : T_("team_groups_no_role", "No role"),
       Outside(person.group)});
  if (const std::string reason = GroupPersonReason(person.reason_id); !reason.empty())
    lines += "\n" + reason;
  if (0 < person.keys_until_millis)
    lines += "\n" + Format(T_("team_groups_keys_until",
                              "Loses the role once a device that has its keys is on, and at the "
                              "latest at {}."),
                           InSentence(LocalDateTime(person.keys_until_millis / 1000)));
  return lines;
}

std::vector<std::string> FollowLosses(
    const std::optional<urnet::SidecarTeamGroupPersonList>& losing, bool bySignIn) {
  std::vector<std::string> lines;
  const auto& people = ValuesOf(losing);
  if (!people.empty())
    lines.push_back(Format(TN_("team_groups_follow_losing",
                               "{} person left the group earlier. They lose the role:",
                               "{} people left the group earlier. They lose the role:",
                               static_cast<unsigned long>(people.size())),
                           CountText(static_cast<int64_t>(people.size()))));
  for (const auto& person : people)
    lines.push_back(PersonName(person.email) + "\n" + GroupPersonLines(person));
  if (bySignIn)
    lines.push_back(T_("team_groups_follow_by_sign_in",
                       "A person whose sign-in names no groups counts as in none, and loses the "
                       "role."));
  return lines;
}

std::string FollowsGroupWords(const std::string& role, const std::string& group) {
  if (group.empty()) return {};
  return Format(T_("team_role_change_follows_group",
                   "{0} follows the group {1} at your sign-in provider. A person who has left "
                   "that group loses the role again, usually within minutes. An Admin, Billing "
                   "admin or Auditor may keep it for up to a day."),
                InSentence(role), InSentence(Outside(group)));
}

}  // namespace urnw::sidecar::account
