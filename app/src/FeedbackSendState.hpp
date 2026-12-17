// The feedback form's Send button (SupportPage), decided pure so
// tests/FeedbackSendStateTest.cpp pins it without GTK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

#include "ApiFailureText.hpp"

namespace urnw::feedback {

// What the Send button shows.
struct SendButton {
  // false while the request is out, so one press is one report, and while the
  // form has nothing to send
  bool sensitive;
  // gettext msgctxt of the label (and the accessible name) and its English
  const char* labelKey;
  const char* labelEnglish;
};

// The button only went insensitive while the request was out and kept
// reading "Send", so a slow send looked like a dead button. It reads
// "Sending…" until the answer lands; either answer puts "Send" back (on a
// failure the text stays, so Send is the retry).
//
// `formSendable` is the sdk's rule for the form (urnet::feedbackSendEnabled:
// some text or a rating). The button used to be sensitive for an empty form,
// which sent feedback with no text and no stars.
inline SendButton SendButtonFor(bool sending, bool formSendable) {
  if (sending) return {false, "feedback_sending", "Sending…"};
  return {formSendable, "send", "Send"};
}

// The feedback screen's line for a send that failed, by the sdk's kind of the
// call's error (the sdk's FeedbackSendErrorKindFor folds every call error into
// "failed"; linux audit LIN-13): an unknown outcome says the feedback may have
// arrived, so check before sending it again, which would deliver it twice;
// busy; sign in again; else the screen's line. The message stays in its field.
inline constexpr ApiLine kFeedbackSendFailed{
    "error_sending_feedback", "There was an error sending your feedback. Please try again later."};
inline constexpr ApiLine kFeedbackSendUnconfirmed{
    "feedback_send_outcome_unknown",
    "We couldn't confirm your feedback was sent. It may have arrived, so check before sending it "
    "again."};

inline ApiLine FeedbackSendFailureLine(std::string_view kind) {
  return ApiFailureLine(kind, kFeedbackSendFailed, kFeedbackSendUnconfirmed);
}

}  // namespace urnw::feedback
