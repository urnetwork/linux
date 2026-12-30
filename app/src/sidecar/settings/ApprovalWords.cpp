// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/ApprovalWords.hpp"

#include <cstdlib>

#include "DisplayText.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitRules.hpp"
#include "urnetwork_sdk.hpp"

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
  if (action == "agent_request") return T_("approval_act_agent_request", "Session request");
  if (action == "payment") return T_("approval_act_payment", "Make a payment");
  if (action == "restore") return T_("approval_act_restore", "Restore files");
  if (action == "mail_tls_unauthenticated")
    return T_("approval_act_mail_tls_unauthenticated", "Send mail to an unverified server");
  if (action == "assistant_use")
    return T_("approval_act_assistant_use", "Connect an assistant");
  if (action == "enclave_create") return T_("approval_act_enclave_create", "Create an enclave");
  if (action == "enclave_egress_direct")
    return T_("approval_act_enclave_egress_direct", "Direct internet for an enclave");
  if (action == "compute_budget_raise")
    return T_("approval_act_compute_budget_raise", "Raise a compute budget");
  if (action == "given_folder_change")
    return T_("approval_act_given_folder_change", "Change a file in a folder");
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
  if (action == "git_push") return T_("approval_act_git_push", "Push to a git host");
  if (action == "git_repository_use")
    return T_("approval_act_git_repository_use", "Use a git repository");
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
  if (kind == "agent_request") return T_("approval_act_agent_request", "Session request");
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

