// The sign-up pages' wiring to SdkHost (linux audit LIN-2 to LIN-4), read
// from the sources with comments blanked (WiringSource.hpp): once a create or
// a verify answered with the account's token, a failed client step is
// finished by RetryClientStep alone, under Finish signing in, and never by
// the create or the verify again. The real SdkHost methods behind them run in
// the auth-session regression.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(SignUpWiring_AClientStepIsFinishedAlone) {
  const std::string window = ReadCode("MainWindow.cpp");
  // the instant page: Create reads Finish signing in and retries the client
  // step, before anything can create a second account
  const std::string submit = FunctionBody(window, "void MainWindow::OnInstantSubmit() {");
  UR_EXPECT_TRUE(Before(submit, "FinishInstantSignIn();", "host_.CreateInstantAccount("));
  const std::string finish = FunctionBody(window, "void MainWindow::FinishInstantSignIn() {");
  UR_EXPECT_TRUE(Contains(finish, "host_.RetryClientStep("));
  UR_EXPECT_FALSE(Contains(finish, "CreateInstantAccount("));
  UR_EXPECT_TRUE(Contains(submit, "r.clientStepPending"));
  const std::string failure =
      FunctionBody(window, "void MainWindow::ShowInstantClientStepFailure(const AuthResult& r) {");
  UR_EXPECT_TRUE(Contains(failure, "kFinishSigningIn"));
  UR_EXPECT_TRUE(Contains(failure, "ClientStepLine(r.apiErrorKind)"));

  const std::string views = ReadCode("AuthViews.cpp");
  // the create page: a pending client step is retried before any create
  const std::string onContinue = FunctionBody(views, "void CreateNetworkPage::OnContinue() {");
  const std::string answer = FunctionBody(
      views, "void CreateNetworkPage::ApplyAnswer(const std::string& userAuth, const AuthResult& r) {");
  UR_EXPECT_TRUE(Contains(answer, "r.clientStepPending"));
  UR_EXPECT_TRUE(Before(onContinue, "host_.RetryClientStep(done);", "host_.CreateNetwork("));
  // never the call's own words, nor a wallet flow's own English
  UR_EXPECT_FALSE(Contains(answer, "r.error"));
  // the verify page: a spent code is not retyped; Finish signing in retries
  const std::string verified = FunctionBody(views, "void VerifyPage::FinishSigningIn() {");
  UR_EXPECT_TRUE(Contains(verified, "host_.RetryClientStep("));
  UR_EXPECT_FALSE(Contains(verified, "VerifyCode("));
  const std::string submitCode = FunctionBody(views, "void VerifyPage::Submit() {");
  UR_EXPECT_TRUE(Before(submitCode, "r.clientStepPending", "code_->set_text(\"\");"));
}

// A stored sign-in without this device's client is finished from the login
// screen, which offers it whenever it shows (owner decision 10).
UR_TEST(SignUpWiring_TheLoginScreenFinishesASignIn) {
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(window, "void MainWindow::OnFinishSigningIn() {"),
                          "host_.FinishSigningIn("));
  UR_EXPECT_TRUE(Contains(FunctionBody(window, "void MainWindow::RefreshFinishSigningIn() {"),
                          "host_.CanFinishSigningIn()"));
  UR_EXPECT_TRUE(Contains(FunctionBody(window, "void MainWindow::ApplyAuthState(bool loggedIn) {"),
                          "RefreshFinishSigningIn();"));
  // the new account's sign-in is saved as it is created
  const std::string host = ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(Before(FunctionBody(host, "void SdkHost::CreateInstantAccount("),
                        "SaveSignIn(*result->network->by_jwt, authEpoch);", "out.ok = true;"));
}

