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
  if (kind == "admission") return T_("settings_approval_admission", "Let a device in");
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
  if (label == "address") return T_("burner_address_label", "Address");
  if (label == "url") return T_("approval_field_url", "Link");
  // approval_lines.go's
  if (label == "agent_reason") return T_("approval_field_agent_reason", "What the agent says");
  if (label == "preview") return T_("approval_field_preview", "Preview");
  if (label == "answer_by") return T_("approval_field_answer_by", "Answer by");
  if (label == "run_id") return T_("approval_field_run_id", "Run ID");
  if (label == "agent_id") return T_("approval_field_agent_id", "Agent ID");
  if (label == "to") return T_("approval_field_to", "To");
  if (label == "from") return T_("approval_field_from", "From");
  if (label == "group") return T_("approval_field_group", "Group");
  if (label == "mail_domain") return T_("approval_field_mail_domain", "Mail to");
  if (label == "content_hash") return T_("approval_field_content_hash", "SHA-256");
  if (label == "repository_id") return T_("approval_field_repository_id", "Repository ID");
  if (label == "path") return T_("approval_field_path", "Path");
  if (label == "version") return T_("approval_field_version", "Version");
  if (label == "why") return T_("approval_field_why", "Why it asks");
  if (label == "content") return T_("approval_field_content", "What is sent");
  if (label == "input") return T_("approval_field_input", "Input to the command");
  if (label == "tool") return T_("approval_field_tool", "Tool");
  if (label == "member") return T_("approval_field_member", "Member");
  if (label == "device") return T_("approval_field_device", "Device");
  if (label == "mode") return T_("approval_field_mode", "How it starts");
  if (label == "when_busy") return T_("approval_field_when_busy", "If the agent is busy");
  if (label == "folder") return T_("approval_field_folder", "Folder");
  if (label == "file") return T_("approval_field_file", "File");
  if (label == "file_text") return T_("approval_field_file_text", "Text of the file");
  if (label == "model") return T_("approval_field_model", "Model");
  if (label == "effort") return T_("approval_field_effort", "Effort");
  if (label == "tools") return T_("approval_field_tools", "Tools");
  if (label == "harness") return T_("approval_field_harness", "Harness");
  if (label == "agent") return T_("approval_field_agent", "Agent");
  if (label == "session") return T_("approval_field_session", "Session");
  if (label == "project") return T_("approval_field_project", "Project");
  if (label == "permissions") return T_("approval_field_permissions", "Permissions");
  if (label == "read_only") return T_("approval_field_read_only", "Reads only");
  if (label == "budget") return T_("approval_field_budget", "Budget");
  if (label == "budget_now") return T_("approval_field_budget_now", "Budget now");
  if (label == "budget_period") return T_("approval_field_budget_period", "The budget is for");
  if (label == "enclave") return T_("approval_field_enclave", "Enclave");
  if (label == "size") return T_("approval_field_size", "Machine size");
  if (label == "provider") return T_("approval_field_provider", "Provider");
  if (label == "protection") return T_("approval_field_protection", "Protection");
  if (label == "region") return T_("approval_field_region", "Region");
  if (label == "price_per_hour") return T_("approval_field_price_per_hour", "Price per hour");
  if (label == "month_kept") return T_("approval_field_month_kept", "A month set aside");
  if (label == "amount_kept") return T_("approval_field_amount_kept", "Set aside");
  if (label == "internet") return T_("approval_field_internet", "Internet access");
  if (label == "takes") return T_("approval_field_takes", "What it’s for");
  if (label == "takes_steps") return T_("approval_field_takes_steps", "Steps it takes along");
  if (label == "takes_flagged") return T_("approval_field_takes_flagged", "Of these, flagged");
  if (label == "takes_outside") return T_("approval_field_takes_outside", "Of these, from outside");
  if (label == "takes_mails") return T_("approval_field_takes_mails", "Emails in it");
  if (label == "takes_events") return T_("approval_field_takes_events", "Calendar events in it");
  if (label == "takes_pages") return T_("approval_field_takes_pages", "Web pages in it");
  if (label == "takes_results")
    return T_("approval_field_takes_results", "Answers of services in it");
  if (label == "connection") return T_("approval_field_connection", "Connection");
  if (label == "service") return T_("approval_field_service", "Service");
  if (label == "method") return T_("approval_field_method", "Type of call");
  if (label == "query") return T_("approval_field_query", "Added to the address");
  if (label == "effect") return T_("approval_field_effect", "What it changes");
  if (label == "result") return T_("approval_field_result", "Result");
  if (label == "reviewer") return T_("approval_field_reviewer", "Reviewer");
  if (label == "severity") return T_("approval_field_severity", "How serious it is");
  if (label == "criterion") return T_("approval_field_criterion", "What was checked");
  if (label == "criterion_met") return T_("approval_field_criterion_met", "Checked and fine");
  if (label == "finding") return T_("approval_field_finding", "What is wrong");
  if (label == "evidence") return T_("approval_field_evidence", "What it rests on");
  if (label == "review_cost") return T_("approval_field_review_cost", "Cost of the review");
  if (label == "details") return T_("approval_field_details", "Details");
  if (label == "gateway_access") return T_("approval_field_gateway_access", "Model access of");
  if (label == "keeps_versions")
    return T_("approval_field_keeps_versions", "Keeps earlier versions");
  if (label == "restored_run") return T_("approval_field_restored_run", "Undoes the changes of");
  if (label == "restored") return T_("approval_field_restored", "Files put back");
  if (label == "conversation")
    return T_("approval_field_conversation", "Reply in the conversation");
  if (label == "answers_to") return T_("approval_field_answers_to", "Answers go to");
  if (label == "files") return T_("approval_field_files", "Files");
  if (label == "file_names") return T_("approval_field_file_names", "File names");
  if (label == "files_unnamed")
    return T_("approval_field_files_unnamed", "More files, not named here");
  if (label == "unshown") return T_("approval_field_unshown", "Not shown here");
  if (label == "record_name") return T_("approval_field_record_name", "Name");
  if (label == "record_type") return T_("approval_field_record_type", "Type");
  if (label == "record_value") return T_("approval_field_record_value", "Value");
  if (label == "record_kept") return T_("approval_field_record_kept", "Remembered for (seconds)");
  return {};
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

