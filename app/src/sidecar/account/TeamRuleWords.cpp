// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamRuleWords.hpp"

#include "I18n.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamRoleChange.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::account {
namespace {

std::string Joined(const std::vector<std::string>& names) {
  std::string joined;
  for (const std::string& name : names) joined += (joined.empty() ? "" : ", ") + name;
  return joined;
}

// The policy's own groups (DESIGN §8.4), "" for one without words here.
std::string OwnGroup(const std::string& id) {
  if (id == "member") return T_("team_rule_everyone", "Everyone in the team");
  if (id == "owner") return TeamRole(urnet::SidecarTeamRoleOwner);
  if (id == "admin") return T_("team_rule_admins", "Admins");
  if (id == "auditor") return T_("team_rule_auditors", "Auditors");
  if (id == "network")
    return T_("team_rule_network", "Every device, also ones that weren’t let in");
  if (id == "sidecar") return T_("team_rule_let_in", "Every device that was let in");
  if (id == "self") return T_("team_rule_own", "Their own devices");
  if (id == "dst-owner") return T_("team_rule_owner", "Whoever owns the device");
  if (id == "sponsor") return T_("team_rule_sponsor", "Whoever added the device");
  if (id == "tagged") return T_("team_rule_tagged", "Devices with a tag");
  if (id == "untagged") return T_("team_rule_untagged", "Devices without a tag");
  if (id == "ephemeral") return T_("team_rule_temporary", "Temporary devices");
  if (id == "internet") return T_("team_rule_internet", "The internet");
  if (id == "public") return T_("team_rule_public", "Anyone, also outside the team");
  return {};
}

}  // namespace

std::string PartTitle(const urnet::SidecarTeamRulePart& part) {
  if (part.kind_id == urnet::SidecarTeamRulePartEveryone) {
    if (const std::string words = OwnGroup(part.name); !words.empty()) return words;
    return Outside(part.text);
  }
  if (part.kind_id == urnet::SidecarTeamRulePartAll) return T_("team_scope_all", "Everything");
  if (part.kind_id == urnet::SidecarTeamAccessDevice)
    return part.name.empty() ? T_("approval_field_device", "Device") : Outside(part.name);
  return Outside(part.name.empty() ? part.text : part.name);
}

std::string PartFacts(const urnet::SidecarTeamRulePart& part) {
  if (part.kind_id == urnet::SidecarTeamAccessGroup) return T_("approval_field_group", "Group");
  if (part.kind_id == urnet::SidecarTeamAccessTag) return T_("team_role_tag", "Tag");
  if (part.kind_id == urnet::SidecarTeamAccessDevice)
    return JoinFacts({T_("approval_field_device", "Device"), Outside(part.email),
                      part.name.empty() ? Outside(part.text) : std::string()});
  if (part.kind_id == urnet::SidecarTeamRulePartPerson && part.gone)
    return T_("team_rule_person_gone", "Not in the team anymore");
  return {};
}

std::string PartsLine(const std::optional<urnet::SidecarTeamRulePartList>& parts) {
  std::vector<std::string> names;
  for (const urnet::SidecarTeamRulePart& part : ValuesOf(parts)) names.push_back(PartTitle(part));
  return Joined(names);
}

std::string WayTitle(const std::string& wayId) {
  if (wayId == "dial") return T_("team_rule_way_dial", "Connect to it");
  if (wayId == "listen") return T_("team_rule_way_listen", "Answer connections");
  if (wayId == "route") return T_("team_rule_way_route", "Carry traffic to other networks");
  if (wayId == "publish") return T_("team_rule_way_publish", "Publish at an address");
  if (wayId == "read") return T_("team_rule_way_read", "Read");
  if (wayId == "write") return T_("team_rule_way_write", "Read and write");
  if (wayId == "admin") return T_("team_rule_way_admin", "Manage it");
  if (wayId == "deposit") return T_("team_rule_way_deposit", "Add to it without reading it");
  if (wayId == "send") return T_("team_rule_way_send", "Send mail from it");
  if (wayId == "infer") return T_("team_rule_way_infer", "Use AI models");
  if (wayId == "create") return T_("team_rule_way_create", "Create cloud computers");
  if (wayId == "buy") return T_("team_rule_way_buy", "Buy computing");
  if (wayId == "query") return T_("team_rule_way_query", "Search it");
  if (wayId == "ssh") return T_("team_rule_way_ssh", "Sign in to it with SSH");
  if (wayId == "attach") return T_("team_rule_way_attach", "Open Bot sessions there");
  return Outside(wayId);
}

std::string WaysLine(const std::optional<urnet::StringList>& ways) {
  std::vector<std::string> names;
  for (const std::string& way : ValuesOf(ways)) names.push_back(WayTitle(way));
  return Joined(names);
}

std::string PortsLine(const std::optional<urnet::StringList>& ports) {
  const std::string names = Joined(PolicyNames(ports));
  return names.empty() ? names : Format(T_("team_rules_ports", "Ports {}"), InSentence(names));
}

