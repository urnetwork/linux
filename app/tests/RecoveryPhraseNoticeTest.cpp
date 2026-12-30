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

// The server ended the old phrase as it made the new one, so the answer is the
// only copy of the way back in: a sign-out before it comes doesn't lose it.
UR_TEST(RecoveryPhraseNotice_ANewPhraseIsShownAfterASignOutToo) {
  const std::string asked = "019b0000-0000-7000-8000-0000000000a1";
  const std::string other = "019b0000-0000-7000-8000-0000000000b2";
  // the network that signed in last, which a sign-out doesn't change
  UR_EXPECT_TRUE(rp::ShowsNewPhrase(asked, asked));
  // one signed in since would take it for its own, also once it signed out again
  // or its sign-in failed; and so would one whose token doesn't say who it is
  UR_EXPECT_FALSE(rp::ShowsNewPhrase(asked, other));
  UR_EXPECT_FALSE(rp::ShowsNewPhrase(asked, ""));
  UR_EXPECT_EQ(rp::MarkAfterSaved(asked, asked), std::string());
  UR_EXPECT_EQ(rp::MarkAfterSaved(other, asked), other);
  UR_EXPECT_EQ(rp::MarkAfterSaved("", asked), std::string());
}

UR_TEST(RecoveryPhraseNoticeWiring_TheEndOfTheSessionKeepsANewPhrase) {
  using urnw::testing::wiring::Before;
  using urnw::testing::wiring::Contains;
  using urnw::testing::wiring::FunctionBody;
  using urnw::testing::wiring::ReadCode;
  const std::string account = ReadCode("AccountPage.cpp");
  const std::string release =
      FunctionBody(account, "void AccountPage::ReleaseInFlight(bool sessionEnded) {");
  UR_EXPECT_TRUE(Contains(release, "resetFlow_.Abandon();"));
  UR_EXPECT_FALSE(Contains(release, "regenerateFlow_.Abandon();"));
  const std::string regenerate =
      FunctionBody(account, "void AccountPage::RegenerateRecoveryPhrase() {");
  UR_EXPECT_FALSE(Contains(regenerate, "keyedEpoch_"));
  UR_EXPECT_TRUE(Before(regenerate, "recovery_phrase::ShowsNewPhrase(asked, host_.LastSignInNetworkId())",
                        "std::make_unique<SeedphraseSheet>("));
  UR_EXPECT_TRUE(Before(regenerate, "host_.NoteSignIn(host_.StoredClaimsJwt());",
                        "host_.api().regenerateSeedphrase("));
}

// The network that signed in last is noted as its sign-in is let in, before
// anything of it can fail, and a stored one as its space is switched to
// (AuthSessionRegression runs the bodies).
UR_TEST(RecoveryPhraseNoticeWiring_ASignInIsNotedBeforeItCanFail) {
  using urnw::testing::wiring::Before;
  using urnw::testing::wiring::Contains;
  using urnw::testing::wiring::FunctionBody;
  using urnw::testing::wiring::ReadCode;
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string registration = FunctionBody(host, "void SdkHost::RegisterNetworkClient(");
  UR_EXPECT_TRUE(Before(registration, "KeepAccountSignIn(", "NoteSignIn(byJwt);"));
  UR_EXPECT_TRUE(Before(registration, "NoteSignIn(byJwt);", "PostToMain("));
  UR_EXPECT_TRUE(Before(FunctionBody(host, "void SdkHost::SaveSignIn("), "NoteSignIn(byJwt);", "PostToMain("));
  UR_EXPECT_TRUE(Contains(FunctionBody(host, "bool SdkHost::ApplyNetworkServer("), "if (loggedIn) NoteSignIn("));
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
