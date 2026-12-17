// The feedback form follows the sdk's rules (owner, 2026-12-08: "Fix now,
// through the SDK"), read from SupportPage.cpp with its comments blanked:
//   - Send is sensitive for text or a rating (urnet::feedbackSendEnabled), and
//     every edit of either reads it again. It was sensitive for an empty form,
//     which sent feedback with no text and no stars.
//   - what goes out is the sdk's (urnet::feedbackSendArgsForForm), which
//     sends no rating as star_count 0. The untouched rating's -1 went out as
//     is.
//   - a failure is the sdk's kind (urnet::feedbackSendErrorKindFor), shown as
//     the store line. The transport error's text was shown verbatim.
//   - the email reason clears through the sdk's rule
//     (urnet::feedbackEmailReasonAfterSend), not the page's own copy.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(FeedbackSdkRules_SendIsSensitiveByTheSdksRule) {
  const std::string page = ReadCode("SupportPage.cpp");
  const std::string apply = FunctionBody(page, "void SupportPage::ApplySendButton()");
  UR_EXPECT_TRUE(Contains(apply, "urnet::feedbackSendEnabled("));
  UR_EXPECT_TRUE(Contains(apply, "feedback::SendButtonFor(sending_, formSendable)"));
  const std::string setSending = FunctionBody(page, "void SupportPage::SetSending(bool sending)");
  UR_EXPECT_TRUE(Contains(setSending, "ApplySendButton();"));
  // each edit reads the rule again: the text, a star, and a campaign link's rating
  const std::string build = FunctionBody(page, "void SupportPage::BuildMainStack()");
  UR_EXPECT_TRUE(
      Contains(build, "feedbackView_->get_buffer()->signal_changed().connect([this] { ApplySendButton(); });"));
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void SupportPage::SetRating(int value)"), "ApplySendButton();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void SupportPage::PrefillFromCampaign("),
                          "ApplySendButton();"));
}

UR_TEST(FeedbackSdkRules_TheFeedbackGoesOutAsTheSdkBuildsIt) {
  const std::string send =
      FunctionBody(ReadCode("SupportPage.cpp"), "void SupportPage::OnSendFeedback()");
  UR_EXPECT_TRUE(!send.empty());
  UR_EXPECT_TRUE(Contains(send, "urnet::feedbackSendArgsForForm("));
  // the page's own copy of the star mapping sent the untouched -1
  UR_EXPECT_FALSE(Contains(send, "star_count ="));
  UR_EXPECT_FALSE(Contains(send, "needs.other"));
}

UR_TEST(FeedbackSdkRules_AFailureIsTheSdksKindNotTheErrorText) {
  const std::string send =
      FunctionBody(ReadCode("SupportPage.cpp"), "void SupportPage::OnSendFeedback()");
  UR_EXPECT_TRUE(Contains(send, "urnet::feedbackSendErrorKindFor("));
  // the line by the call's kind (FeedbackSendState.hpp FeedbackSendFailureLine)
  UR_EXPECT_TRUE(Contains(send, "feedback::FeedbackSendFailureLine(callKind)"));
  // the transport error was the snackbar's text when it had one
  UR_EXPECT_FALSE(Contains(send, "Glib::ustring(detail)"));
  UR_EXPECT_FALSE(Contains(send, "Snack(detail"));
  UR_EXPECT_FALSE(Contains(send, "Snack(*err"));
  UR_EXPECT_FALSE(Contains(send, "Glib::ustring(*err"));
}

UR_TEST(FeedbackSdkRules_TheEmailReasonClearsByTheSdksRule) {
  const std::string send =
      FunctionBody(ReadCode("SupportPage.cpp"), "void SupportPage::OnSendFeedback()");
  UR_EXPECT_TRUE(Contains(send, "urnet::feedbackEmailReasonAfterSend(emailReason_, sentEmailReason)"));
  UR_EXPECT_FALSE(Contains(send, "emailReason_.clear()"));
  UR_EXPECT_FALSE(Contains(send, "emailReason_ == sentEmailReason"));
}
