// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamWords.hpp"

#include "DisplayText.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitRules.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

constexpr size_t kShortIdLength = 8;  // as Sessions has it

}  // namespace

std::string Outside(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string TeamRole(const std::string& id) {
  if (id == urnet::SidecarTeamRoleOwner) return T_("team_people_role_owner", "Owner");
  if (id == urnet::SidecarTeamRoleAdmin) return T_("team_people_role_admin", "Admin");
  if (id == urnet::SidecarTeamRoleNetworkAdmin)
    return T_("team_people_role_network_admin", "Network admin");
  if (id == urnet::SidecarTeamRoleItAdmin) return T_("team_people_role_it_admin", "IT admin");
  if (id == urnet::SidecarTeamRoleBillingAdmin)
    return T_("team_people_role_billing_admin", "Billing admin");
  if (id == urnet::SidecarTeamRoleAuditor) return T_("team_people_role_auditor", "Auditor");
  if (id == urnet::SidecarTeamRoleMember) return T_("team_people_role_member", "Member");
  return T_("team_people_role_unavailable", "Role unavailable");
}

std::string TeamTier(const std::string& id) {
  if (id == "free") return T_("free", "Free");
  if (id == "pro") return T_("supporter", "Pro");
  if (id == "team") return T_("account_team", "Team");
  return {};
}

std::string PersonName(const std::string& email) {
  return email.empty() ? T_("team_person_no_email", "No email address") : Outside(email);
}

std::string ShortId(const std::string& id) {
  if (id.empty()) return {};
  return Format(T_("sessions_id", "ID {}"), InSentence(id.substr(0, kShortIdLength)));
}

std::string PersonId(const std::string& email, const std::string& id) {
  return email.empty() ? ShortId(id) : std::string();
}

std::string AdminsOneLeft(const std::string& standingId) {
  if (standingId != urnet::SidecarTeamAdminsOneLeft) return {};
  return T_("team_admins_one_left",
            "If another admin goes before this is signed, the Team can’t change its admins any "
            "more.");
}

std::string AdminsShort(const std::string& standingId) {
  if (standingId != urnet::SidecarTeamAdminsShort) return {};
  return T_("team_admins_short",
            "Too few admins are left to sign. The Team, its data and its members go on. Its "
            "admins, their number of signatures and the removals that wait can’t be changed any "
            "more. For that you need a new Team.");
}

std::string NewerVersion() {
  return T_("sidecar_update_required", "This network needs a newer version of URnetwork");
}

std::string TeamReason(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarTeamNotRole)
    return T_("team_reason_role", "Your role doesn’t include this.");
  if (id == urnet::SidecarTeamNotUnsigned)
    return T_("team_reason_unsigned", "Needs a device that can approve changes.");
  if (id == urnet::SidecarTeamNotOffline) return T_("bot_agent_status_offline", "Offline");
  if (id == urnet::SidecarTeamRoleNotAdmitted)
    return T_("team_role_not_let_in",
              "Nobody has let them into the team yet, so their role can’t be changed.");
  if (id == urnet::SidecarViewNotBuilt) return T_("coming_soon", "Coming soon");
  if (id == urnet::SidecarViewUpdateRequired) return NewerVersion();
  return T_("sidecar_state_unavailable", "Not available right now");
}

std::string InvitationRefusal(const std::string& errorId) {
  if (errorId == urnet::SidecarTeamErrorInviteInvalid)
    return T_("team_invitation_invalid",
              "This invitation doesn’t exist any more, or the link isn’t whole. Ask for a new "
              "one.");
  if (errorId == urnet::SidecarTeamErrorInviteExpired)
    return T_("team_invitation_expired", "This invitation has ended. Ask for a new one.");
  if (errorId == urnet::SidecarTeamErrorInviteOtherEmail)
    return T_("team_invitation_other_email",
              "This invitation is for another email address. Sign in with the one it was sent "
              "to.");
  if (errorId == urnet::SidecarTeamErrorInviteInviterSignIn)
    return T_("team_invitation_inviter_sign_in",
              "The person who invited you has to sign in again first.");
  if (errorId == urnet::SidecarTeamErrorInviteAlreadyMember)
    return T_("team_invitation_already_member", "You’re in this team already.");
  if (errorId == urnet::SidecarTeamErrorInviteKeysUsed)
    return T_("team_invitation_keys_used",
              "This invitation was used on too many devices. Ask for a new one.");
  return {};
}

std::string RefusalText(const std::string& errorId, const std::string& message) {
  if (errorId.empty()) return {};
  if (const std::string invitation = InvitationRefusal(errorId); !invitation.empty())
    return invitation;
  if (errorId == urnet::SidecarViewUpdateRequired) return NewerVersion();
  if (!message.empty()) return Outside(message);
  if (errorId == urnet::SidecarTeamErrorUnknown)
    return T_("product_updates_email_outcome_unknown",
              "We couldn't confirm the change. This shows what's saved.");
  if (errorId == urnet::SidecarTeamErrorChanged)
    return T_("team_error_changed", "Something changed, so nothing was done. Check it again.");
  if (errorId == urnet::SidecarTeamErrorSignedOut)
    return T_("sidecar_state_not_signed_in", "Sign in to use this");
  return T_("storage_act_refused", "That change didn’t go through.");
}

ReadWords TeamReadWords(const std::string& errorId, const std::string& empty) {
  ReadWords words{empty, T_("team_failed", "The team couldn’t be read.")};
  words.notAllowed = T_("team_reason_role", "Your role doesn’t include this.");
  if (errorId == urnet::SidecarTeamErrorSignedOut)
    words.unavailable = T_("sidecar_state_not_signed_in", "Sign in to use this");
  if (errorId == urnet::SidecarViewNotBuilt) words.unavailable = T_("coming_soon", "Coming soon");
  if (errorId == urnet::SidecarViewUpdateRequired) words.unavailable = NewerVersion();
  return words;
}

std::string DayAndTime(int64_t atMillis) {
  return atMillis <= 0 ? std::string() : InOwnDigits(LocalDateTime(atMillis / 1000));
}

std::string LetsPersonIn(const std::string& email, const std::string& roleId) {
  return Format(T_("team_waiting_invited_note",
                   "Approving this device also lets {0} into the Team as {1}."),
                InSentence(PersonName(email)), InSentence(TeamRole(roleId)));
}

std::string NumberLines(const std::vector<std::string>& groups) {
  constexpr size_t kPerLine = 4;
  std::string lines;
  for (size_t i = 0; i < groups.size(); ++i) {
    if (i) lines += i % kPerLine ? " " : "\n";
    lines += groups[i];
  }
  return lines;
}

}  // namespace urnw::sidecar::account