std::string ApprovalNoteWords(const std::string& id, const std::string& line) {
  const auto aboutLine = [&line](const char* words) {
    return line.empty() ? std::string() : Format(words, InSentence(line));
  };
  if (id == "calendar_host")
    return T_("approval_note_calendar_host", "The calendar’s host name isn’t valid.");
  if (id == "calendar_link_changed")
    return T_("approval_note_calendar_link_changed",
              "The calendar link now leads to another calendar or account.");
  if (id == "calendar_link_gone")
    return T_("approval_note_calendar_link_gone",
              "The calendar link isn’t on this device anymore.");
  if (id == "calendar_link_unread")
    return T_("approval_note_calendar_link_unread", "This device couldn’t read the calendar link.");
  if (id == "cathedral_commands")
    return T_("approval_note_cathedral_commands",
              "Cathedral: URnetwork and Cathedral can run commands inside");
  if (id == "cathedral_reads_mail")
    return T_("approval_note_cathedral_reads_mail",
              "Cathedral and anyone with URnetwork’s account key can read this mail, including "
              "password reset messages.");
  if (id == "disclosure_missing")
    return T_("approval_note_disclosure_missing",
              "This device couldn’t show a disclosure that belongs to this request.");
  if (id == "does_admit_device")
    return T_("approval_note_does_admit_device",
              "The new device gets access to your network. Approve only if it shows the same "
              "safety number.");
  if (id == "does_attached_task")
    return T_("approval_note_does_attached_task",
              "The whole task goes to a session on that device. It runs on your plan, with that "
              "device’s permissions.");
  if (id == "does_call_service")
    return T_("approval_note_does_call_service",
              "This goes to a service you connected, as your account.");
  if (id == "does_create_address")
    return T_("approval_note_does_create_address", "Approving creates this address.");
  if (id == "does_create_enclave")
    return T_("approval_note_does_create_enclave", "This creates a private machine in the cloud.");
  if (id == "does_delete_enclave")
    return T_("approval_note_does_delete_enclave",
              "The machine is destroyed with everything on it, and its settings are erased.");
  if (id == "does_delete_record")
    return T_("approval_note_does_delete_record",
              "This deletes every record that has this name and type.");
  if (id == "does_finish_work")
    return T_("approval_note_does_finish_work",
              "Approving merges and pushes this work as the plan here says.");
  if (id == "does_import")
    return T_("approval_note_does_import",
              "It runs what was imported, within the monthly budget named here. While it’s "
              "stopped, it costs nothing.");
  if (id == "does_internet_after")
    return T_("approval_note_does_internet_after",
              "It had read content from outside while it couldn’t reach the internet.");
  if (id == "does_internet_change")
    return T_("approval_note_does_internet_change",
              "This changes how this device reaches the internet.");
  if (id == "does_internet_exits")
    return T_("approval_note_does_internet_exits",
              "This device reaches the internet only through the exits named here.");
  if (id == "does_internet_kept")
    return T_("approval_note_does_internet_kept",
              "It has to keep its internet access through URnetwork turned on.");
  if (id == "does_internet_none")
    return T_("approval_note_does_internet_none",
              "This device can’t reach the internet after this.");
  if (id == "does_internet_open")
    return T_("approval_note_does_internet_open",
              "This device can reach the internet through URnetwork again.");
  if (id == "does_mail_unverified")
    return T_("approval_note_does_mail_unverified",
              "Mail to this domain is sent even though its server can’t prove who it is. Someone "
              "in between could read it.");
  if (id == "does_manage_agents")
    return T_("approval_note_does_manage_agents",
              "This device can give tasks to the agents there, steer them and stop them. They "
              "spend their sponsor’s budget. It can’t start new agents or open a shell.");
  if (id == "does_open_address")
    return T_("approval_note_does_open_address",
              "The agent put this address together itself. The site gets the whole address, with "
              "anything the agent wrote into it.");
  if (id == "does_own_cloud")
    return T_("approval_note_does_own_cloud", "Your own cloud account is billed for it.");
  if (id == "does_price_unknown")
    return T_("approval_note_does_price_unknown", "Its price isn’t known here.");
  if (id == "does_raise_budget")
    return T_("approval_note_does_raise_budget", "Up to the new budget can be spent after this.");
  if (id == "does_schedule")
    return T_("approval_note_does_schedule",
              "The program runs at these times without asking you, within the limits named here, "
              "until it changes.");
  if (id == "does_scheduled")
    return T_("approval_note_does_scheduled",
              "The program’s schedule asks for your approval here.");
  if (id == "does_send_device")
    return T_("approval_note_does_send_device", "This goes to the device named here.");
  if (id == "does_send_enclave")
    return T_("approval_note_does_send_enclave", "This goes into the enclave named here.");
  if (id == "does_send_mail")
    return T_("approval_note_does_send_mail", "Approving sends this email.");
  if (id == "does_send_member")
    return T_("approval_note_does_send_member", "This goes to another member’s agent.");
  if (id == "does_send_reviewed")
    return T_("approval_note_does_send_reviewed",
              "The reviewer didn’t pass this. If you approve, it still needs any other approval it "
              "usually needs.");
  if (id == "does_set_record")
    return T_("approval_note_does_set_record",
              "This replaces every record that has this name and type.");
  if (id == "does_share_in")
    return T_("approval_note_does_share_in",
              "Another network can reach what is named here after this.");
  if (id == "does_share_out")
    return T_("approval_note_does_share_out", "Your device can reach another network after this.");
  if (id == "does_share_program")
    return T_("approval_note_does_share_program",
              "People who have the link see the program as it is now, not what you change later.");
  if (id == "does_straight")
    return T_("approval_note_does_straight",
              "Its traffic goes to the internet straight from its provider, who can see which "
              "addresses it reaches.");
  if (id == "does_support")
    return T_("approval_note_does_support", "Approving sends this message to support.");
  if (id == "does_unsubscribe")
    return T_("approval_note_does_unsubscribe",
              "This asks the list to stop its mail to the address the message came to. The list "
              "learns nothing else, not even your IP address.");
  if (id == "does_write_events")
    return T_("approval_note_does_write_events",
              "Approving writes the events whose switch is on, and none of the others.");
  if (id == "event_address")
    return aboutLine(
        T_("approval_note_event_address", "{}: the domain of this address isn’t valid."));
  if (id == "event_address_before")
    return aboutLine(T_("approval_note_event_address_before",
                        "{}, before the change: the domain of this address isn’t valid."));
  if (id == "event_hidden")
    return aboutLine(
        T_("approval_note_event_hidden", "{}: hidden characters are shown here as codes."));
  if (id == "event_hidden_before")
    return aboutLine(T_("approval_note_event_hidden_before",
                        "{}, before the change: hidden characters are shown here as codes."));
  if (id == "event_link")
    return T_("approval_note_event_link",
              "This event has a link that can be opened from a calendar app.");
  if (id == "event_link_host")
    return T_("approval_note_event_link_host",
              "This event has a link to a host whose name isn’t valid.");
  if (id == "event_link_unknown")
    return T_("approval_note_event_link_unknown",
              "This event has a link, and this device can’t tell where it leads.");
  if (id == "event_source_location")
    return T_("approval_note_event_source_location",
              "The location has a link that isn’t in the message the agent cites.");
  if (id == "event_source_title")
    return T_("approval_note_event_source_title",
              "The title isn’t in the message the agent cites.");
  if (id == "event_source_unread")
    return T_("approval_note_event_source_unread",
              "This device couldn’t read the message the agent cites.");
  if (id == "holder_reads")
    return T_("approval_note_holder_reads",
              "Whoever holds this machine could read everything your devices hold, by an attack no "
              "check can detect.");
  if (id == "holder_reads_mail")
    return T_("approval_note_holder_reads_mail",
              "Its holder could read every member’s mail it receives.");
  if (id == "host_international")
    return T_("approval_note_host_international",
              "This host name has special letters. It’s shown here in its encoded form.");
  if (id == "import_offline")
    return T_("approval_note_import_offline", "It runs in its own enclave, with no internet.");
  if (id == "import_online")
    return T_(
        "approval_note_import_online",
        "It runs in its own enclave and uses your network’s internet, like your other enclaves.");
  if (id == "import_reads_all")
    return T_(
        "approval_note_import_reads_all",
        "It can read your files, mail, calendar and history. It asks before it writes or sends.");
  if (id == "import_reads_repos")
    return T_("approval_note_import_reads_repos",
              "It can read your repos and history. It asks before it reads your mail, calendar, "
              "services or private files, and before it writes or sends.");
  if (id == "indexer_reads_mail")
    return T_("approval_note_indexer_reads_mail",
              "It will read every member’s incoming mail, and each mailbox that a member gives it "
              "access to.");
  if (id == "instead_device")
    return T_("approval_note_instead_device", "Approve it on another of your devices.");
  if (id == "instead_device_key")
    return T_("approval_note_instead_device_key",
              "Approve it on another of your devices, or add an approval key to this computer and "
              "approve it here.");
  if (id == "instead_git_list")
    return T_("approval_note_instead_git_list",
              "Another device can approve this, or add the repository yourself in Settings.");
  if (id == "instead_key")
    return T_("approval_note_instead_key",
              "Add an approval key to this computer, then approve it here.");
  if (id == "key_approves")
    return T_("approval_note_key_approves",
              "Your approval key on this computer approves this request.");
  if (id == "key_lasting")
    return T_("approval_note_key_lasting",
              "An unlock on this computer approves one act at a time. This request allows more "
              "than that. Your approval key on this computer approves this request.");
  if (id == "key_policy")
    return T_("approval_note_key_policy",
              "Your network’s rules don’t accept an unlock on this computer for this request. "
              "Your approval key on this computer approves this request.");
  if (id == "link_host")
    return T_("approval_note_link_host", "The host name in this link isn’t valid.");
  if (id == "link_unknown")
    return T_("approval_note_link_unknown", "This device can’t tell where this link leads.");
  if (id == "request_hidden")
    return T_("approval_note_request_hidden",
              "Hidden characters in this request are shown as codes.");
  if (id == "request_high_risk")
    return T_("approval_note_request_high_risk", "This request counts as high risk.");
  if (id == "request_long")
    return T_("approval_note_request_long",
              "This request is too long to show in full on this device.");
  if (id == "request_mismatch")
    return T_("approval_note_request_mismatch",
              "What this request shows doesn’t match what it would do.");
  if (id == "request_name")
    return T_("approval_note_request_name", "This device couldn’t check the name in this request.");
  if (id == "request_newer")
    return T_("approval_note_request_newer",
              "This version of the app can’t show the whole request.");
  if (id == "request_read_outside")
    return T_("approval_note_request_read_outside",
              "The agent read content from outside before it asked. That content may have told it "
              "to ask.");
  if (id == "request_sealed")
    return T_("approval_note_request_sealed", "This device couldn’t open part of this request.");
  if (id == "request_unread")
    return T_("approval_note_request_unread",
              "This device couldn’t read everything this request is about.");
  if (id == "runs_unwatched")
    return T_(
        "approval_note_runs_unwatched",
        "Nobody watches these runs. Your plan’s terms apply, and following them is up to you.");
  if (id == "support_files")
    return T_("approval_note_support_files", "The files in this message can’t be shown here.");
  if (id == "support_readers")
    return T_(
        "approval_note_support_readers",
        "URnetwork’s support, and the companies its disclosure names, will read this message.");
  if (id == "support_readers_person")
    return T_("approval_note_support_readers_person",
              "A person on URnetwork’s support team will read this message.");
  if (id == "support_readers_triage")
    return T_("approval_note_support_readers_triage",
              "A person on URnetwork’s support team, the AI agent and its model’s provider will "
              "read this message.");
  if (id == "unlock_lasting")
    return T_("approval_note_unlock_lasting",
              "An unlock on this computer approves one act at a time. This request allows more than "
              "that.");
  if (id == "unlock_policy")
    return T_("approval_note_unlock_policy",
              "Your network’s rules don’t accept an unlock on this computer for this request.");
  if (id == "unlock_policy_unread")
    return T_("approval_note_unlock_policy_unread",
              "This computer couldn’t read your network’s rules for this request.");
  if (id == "unlock_unshown")
    return T_("approval_note_unlock_unshown",
              "This computer can’t show all of this request, so it can’t approve it.");
  return {};
}