std::string ApprovalFieldLabel(const std::string& label, bool calendar) {
  if (!calendar) {
    if (label == "account") return T_("approval_field_account", "Account");
    if (label == "audience") return T_("approval_field_audience", "Who can open it");
    if (label == "description") return T_("approval_field_description", "Description");
  }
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
  if (label == "when_busy") return T_("approval_field_when_busy", "If the session is busy");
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
  if (label == "assistant") return T_("approval_field_assistant", "Assistant");
  if (label == "assistant_address") return T_("approval_field_assistant_address", "Address");
  if (label == "assistant_changes") return T_("approval_field_assistant_changes", "Changes");
  if (label == "assistant_code") return T_("approval_field_assistant_code", "Code");
  if (label == "assistant_days") return T_("approval_field_assistant_days", "Ends after days");
  if (label == "assistant_reads") return T_("approval_field_assistant_reads", "Reads");
  if (label == "assistant_site") return T_("approval_field_assistant_site", "Returns to");
  if (label == "enclave") return T_("approval_field_enclave", "Enclave");
  if (label == "size") return T_("approval_field_size", "Machine size");
  if (label == "provider") return T_("approval_field_provider", "Provider");
  if (label == "protection") return T_("approval_field_protection", "Protection");
  if (label == "region") return T_("approval_field_region", "Region");
  if (label == "price") return T_("approval_field_price", "Price");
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
  if (label == "public_name") return T_("approval_field_public_name", "Public name");
  if (label == "public_name_also")
    return T_("approval_field_public_name_also", "Also opens at");
  if (label == "signs_out") return T_("approval_field_signs_out", "Also signs out");
  if (label == "port_program") return T_("approval_field_port_program", "Program on the port");
  if (label == "strangers") return T_("approval_field_strangers", "Strangers can reach it");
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
  if (label == "address_ranges") return T_("approval_field_address_ranges", "Address ranges");
  if (label == "after_merge") return T_("approval_field_after_merge", "Only after the merge of");
  if (label == "allows") return T_("approval_field_allows", "Allows");
  if (label == "also_read") return T_("approval_field_also_read", "This session has also read");
  if (label == "app_mode") return T_("approval_field_app_mode", "What it is");
  if (label == "applies_to") return T_("approval_field_applies_to", "Applies to");
  if (label == "approved_before") return T_("approval_field_approved_before", "Approved before");
  if (label == "branch") return T_("approval_field_branch", "Branch");
  if (label == "branch_prefix")
    return T_("approval_field_branch_prefix", "Its branches start with");
  if (label == "catch_up") return T_("approval_field_catch_up", "Late start at most (minutes)");
  if (label == "checks") return T_("approval_field_checks", "Checks");
  if (label == "commands") return T_("approval_field_commands", "Commands");
  if (label == "commit_after") return T_("approval_field_commit_after", "Commit after the push");
  if (label == "commit_files") return T_("approval_field_commit_files", "Files to commit");
  if (label == "commit_now") return T_("approval_field_commit_now", "Commit there now");
  if (label == "commits") return T_("approval_field_commits", "The newest commits");
  if (label == "connects_from") return T_("approval_field_connects_from", "Connects from");
  if (label == "destination") return T_("approval_field_destination", "Pushes to");
  if (label == "disclosure") return T_("approval_field_disclosure", "Disclosure you accept");
  if (label == "does_first") return T_("approval_field_does_first", "First");
  if (label == "drafts_cost") return T_("approval_field_drafts_cost", "Extra cost per run");
  if (label == "drafts_model") return T_("approval_field_drafts_model", "Model for drafts");
  if (label == "due_after") return T_("approval_field_due_after", "Due after its start (minutes)");
  if (label == "enclave_for") return T_("approval_field_enclave_for", "Used for");
  if (label == "exits") return T_("approval_field_exits", "Exits");
  if (label == "featured") return T_("approval_field_featured", "From URnetwork’s list");
  if (label == "file_size") return T_("approval_field_file_size", "File size");
  if (label == "file_type") return T_("approval_field_file_type", "File type");
  if (label == "first_run") return T_("approval_field_first_run", "First run");
  if (label == "goal") return T_("approval_field_goal", "Goal");
  if (label == "history") return T_("approval_field_history", "With its history");
  if (label == "holds_agents") return T_("approval_field_holds_agents", "Agents");
  if (label == "holds_file_reads")
    return T_("approval_field_holds_file_reads", "Files read by agents");
  if (label == "holds_files") return T_("approval_field_holds_files", "Files");
  if (label == "holds_inputs") return T_("approval_field_holds_inputs", "Inputs");
  if (label == "holds_links") return T_("approval_field_holds_links", "Links between agents");
  if (label == "holds_messages") return T_("approval_field_holds_messages", "Messages");
  if (label == "holds_other") return T_("approval_field_holds_other", "Also in it");
  if (label == "holds_searches") return T_("approval_field_holds_searches", "Web searches");
  if (label == "holds_sessions") return T_("approval_field_holds_sessions", "Sessions");
  if (label == "holds_unread") return T_("approval_field_holds_unread", "Files no scan can read");
  if (label == "host_runs")
    return T_("approval_field_host_runs", "Changed files that the git host runs");
  if (label == "host_runs_more") return T_("approval_field_host_runs_more", "More such files");
  if (label == "idle_stop")
    return T_("approval_field_idle_stop", "Stops after idle time (minutes)");
  if (label == "import_formats") return T_("approval_field_import_formats", "What it holds");
  if (label == "import_repository")
    return T_("approval_field_import_repository", "Repository it works on");
  if (label == "import_source") return T_("approval_field_import_source", "Imported from");
  if (label == "import_version") return T_("approval_field_import_version", "Branch or tag");
  if (label == "later_sites")
    return T_("approval_field_later_sites", "Sites it may reach afterwards");
  if (label == "left_out") return T_("approval_field_left_out", "Left out");
  if (label == "left_out_private")
    return T_("approval_field_left_out_private", "Private runs left out");
  if (label == "licence") return T_("approval_field_licence", "Licence");
  if (label == "link_shows") return T_("approval_field_link_shows", "Anyone with the link sees");
  if (label == "local_port") return T_("approval_field_local_port", "Port on this device");
  if (label == "log_events") return T_("approval_field_log_events", "Events in the app’s log");
  if (label == "log_from") return T_("approval_field_log_from", "Log starts");
  if (label == "log_size") return T_("approval_field_log_size", "Log size");
  if (label == "log_to") return T_("approval_field_log_to", "Log ends");
  if (label == "may_call") return T_("approval_field_may_call", "May use services");
  if (label == "may_fetch") return T_("approval_field_may_fetch", "May read pages from");
  if (label == "may_finish") return T_("approval_field_may_finish", "May finish the branch");
  if (label == "may_mail") return T_("approval_field_may_mail", "May mail");
  if (label == "may_mail_domains")
    return T_("approval_field_may_mail_domains", "May mail anyone at");
  if (label == "may_use_git") return T_("approval_field_may_use_git", "May use git repositories");
  if (label == "may_write_calendars")
    return T_("approval_field_may_write_calendars", "May change calendars");
  if (label == "month_budget") return T_("approval_field_month_budget", "Monthly budget");
  if (label == "new_access") return T_("approval_field_new_access", "New: it may also use");
  if (label == "new_agents") return T_("approval_field_new_agents", "New or changed agents");
  if (label == "new_commits") return T_("approval_field_new_commits", "New commits");
  if (label == "older_commits")
    return T_("approval_field_older_commits", "Older commits not listed");
  if (label == "open_routes") return T_("approval_field_open_routes", "Some pages need no sign-in");
  if (label == "other_network") return T_("approval_field_other_network", "Other network");
  if (label == "pause_limit")
    return T_("approval_field_pause_limit", "Waits for your answer (minutes)");
  if (label == "plain_letters")
    return T_("approval_field_plain_letters", "Its name in plain letters");
  if (label == "port") return T_("approval_field_port", "Port");
  if (label == "practice") return T_("approval_field_practice", "How it finishes");
  if (label == "program") return T_("approval_field_program", "Program");
  if (label == "program_changed") return T_("approval_field_program_changed", "Program changed");
  if (label == "protocols") return T_("approval_field_protocols", "Protocols");
  if (label == "rating") return T_("approval_field_rating", "Rating (1–5)");
  if (label == "reaches") return T_("approval_field_reaches", "Can reach");
  if (label == "read_by") return T_("approval_field_read_by", "Read by");
  if (label == "ref_change") return T_("approval_field_ref_change", "What happens there");
  if (label == "remote") return T_("approval_field_remote", "Remote");
  if (label == "replaced_commits") return T_("approval_field_replaced_commits", "Commits replaced");
  if (label == "replaced_commits_at_least")
    return T_("approval_field_replaced_commits_at_least", "Commits replaced, at least");
  if (label == "repository") return T_("approval_field_repository", "Repository");
  if (label == "review_cost_most")
    return T_("approval_field_review_cost_most", "One check costs at most");
  if (label == "review_hold")
    return T_("approval_field_review_hold", "Reserved for two checks per run");
  if (label == "run_budget") return T_("approval_field_run_budget", "Budget per run");
  if (label == "runs_at") return T_("approval_field_runs_at", "When");
  if (label == "runs_every") return T_("approval_field_runs_every", "Runs every (hours)");
  if (label == "runs_on") return T_("approval_field_runs_on", "Runs on");
  if (label == "secrets_removed") return T_("approval_field_secrets_removed", "Secrets removed");
  if (label == "setting") return T_("approval_field_setting", "Setting");
  if (label == "setup_minutes")
    return T_("approval_field_setup_minutes", "Setup time limit in minutes");
  if (label == "setup_sites") return T_("approval_field_setup_sites", "Sites it needs for setup");
  if (label == "shares") return T_("approval_field_shares", "What is shared");
  if (label == "socket_name") return T_("approval_field_socket_name", "Answers as");
  if (label == "spend_limit") return T_("approval_field_spend_limit", "Spending limit");
  if (label == "support_item") return T_("approval_field_support_item", "Continues");
  if (label == "support_kind") return T_("approval_field_support_kind", "About");
  if (label == "tag") return T_("approval_field_tag", "Tag");
  if (label == "target_branch") return T_("approval_field_target_branch", "Target branch");
  if (label == "template") return T_("approval_field_template", "Template");
  if (label == "template_files") return T_("approval_field_template_files", "Files");
  if (label == "time_zone") return T_("approval_field_time_zone", "Time zone");
  if (label == "timing") return T_("approval_field_timing", "Timing");
  if (label == "turned_off") return T_("approval_field_turned_off", "Turned off");
  if (label == "turned_on") return T_("approval_field_turned_on", "Turned on");
  if (label == "visitor_pays") return T_("approval_field_visitor_pays", "Visitors pay for data");
  if (label == "was") return T_("approval_field_was", "Until now");
  if (label == "weight") return T_("approval_field_weight", "Share of connections (weight)");
  if (label == "widens") return T_("approval_field_widens", "New in this approval");
  if (label == "worked") return T_("approval_field_worked", "The fix works");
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

std::string SignsOutWords(const std::string& id, const std::string& device,
                          const std::string& day, int64_t count, int64_t days) {
  const bool one = !device.empty() && !day.empty();
  if (id == "signs_out_browser" && one)
    return Format(T_("approval_note_signs_out_browser",
                     "This also signs out {0}, last used on {1}."),
                  InSentence(device), InSentence(day));
  if (id == "signs_out_their_browser" && one)
    return Format(T_("approval_note_signs_out_their_browser",
                     "This also signs out their browser {0}, last used on {1}."),
                  InSentence(device), InSentence(day));
  if (count <= 0 || days <= 0) return {};
  if (id == "signs_out_browsers")
    return Format(TN_("approval_note_signs_out_browsers",
                      "This also signs out {0} browser you haven't used for {1} days.",
                      "This also signs out {0} browsers you haven't used for {1} days.", count),
                  CountText(count), CountText(days));
  if (id == "signs_out_their_browsers")
    return Format(TN_("approval_note_signs_out_their_browsers",
                      "This also signs out {0} browser they haven't used for {1} days.",
                      "This also signs out {0} browsers they haven't used for {1} days.", count),
                  CountText(count), CountText(days));
  return {};
}

std::string ApprovalNoteWords(const std::string& id, const std::string& line,
                              const std::string& device, const std::string& time) {
  const auto aboutLine = [&line](const char* words) {
    return line.empty() ? std::string() : Format(words, InSentence(line));
  };
  // without the device or the time that it asks for, the core's own sentence stands
  const auto aboutAct = [&](const char* words) {
    const bool asksTime = std::string_view(words).find("{1}") != std::string_view::npos;
    if (device.empty() || (asksTime && time.empty())) return std::string();
    return Format(words, InSentence(device), InSentence(time));
  };
  if (id == "act_done")
    return aboutAct(T_("approval_note_act_done",
                       "{0} already did exactly this action ({1}), before the session went on "
                       "here. If you approve, it happens again."));
  if (id == "act_done_similar")
    return aboutAct(T_("approval_note_act_done_similar",
                       "{0} already did an action of this kind ({1}), before the session went on "
                       "here. This may be the same one. If you approve, it can happen twice."));
  if (id == "act_offline")
    return aboutAct(T_("approval_note_act_offline",
                       "{} was offline when you went on here. It may have done this already."));
  if (id == "act_uncertain")
    return aboutAct(T_("approval_note_act_uncertain",
                       "{0} already tried exactly this action ({1}), and it isn’t certain that it "
                       "failed. If you approve, it can happen twice."));
  if (id == "act_uncertain_similar")
    return aboutAct(T_("approval_note_act_uncertain_similar",
                       "{0} already tried an action of this kind ({1}), and it isn’t certain that "
                       "it failed. This may be the same one. If you approve, it can happen "
                       "twice."));
  if (id == "act_unconfirmed")
    return aboutAct(T_("approval_note_act_unconfirmed",
                       "{0} already started exactly this action ({1}), and its result isn’t known. "
                       "It may already have happened. If you approve, it can happen twice."));
  if (id == "act_unconfirmed_similar")
    return aboutAct(T_("approval_note_act_unconfirmed_similar",
                       "{0} already started an action of this kind ({1}), and its result isn’t "
                       "known. This may be the same one. If you approve, it can happen twice."));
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
  if (id == "check_always")
    return T_("approval_note_check_always", "Requests like this always come to you.");
  if (id == "check_asked_before")
    return T_("approval_note_check_asked_before",
              "You were asked about something else in this run already.");
  if (id == "check_asks")
    return T_("approval_note_check_asks", "This wasn’t approved automatically.");
  if (id == "check_attached")
    return T_("approval_note_check_attached",
              "It gives work to a session of another harness on one of your devices.");
  if (id == "check_budget")
    return T_("approval_note_check_budget",
              "Its budget is above what can be approved automatically.");
  if (id == "check_calendar_shared")
    return T_("approval_note_check_calendar_shared", "Other people may see this calendar.");
  if (id == "check_continues")
    return T_("approval_note_check_continues", "It continues an earlier run.");
  if (id == "check_copied")
    return T_("approval_note_check_copied",
              "Where it goes may have been copied from content somebody else wrote.");
  if (id == "check_crosses")
    return T_("approval_note_check_crosses",
              "It moves something between your private data and an enclave.");
  if (id == "check_event_link")
    return T_("approval_note_check_event_link", "An event holds a suspicious link.");
  if (id == "check_file") return T_("approval_note_check_file", "It names a file.");
  if (id == "check_hidden")
    return T_("approval_note_check_hidden", "It contains characters that can’t be seen.");
  if (id == "check_instructions")
    return T_("approval_note_check_instructions",
              "What the agent read may hold instructions hidden for it.");
  if (id == "check_limit")
    return T_("approval_note_check_limit", "Automatic approvals have reached their limit for now.");
  if (id == "check_marked")
    return T_("approval_note_check_marked",
              "You said that requests like this one should come to you.");
  if (id == "check_member")
    return T_("approval_note_check_member", "It reaches another member’s agent, enclave or inbox.");
  if (id == "check_new_destination")
    return T_("approval_note_check_new_destination", "It goes somewhere you haven’t used before.");
  if (id == "check_not_acknowledged")
    return T_("approval_note_check_not_acknowledged",
              "To use automatic approvals, first read and acknowledge their text under "
              "Disclosures.");
  if (id == "check_other")
    return T_("approval_note_check_other", "It has a reason this version of the app can’t show.");
  if (id == "check_own_definition")
    return T_("approval_note_check_own_definition",
              "It uses a service connection you defined yourself.");
  if (id == "check_people") return T_("approval_note_check_people", "It reaches other people.");
  if (id == "check_read_missing")
    return T_("approval_note_check_read_missing",
              "This device no longer has everything the agent read.");
  if (id == "check_secret")
    return T_("approval_note_check_secret", "It may contain a password, a key or another secret.");
  if (id == "check_session")
    return T_("approval_note_check_session",
              "It opens a session that takes commands until it is closed.");
  if (id == "check_support_private")
    return T_("approval_note_check_support_private", "It would send private data to support.");
  if (id == "check_support_tee")
    return T_("approval_note_check_support_tee",
              "Your agents only work in private, and support would read this.");
  if (id == "check_unavailable")
    return T_("approval_note_check_unavailable",
              "Automatic approvals don’t work on this device at the moment.");
  if (id == "check_unclassified")
    return T_("approval_note_check_unclassified",
              "It isn’t known what this call to the service does.");
  if (id == "disclosure_missing")
    return T_("approval_note_disclosure_missing",
              "This device couldn’t show a disclosure that belongs to this request.");
  if (id == "does_admit_device")
    return T_("approval_note_does_admit_device",
              "The new device gets access to your network. Approve only if it shows the same "
              "safety number.");
  if (id == "does_admit_browser")
    return T_("approval_note_does_admit_browser",
              "This is a browser. While ur.io is open in it, the code that the site sends can act "
              "for the person who uses it, and can let in other devices that keep their access.");
  if (id == "does_prompt_agent")
    return T_("approval_note_does_prompt_agent",
              "This device can give that one session tasks and stop them. The session reads and "
              "changes the files it can use now, for this person too. What their tasks cost "
              "stops at the limit here, and none of them uses a plan of yours. For them it "
              "opens no web page, mail, calendar, connected service or shell, starts no other "
              "agent, and writes nothing where others in your team can read it. This person "
              "gets an answer only after you read it and send it. The files it changes stay, "
              "and you or your agents may run them later. What this person writes stays in the "
              "session too, and its agents read it at your next task there.");
  if (id == "does_see_agent")
    return T_("approval_note_does_see_agent",
              "This device can see whether that one session works or waits, and nothing of what "
              "it works on.");
  if (id == "does_attached_task")
    return T_("approval_note_does_attached_task",
              "The whole task goes to a session on that device. It runs on your plan, with that "
              "device’s permissions.");
  if (id == "does_call_service")
    return T_("approval_note_does_call_service",
              "This goes to a service you connected, as your account.");
  if (id == "does_create_address")
    return T_("approval_note_does_create_address", "Approving creates this address.");
  if (id == "does_assistant_change")
    return T_("approval_note_does_assistant_change",
              "It can also change files, sessions and settings there without asking. What reaches "
              "other people still asks you.");
  if (id == "does_assistant_code")
    return T_("approval_note_does_assistant_code",
              "Approve only if your browser shows this code now. Somebody else who has the "
              "address can ask too.");
  if (id == "does_assistants_open")
    return T_("approval_note_does_assistants_open",
              "Claude, ChatGPT and other assistants can then ask to use your network through this "
              "cloud computer. You approve each one by itself.");
  if (id == "does_assistants_provider")
    return T_("approval_note_does_assistants_provider",
              "If this computer runs on Cathedral, URnetwork’s account key and Cathedral’s staff "
              "can run commands on it, so they could read what an assistant reads there.");
  if (id == "does_assistant_read")
    return T_("approval_note_does_assistant_read",
              "This assistant can read these parts of your network from now on, and its company "
              "gets what it reads.");
  if (id == "does_create_enclave")
    return T_("approval_note_does_create_enclave", "This creates a private machine in the cloud.");
  if (id == "does_delete_enclave")
    return T_("approval_note_does_delete_enclave",
              "The machine is destroyed with everything on it, and its settings are erased.");
  if (id == "does_delete_record")
    return T_("approval_note_does_delete_record",
              "This deletes every record that has this name and type.");
  if (id == "does_delete_ref")
    return T_("approval_note_does_delete_ref",
              "This push deletes a branch or a tag on the git host.");
  if (id == "does_expose")
    return T_("approval_note_does_expose",
              "The devices your network’s policy allows can reach what is named here, through "
              "the device named here.");
  if (id == "does_expose_internet")
    return T_("approval_note_does_expose_internet",
              "The devices your network’s policy allows can reach the internet through the "
              "device named here.");
  if (id == "does_expose_unnamed")
    return T_("approval_note_does_expose_unnamed",
              "The request doesn’t say which machine this port is on. It can be any machine that "
              "the device named here reaches.");
  if (id == "does_finish_work")
    return T_("approval_note_does_finish_work",
              "Approving merges and pushes this work as the plan here says.");
  if (id == "does_git_cloud")
    return T_("approval_note_does_git_cloud",
              "Agents on your cloud computers can read this repository from now on. What they read "
              "there can reach the internet.");
  if (id == "does_given_folder_delete")
    return T_("approval_note_does_given_folder_delete",
              "Approving deletes this file. Sidecar keeps no copy of it.");
  if (id == "does_given_folder_replace")
    return T_("approval_note_does_given_folder_replace",
              "Approving replaces what is in this file now. Sidecar keeps no copy of it.");
  if (id == "does_start_device")
    return T_("approval_note_does_start_device",
              "An agent starts on the device named here. It works with that device’s files and "
              "programs until the task is done.");
  if (id == "does_start_enclave")
    return T_("approval_note_does_start_enclave",
              "An agent starts in the enclave named here. It works with that enclave’s files and "
              "programs until the task is done.");
  if (id == "does_git_away")
    return T_("approval_note_does_git_away",
              "A cloud computer needs this repository now. Your SSH key stays on your devices, "
              "and none of them answered. Keep the app open after you approve.");
  if (id == "does_git_list")
    return T_("approval_note_does_git_list",
              "Your agents can read this repository from now on, until you remove it from your "
              "list. Each push still asks you.");
  if (id == "does_git_run")
    return T_("approval_note_does_git_run",
              "This repository is on your list, but you didn’t choose it for this scheduled "
              "program. Approving allows it for this run. To allow it for every run, change the "
              "program’s schedule.");
  if (id == "does_git_session")
    return T_("approval_note_does_git_session",
              "This repository is on your list, but the session has read text from outside, which "
              "can mislead an agent. Approving allows it for this session.");
  if (id == "does_git_use")
    return T_("approval_note_does_git_use", "An agent asks to use the git repository named here.");
  if (id == "does_host_runs")
    return T_("approval_note_does_host_runs",
              "It changes files that tell the git host what to run.");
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
  if (id == "does_mail_again")
    return T_("approval_note_does_mail_again",
              "After this, agents can send email from this address to these addresses outside "
              "your network without asking you again, unless they have read text from outside. "
              "Approving with a computer’s unlock allows this email only.");
  if (id == "does_mail_unverified")
    return T_("approval_note_does_mail_unverified",
              "Mail to this domain is sent even though its server can’t prove who it is. Someone "
              "in between could read it.");
  if (id == "does_manage_agents")
    return T_("approval_note_does_manage_agents",
              "This device can give tasks to the sessions there, steer them and stop them. "
              "They spend their sponsor’s budget. It can’t start new sessions or open a "
              "shell.");
  if (id == "does_move_tag")
    return T_("approval_note_does_move_tag", "This push moves a tag that the git host has now.");
  if (id == "does_open_address")
    return T_("approval_note_does_open_address",
              "The agent put this address together itself. The site gets the whole address, with "
              "anything the agent wrote into it.");
  if (id == "does_own_cloud")
    return T_("approval_note_does_own_cloud", "Your own cloud account is billed for it.");
  if (id == "does_price_unknown")
    return T_("approval_note_does_price_unknown", "Its price isn’t known here.");
  if (id == "does_push")
    return T_("approval_note_does_push", "Approving sends this push to the git host, once.");
  if (id == "does_push_again")
    return T_("approval_note_does_push_again", "This session has asked for this same push before.");
  if (id == "does_raise_budget")
    return T_("approval_note_does_raise_budget", "Up to the new budget can be spent after this.");
  if (id == "does_receive_mail")
    return T_("approval_note_does_receive_mail",
              "This device receives your network’s mail after this.");
  if (id == "does_recover_ask")
    return T_("approval_note_does_recover_ask",
              "Somebody used this person’s recovery code. Ask them in another way whether it "
              "was them.");
  if (id == "does_recover_cosign")
    return T_("approval_note_does_recover_cosign",
              "The new device gets in once three days have passed and enough admins have "
              "signed, unless an Owner or another device of this person stops it.");
  // without the time the core's own sentence stands
  if (id == "does_recover_from")
    return time.empty() ? std::string()
                        : Format(T_("approval_note_does_recover_from",
                                    "The device can get in from {}."),
                                 InSentence(time));
  if (id == "does_recover_mine")
    return T_("approval_note_does_recover_mine",
              "Somebody used your recovery code. If it wasn’t you, it has to be stopped before "
              "the device gets in.");
  if (id == "does_recover_owner")
    return T_("approval_note_does_recover_owner",
              "The new device gets in three days after the recovery started, unless an Owner or "
              "another device of this person stops it.");
  if (id == "does_recover_refused")
    return T_("approval_note_does_recover_refused",
              "This recovery was stopped, so this device doesn’t accept the new device. Until you "
              "remove the new device, this device gets no more changes to your network.");
  if (id == "does_recover_same_code")
    return T_("approval_note_does_recover_same_code",
              "This device got in with one of this person’s recovery codes, so denying doesn’t "
              "stop this recovery. The new device then also needs an admin’s signature. Another "
              "Owner can stop it, or a device of this person that got in another way.");
  if (id == "does_recover_signed")
    return T_("approval_note_does_recover_signed",
              "The new device gets in once three days have passed and enough admins have "
              "signed, unless an Owner or an admin stops it.");
  if (id == "does_replace_commits")
    return T_("approval_note_does_replace_commits",
              "This push replaces commits that the git host has now.");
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
  if (id == "does_calendar_session")
    return T_("approval_note_does_calendar_session",
              "If every switch is on, your yes also holds for the rest of this session on this "
              "calendar account. An event with other people in it still waits for you each time.");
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
  // the price itself stands under it
  if (id == "import_price")
    return T_("approval_note_import_price", "It runs on a model with this price.");
  if (id == "import_price_unread")
    return T_("approval_note_import_price_unread", "This device can’t read its model’s price.");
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
  if (id == "instead_budget")
    return T_("approval_note_instead_budget",
              "Another device can approve this, or raise the budget yourself in a terminal: ur "
              "compute budget raise.");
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
  if (id == "instead_rules_file")
    return T_("approval_note_instead_rules_file",
              "Another device can approve this, or change the file yourself.");
  if (id == "key_approves")
    return T_("approval_note_key_approves",
              "Your approval key on this computer approves this request.");
  if (id == "key_lasting")
    return T_("approval_note_key_lasting",
              "This request lasts or allows more than one act. An unlock on this computer approves "
              "that only if you started it here yourself. Your approval key on this computer "
              "approves this request.");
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
  if (id == "support_image")
    return T_("approval_note_support_image",
              "An image in this message can hold more than you see, such as a comment. That is "
              "sent too, and isn’t shown here.");
  if (id == "support_readers")
    return T_(
        "approval_note_support_readers",
        "URnetwork’s support, and the companies its disclosure names, will read this message.");
  if (id == "support_readers_own")
    return T_("approval_note_support_readers_own",
              "A person on URnetwork’s support team and an AI agent on our own machines will read "
              "this message.");
  if (id == "support_readers_person")
    return T_("approval_note_support_readers_person",
              "A person on URnetwork’s support team will read this message.");
  if (id == "support_readers_triage")
    return T_("approval_note_support_readers_triage",
              "A person on URnetwork’s support team, the AI agent and its model’s provider will "
              "read this message.");
  if (id == "unlock_lasting")
    return T_("approval_note_unlock_lasting",
              "This request lasts or allows more than one act. An unlock on this computer approves "
              "that only if you started it here yourself.");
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
  if (id == "all_work")
    return T_("approval_word_all_work",
              "All work in this repository from now on, until you revoke it");
  if (id == "any_account")
    return T_("approval_word_any_account", "Anyone with a URnetwork account");
  if (id == "any_connection")
    return T_("approval_word_any_connection",
              "Any encrypted connection, without URnetwork’s sign-in");
  if (id == "asks_later") return T_("approval_word_asks_later", "It asks later");
  if (id == "blocker") return T_("approval_word_blocker", "Blocking issue");
  if (id == "bug") return T_("approval_word_bug", "Problem");
  if (id == "calendar_viewers")
    return T_("approval_word_calendar_viewers", "Anyone who can see this calendar");
  if (id == "cheapest_by")
    return T_("approval_word_cheapest_by",
              "As cheaply as possible by the deadline; work may wait for a lower price");
  if (id == "chosen_for_you") return T_("approval_word_chosen_for_you", "chosen automatically");
  if (id == "conflict") return T_("approval_word_conflict", "Conflict to resolve");
  if (id == "crosses")
    return T_("approval_word_crosses", "A command on that device gets what this run holds");
  if (id == "draft_settings")
    return T_("approval_word_draft_settings",
              "Only draft settings change. Your schedule stays the same and nothing runs now.");
  if (id == "every_day") return T_("approval_word_every_day", "Every day");
  if (id == "everyone") return T_("approval_word_everyone", "Public");
  if (id == "feature") return T_("approval_word_feature", "Idea");
  if (id == "fix_check") return T_("approval_word_fix_check", "Check of a fix");
  if (id == "friday") return T_("approval_word_friday", "Friday");
  if (id == "from_assistant")
    return T_("approval_word_from_assistant", "An assistant outside URnetwork asks");
  if (id == "from_container")
    return T_("approval_word_from_container", "It comes from a container in an enclave");
  if (id == "assistant_also_changes")
    return T_("approval_word_assistant_also_changes", "Also changes things");
  if (id == "assistant_files")
    return T_("approval_word_assistant_files", "Files and repositories");
  if (id == "assistant_mail")
    return T_("approval_word_assistant_mail", "Mail and calendar");
  if (id == "assistant_network")
    return T_("approval_word_assistant_network", "Devices and network");
  if (id == "assistant_reads_only")
    return T_("approval_word_assistant_reads_only", "Only reads");
  if (id == "assistant_sessions")
    return T_("approval_word_assistant_sessions", "Sessions and agents");
  if (id == "from_enclave") return T_("approval_word_from_enclave", "It comes from an enclave");
  if (id == "goes_on") return T_("approval_word_goes_on", "An agent goes on with this run");
  if (id == "in_enclave") return T_("approval_word_in_enclave", "Enclave");
  if (id == "in_tee") return T_("approval_word_in_tee", "in a TEE");
  if (id == "in_tee_holder") return T_("approval_word_in_tee_holder", "in a TEE, holder known");
  if (id == "internet_chosen")
    return T_("approval_word_internet_chosen", "Through the exits you chose");
  if (id == "internet_exits") return T_("approval_word_internet_exits", "Through URnetwork");
  if (id == "internet_listed")
    return T_("approval_word_internet_listed", "Only the sites listed here");
  if (id == "internet_none") return T_("approval_word_internet_none", "None");
  if (id == "internet_straight")
    return T_("approval_word_internet_straight", "Directly from its provider");
  if (id == "into_running")
    return T_("approval_word_into_running", "In the middle of the work that is running");
  if (id == "invited") return T_("approval_word_invited", "Invited accounts");
  if (id == "it_decides") return T_("approval_word_it_decides", "The other device decides");
  if (id == "major") return T_("approval_word_major", "Major issue");
  if (id == "may_answer") return T_("approval_word_may_answer", "Answer connections to this name");
  if (id == "may_connect") return T_("approval_word_may_connect", "Connect to it");
  if (id == "may_prompt_agent")
    return T_("approval_word_may_prompt_agent", "Give the session tasks and stop them");
  if (id == "may_publish") return T_("approval_word_may_publish", "Publish at this address");
  if (id == "may_route") return T_("approval_word_may_route", "Carry traffic to these addresses");
  if (id == "may_run_agents")
    return T_("approval_word_may_run_agents", "Start and answer agents there");
  if (id == "may_see_agent")
    return T_("approval_word_may_see_agent", "See whether the session works or waits");
  if (id == "merge_push") return T_("approval_word_merge_push", "Merge and push");
  if (id == "monday") return T_("approval_word_monday", "Monday");
  if (id == "network_members")
    return T_("approval_word_network_members", "Members of your network");
  if (id == "new_session") return T_("approval_word_new_session", "New session");
  if (id == "new_task") return T_("approval_word_new_task", "As a new task");
  if (id == "no") return T_("approval_word_no", "No");
  if (id == "no_end") return T_("approval_word_no_end", "No end");
  if (id == "nobody") return T_("approval_word_nobody", "No one");
  if (id == "none") return T_("approval_word_none", "None");
  if (id == "not_in_tee")
    return T_("approval_word_not_in_tee", "not in a TEE: the provider can read this");
  if (id == "not_read") return T_("approval_word_not_read", "Couldn’t be read on this device");
  if (id == "nothing_first")
    return T_("approval_word_nothing_first", "Nothing: it is up to date and has no conflict");
  if (id == "off") return T_("approval_word_off", "Off");
  if (id == "on_device") return T_("approval_word_on_device", "on the device that runs it");
  if (id == "on_time") return T_("approval_word_on_time", "On time");
  if (id == "once") return T_("approval_word_once", "Once");
  if (id == "other_text")
    return T_("approval_word_other_text",
              "Another version of the text, which can say something else");
  if (id == "other_topic") return T_("approval_word_other_topic", "Other");
  if (id == "own_data") return T_("approval_word_own_data", "Your own data in the service");
  if (id == "own_pulls")
    return T_("approval_word_own_pulls",
              "Only by its own pull requests, never straight to the default branch");
  if (id == "per_day") return T_("approval_word_per_day", "Each day");
  if (id == "per_month") return T_("approval_word_per_month", "Each month");
  if (id == "per_run") return T_("approval_word_per_run", "Each run");
  if (id == "picture") return T_("approval_word_picture", "Picture");
  if (id == "praise") return T_("approval_word_praise", "Praise");
  if (id == "program_not_trusted")
    return T_("approval_word_program_not_trusted", "You haven’t trusted this program");
  if (id == "program_part") return T_("approval_word_program_part", "The part for one goal");
  if (id == "program_whole") return T_("approval_word_program_whole", "The whole program");
  if (id == "pull_opened") return T_("approval_word_pull_opened", "Open a pull request");
  if (id == "pull_updated") return T_("approval_word_pull_updated", "Update the pull request");
  if (id == "push_asks") return T_("approval_word_push_asks", "Each push still asks you");
  if (id == "question") return T_("approval_word_question", "Question");
  if (id == "reaches_people") return T_("approval_word_reaches_people", "It reaches other people");
  if (id == "read_by_own")
    return T_("approval_word_read_by_own",
              "A person at URnetwork, and an AI agent on our own machines");
  if (id == "read_by_person") return T_("approval_word_read_by_person", "A person at URnetwork");
  if (id == "read_by_triage")
    return T_("approval_word_read_by_triage",
              "A person at URnetwork, and an AI model that sorts messages");
  if (id == "read_outside")
    return T_("approval_word_read_outside", "The agent read content from outside");
  if (id == "reads_unseen")
    return T_("approval_word_reads_unseen", "URnetwork can’t see what this session reads");
  if (id == "record_unread")
    return T_("approval_word_record_unread", "The record of the agent’s work can’t be read");
  if (id == "ref_adds") return T_("approval_word_ref_adds", "New commits are added");
  if (id == "ref_deletes") return T_("approval_word_ref_deletes", "Deleted there");
  if (id == "ref_moves") return T_("approval_word_ref_moves", "Moved to another commit");
  if (id == "ref_new") return T_("approval_word_ref_new", "New there");
  if (id == "ref_replaces") return T_("approval_word_ref_replaces", "Commits there are replaced");
  if (id == "review") return T_("approval_word_review", "Review");
  if (id == "runs_agents") return T_("approval_word_runs_agents", "Running agents");
  if (id == "runs_search")
    return T_("approval_word_runs_search",
              "Searching your network’s data, of which it holds a copy");
  if (id == "same_family")
    return T_("approval_word_same_family", "Same family as the worker: no other is allowed here");
  if (id == "same_program")
    return T_("approval_word_same_program",
              "Another session of the same app read content from outside");
  if (id == "saturday") return T_("approval_word_saturday", "Saturday");
  if (id == "scheduled")
    return T_("approval_word_scheduled", "The program’s schedule asks for your approval here");
  if (id == "security") return T_("approval_word_security", "Security");
  if (id == "session_folder") return T_("approval_word_session_folder", "The session’s own folder");
  if (id == "settings_changed")
    return T_("approval_word_settings_changed", "The agent’s settings changed");
  if (id == "share_preview")
    return T_("approval_word_share_preview",
              "Its name, description, number of agents and date, and your network’s name");
  if (id == "signed_link") return T_("approval_word_signed_link", "Anyone with the signed link");
  if (id == "sunday") return T_("approval_word_sunday", "Sunday");
  if (id == "tee_platform")
    return T_("approval_word_tee_platform",
              "in a TEE with the provider’s own code inside: you trust the provider");
  if (id == "template_install")
    return T_("approval_word_template_install", "Installs the template in the repository");
  if (id == "template_update")
    return T_("approval_word_template_update", "Updates the template in the repository");
  if (id == "text_file") return T_("approval_word_text_file", "Text");
  if (id == "thursday") return T_("approval_word_thursday", "Thursday");
  if (id == "tuesday") return T_("approval_word_tuesday", "Tuesday");
  if (id == "unwatched")
    return T_("approval_word_unwatched", "Part of the agent’s work wasn’t recorded");
  if (id == "update_first") return T_("approval_word_update_first", "Brought up to date first");
  if (id == "verified_members")
    return T_("approval_word_verified_members", "Members with a verified device");
  if (id == "visitors_asked") return T_("approval_word_visitors_asked", "Ask");
  if (id == "visitors_required") return T_("approval_word_visitors_required", "Required");
  if (id == "waits") return T_("approval_word_waits", "The task waits");
  if (id == "web_site") return T_("approval_word_web_site", "Web site");
  if (id == "web_tool") return T_("approval_word_web_tool", "The agent used the web");
  if (id == "wednesday") return T_("approval_word_wednesday", "Wednesday");
  if (id == "yes") return T_("approval_word_yes", "Yes");
  return {};
}

std::string ApprovalOperation(const std::string& operation) {
  if (operation == "add") return T_("approval_event_add", "Add");
  if (operation == "change") return T_("approval_event_change", "Change");
  if (operation == "remove") return T_("approval_event_remove", "Remove");
  return operation;
}

std::string ApprovalRetiredWords() { return T_("approval_retired", "No longer waited for"); }

std::string ApprovalEndedWords() {
  return T_("approval_outcome_ended", "The run had already ended. Nothing was done.");
}

std::string ApprovalOutcome(const std::string& outcome, const std::string& text,
                            const std::string& closed) {
  if (outcome.empty())
    return closed == "changed"
               ? T_("settings_approvals_changed",
                    "The item changed or could not be verified. Review the current list.")
               : "";
  if (outcome == "done") return T_("settings_approvals_recorded", "Decision recorded");
  if (outcome == urnet::SidecarApprovalsOutcomeEnded) return ApprovalEndedWords();
  if (outcome == urnet::SidecarApprovalsOutcomeUnsent)
    return T_("bot_run_approval_unsent", "You answered, but your answer hasn’t been sent yet");
  if (outcome == urnet::SidecarApprovalsOutcomeFiles)
    return T_("approval_files_first", "Open each file before you approve.");
  // the page of the removal says it, and opens at once
  if (outcome == urnet::SidecarApprovalsOutcomeLosesFiles) return {};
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

std::string UnlockWayWords(const std::string& way) {
  if (way == urnet::SidecarUnlockWayDevice)
    return T_("unlock_way_device", "Approve it on another of your devices.");
  if (way == urnet::SidecarUnlockWayPackage)
    return T_("unlock_way_package",
              "Install the URnetwork package for your system. It adds the part that asks for your "
              "password.");
  if (way == urnet::SidecarUnlockWayPassword)
    return T_("unlock_way_password",
              "Give your account on this computer a password in the system’s settings.");
  if (way == urnet::SidecarUnlockWayTerminal)
    return T_("unlock_way_terminal",
              "Open a terminal and run ur approve. It asks for your password there.");
  if (way == urnet::SidecarUnlockWayHere)
    return T_("unlock_way_here", "Sign in at this computer’s own screen and approve it there.");
  if (way == urnet::SidecarUnlockWayKey)
    return T_("unlock_way_key",
              "Add an approval key to this device, for example a security key.");
  if (way == urnet::SidecarUnlockWayBrowser)
    return T_("unlock_way_browser",
              "Open ur.io in this computer’s browser and sign in. Let the browser in here, then "
              "approve it there.");
  return {};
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

std::string SignsOutText(const std::string& hint) {
  if (hint == urnet::SidecarSignOutHintEnds)
    return T_("other_device_signs_out",
              "It’s also signed out of URnetwork. Its VPN and providing stop until you sign in "
              "there again.");
  if (hint == urnet::SidecarSignOutHintUnless)
    return T_("other_device_signs_out_unless",
              "It’s also signed out of URnetwork, unless you’ve set up Sidecar there again. Its "
              "VPN and providing then stop until you sign in there again.");
  return {};
}

}  // namespace urnw::sidecar::settings