// A sign-up whose create ended unknown or busy waits to resume, and its pages
// send the same request again rather than one built from the form (linux
// audit LIN-4; owner decisions 3, 6 and 7).
UR_TEST(SignUpWiring_AWaitingSignUpIsSentAgainUnchanged) {
  const std::string views = ReadCode("AuthViews.cpp");
  const std::string onContinue = FunctionBody(views, "void CreateNetworkPage::OnContinue() {");
  // the waiting sign-up goes first: its own request, the policy's hold, or
  // the discovery past the window, before any create from the form
  UR_EXPECT_TRUE(Before(onContinue, "host_.PendingSignUpDecision()", "host_.CreateNetwork("));
  UR_EXPECT_TRUE(Before(onContinue, "host_.RetryPendingSignUp(", "host_.CreateNetwork("));
  UR_EXPECT_TRUE(Before(onContinue, "Discover();", "host_.CreateNetworkWithPendingWallet("));
  UR_EXPECT_TRUE(Contains(FunctionBody(views, "void CreateNetworkPage::Discover() {"),
                          "host_.DiscoverPendingSignUp("));
  // the form is locked while it waits
  UR_EXPECT_TRUE(Contains(FunctionBody(views, "void CreateNetworkPage::SetCreating(bool creating) {"),
                          "!waiting_"));

  const std::string window = ReadCode("MainWindow.cpp");
  // the instant page holds its form to the sdk's waiting sign-up on open and
  // after an unknown create, the referral code included
  const std::string hold = FunctionBody(
      window, "void MainWindow::HoldInstantToWaitingSignUp(const std::string& kind, int64_t retryAfterMillis) {");
  UR_EXPECT_TRUE(Contains(hold, "host_.WaitingInstantSignUp()"));
  UR_EXPECT_TRUE(Contains(hold, "instantReferralCode_->Hold(waiting->referralCode);"));
  UR_EXPECT_TRUE(Contains(hold, "instantProductUpdates_->set_active(!waiting->productUpdatesOptOut);"));
  const std::string submit = FunctionBody(window, "void MainWindow::OnInstantSubmit() {");
  UR_EXPECT_TRUE(Contains(submit, "HoldInstantToWaitingSignUp(account.apiErrorKind"));
  UR_EXPECT_TRUE(Contains(submit, "instantReferralCode_->CreateCode()"));
  // a held referral code is sent exactly as it was
  const std::string box = ReadCode("ReferralCodeBox.cpp");
  UR_EXPECT_TRUE(Before(FunctionBody(box, "std::string ReferralCodeBox::CreateCode() const {"),
                        "if (held_) return *held_;", "entry_->getSnapshot()"));
  // the wallet sign-up's Continue never asks for a new challenge while one waits
  UR_EXPECT_TRUE(Before(onContinue, "if (waiting_ && !clientStep_)", "CreateNetworkWithPendingWallet("));
}

// The Account page's and the guest conversion's other calls (adding and
// removing a sign-in, its verify, the billing portal, the network name) show
// a refusal's words or their own line, never a call's own error text (owner
// decision 5; the linux audit's section 7): FirstMessage logs it.
UR_TEST(SignUpWiring_NoCallTextReachesAScreen) {
  for (const char* file : {"AccountPage.cpp", "GuestConversionSheet.cpp"}) {
    const std::string body =
        FunctionBody(ReadCode(file), "std::string FirstMessage(const std::string& serverMessage,");
    UR_EXPECT_TRUE_MSG(file, !body.empty());
    UR_EXPECT_TRUE_MSG(file, !Contains(body, "return *err;"));
  }
}