std::string ApprovalValueWords(const std::string& id) {
  if (id == "afterwards") return T_("approval_word_afterwards", "After the work that is running");
  if (id == "blocker") return T_("approval_word_blocker", "Blocking issue");
  if (id == "calendar_viewers")
    return T_("approval_word_calendar_viewers", "Anyone who can see this calendar");
  if (id == "crosses")
    return T_("approval_word_crosses", "A command on that device gets what this run holds");
  if (id == "from_container")
    return T_("approval_word_from_container", "It comes from a container in an enclave");
  if (id == "from_enclave") return T_("approval_word_from_enclave", "It comes from an enclave");
  if (id == "goes_on") return T_("approval_word_goes_on", "An agent goes on with this run");
  if (id == "internet_chosen")
    return T_("approval_word_internet_chosen", "Through the exits you chose");
  if (id == "internet_exits") return T_("approval_word_internet_exits", "Through URnetwork");
  if (id == "internet_none") return T_("approval_word_internet_none", "None");
  if (id == "internet_straight")
    return T_("approval_word_internet_straight", "Directly from its provider");
  if (id == "into_running")
    return T_("approval_word_into_running", "In the middle of the work that is running");
  if (id == "it_decides") return T_("approval_word_it_decides", "The other device decides");
  if (id == "major") return T_("approval_word_major", "Major issue");
  if (id == "new_session") return T_("approval_word_new_session", "New session");
  if (id == "new_task") return T_("approval_word_new_task", "As a new task");
  if (id == "no") return T_("approval_word_no", "No");
  if (id == "no_end") return T_("approval_word_no_end", "No end");
  if (id == "nobody") return T_("approval_word_nobody", "No one");
  if (id == "not_read") return T_("approval_word_not_read", "Couldn’t be read on this device");
  if (id == "other_text")
    return T_("approval_word_other_text",
              "Another version of the text, which can say something else");
  if (id == "own_data") return T_("approval_word_own_data", "Your own data in the service");
  if (id == "per_day") return T_("approval_word_per_day", "Each day");
  if (id == "per_month") return T_("approval_word_per_month", "Each month");
  if (id == "per_run") return T_("approval_word_per_run", "Each run");
  if (id == "program_not_trusted")
    return T_("approval_word_program_not_trusted", "You haven’t trusted this program");
  if (id == "reaches_people") return T_("approval_word_reaches_people", "It reaches other people");
  if (id == "read_outside")
    return T_("approval_word_read_outside", "The agent read content from outside");
  if (id == "reads_unseen")
    return T_("approval_word_reads_unseen", "URnetwork can’t see what this session reads");
  if (id == "record_unread")
    return T_("approval_word_record_unread", "The record of the agent’s work can’t be read");
  if (id == "same_program")
    return T_("approval_word_same_program",
              "Another session of the same app read content from outside");
  if (id == "scheduled")
    return T_("approval_word_scheduled", "The program’s schedule asks for your approval here");
  if (id == "session_folder") return T_("approval_word_session_folder", "The session’s own folder");
  if (id == "settings_changed")
    return T_("approval_word_settings_changed", "The agent’s settings changed");
  if (id == "unwatched")
    return T_("approval_word_unwatched", "Part of the agent’s work wasn’t recorded");
  if (id == "waits") return T_("approval_word_waits", "The task waits");
  if (id == "web_tool") return T_("approval_word_web_tool", "The agent used the web");
  if (id == "yes") return T_("approval_word_yes", "Yes");
  return {};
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

std::string ApprovalKeyWords(const std::string& key) {
  if (key == "unsupported")
    return T_("approval_key_no_security",
              "No security key with a fingerprint reader answered. Plug one in, then try again.");
  if (key == "locked_out")
    return T_("approval_key_locked_security",
              "The security key is locked after too many tries. Unlock it with its PIN, then try "
              "again.");
  if (key == "lost")
    return T_("approval_key_lost",
              "The approval key is gone from this device, so it can’t approve. Remove it on "
              "another device of yours that has an approval key, then add a new one here.");
  if (key == "refused")
    return T_("approval_key_refused", "Not confirmed. Nothing changed. You can try again.");
  return T_("approval_key_failed",
            "The approval key can’t be used right now. Nothing changed. Try again.");
}

std::string ApprovalUnlockWords(const std::string& unlock) {
  if (unlock.empty() || unlock == "UNLOCK_DECLINED" || unlock == "UNLOCK_ENDED" ||
      unlock == "UNLOCK_TIMED_OUT") {
    return {};
  }
  if (unlock == "UNLOCK_OTHER_ASKED")
    return T_("approval_unlock_other_asked",
              "Another program on this computer asked for an unlock at the same moment, so nothing "
              "was approved. Try again.");
  if (unlock == "UNLOCK_STILL_OPEN")
    return T_("unlock_still_open",
              "An earlier unlock prompt is still on the screen. Close it, then try again.");
  if (unlock == "UNLOCK_TOO_MANY")
    return T_("unlock_too_many",
              "Too many unlock prompts in a short time. Wait a few minutes, then try again.");
  if (unlock == "UNLOCK_CHANGED")
    return T_("settings_approvals_changed",
              "The item changed or could not be verified. Review the current list.");
  if (unlock == "UNLOCK_KEYS_LOST" || unlock == "UNLOCK_KEYS_LOST_OTHER")
    return T_("approval_unlock_keys_lost",
              "Nothing can be approved here while a network on this computer has lost its keys. "
              "Open or start it new first.");
  if (unlock == "UNLOCK_NO_KEY")
    return ApprovalKeyWords("unsupported");
  if (unlock == "UNLOCK_KEY_LOCKED")
    return ApprovalKeyWords("locked_out");
  if (unlock == "UNLOCK_NO_DISPLAY")
    return T_("unlock_no_display",
              "There is no screen here to ask you to unlock on. Sign in at the computer itself, "
              "then try again.");
  if (unlock == "UNLOCK_NO_AGENT")
    return T_("approval_unlock_no_agent",
              "Nothing on this desktop can ask for your password. Approve it on another of your "
              "devices.");
  if (unlock == "UNLOCK_NOT_SET_UP")
    return T_("unlock_not_set_up",
              "Your account on this computer has no password to unlock with. Set one in the "
              "system’s settings, then try again.");
  if (unlock == "UNLOCK_NEVER_ASKS")
    return T_("approval_unlock_never_asks",
              "This computer is set to allow this without asking you, so nothing was approved. Its "
              "administrator can change that.");
  // where our service is not installed, the banner that installs it stands over this
  if (unlock == "UNLOCK_NOT_INSTALLED" || unlock == "UNLOCK_UNSUPPORTED")
    return T_("approval_unlock_unsupported",
              "URnetwork can’t ask for an unlock on this computer. Approve it on another of your "
              "devices.");
  return T_("approval_unlock_failed",
            "The system’s unlock prompt failed, so nothing was approved. Try again.");
}

std::string ApprovalUnlockCode(const std::string& code) {
  if (code.empty()) return {};
  return Format(T_("approval_unlock_code",
                   "Your system’s prompt will show this code: {}. Unlock only if it matches."),
                code);
}

std::string ApprovalAskWords(const std::string& code, bool key) {
  std::string words = code.empty() ? "" : ApprovalUnlockCode(code);
  // no window of the system says that the key waits
  if (key) {
    words += words.empty() ? "" : "\n";
    words += T_("approval_key_touch", "Put your finger on the security key when it blinks.");
  }
  return words;
}

}  // namespace urnw::sidecar::settings
