// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamAccessWords.hpp"

#include "I18n.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/InboxLoss.hpp"
#include "sidecar/account/TeamOwnRoleParts.hpp"
#include "sidecar/account/TeamRoleChange.hpp"
#include "sidecar/account/TeamRuleWords.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {
namespace {

void AddLine(std::string& lines, const std::string& line) {
  if (!line.empty()) lines += (lines.empty() ? "" : "\n") + line;
}

// The names of a list of the policy on one line, as the policy itself writes them.
std::string Listed(const std::optional<urnet::StringList>& names) {
  std::string listed;
  for (const std::string& name : ValuesOf(names)) listed += (listed.empty() ? "" : ", ") + name;
  return Outside(listed);
}

// Why this device doesn't say what the policy has, "" for another reason.
std::string PolicyUnread(const std::string& id) {
  if (id == urnet::SidecarTeamAccessNotHeld)
    return T_("team_roles_not_held", "This device hasn’t checked the team’s policy yet.");
  if (id == urnet::SidecarTeamAccessUpgrade)
    return T_("team_roles_upgrade",
              "The team’s policy has rules that this version of the app can’t read. Update the "
              "app.");
  if (id == urnet::SidecarTeamAccessForked)
    return T_("team_roles_forked",
              "The team’s log contradicts itself, so nothing from it is shown.");
  return {};
}

}  // namespace

bool IsPolicyGroup(const urnet::SidecarTeamAccessRoleRow& role) {
  return role.kind_id == urnet::SidecarTeamAccessGroup;
}

bool IsPolicyTag(const urnet::SidecarTeamAccessRoleRow& role) {
  return role.kind_id == urnet::SidecarTeamAccessTag;
}

bool IsOwnRole(const urnet::SidecarTeamAccessRoleRow& role) {
  return role.kind_id == urnet::SidecarTeamAccessOwn;
}

bool IsKnownRole(const urnet::SidecarTeamAccessRoleRow& role) {
  return role.kind_id == urnet::SidecarTeamAccessBuiltIn || IsOwnRole(role) ||
         IsPolicyGroup(role) || IsPolicyTag(role);
}

std::string RoleTitle(const urnet::SidecarTeamAccessRoleRow& role) {
  return role.kind_id == urnet::SidecarTeamAccessBuiltIn ? TeamRole(role.role_id)
                                                         : Outside(role.name);
}

