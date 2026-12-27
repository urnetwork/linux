// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/ComposeWords.hpp"

#include "I18n.hpp"
#include "sidecar/LimitWords.hpp"
#include "sidecar/burner/BurnerParts.hpp"

namespace urnw::sidecar::burner {
namespace {

std::string DelayText(int64_t hours, int64_t minutes) {
  if (hours == 0)
    return Format(T_("provider_connected_duration_minutes", "{}m"), CountText(minutes));
  return Format(T_("provider_connected_duration_hours", "{0}h {1}m"), CountText(hours),
                CountText(minutes));
}

// the time today, else with its date
std::string RetryText(int64_t millis) {
  return TimeText(millis, "%F") == TimeText(g_get_real_time() / 1000, "%F") ? TimeText(millis, "%R")
                                                                            : DateTimeText(millis);
}

}  // namespace

Said SendLineText(const urnet::SidecarMailSendLine& line) {
  const std::string domain = AddressText(line.domain);
  if (line.kind == urnet::SidecarMailSendLineTooLarge) {
    return {Format(T_("burner_check_too_large",
                      "{0} accepts messages only up to {1} from your devices, and this one is "
                      "{2}. Send {0} a smaller message; your other recipients aren’t affected."),
                   domain, SizeText(line.cap), SizeText(line.size)),
            Tone::Danger};
  }
  if (line.kind == urnet::SidecarMailSendLineMaybeLarge) {
    return {Format(T_("burner_check_maybe_large",
                      "If {0}’s mail server is an older kind, it accepts only up to {1}, and "
                      "this message is {2}."),
                   domain, SizeText(line.cap), SizeText(line.size)),
            Tone::Caution};
  }
  if (line.kind == urnet::SidecarMailSendLineUpload) {
    return {Format(T_("burner_check_upload",
                      "Sending to {0} uploads about {1}, because its server doesn’t take mail in "
                      "pieces."),
                   domain, SizeText(line.size)),
            Tone::Neutral};
  }
  return {Format(T_("burner_check_slow", "Sending to {0} takes about {1}."), domain,
                 DelayText(line.delay_hour_count, line.delay_minute_count)),
          Tone::Neutral};
}

Said OutcomeText(const urnet::SidecarMailSentDomain& domain) {
  const std::string name = AddressText(domain.domain);
  const std::string& outcome = domain.outcome;
  // not an answer of the domain's server
  if (domain.limit)
    return {LimitText(domain.limit),
            outcome == urnet::SidecarMailOutcomeDeferred ? Tone::Caution : Tone::Danger};
  if (outcome == urnet::SidecarMailOutcomeSent)
    return {T_("burner_state_sent", "Sent"), Tone::Good};
  // this app sends it itself, while it is open
  if (outcome == urnet::SidecarMailOutcomeQueuedHere)
    return {domain.size ? Format(T_("burner_outcome_queued_here_size",
                                    "Sending… About {} to upload."),
                                 SizeText(domain.size))
                        : T_("burner_outcome_queued_here", "Sending…"),
            Tone::Caution};
  if (outcome == urnet::SidecarMailOutcomeQueued) {
    return {T_("burner_outcome_queued", "Waiting for another of your devices to send it."),
            Tone::Caution};
  }
  if (outcome == urnet::SidecarMailOutcomeQueuedNeedsComputer)
    return {T_("burner_outcome_queued_needs_computer",
               "Not sent yet. Sending it needs a computer running ur, with mail turned on."),
            Tone::Caution};
  if (outcome == urnet::SidecarMailOutcomeQueuedUnknown)
    return {T_("burner_outcome_queued_unknown", "Not sent yet."), Tone::Caution};
  // it may have arrived: never said to have failed
  if (outcome == urnet::SidecarMailOutcomeUnconfirmed)
    return {Format(T_("burner_outcome_unconfirmed",
                      "We can’t tell whether {} took this mail. Check with the recipient before "
                      "you send it again."),
                   name),
            Tone::Caution};
  if (outcome == urnet::SidecarMailOutcomeCancelled)
    return {T_("burner_outcome_cancelled", "Canceled. It wasn’t sent."), Tone::Neutral};
  if (outcome == urnet::SidecarMailOutcomeDeferred) {
    return {domain.retry_at_millis == 0
                ? std::string(T_("burner_state_on_way", "On its way"))
                : Format(T_("burner_outcome_deferred", "Sending again at {}."),
                         RetryText(domain.retry_at_millis)),
            Tone::Caution};
  }
  if (outcome == urnet::SidecarMailOutcomeTooLarge) {
    return {domain.size && domain.cap
                ? Format(T_("burner_check_too_large",
                            "{0} accepts messages only up to {1} from your devices, and this "
                            "one is {2}. Send {0} a smaller message; your other recipients "
                            "aren’t affected."),
                         name, SizeText(domain.cap), SizeText(domain.size))
                : Format(T_("burner_outcome_too_large", "Too large for {}."), name),
            Tone::Danger};
  }
  if (outcome == urnet::SidecarMailOutcomeRefused) {
    return {domain.reply_code > 0
                ? Format(T_("burner_outcome_refused", "{0} refused it ({1})."), name,
                         std::to_string(domain.reply_code))
                : Format(T_("burner_outcome_refused_plain", "{} refused it."), name),
            Tone::Danger};
  }
  if (outcome == urnet::SidecarMailOutcomeTlsRefused) {
    return {Format(T_("burner_outcome_tls",
                      "Didn’t send to {}: its mail server can’t be authenticated, so an active "
                      "URnetwork edge could read the message."),
                   name),
            Tone::Danger};
  }
  if (outcome == urnet::SidecarMailOutcomeFailed) {
    return {Format(T_("burner_outcome_failed", "Couldn’t send to {}."), name), Tone::Danger};
  }
  return {T_("burner_outcome_unknown", "Burner can’t tell what became of it."), Tone::Neutral};
}

std::string SendRefusalText(const std::string& errorId) {
  if (errorId == "MAIL_NO_MAILBOX")
    return T_("burner_no_from", "You have no address to write from yet.");
  if (errorId == "MAIL_INVALID" || errorId == "MAIL_REFUSED") {
    return T_("burner_check_message_refused", "This can’t be sent as it is.");
  }
  if (errorId == urnet::SidecarMailErrorFiles) {
    return T_("burner_attach_not_sent", "A file couldn’t be read. Remove it and attach it again.");
  }
  if (errorId == kMailBusy) return T_("burner_send_busy", "Not sent yet. Try again in a moment.");
  return T_("burner_unavailable", "Mail isn’t available right now.");
}

}  // namespace urnw::sidecar::burner
