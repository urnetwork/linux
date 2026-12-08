// The feedback form's Send button (FeedbackSendState.hpp): while the request
// is out it is insensitive and reads "Sending…"; either answer puts back
// "Send", sensitive only when the form has something to send (the sdk's
// urnet::feedbackSendEnabled). The same cases as windows
// tools/feedback-send-tests.cpp.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "FeedbackSendState.hpp"

using urnw::feedback::SendButtonFor;

namespace {

std::string Mismatch(const std::string& expected, const std::string& actual) {
  return "expected \"" + expected + "\", got \"" + actual + "\"";
}

}  // namespace

#define EXPECT_LABEL(expected, actual) \
  UR_EXPECT_TRUE_MSG(Mismatch((expected), (actual)), std::string(expected) == std::string(actual))

UR_TEST(FeedbackSend_SendingReadsSendingAndIsInsensitive) {
  const auto button = SendButtonFor(true, true);
  EXPECT_LABEL("feedback_sending", button.labelKey);
  EXPECT_LABEL("Sending…", button.labelEnglish);
  UR_EXPECT_FALSE(button.sensitive);
  // whatever the form holds
  UR_EXPECT_FALSE(SendButtonFor(true, false).sensitive);
}

UR_TEST(FeedbackSend_IdleAndAfterEitherAnswerReadsSend) {
  const auto button = SendButtonFor(false, true);
  EXPECT_LABEL("send", button.labelKey);
  EXPECT_LABEL("Send", button.labelEnglish);
  UR_EXPECT_TRUE(button.sensitive);
}

// The root cause: an empty form (no text, no stars) left Send sensitive, and
// the press sent empty feedback.
UR_TEST(FeedbackSend_EmptyFormIsInsensitive) {
  const auto button = SendButtonFor(false, false);
  EXPECT_LABEL("send", button.labelKey);
  UR_EXPECT_FALSE(button.sensitive);
}
