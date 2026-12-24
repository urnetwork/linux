// SPDX-License-Identifier: MPL-2.0
#include "sidecar/support/SupportWords.hpp"

#include <glib.h>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/Sentence.hpp"

namespace urnw::sidecar::support {

std::string StatusWords(const std::string& status, const std::string& fixedVersion) {
  if (status == "received") return T_("support_status_received", "Received");
  if (status == "in_progress") return T_("support_status_in_progress", "In progress");
  if (status == "fixed") return T_("support_status_fixed", "Fixed");
  if (status == "fixed_in")
    return Format(T_("support_status_fixed_in", "Fixed in {}"), fixedVersion);
  if (status == "fixed_next") return T_("support_status_fixed_next", "Fixed, in the next version");
  if (status == "not_planned") return T_("support_status_not_planned", "Not planned");
  if (status == "closed") return T_("support_status_closed", "Closed");
  return {};
}

Tone StatusTone(const std::string& status) {
  if (status.rfind("fixed", 0) == 0) return Tone::Good;
  if (status == "received" || status == "in_progress") return Tone::Info;
  return Tone::Neutral;
}

std::string SenderWords(const std::string& sender) {
  if (sender == "support") return T_("support_urnetwork", "URnetwork support");
  if (sender == "agent") return T_("support_sent_by_agent", "sent by agent");
  if (sender == "agent_approved")
    return T_("support_sent_by_agent_approved", "sent by agent · approved by you");
  if (sender == "automatic") return T_("support_sent_automatically", "automatic report");
  return {};
}

std::string ClosedWords(const std::string& reason) {
  if (reason == "support_off")
    return T_("support_refused_off", "Your network has turned off messages to support.");
  if (reason == "paused")
    return T_("support_refused_paused", "Support has paused messages from your network.");
  return {};
}

std::string RefusalWords(const std::string& refusal) {
  if (refusal.empty()) return {};
  if (refusal == "support_off")
    return T_("support_refused_off", "Your network has turned off messages to support.");
  if (refusal == "support_paused")
    return T_("support_refused_paused", "Support has paused messages from your network.");
  if (refusal == "rate_limited")
    return T_("support_refused_rate", "You’ve sent a lot of messages. Try again later.");
  if (refusal == "support_queue_full")
    return T_("support_refused_queue",
              "Too many messages are waiting to be sent. Try again once some have gone.");
  if (refusal == "too_long")
    return T_("support_refused_long", "Your message is too long. Make it shorter.");
  if (refusal == "hidden_text")
    return T_("support_refused_hidden",
              "Your message holds hidden characters. Type it again without them.");
  if (refusal == "file_refused")
    return T_("support_image_refused", "A screenshot couldn’t be attached");
  if (refusal == "not_found")
    return T_("support_refused_not_found", "That item is no longer in your conversation.");
  if (refusal == "no_host" || refusal == "release_off")
    return T_("support_not_open", "Support isn’t open yet");
  // it may have gone, so the person looks before sending again
  if (refusal == "unknown")
    return T_("support_unreadable",
              "The answer couldn’t be read. Check the conversation before you send again.");
  return T_("support_refused", "Your message wasn’t sent");
}

std::string DayWords(int64_t atMillis) {
  if (atMillis <= 0) return {};
  const auto day = [](GDateTime* at) {
    return g_date_time_get_year(at) * 1000 + g_date_time_get_day_of_year(at);
  };
  g_autoptr(GDateTime) at = g_date_time_new_from_unix_local(atMillis / 1000);
  g_autoptr(GDateTime) now = g_date_time_new_now_local();
  if (!at || !now) return {};
  g_autoptr(GDateTime) before = g_date_time_add_days(now, -1);
  if (day(at) == day(now)) return T_("burner_today", "Today");
  if (day(at) == day(before)) return T_("burner_yesterday", "Yesterday");
  return InOwnDigits(LocalDate(atMillis / 1000));
}

}  // namespace urnw::sidecar::support