// A network name that couldn't be saved says why by the kind of the call's
// error, as Windows does: busy, or sign in again. It said that something went
// wrong for each of them. The server's own refusal ("already taken") stays as
// it is written.
UR_TEST(SignUpWiring_ANetworkNameNotSavedIsWordedByItsKind) {
  const std::string account = ReadCode("AccountPage.cpp");
  const std::string save = FunctionBody(account, "void AccountPage::OnSaveNetworkName() {");
  UR_EXPECT_EQ(size_t{2}, CountOf(save, "const std::string callKind = ApiFailureOf(err).kind;"));
  UR_EXPECT_EQ(size_t{2}, CountOf(save, "FinishNameSave(ok, accepted, message, callKind);"));
  const std::string finish = FunctionBody(account, "void AccountPage::FinishNameSave(");
  UR_EXPECT_TRUE(Before(finish, "ApiFailureLine(failure, kNotSaved, kNotSaved)",
                        "refusal.empty() ? Glib::ustring(T_(line.key, line.english))"));
}

// A sign-up, a verify and their client step say they are still working past
// the keyed calls' slow notice, as every keyed call does (owner decisions 4
// and 8).
UR_TEST(SignUpWiring_ASlowSignUpSaysItIsStillWorking) {
  const std::string views = ReadCode("AuthViews.cpp");
  for (const char* signature : {"void CreateNetworkPage::SetCreating(bool creating) {",
                                "void VerifyPage::SetSubmitting(bool submitting) {"}) {
    const std::string body = FunctionBody(views, signature);
    UR_EXPECT_TRUE_MSG(signature, Contains(body, "keyed::DefaultSettings().slowNoticeMs"));
    UR_EXPECT_TRUE_MSG(signature, Contains(body, "kStillWorking"));
  }
  const std::string window = ReadCode("MainWindow.cpp");
  const std::string arm = FunctionBody(window, "void MainWindow::ArmInstantSlowNotice() {");
  UR_EXPECT_TRUE(Contains(arm, "keyed::DefaultSettings().slowNoticeMs") && Contains(arm, "kStillWorking"));
  UR_EXPECT_TRUE(Before(FunctionBody(window, "void MainWindow::OnInstantSubmit() {"),
                        "ArmInstantSlowNotice();", "host_.CreateInstantAccount("));
}

// The password from the sign-up goes with its code, once, by the sdk (its
// api_sign_up_password.go, whose tests hold the sending), and is gone when the
// step is: the page holds no copy, and ends the sdk's when it is left. A
// password that the code ended is said once the person is signed in.
UR_TEST(SignUpWiring_ThePasswordEndsWithItsCodeStep) {
  const std::string views = ReadCode("AuthViews.cpp");
  const std::string page = FunctionBody(views, "VerifyPage::VerifyPage(SdkHost& host)");
  // back, the window's close and the sign-in all unmap the page
  UR_EXPECT_TRUE(Contains(page, "signal_unmap().connect([this] { host_.DropSignUpPassword(); });"));
  const std::string host = ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(host, "void SdkHost::DropSignUpPassword() {"),
                          "api_->dropSignUpPassword();"));
  const std::string verify = FunctionBody(host, "void SdkHost::VerifyCode(");
  UR_EXPECT_FALSE(Contains(verify, "args.password"));
  UR_EXPECT_TRUE(Contains(verify, "r.passwordRetired = passwordRetired;"));

  // said after the sign-in, whichever try of the client step made it
  const std::string submit = FunctionBody(views, "void VerifyPage::Submit() {");
  UR_EXPECT_TRUE(Before(submit, "passwordRetired_ = r.passwordRetired;", "r.clientStepPending"));
  UR_EXPECT_FALSE(Contains(FunctionBody(views, "void VerifyPage::FinishSigningIn() {"),
                           "passwordRetired_"));
  const std::string window = ReadCode("MainWindow.cpp");
  const std::string pages = FunctionBody(window, "void MainWindow::BuildAuthPages() {");
  UR_EXPECT_TRUE(Before(pages, "verifyPage_->PasswordRetired()", "\"sign_up_password_retired\""));
  // the next account's window says nothing of it
  UR_EXPECT_TRUE(Contains(FunctionBody(window, "void MainWindow::ApplyAuthState(bool loggedIn) {"),
                          "shell_->snackbar().Hide();"));
}
