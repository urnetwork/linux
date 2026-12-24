// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamAccessWords.hpp"

#include "I18n.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {
namespace {

void AddLine(std::string& lines, const std::string& line) {
  if (!line.empty()) lines += (lines.empty() ? "" : "\n") + line;
}

}  // namespace

bool IsPolicyGroup(const urnet::SidecarTeamAccessRoleRow& role) {
  return role.kind_id == urnet::SidecarTeamAccessGroup;
}

bool IsPolicyTag(const urnet::SidecarTeamAccessRoleRow& role) {
  return role.kind_id == urnet::SidecarTeamAccessTag;
}

bool IsKnownRole(const urnet::SidecarTeamAccessRoleRow& role) {
  return role.kind_id == urnet::SidecarTeamAccessBuiltIn || IsPolicyGroup(role) ||
         IsPolicyTag(role);
}

std::string RoleTitle(const urnet::SidecarTeamAccessRoleRow& role) {
  return role.kind_id == urnet::SidecarTeamAccessBuiltIn ? TeamRole(role.role_id)
                                                         : Outside(role.name);
}

std::string RoleFacts(const urnet::SidecarTeamAccessRoleRow& role) {
  const int64_t held = IsPolicyTag(role) ? role.device_count : role.person_count;
  return JoinFacts(
      {IsPolicyTag(role) ? T_("team_role_tag", "Tag") : "",
       Format(IsPolicyTag(role) ? TN_("team_roles_devices", "{} device", "{} devices", held)
                                : TN_("burner_group_people", "{} person", "{} people", held),
              CountText(held)),
       Format(TN_("team_roles_rule_count", "{} rule", "{} rules", role.rule_count),
              CountText(role.rule_count)),
       role.directory ? T_("team_role_directory", "Kept by the identity provider") : ""});
}

std::string ManagesWords(const std::string& id) {
  if (id == urnet::SidecarTeamManagesPeople) return T_("team_people", "People");
  if (id == urnet::SidecarTeamManagesDevices) return T_("devices", "Devices");
  if (id == urnet::SidecarTeamManagesAccessRules) return T_("team_scope_policy", "Access rules");
  if (id == urnet::SidecarTeamManagesAuthKeys) return T_("team_auth_keys", "Auth keys");
  if (id == urnet::SidecarTeamManagesSignIn)
    return T_("team_identity_provider", "Identity provider");
  if (id == urnet::SidecarTeamManagesDomains) return T_("team_custom_domain", "Custom domain");
  if (id == urnet::SidecarTeamManagesBilling) return T_("team_billing", "Billing");
  if (id == urnet::SidecarTeamManagesAuditLog) return T_("team_audit_log", "Audit log");
  if (id == urnet::SidecarTeamManagesAuditSending) return T_("team_webhooks", "Webhooks");
  if (id == urnet::SidecarTeamManagesDeletion) return T_("team_delete_action", "Delete Team");
  return {};
}

std::string RuleTitle(const urnet::SidecarTeamAccessRuleRow& rule) {
  return JoinFacts({Format(T_("team_role_rule_number", "Rule {}"), CountText(rule.number)),
                    Outside(rule.name)});
}

std::string RuleLines(const urnet::SidecarTeamAccessRuleRow& rule) {
  std::string lines = JoinFacts(PolicyNames(rule.to));
  std::vector<std::string> allowed = PolicyNames(rule.allow);
  if (const std::vector<std::string> ports = PolicyNames(rule.ports); !ports.empty()) {
    allowed.push_back(T_("approval_field_ports", "Ports"));
    allowed.insert(allowed.end(), ports.begin(), ports.end());
  }
  AddLine(lines, JoinFacts(allowed));
  if (rule.kind_id == urnet::SidecarTeamAccessRuleRequest)
    AddLine(lines, T_("team_role_rule_request", "Only after someone approves a request"));
  if (rule.expired) {
    AddLine(lines, T_("claim_expired", "Expired"));
  } else if (0 < rule.expires_millis) {
    AddLine(lines, JoinFacts({T_("expires", "Expires"), DayAndTime(rule.expires_millis)}));
  }
  AddLine(lines, Outside(rule.note));
  return lines;
}

std::vector<std::string> PolicyNames(const std::optional<urnet::StringList>& names) {
  std::vector<std::string> shown;
  for (const std::string& name : ValuesOf(names)) shown.push_back(Outside(name));
  return shown;
}

ReadWords TeamAccessReadWords(const std::string& errorId) {
  ReadWords words = TeamReadWords(errorId);
  std::string why;
  if (errorId == urnet::SidecarTeamAccessNotHeld)
    why = T_("team_roles_not_held", "This device hasn’t checked the team’s policy yet.");
  if (errorId == urnet::SidecarTeamAccessUpgrade)
    why = T_("team_roles_upgrade",
             "The team’s policy has rules that this version of the app can’t read. Update the "
             "app.");
  if (errorId == urnet::SidecarTeamAccessForked)
    why = T_("team_roles_forked",
             "The team’s log contradicts itself, so nothing from it is shown.");
  if (!why.empty()) words.failed = words.unavailable = why;
  return words;
}

}  // namespace urnw::sidecar::account
