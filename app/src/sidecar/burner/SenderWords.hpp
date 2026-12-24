// The words for a sender the person decides on (B23 to B26), by the sdk's ids for them.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "sidecar/burner/BurnerRules.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {

// What a choice does, on the button that makes it.
inline Words ChoiceWords(const std::string& choice) {
  if (choice == urnet::SidecarMailCleanupKeep) return {"burner_cleanup_keep", "Keep"};
  if (choice == urnet::SidecarMailCleanupLater) return {"burner_cleanup_later", "Later"};
  if (choice == urnet::SidecarMailCleanupUnsubscribe)
    return {"burner_cleanup_both", "Unsubscribe and block"};
  return {"burner_cleanup_block", "Block"};
}

// What kind of sender it is, by the mail it sent.
inline Words KindWords(const std::string& kind) {
  if (kind == "list") return {"burner_cleanup_list", "Mailing list"};
  if (kind == "spam") return {"burner_folder_spam", "Spam"};
  if (kind == "person") return {"burner_cleanup_person", "Personal address"};
  return {"burner_cleanup_bulk", "Bulk mail"};
}

// Why a sender is offered.
inline Words ReasonWords(const std::string& reasonId) {
  if (reasonId == "in_spam") return {"burner_in_spam", "In Spam"};
  if (reasonId == "mailing_list") return {"burner_cleanup_list", "Mailing list"};
  if (reasonId == "sender_checks") return {"burner_spam_sender", "Sender check failed"};
  if (reasonId == "never_opened") return {"burner_cleanup_unopened", "You haven’t opened any"};
  if (reasonId == "opened_count")
    return {"burner_cleanup_opened", "You’ve opened some of this mail"};
  if (reasonId == "personal_address") return {"burner_cleanup_person", "Personal address"};
  return {"burner_cleanup_bulk", "Bulk mail"};
}

// Why the list is asked to stop, with "", or why it is not.
inline Words WhyWords(const std::string& whyId) {
  if (whyId.empty())
    return {"burner_cleanup_signed", "The sender signed the unsubscribe instructions"};
  if (whyId == "sender_authentication") return {"burner_spam_sender", "Sender check failed"};
  if (whyId == "spam") return {"burner_in_spam", "In Spam"};
  if (whyId == "too_few_messages")
    return {"burner_cleanup_few", "Too few messages to verify the list"};
  if (whyId == "not_a_list") return {"burner_cleanup_person", "Personal address"};
  if (whyId == "website") return {"burner_cleanup_website", "Unsubscribe on the website"};
  return {"burner_cleanup_unsafe", "Can’t unsubscribe safely from this message"};
}

// What became of a sender that was decided on.
inline Words StateWords(const std::string& state) {
  if (state == urnet::SidecarMailBlockedKept) return {"burner_cleanup_kept", "Kept"};
  if (state == urnet::SidecarMailBlockedBlocked) return {"blocked", "Blocked"};
  if (state == urnet::SidecarMailBlockedUnblocked) return {"burner_cleanup_unblocked", "Unblocked"};
  if (state == urnet::SidecarMailBlockedUnsubscribed)
    return {"burner_cleanup_unsubscribed", "Unsubscribed"};
  if (state == urnet::SidecarMailBlockedUnsubscribeSent)
    return {"burner_cleanup_sent", "Unsubscribe request sent"};
  if (state == urnet::SidecarMailBlockedUnsubscribeFailed)
    return {"burner_cleanup_failed", "Couldn’t unsubscribe"};
  if (state == urnet::SidecarMailBlockedPending || state == urnet::SidecarMailBlockedQueued ||
      state == urnet::SidecarMailBlockedApproval) {
    return {"burner_cleanup_wait", "Request pending"};
  }
  return {"burner_unavailable", "Mail isn’t available right now."};
}

// Why the list was not asked to stop, or did not answer.
inline Words FailureWords(const std::string& failureId) {
  if (failureId == "timeout") return {"burner_cleanup_timeout", "No confirmation from the list"};
  if (failureId == "approval") return {"burner_cleanup_approval", "Approval wasn’t granted"};
  if (failureId == "bounce" || failureId == "delivery")
    return {"burner_cleanup_delivery", "Couldn’t deliver the unsubscribe request"};
  if (failureId == "refused") return {"burner_cleanup_refused", "The list refused the request"};
  return {"burner_cleanup_unsafe", "Can’t unsubscribe safely from this message"};
}

}  // namespace urnw::sidecar::burner
