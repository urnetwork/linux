// The email change sheet's verdicts (EmailChangeFlow.hpp) on the sdk's
// re-check answers (authEmailChangeAndRecheck,
// authEmailChangeConfirmAndRecheck): a request found waiting goes to its codes
// and is never sent again; a confirmation found complete is done and never
// "ended"; one the re-check can't tell stays where it is, says it couldn't
// confirm and holds the next request; after a request, closing the sheet
// cancels the change it may have left; a failure that changed nothing is
// worded by its kind (linux audit LIN-5, LIN-6; owner decision 2). Every
// unanswered call used to read "Something went wrong.", with nothing held.
//
// EmailChangeWiring reads the sheet: both steps go through the sdk's re-check
// helpers, the confirmation with the address the change is to, and no text
// heuristic decides a sign-in.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "EmailChangeFlow.hpp"
#include "WiringSource.hpp"

namespace ec = urnw::email_change;
namespace e = urnw::api_error;

namespace {

bool IsText(const ec::Line& line, const char* key) {
  return line.kind == ec::Line::Kind::Text && std::string(line.text.key) == key;
}

}  // namespace

UR_TEST(EmailChangeFlow_ARequestFoundWaitingGoesToItsCodes) {
  ec::SendAnswer answer;
  answer.outcome = "done";
  answer.answered = true;
  answer.currentEmail = "p***@example.com";
  answer.newEmail = "new@example.com";
  answer.errorKind = e::kOutcomeUnknown;  // the call's answer was lost
  const ec::SendVerdict v = ec::DecideSend(answer, "NEW@example.com", ec::DefaultSettings());
  UR_EXPECT_TRUE(v.step == ec::Step::Codes);
  UR_EXPECT_TRUE(v.currentEmail == "p***@example.com" && v.newEmail == "new@example.com");
  UR_EXPECT_FALSE(v.closeCancels);
}

UR_TEST(EmailChangeFlow_ARequestTheRecheckCantTellSaysSoHoldsAndCancelsOnClose) {
  ec::SendAnswer answer;
  answer.outcome = "outcome_unknown";
  answer.errorKind = e::kInProgress;
  const ec::SendVerdict v = ec::DecideSend(answer, "new@example.com", ec::DefaultSettings());
  UR_EXPECT_TRUE(v.step == ec::Step::Address);
  UR_EXPECT_TRUE(IsText(v.line, "email_change_send_outcome_unknown"));
  UR_EXPECT_TRUE(3000 <= v.holdMs);
  UR_EXPECT_TRUE(v.closeCancels);
}

UR_TEST(EmailChangeFlow_AFailureThatChangedNothingIsWordedByItsKind) {
  ec::SendAnswer busy;
  busy.outcome = "not_done";
  busy.errorKind = e::kRetryShortly;
  busy.retryAfterMillis = 1000;
  ec::SendVerdict v = ec::DecideSend(busy, "new@example.com", ec::DefaultSettings());
  UR_EXPECT_TRUE(v.step == ec::Step::Address && IsText(v.line, "api_error_busy"));
  UR_EXPECT_EQ(1000, v.holdMs);
  UR_EXPECT_FALSE(v.closeCancels);
  ec::SendAnswer notSent;
  notSent.outcome = "not_done";
  notSent.errorKind = e::kNotSent;
  v = ec::DecideSend(notSent, "new@example.com", ec::DefaultSettings());
  UR_EXPECT_TRUE(IsText(v.line, "email_change_sign_in_required"));
  ec::SendAnswer failed;
  failed.outcome = "not_done";
  failed.errorKind = e::kFailed;
  v = ec::DecideSend(failed, "new@example.com", ec::DefaultSettings());
  UR_EXPECT_TRUE(IsText(v.line, "something_went_wrong"));
  UR_EXPECT_EQ(0, v.holdMs);
}

UR_TEST(EmailChangeFlow_AConfirmationFoundCompleteIsDone) {
  ec::ConfirmAnswer answer;
  answer.outcome = "done";
  answer.answered = true;
  answer.complete = true;
  answer.email = "new@example.com";
  answer.errorKind = e::kOutcomeUnknown;
  const ec::ConfirmVerdict v = ec::DecideConfirm(answer, "new@example.com", false, ec::DefaultSettings());
  UR_EXPECT_TRUE(v.step == ec::Step::Done && v.email == "new@example.com");
}

UR_TEST(EmailChangeFlow_AConfirmationFoundWaitingKeepsTheCodesStep) {
  ec::ConfirmAnswer answer;
  answer.outcome = "not_done";
  answer.answered = true;
  answer.currentConfirmed = true;
  answer.errorKind = e::kOutcomeUnknown;
  const ec::ConfirmVerdict v = ec::DecideConfirm(answer, "new@example.com", false, ec::DefaultSettings());
  UR_EXPECT_TRUE(v.step == ec::Step::Codes && v.currentConfirmed && !v.newConfirmed);
  UR_EXPECT_TRUE(IsText(v.line, "email_change_confirm_again"));
}