std::string LastsText(int64_t millis) {
  if (urnet::SidecarTeamRuleNoEnd <= millis) return T_("provide_share_no_limit", "No limit");
  constexpr int64_t kDay = 24 * 60 * 60 * 1000;
  return millis % kDay == 0 ? DaysText(millis / kDay) : bot::WaitText(millis);
}

std::string MarkWords(const std::string& markId) {
  if (markId == urnet::SidecarTeamRulesMarkAdded) return T_("team_rule_added", "Added");
  if (markId == urnet::SidecarTeamRulesMarkChanged) return T_("team_rule_changed", "Changed");
  if (markId == urnet::SidecarTeamRulesMarkRemoved) return T_("team_rule_removed", "Removed");
  if (markId == urnet::SidecarTeamRulesMarkMoved) return T_("team_rule_moved", "Moved");
  if (markId == urnet::SidecarTeamRulesMarkConflict)
    return T_("team_rule_conflict", "Changed by someone else too");
  return {};
}

std::string DraftWords(int64_t edits, int64_t conflicts, const std::string& reviewReasonId) {
  std::string words = Format(T_("team_rules_unsaved", "Changes not saved: {}"), CountText(edits));
  if (0 < conflicts)
    words += "\n" + Format(T_("team_rules_conflicts", "Changed by someone else too: {}"),
                           CountText(conflicts));
  // the line above says it of a conflict
  if (!reviewReasonId.empty() && reviewReasonId != urnet::SidecarTeamRulesMarkConflict)
    words += "\n" + (reviewReasonId == urnet::SidecarTeamRulesRoleName
                          ? std::string(T_("team_own_role_name_first",
                                           "Give the role a valid name first."))
                          : TeamReason(reviewReasonId));
  return words;
}

std::string ProblemWords(const urnet::SidecarTeamRuleProblem& problem) {
  const std::string& id = problem.reason_id;
  const std::string value = InSentence(problem.value);
  if (id == urnet::SidecarTeamRuleProblemText)
    return Format(T_("team_rule_bad_text", "A rule can’t name this: {}"), value);
  if (id == urnet::SidecarTeamRuleProblemPlace)
    return Format(T_("team_rule_bad_place", "This can’t stand here: {}"), value);
  if (id == urnet::SidecarTeamRuleProblemEmpty)
    return T_("team_rule_bad_empty", "Choose from whom, what they can reach and what it allows.");
  if (id == urnet::SidecarTeamRuleProblemRule)
    return T_("team_rule_bad_rule", "These parts don’t go together.");
  if (id == urnet::SidecarTeamRuleProblemPerson)
    return Format(T_("team_rule_bad_person", "Not in the team: {}"), value);
  if (id == urnet::SidecarTeamRuleProblemGroup)
    return Format(T_("team_rule_bad_group", "The team has no such group: {}"), value);
  if (id == urnet::SidecarTeamRuleProblemTag)
    return Format(T_("team_rule_bad_tag", "The team has no such tag: {}"), value);
  if (id == urnet::SidecarTeamRuleProblemNetwork)
    return Format(T_("team_rule_bad_network", "The team knows no such network: {}"), value);
  if (id == urnet::SidecarTeamRuleProblemRepo)
    return Format(T_("team_rule_bad_repo", "The team has no such repository: {}"), value);
  if (id == urnet::SidecarTeamRuleProblemPorts)
    return T_("team_rule_bad_ports", "Ports only go with devices.");
  if (id == urnet::SidecarTeamRuleProblemVia)
    return T_("team_rule_bad_via", "“Only through” goes with other networks alone.");
  if (id == urnet::SidecarTeamRuleProblemApprovers)
    return T_("team_rule_bad_approvers", "The team’s plan allows one approval, not two.");
  if (id == urnet::SidecarTeamRuleProblemTooLong)
    return T_("team_rule_bad_too_long", "The team’s plan doesn’t allow access for this long.");
  if (id == urnet::SidecarTeamRuleProblemLimit)
    return T_("team_rule_bad_limit", "The team’s plan has no room for more rules or groups.");
  if (id == urnet::SidecarTeamRuleProblemDirectory)
    return T_("team_rule_bad_directory", "Your identity provider keeps this group.");
  if (id == urnet::SidecarTeamRuleProblemRole)
    return T_("team_rule_bad_role", "One of the team’s roles is made of this group.");
  if (id == urnet::SidecarTeamRuleProblemName)
    return T_("team_own_role_name_bad", "A role can’t have this name.");
  if (id == urnet::SidecarTeamRuleProblemRoleRights)
    return T_("team_own_role_has_rights", "First take the rights from everyone who has them.");
  if (id == urnet::SidecarTeamErrorAddressUnconfirmed) return AddressWords(id);
  return T_("team_rule_bad_other", "The policy doesn’t take this.");
}

}  // namespace urnw::sidecar::account