std::string RoleFacts(const urnet::SidecarTeamAccessRoleRow& role) {
  const std::string people = Format(
      TN_("burner_group_people", "{} person", "{} people", role.person_count),
      CountText(role.person_count));
  const std::string devices = Format(
      TN_("team_roles_devices", "{} device", "{} devices", role.device_count),
      CountText(role.device_count));
  // an own role is held by either
  return JoinFacts(
      {MarkWords(role.mark_id), IsPolicyTag(role) ? T_("team_role_tag", "Tag") : "",
       IsPolicyTag(role) ? std::string() : people,
       IsPolicyTag(role) || (IsOwnRole(role) && 0 < role.device_count) ? devices : std::string(),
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

bool IsRequestRule(const urnet::SidecarTeamAccessRuleRow& rule) {
  return rule.kind_id == urnet::SidecarTeamAccessRuleRequest;
}

std::string RuleLine(const urnet::SidecarTeamAccessRuleRow& rule) {
  const std::string ports = Listed(rule.ports);
  return JoinFacts(
      {Format(T_("team_rules_line", "{0} can reach {1}"), InSentence(Listed(rule.from)),
              InSentence(Listed(rule.to))),
       ports.empty() ? std::string() : Format(T_("team_rules_ports", "Ports {}"), InSentence(ports)),
       // one that ended lets nobody in
       rule.expired ? T_("claim_expired", "Expired") : ""});
}

AccessFacts RuleFacts(const urnet::SidecarTeamAccessRuleRow& rule) {
  AccessFacts facts;
  const auto add = [&facts](const char* name, const std::string& value) {
    if (!value.empty()) facts.emplace_back(name, value);
  };
  add(T_("approval_field_from", "From"), Listed(rule.from));
  add(T_("approval_field_reaches", "Can reach"), Listed(rule.to));
  add(T_("approval_field_allows", "Allows"), Listed(rule.allow));
  add(T_("approval_field_ports", "Ports"), Listed(rule.ports));
  add(T_("team_rules_via", "Only through"), Listed(rule.via));
  add(T_("team_rules_approvers", "Who can approve"), Listed(rule.approvers));
  // one is what a person expects
  if (1 < rule.approver_count)
    add(T_("team_rules_approvals_needed", "Approvals needed"), CountText(rule.approver_count));
  if (0 < rule.max_duration_millis)
    add(T_("team_rules_at_most", "For at most"), LastsText(rule.max_duration_millis));
  return facts;
}

std::vector<std::string> RuleNotes(const urnet::SidecarTeamAccessRuleRow& rule) {
  std::vector<std::string> notes;
  if (IsRequestRule(rule))
    notes.push_back(T_("team_role_rule_request", "Only after someone approves a request"));
  if (rule.expired) {
    notes.push_back(T_("claim_expired", "Expired"));
  } else if (0 < rule.expires_millis) {
    notes.push_back(JoinFacts({T_("expires", "Expires"), DayAndTime(rule.expires_millis)}));
  }
  if (!rule.note.empty()) notes.push_back(Outside(rule.note));
  return notes;
}

bool IsDeviceChoice(const urnet::SidecarTeamAccessChoice& choice) {
  return choice.kind_id == urnet::SidecarTeamAccessDevice;
}

std::string ChoiceTitle(const urnet::SidecarTeamAccessChoice& choice) {
  if (choice.kind_id == urnet::SidecarTeamAccessBuiltIn) return TeamRole(choice.role_id);
  return choice.name.empty() ? T_("approval_field_device", "Device") : Outside(choice.name);
}

std::string ChoiceFacts(const urnet::SidecarTeamAccessChoice& choice) {
  if (choice.kind_id == urnet::SidecarTeamAccessGroup) return T_("approval_field_group", "Group");
  if (choice.kind_id == urnet::SidecarTeamAccessTag) return T_("team_role_tag", "Tag");
  if (!IsDeviceChoice(choice)) return {};
  return JoinFacts({Outside(choice.email), Outside(choice.address),
                    choice.name.empty() ? ShortId(choice.key) : std::string()});
}

std::string AnswerWords(const std::string& answerId) {
  if (answerId == urnet::SidecarTeamAccessAllowed)
    return T_("team_rules_allowed", "Yes, this is allowed");
  if (answerId == urnet::SidecarTeamAccessDenied)
    return T_("team_rules_denied", "No, this isn’t allowed");
  return T_("team_rules_unknown", "This device can’t tell");
}

std::string AnswerReason(const urnet::SidecarTeamAccessCheck& check) {
  const std::string& id = check.reason_id;
  if (id == urnet::SidecarTeamAccessReasonRule)
    return check.granted ? T_("team_rules_why_approved", "Someone approved a request for it.")
                         : T_("team_rules_why_rule", "This rule allows it.");
  if (id == urnet::SidecarTeamAccessReasonNoRule)
    return T_("team_rules_why_none", "No rule allows it.");
  if (id == urnet::SidecarTeamAccessReasonOwnDevices)
    return T_("team_rules_why_own_devices", "The rule lets people reach only their own devices.");
  if (id == urnet::SidecarTeamAccessReasonShared)
    return T_("team_rules_why_shared",
              "The rule opens this port only while the device shares a service on it, and this "
              "device can’t see whether it does.");
  if (id == urnet::SidecarTeamAccessReasonSealed)
    return T_("team_rules_why_sealed",
              "Someone approved a request here, but this device can’t read what it allows.");
  if (!DeviceOutWords(id).empty())
    return T_("team_rules_why_device", "One of the two devices can’t be used right now.");
  return PolicyUnread(id);
}

std::string DeviceOutWords(const std::string& reasonId) {
  if (reasonId == urnet::SidecarTeamAccessReasonUnadmitted)
    return T_("team_rules_not_let_in", "Not let in");
  if (reasonId == urnet::SidecarTeamAccessReasonRevoked)
    return T_("other_device_revoked", "Revoked");
  if (reasonId == urnet::SidecarTeamAccessReasonExpired) return T_("claim_expired", "Expired");
  if (reasonId == urnet::SidecarTeamAccessReasonParked) return T_("bot_wait_parked", "Parked");
  if (reasonId == urnet::SidecarTeamAccessReasonSuspended)
    return T_("connections_suspended", "Suspended");
  return {};
}

namespace {

// "" for a change that this version has no words for.
std::string KnownChange(const std::string& id) {
  if (id == urnet::SidecarTeamChangeRoles) return T_("team_change_roles", "Change roles");
  if (id == urnet::SidecarTeamChangeRoleRights)
    return T_("team_change_role_rights", "Rights of a role");
  if (id == urnet::SidecarTeamChangeRoleFollow)
    return T_("team_change_role_follow", "Group of a role");
  if (id == urnet::SidecarTeamChangeMemberAdmit)
    return T_("team_change_member_admit", "Let a person in");
  if (id == urnet::SidecarTeamChangeMemberRemove)
    return T_("team_remove", "Remove from the team");
  if (id == urnet::SidecarTeamChangeDeviceAdmit)
    return T_("team_change_device_admit", "Let a device in");
  if (id == urnet::SidecarTeamChangeEnclaveAdmit)
    return T_("team_change_enclave_admit", "Let a cloud computer in");
  if (id == urnet::SidecarTeamChangeDeviceRevoke)
    return T_("team_change_device_revoke", "Remove a device");
  if (id == urnet::SidecarTeamChangeSuspend) return T_("team_change_suspend", "Suspend access");
  if (id == urnet::SidecarTeamChangeUnsuspend)
    return T_("team_change_unsuspend", "End a suspension");
  if (id == urnet::SidecarTeamChangeRecoveryCode)
    return T_("team_change_recovery_code", "Approve a recovery code");
  return {};
}

}  // namespace

std::string ChangeTitle(const urnet::SidecarTeamAccessChange& change) {
  const std::string known = KnownChange(change.change_id);
  return known.empty() ? T_("team_change_other", "A change this app can’t show") : known;
}

std::string ChangeSignatures(const urnet::SidecarTeamAccessChange& change) {
  return Format(T_("team_change_signatures", "{0} of {1} signatures"),
                CountText(change.signed_count), CountText(change.needed_count));
}

std::string OwnerSigns() { return T_("team_sign_owner_needed", "An Owner has to sign it too."); }

// What becomes of a role that follows a group of the identity provider, "" for any other
// change.
std::string FollowLine(const urnet::SidecarTeamAccessChange& change) {
  if (change.change_id != urnet::SidecarTeamChangeRoleFollow) return {};
  const std::string role =
      InSentence(change.role_name.empty() ? TeamRole(change.role_id) : Outside(change.role_name));
  return change.follows
             ? Format(T_("team_change_role_follow_to",
                         "{0} follows {1}. Whoever leaves the group loses the role."),
                      role, InSentence(Outside(change.follow_group)))
             : Format(T_("team_change_role_follow_none",
                         "{} stops following a group. Whoever has the role keeps it."),
                      role);
}

std::string ChangeLine(const urnet::SidecarTeamAccessChange& change) {
  std::string whom;
  if (std::string line = FollowLine(change); !line.empty()) {
    whom = std::move(line);
  } else if (change.subject && change.change_id == urnet::SidecarTeamChangeEnclaveAdmit) {
    // it has no name yet: whose it is, and which
    whom = JoinFacts({PersonName(change.subject->email), ShortId(change.subject->device_id)});
  } else if (change.subject) {
    whom = SubjectTitle(*change.subject);
  } else if (change.roles && change.roles->size() == 1 && change.roles->front().person) {
    // of several people the change's own page names each
    whom = SubjectTitle(*change.roles->front().person);
  } else if (!change.role_name.empty()) {
    whom = Outside(change.role_name);
  }
  return JoinFacts({whom, ChangeSignatures(change)});
}

AccessFacts ChangeFacts(const urnet::SidecarTeamAccessChange& change) {
  AccessFacts facts;
  if (change.subject) {
    const urnet::SidecarTeamAccessSubject& subject = *change.subject;
    const bool device = !subject.device_id.empty();
    facts.emplace_back(
        device ? T_("approval_field_device", "Device") : T_("approval_field_member", "Member"),
        JoinFacts({SubjectTitle(subject), subject.me ? T_("team_people_you", "You") : "",
                   device && !subject.me ? Outside(subject.email) : std::string(),
                   !device                      ? PersonId(subject.email, subject.member_id)
                   : subject.device_name.empty() ? ShortId(subject.device_id)
                                                 : std::string()}));
  }
  if (!change.role_id.empty())
    facts.emplace_back(T_("team_change_role", "Role"), TeamRole(change.role_id));
  if (const std::string tags = Listed(change.tags); !tags.empty())
    facts.emplace_back(T_("team_change_tags", "Tags"), tags);
  if (change.roles) {
    for (const urnet::SidecarTeamAccessRoleChange& role : *change.roles) {
      std::string lines = Format(T_("team_change_from_to", "Now {0}, then {1}"),
                                 InSentence(TeamRole(role.before_role_id)),
                                 InSentence(TeamRole(role.after_role_id)));
      // who that is: an address alone can name the wrong person
      for (const std::string& line : {DeviceNames(role.devices), AddressWords(role.address_id)})
        if (!line.empty()) lines += "\n" + line;
      facts.emplace_back(role.person ? SubjectTitle(*role.person)
                                     : std::string(T_("approval_field_member", "Member")),
                         lines);
    }
  }
  // an own role's rights: whom it gives which, and from whom it takes them
  if (!change.role_name.empty())
    facts.emplace_back(T_("team_change_role", "Role"), Outside(change.role_name));
  if (const std::string role = RightsMovedLines(change.rights_before, change.rights_after);
      !role.empty())
    facts.emplace_back(T_("team_role_manages", "Can manage"), role);
  for (const urnet::SidecarTeamRightsPerson& person : ValuesOf(change.people))
    facts.emplace_back(PersonName(person.email), RightsLines(person));
  if (0 < change.needed_after && change.needed_before != change.needed_after) {
    facts.emplace_back(
        T_("team_change_needed", "Admins who must sign"),
        Format(T_("team_change_from_to", "Now {0}, then {1}"), CountText(change.needed_before),
               CountText(change.needed_after)));
  }
  return facts;
}

std::vector<std::string> ChangeNotes(const urnet::SidecarTeamAccessChange& change) {
  std::vector<std::string> notes;
  if (std::string line = FollowLine(change); !line.empty()) notes.push_back(std::move(line));
  if (change.change_id == urnet::SidecarTeamChangeEnclaveAdmit) {
    notes.push_back(T_("team_change_enclave_admit_body",
                       "This person’s agents work on it. It can read and change everything that "
                       "this person’s own devices can. It can’t approve anything or let anyone "
                       "in."));
    if (0 < change.enclave_ends_millis)
      notes.push_back(Format(T_("team_change_enclave_until", "Let in until {}"),
                             DayAndTime(change.enclave_ends_millis)));
  }
  if (change.needs_owner) notes.push_back(OwnerSigns());
  for (std::string& line : InboxLossLines(change.inbox_keys)) notes.push_back(std::move(line));
  const bool code = change.change_id == urnet::SidecarTeamChangeRecoveryCode;
  if (code) {
    notes.push_back(change.replaces
                        ? T_("team_change_recovery_code_replaces",
                             "It replaces the code they have now, which stops working.")
                        : T_("team_change_recovery_code_first", "They have no recovery code yet."));
    if (change.compromised)
      notes.push_back(T_("team_change_recovery_code_compromised",
                         "Somebody else may have their old code."));
    notes.push_back(T_("team_change_recovery_code_body",
                       "With this code, they can let in their next device. Sign only if they told "
                       "you themselves that they asked for it."));
  }
  if (change.compromised && !code)
    notes.push_back(T_("team_change_compromised",
                       "The device was lost or stolen, so what it signed is held back too."));
  // an Owner's own code lets one device of theirs in, and no admin can stop that
  if (change.recovery_wait && change.recovery_owner)
    notes.push_back(T_("team_change_recovery_wait_owner",
                       "It was signed with an Owner’s recovery code, so it takes effect three days "
                       "later without another signature. Only an Owner or another device of this "
                       "person can stop it until then."));
  else if (change.recovery_wait)
    notes.push_back(T_("team_change_recovery_wait",
                       "It was signed with a recovery key, so it takes effect three days later at "
                       "the earliest, however many admins sign. An admin can stop it until then."));
  if (0 < change.ends_millis)
    notes.push_back(
        Format(T_("team_change_ends", "Ends by itself: {}"), DayAndTime(change.ends_millis)));
  return notes;
}

std::string ChangeReason(const urnet::SidecarTeamAccessChange& change) {
  if (change.reason_id == urnet::SidecarTeamChangeSigned)
    return T_("team_change_signed", "You signed this on this device.");
  if (change.reason_id == urnet::SidecarTeamChangeNotCounted)
    return T_("team_change_not_counted", "Your signature doesn’t count for this change.");
  if (change.reason_id == urnet::SidecarTeamChangeNotShown)
    return T_("team_change_not_shown",
              "This app can’t show all of this change, so you can’t agree to it here. Update the "
              "app.");
  if (change.reason_id == urnet::SidecarTeamChangeSuperseded)
    return T_("team_sign_superseded", "A newer change is waiting. Sign that one instead.");
  if (change.reason_id == urnet::SidecarTeamChangeAllAdmins)
    return T_("team_sign_all_admins",
              "After this, every admin would have to sign each later change of the admins. None of "
              "them could then be removed, so this can’t be signed.");
  if (change.reason_id == urnet::SidecarTeamChangeOnApprovals)
    return T_("team_sign_on_approvals", "Approve or deny this device in Approvals.");
  if (change.reason_id == urnet::SidecarTeamChangeNoDevice)
    return T_("team_right_no_device", "None of their devices is in the team’s network yet.");
  if (change.reason_id == urnet::SidecarTeamErrorAddressUnconfirmed)
    return AddressWords(change.reason_id);
  // it may be there all the same
  if (change.reason_id == urnet::SidecarTeamChangeNoAnswer)
    return T_("team_sign_no_answer",
              "Your signature got no answer, so it may be there already. Open this change again "
              "to see.");
  // the change's notes say it already
  if (change.reason_id == urnet::SidecarTeamChangeOwnerFirst)
    return change.needs_owner ? std::string() : OwnerSigns();
  return TeamReason(change.reason_id);
}

std::string SubjectTitle(const urnet::SidecarTeamAccessSubject& subject) {
  if (subject.device_id.empty()) return PersonName(subject.email);
  return subject.device_name.empty() ? T_("approval_field_device", "Device")
                                     : Outside(subject.device_name);
}

std::string SignerTitle(const urnet::SidecarTeamAccessSubject& signer) {
  // the person is who signed, and the device says where
  return signer.email.empty() && !signer.device_id.empty() ? SubjectTitle(signer)
                                                           : PersonName(signer.email);
}

std::string SignerFacts(const urnet::SidecarTeamAccessSubject& signer) {
  return JoinFacts({signer.me ? T_("team_people_you", "You") : "",
                    signer.email.empty() ? std::string() : Outside(signer.device_name),
                    signer.recovery ? T_("team_change_recovery", "With a recovery key") : ""});
}

std::vector<std::string> PolicyNames(const std::optional<urnet::StringList>& names) {
  std::vector<std::string> shown;
  for (const std::string& name : ValuesOf(names)) shown.push_back(Outside(name));
  return shown;
}

ReadWords TeamAccessReadWords(const std::string& errorId) {
  ReadWords words = TeamReadWords(errorId);
  if (const std::string why = PolicyUnread(errorId); !why.empty()) words.failed = words.unavailable = why;
  return words;
}

}  // namespace urnw::sidecar::account