// The re-check could not tell (a read failed, or the address was empty after
// the sheet reopened): the codes step stays, never the "ended" address step.
UR_TEST(EmailChangeFlow_AConfirmationTheRecheckCantTellStaysOnTheCodes) {
  ec::ConfirmAnswer answer;
  answer.outcome = "outcome_unknown";
  answer.errorKind = e::kOutcomeUnknown;
  const ec::ConfirmVerdict v = ec::DecideConfirm(answer, "", false, ec::DefaultSettings());
  UR_EXPECT_TRUE(v.step == ec::Step::Codes);
  UR_EXPECT_TRUE(IsText(v.line, "email_change_confirm_outcome_unknown"));
  UR_EXPECT_FALSE(v.clearCodes);
  UR_EXPECT_TRUE(3000 <= v.holdMs);
  UR_EXPECT_TRUE(v.mayBeChanged);
}

// A confirmation without an answer changed the email. The next one is told that
// no change waits, and the sheet said "This email change ended before it was
// confirmed. Start again." The account's email decides now.
UR_TEST(EmailChangeFlow_AnEmailThatALostConfirmationChangedIsNotCalledEnded) {
  ec::ConfirmAnswer answer;
  answer.outcome = "not_done";
  answer.answered = true;
  answer.refusalCode = "no_change";
  answer.refusalMessage = "No email change is waiting.";
  answer.endsRequest = true;
  const ec::Settings settings = ec::DefaultSettings();
  ec::ConfirmVerdict v = ec::DecideConfirm(answer, "new@example.com", true, settings);
  UR_EXPECT_TRUE(v.readsEmail && v.step == ec::Step::Codes);
  UR_EXPECT_TRUE(v.line.kind == ec::Line::Kind::None);
  v = ec::DecideEnded(answer, "New@Example.com", "new@example.com", settings);
  UR_EXPECT_TRUE(v.step == ec::Step::Done && v.email == "New@Example.com");
  UR_EXPECT_FALSE(v.othersSignedOut);
  // an email that can't be read: still not known
  v = ec::DecideEnded(answer, "", "new@example.com", settings);
  UR_EXPECT_TRUE(v.step == ec::Step::Codes && v.mayBeChanged && 3000 <= v.holdMs);
  UR_EXPECT_TRUE(IsText(v.line, "email_change_confirm_outcome_unknown"));
  // the old email: it did end
  v = ec::DecideEnded(answer, "old@example.com", "new@example.com", settings);
  UR_EXPECT_TRUE(v.step == ec::Step::Address && v.line.refusalCode == "no_change");
  // and so where every confirmation was answered
  v = ec::DecideConfirm(answer, "new@example.com", false, settings);
  UR_EXPECT_TRUE(v.step == ec::Step::Address && !v.readsEmail);
}

UR_TEST(EmailChangeWiring_BothStepsGoThroughTheRecheckHelpers) {
  using urnw::testing::wiring::Contains;
  using urnw::testing::wiring::FunctionBody;
  using urnw::testing::wiring::ReadCode;
  const std::string account = ReadCode("AccountPage.cpp");
  const std::string send = FunctionBody(account, "  void SendCodes() {");
  UR_EXPECT_TRUE(Contains(send, ".authEmailChangeAndRecheck("));
  UR_EXPECT_FALSE(Contains(send, ".authEmailChange("));
  const std::string confirm = FunctionBody(account, "  void Confirm() {");
  UR_EXPECT_TRUE(Contains(confirm, ".authEmailChangeConfirmAndRecheck("));
  UR_EXPECT_TRUE(Contains(confirm, "sentEmail_,"));
  // no change waits, after a confirmation without an answer: the account's
  // email is read before the sheet says that the change ended
  UR_EXPECT_TRUE(Contains(confirm, "DecideConfirm(answer, sentEmail_, mayBeChanged_, settings_)"));
  UR_EXPECT_TRUE(Contains(confirm, "if (verdict.readsEmail) {"));
  const std::string reads =
      FunctionBody(account, "  void ReadChangedEmail(const email_change::ConfirmAnswer& answer) {");
  UR_EXPECT_TRUE(Contains(reads, ".getNetworkUser("));
  UR_EXPECT_TRUE(
      Contains(reads, "email_change::DecideEnded(answer, email, sentEmail_, settings_)"));
  // the kind decides a sign-in, never a guess from the credential
  UR_EXPECT_FALSE(Contains(account, "NoAnswerText"));
}
