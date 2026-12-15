// A new account whose recovery phrase was never confirmed as saved
// (RecoveryPhraseNotice.hpp; owner decision 10): the Account page's notice
// shows only for the network the mark names, and a Regenerate that failed is
// worded by its kind, an unknown outcome warning that the old phrase may no
// longer work. The window marks the saved account's network and clears it at
// the phrase sheet's confirmation; the page offers Show recovery phrase,
// after a warning, through a keyed Regenerate.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "RecoveryPhraseNotice.hpp"
#include "WiringSource.hpp"

namespace rp = urnw::recovery_phrase;

UR_TEST(RecoveryPhraseNotice_ShowsOnlyForTheMarkedNetwork) {
  UR_EXPECT_TRUE(rp::ShowsNotice("019b0000-0000-7000-8000-0000000000a1", "019b0000-0000-7000-8000-0000000000a1"));
  UR_EXPECT_FALSE(rp::ShowsNotice("019b0000-0000-7000-8000-0000000000a1", "019b0000-0000-7000-8000-0000000000b2"));
  UR_EXPECT_FALSE(rp::ShowsNotice("", ""));
  UR_EXPECT_FALSE(rp::ShowsNotice("", "019b0000-0000-7000-8000-0000000000b2"));
}

UR_TEST(RecoveryPhraseNotice_ARegenerateIsWordedByItsKind) {
  UR_EXPECT_TRUE(std::string(rp::RegenerateFailureLine("outcome_unknown").key) ==
                 "seedphrase_regenerate_outcome_unknown");
  UR_EXPECT_TRUE(std::string(rp::RegenerateFailureLine("in_progress").key) ==
                 "seedphrase_regenerate_outcome_unknown");
  UR_EXPECT_TRUE(std::string(rp::RegenerateFailureLine("retry_shortly").key) == "api_error_busy");
  UR_EXPECT_TRUE(std::string(rp::RegenerateFailureLine("not_sent").key) == "api_error_sign_in_again");
  UR_EXPECT_TRUE(std::string(rp::RegenerateFailureLine("failed").key) == "seedphrase_regenerate_failed");
}

UR_TEST(RecoveryPhraseNoticeWiring_TheMarkAndShowRecoveryPhrase) {
  using urnw::testing::wiring::Before;
  using urnw::testing::wiring::Contains;
  using urnw::testing::wiring::FunctionBody;
  using urnw::testing::wiring::ReadCode;
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(Contains(window, "host_.SetSignInSavedHandler("));
  UR_EXPECT_TRUE(Contains(window, "if (!instantPhraseConfirmed_) prefs::Set(recovery_phrase::kUnconfirmedNetworkKey, networkId);"));
  const std::string submit = FunctionBody(window, "void MainWindow::OnInstantSubmit() {");
  UR_EXPECT_TRUE(Before(submit, "instantPhraseConfirmed_ = false;", "host_.CreateInstantAccount("));
  UR_EXPECT_TRUE(Before(submit, "instantPhraseConfirmed_ = true;", "host_.ConfirmInstantAccount("));
  const std::string account = ReadCode("AccountPage.cpp");
  const std::string regenerate = FunctionBody(account, "void AccountPage::RegenerateRecoveryPhrase() {");
  UR_EXPECT_TRUE(Contains(regenerate, "regenerateFlow_.Begin("));
  UR_EXPECT_TRUE(Contains(regenerate, ".regenerateSeedphrase("));
  UR_EXPECT_TRUE(Contains(regenerate, "recovery_phrase::RegenerateFailureLine(kind)"));
  UR_EXPECT_TRUE(Contains(FunctionBody(account, "void AccountPage::ConfirmShowRecoveryPhrase() {"),
                          "recovery_phrase::kShowWarningLine.key"));
  UR_EXPECT_TRUE(Contains(FunctionBody(account, "void AccountPage::Load() {"), "ApplyRecoveryPhraseNotice();"));
}
