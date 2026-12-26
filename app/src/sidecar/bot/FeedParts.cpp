// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/FeedParts.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

}  // namespace

Dot AgentDot(const std::string& state, bool retired) {
  if (retired) return Dot::Idle;
  if (state == "working") return Dot::Working;
  if (state == "waiting") return Dot::Waiting;
  if (state == "blocked") return Dot::Caution;
  if (state == "offline") return Dot::Offline;
  return Dot::Idle;
}

std::string AgentStateWords(const std::string& state, bool retired, bool stopped) {
  if (retired) return T_("bot_agent_retired", "Retired");
  if (stopped) return T_("bot_run_stopped", "Stopped");
  if (state == "working") return T_("bot_agent_status_working", "Working");
  if (state == "waiting") return T_("bot_agent_status_waiting", "Waiting");
  if (state == "idle") return T_("bot_agent_status_idle", "Idle");
  if (state == "blocked") return T_("bot_agent_status_blocked", "Blocked");
  if (state == "offline") return T_("bot_agent_status_offline", "Offline");
  return T_("bot_agent_status_unknown", "Unknown");
}

std::string UnverifiedWords(bool verified) {
  return verified ? std::string() : std::string(T_("bot_agents_unverified", "Unverified"));
}

std::string NamesText(const std::vector<std::string>& names) {
  std::string line;
  for (const std::string& name : names) {
    if (!line.empty()) line += ", ";
    line += InSentence(Shown(name));
  }
  return line;
}

std::string SenderName(const urnet::SidecarFeedRow& row) {
  return row.person ? std::string(T_("bot_agents_you", "You")) : Shown(row.agent_name);
}

std::string SenderName(const urnet::SidecarFeedReply& reply) {
  return reply.person ? std::string(T_("bot_agents_you", "You")) : Shown(reply.agent_name);
}

std::string MessageText(const std::string& text, bool withheld) {
  return withheld
             ? std::string(T_("bot_agents_message_withheld", "Withheld: the sender isn’t verified"))
             : Shown(text);
}

std::string ThreadFacts(const urnet::SidecarFeedRow& row) {
  std::string to = NamesText(ValuesOf(row.to_names));
  if (to.empty()) {
    to = row.person ? T_("bot_agents_all_agents", "All agents") : T_("bot_agents_you", "You");
  }
  return JoinFacts({Format(T_("bot_agents_goes_to", "To: {}"), to),
                    row.closed ? T_("bot_agents_closed", "Closed") : "",
                    UnverifiedWords(row.verified)});
}

ThreadSheet::ThreadSheet(Gtk::Widget& over, std::function<void()> retry, std::function<void()> left)
    : LiveSheet(over, T_("bot_agent_thread", "Thread"), std::move(left)) {
  read_.OnRetry(std::move(retry));
  column().append(read_);
}

void ThreadSheet::Show(const urnet::SidecarFeedRow* thread, const ReadView& view) {
  if (!thread) {
    read_.Show(view);
    return;
  }
  ReadView shown;
  shown.body = ReadBody::Content;
  read_.Show(shown);
  // drawn again only as it changes, so what is selected in it stays so
  const std::string digest =
      nlohmann::json(*thread).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  if (digest == digest_) return;
  digest_ = digest;
  while (auto* child = thread_.get_first_child()) thread_.remove(*child);
  thread_.append(*MakeNote(ThreadFacts(*thread)));
  AddMessage(SenderName(*thread), thread->verified, thread->at_millis,
             MessageText(thread->text, thread->withheld));
  const auto& replies = ValuesOf(thread->replies);
  // the replies between the first message and these are not read here
  const int64_t more = thread->reply_count - static_cast<int64_t>(replies.size());
  if (more > 0) {
    thread_.append(*MakeNote(Format(TN_("bot_agents_more_replies", "+{} more reply",
                                        "+{} more replies", static_cast<unsigned long>(more)),
                                    CountText(more))));
  }
  for (const auto& reply : replies) {
    AddMessage(SenderName(reply), reply.verified, reply.at_millis,
               MessageText(reply.text, reply.withheld));
  }
}

void ThreadSheet::AddMessage(const std::string& sender, bool verified, int64_t atMillis,
                             const std::string& text) {
  auto* message = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  message->append(*MakeWords(JoinFacts({sender, UnverifiedWords(verified), AgoText(atMillis)}),
                             "ur-sc-detail"));
  message->append(*MakeWords(text, "ur-sc-body", true));
  thread_.append(*message);
}

}  // namespace urnw::sidecar::bot
