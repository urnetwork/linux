// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/ApprovalWords.hpp"

#include <cstdlib>

#include "DisplayText.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitRules.hpp"

namespace urnw::sidecar::settings {

// by record.proto's names
std::string ApprovalActWords(std::string_view action) {
  if (action == "publish") return T_("approval_act_publish", "Publish a site");
  if (action == "listen") return T_("approval_act_listen", "Open a port");
  if (action == "forward") return T_("approval_act_forward", "Forward a port");
  if (action == "expose") return T_("approval_act_expose", "Expose a service");
  if (action == "egress_change") return T_("approval_act_egress_change", "Change internet access");
  if (action == "invite") return T_("approval_act_invite", "Invite a person");
  if (action == "share") return T_("approval_act_share", "Share access");
  if (action == "alias_create") return T_("approval_act_alias_create", "Create an email address");
  if (action == "alias_delete") return T_("approval_act_alias_delete", "Delete an email address");
  if (action == "agent_config_write")
    return T_("approval_act_agent_config_write", "Change agent settings");
  if (action == "agent_config_delete")
    return T_("approval_act_agent_config_delete", "Delete agent settings");
  if (action == "dns_set") return T_("approval_act_dns_set", "Change a DNS record");
  if (action == "dns_delete") return T_("approval_act_dns_delete", "Delete a DNS record");
  if (action == "mail_send") return T_("approval_act_mail_send", "Send an email");
  if (action == "access_request") return T_("approval_act_access_request", "Access request");
  if (action == "payment") return T_("approval_act_payment", "Make a payment");
  if (action == "restore") return T_("approval_act_restore", "Restore files");
  if (action == "mail_tls_unauthenticated")
    return T_("approval_act_mail_tls_unauthenticated", "Send mail to an unverified server");
  if (action == "enclave_create") return T_("approval_act_enclave_create", "Create an enclave");
  if (action == "enclave_egress_direct")
    return T_("approval_act_enclave_egress_direct", "Direct internet for an enclave");
  if (action == "compute_budget_raise")
    return T_("approval_act_compute_budget_raise", "Raise a compute budget");
  if (action == "enclave_delete") return T_("approval_act_enclave_delete", "Delete an enclave");
  if (action == "fetch_unlisted_url")
    return T_("approval_act_fetch_unlisted_url", "Open a web address");
  if (action == "tainted_send")
    return T_("approval_act_tainted_send", "Send after reading outside content");
  if (action == "calendar_write") return T_("approval_act_calendar_write", "Change a calendar");
  if (action == "service_write")
    return T_("approval_act_service_write", "Change something in a connected service");
  if (action == "support_send") return T_("approval_act_support_send", "Send to support");
  if (action == "program_share") return T_("approval_act_program_share", "Share a program");
  if (action == "program_schedule")
    return T_("approval_act_program_schedule", "Schedule a program");
  if (action == "mail_unsubscribe")
    return T_("approval_act_mail_unsubscribe", "Unsubscribe from mail");
  if (action == "delivery_review")
    return T_("approval_act_delivery_review", "Send after a failed review");
  if (action == "threads_finish") return T_("approval_act_threads_finish", "Finish threads");
  return {};
}

std::string ApprovalTitle(const std::string& kind, const std::string& action) {
  if (kind == "request") {
    const std::string words = ApprovalActWords(action);
    return words.empty() ? T_("bot_run_approval_title", "Approval needed") : words;
  }
  if (kind == "admission") return T_("settings_approval_admission", "Device admission");
  if (kind == "admission_alarm") return T_("approval_kind_admission_alarm", "A device was added");
  if (kind == "recovery_window") return T_("approval_kind_recovery_window", "Recovery started");
  if (kind == "recovery_rebind")
    return T_("approval_kind_recovery_rebind", "Recovery sign-in changed");
  if (kind == "recovery_unseen")
    return T_("approval_kind_recovery_unseen", "Device added by recovery");
  if (kind == "access_request") return T_("approval_act_access_request", "Access request");
  if (kind == "revocation_proposal")
    return T_("approval_kind_revocation_proposal", "Device removal needs your signature");
  if (kind == "admissions_near_cap")
    return T_("approval_kind_admissions_near_cap", "Old browser devices to remove");
  return T_("bot_run_approval_title", "Approval needed");
}

std::string UnnamedApprovalAct(const std::string& kind, const std::string& action) {
  if (kind != "request" || !ApprovalActWords(action).empty()) return {};
  return SanitizeExternalDisplayText(action);
}

std::string ApprovalFieldLabel(const std::string& label) {
  if (label == "name") return T_("name_label", "Name");
  if (label == "link") return T_("settings_calendar_link", "Calendar link");
  if (label == "host") return T_("bot_agent_host", "Host");
  if (label == "account") return T_("account", "Account");
  if (label == "audience") return T_("settings_calendar_audience", "Who can see these events");
  if (label == "event_id") return T_("settings_calendar_event_id", "Event ID");
  if (label == "occurrence") return T_("settings_calendar_occurrence", "Occurrence");
  if (label == "revision") return T_("settings_calendar_revision", "Expected revision");
  if (label == "title") return T_("settings_calendar_title", "Title");
  if (label == "start") return T_("settings_calendar_start", "Start");
  if (label == "end") return T_("settings_calendar_end", "End");
  if (label == "zone") return T_("settings_calendar_zone", "Time zone");
  if (label == "all_day") return T_("settings_calendar_all_day", "All day");
  if (label == "recurrence") return T_("settings_calendar_recurrence", "Recurrence");
  if (label == "location") return T_("settings_calendar_location", "Location");
  if (label == "reminders") return T_("reengage_reminders_channel_name", "Reminders");
  if (label == "attendees") return T_("settings_calendar_attendees", "Attendees");
  if (label == "description") return T_("settings_calendar_description", "Description");
  if (label == "mails") return T_("settings_calendar_mails", "Who will receive email");
  if (label == "source")
    return T_("settings_calendar_claimed_source", "Source claimed by the agent");
  if (label == "sender") return T_("settings_calendar_sender", "Sender read on this device");
  if (label == "subject") return T_("burner_subject", "Subject");
  if (label == "snippet") return T_("settings_calendar_snippet", "Excerpt read on this device");
  if (label == "target") return T_("approval_field_target", "Target");
  if (label == "access") return T_("approval_field_access", "Access");
  if (label == "ports") return T_("approval_field_ports", "Ports");
  if (label == "reason") return T_("approval_field_reason", "Reason");
  if (label == "for") return T_("approval_field_for", "Who it’s for");
  if (label == "filed_by") return T_("approval_field_filed_by", "Requested by");
  if (label == "until") return T_("approval_field_until", "Until");
  if (label == "proposal") return T_("settings_approval_proposal", "Proposal ID");
  if (label == "tainted") return T_("approval_field_tainted", "Read outside content");
  return label;
}

std::string ApprovalFieldText(const std::string& label, const std::string& text) {
  if (label == "all_day" || label == "tainted")
    return text == "true" ? T_("yes", "Yes") : T_("no", "No");
  if (label == "until") {
    char* end = nullptr;
    const long long millis = std::strtoll(text.c_str(), &end, 10);
    if (!text.empty() && *end == '\0') return InOwnDigits(LocalDateTime(millis / 1000));
  }
  return text.empty() ? T_("none", "None") : SanitizeExternalDisplayText(text);
}

std::string ApprovalOperation(const std::string& operation) {
  if (operation == "add") return T_("approval_event_add", "Add");
  if (operation == "change") return T_("approval_event_change", "Change");
  if (operation == "remove") return T_("approval_event_remove", "Remove");
  return operation;
}

std::string ApprovalOutcome(const std::string& outcome, const std::string& text,
                            const std::string& closed) {
  if (outcome.empty())
    return closed == "changed"
               ? T_("settings_approvals_changed",
                    "The item changed or could not be verified. Review the current list.")
               : "";
  if (outcome == "done") return T_("settings_approvals_recorded", "Decision recorded");
  if (outcome == "cosign")
    return T_("approval_outcome_cosign", "Signed. Another admin must sign too.");
  if (outcome == "changed")
    return T_("settings_approvals_changed",
              "The item changed or could not be verified. Review the current list.");
  if (outcome == "presence")
    return T_("settings_approvals_presence", "This request needs a device with a presence key.");
  if (outcome == "not_here")
    return T_("approval_outcome_not_here",
              "This device can’t record the decision. Use another device.");
  if (outcome == "unknown")
    return T_("approval_outcome_unknown",
              "The decision may have been recorded. Check the list before you try again.");
  return text.empty() ? T_("approval_outcome_refused", "The network didn’t record the decision.")
                      : text;
}

}  // namespace urnw::sidecar::settings
