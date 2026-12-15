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
  UR_EXPECT_TRUE(Contains(onContinue, "r.clientStepPending"));
  UR_EXPECT_TRUE(Before(onContinue, "host_.RetryClientStep(done);", "host_.CreateNetwork("));
  // never the call's own words, nor a wallet flow's own English
  UR_EXPECT_FALSE(Contains(onContinue, "r.error"));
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
