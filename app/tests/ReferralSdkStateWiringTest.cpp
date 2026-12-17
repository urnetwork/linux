// The referral program is the sdk's ReferralCodeViewController (owner
// 2026-12-08: "Fix now, through the SDK"; the first slice of "everyone onto
// Referral"), read from the sources with their comments blanked:
//   - the balance store opens one controller per signed-in session on the Api
//     (the app has no device while disconnected), starts and stops its poll
//     with the window and closes it at sign-out. It polled GET
//     /account/referral-code itself on a timer of its own, kept its own load
//     state (ReferralCodeState.hpp, ReferralTotalsState.hpp), its own display
//     defaults and its own GiB/day conversion, and the Account page fetched
//     the code a second time.
//   - the update referral network sheet links and unlinks through the
//     controller and words its outcome kinds. A link that failed in transport
//     read "Invalid referral code"; the code gate was the page's own (trimmed,
//     six or more), not the sdk's.
//   - the referral network row and the sheet draw the controller's network
//     state, and every figure (paid referrals, the GiB per day they earn, the
//     cap, the bonus in the celebrations) is the snapshot's.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;
using urnw::testing::wiring::ReadRaw;

UR_TEST(ReferralSdkState_TheStoreOpensOneControllerPerSessionOnTheApi) {
  const std::string store = ReadCode("SubscriptionBalance.cpp");
  const std::string open = FunctionBody(store, "void SubscriptionBalanceStore::OpenReferral()");
  UR_EXPECT_TRUE(Contains(open, "host_.api().openReferralCodeViewController()"));
  UR_EXPECT_TRUE(Contains(open, "referralVc_->addSnapshotListener("));
  UR_EXPECT_TRUE(Contains(open, "if (windowVisible_) referralVc_->start();"));
  const std::string close = FunctionBody(store, "void SubscriptionBalanceStore::CloseReferral()");
  UR_EXPECT_TRUE(Before(close, "referralSub_.reset();", "referralVc_->close();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(store, "void SubscriptionBalanceStore::Start()"),
                          "OpenReferral();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(store, "void SubscriptionBalanceStore::Stop()"),
                          "CloseReferral();"));
  // the poll follows the window, as the store's own timer did
  const std::string visible =
      FunctionBody(store, "void SubscriptionBalanceStore::SetWindowVisible(bool visible)");
  UR_EXPECT_TRUE(Before(visible, "referralVc_->stop();", "referralVc_->start();"));
  // the Try again and the screens' actions are the controller's
  UR_EXPECT_TRUE(Contains(FunctionBody(store, "void SubscriptionBalanceStore::RetryReferral()"),
                          "referralVc_->retry();"));
  UR_EXPECT_TRUE(Contains(
      FunctionBody(store, "void SubscriptionBalanceStore::RefreshReferralNetwork()"),
      "referralVc_->refreshReferralNetwork();"));
  UR_EXPECT_TRUE(Contains(store, "referralVc_->updateReferralNetwork(code, ReferralOutcomeTo("));
  UR_EXPECT_TRUE(Contains(store, "referralVc_->unlinkReferralNetwork(ReferralOutcomeTo("));
}

UR_TEST(ReferralSdkState_TheAppKeepsNoReferralPollOrRuleOfItsOwn) {
  const std::string store = ReadCode("SubscriptionBalance.cpp");
  const std::string header = ReadCode("SubscriptionBalance.hpp");
  UR_EXPECT_FALSE(Contains(store, "getNetworkReferralCode("));
  UR_EXPECT_FALSE(Contains(store + header, "referralTimer_"));
  UR_EXPECT_FALSE(Contains(store + header, "FetchReferralCode"));
  // the GiB/day conversion and the "keep a default for a zero" terms
  UR_EXPECT_FALSE(Contains(store, "bonus_per_referral_bytes"));
  UR_EXPECT_FALSE(Contains(store + header, "maxReferrals_"));
  // the app's load states went in favour of the snapshot's
  UR_EXPECT_TRUE(ReadRaw("ReferralCodeState.hpp").empty());
  UR_EXPECT_TRUE(ReadRaw("ReferralTotalsState.hpp").empty());
  // the stale reason for not using the controller
  UR_EXPECT_FALSE(Contains(ReadRaw("SubscriptionBalance.cpp"), "streams just the"));
  // no display defaults or paid-referrals rule of the app's own
  const std::string royalty = ReadCode("ReferralRoyalty.hpp");
  UR_EXPECT_FALSE(Contains(royalty, "kReferralGiBPerDay"));
  UR_EXPECT_FALSE(Contains(royalty, "kReferralMaxReferrals"));
  UR_EXPECT_FALSE(Contains(royalty, "PaidReferrals"));
}

// Audit 10.8: the Account page read the referral code a second time.
UR_TEST(ReferralSdkState_NoScreenCallsTheReferralApiItself) {
  for (const char* file : {"AccountPage.cpp", "ReferralsPage.cpp", "Onboarding.cpp",
                           "MainWindow.cpp", "SubscriptionBalance.cpp"}) {
    const std::string code = ReadCode(file);
    UR_EXPECT_TRUE_MSG(file, !code.empty());
    UR_EXPECT_TRUE_MSG(file, !Contains(code, "api().getNetworkReferralCode("));
    UR_EXPECT_TRUE_MSG(file, !Contains(code, "api().getReferralNetwork("));
    UR_EXPECT_TRUE_MSG(file, !Contains(code, "api().setNetworkReferral("));
    UR_EXPECT_TRUE_MSG(file, !Contains(code, "api().unlinkReferralNetwork("));
  }
  const std::string account = ReadCode("AccountPage.cpp");
  UR_EXPECT_FALSE(Contains(account, "LoadReferralInfo"));
  UR_EXPECT_TRUE(Contains(FunctionBody(account, "void AccountPage::ApplyReferralsRow()"),
                          "ReferralFieldState(referral, CanCallApi())"));
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(Contains(window, "snapshot.referral = balance_.Referral();"));
  UR_EXPECT_TRUE(Contains(window, "accountPage_->on_retry_referral = [this] { balance_.RetryReferral(); };"));
}

// Item 20: a link that failed in transport read "Invalid referral code".
UR_TEST(ReferralSdkState_TheUpdateSheetWordsTheControllersOutcome) {
  const std::string page = ReadCode("ReferralsPage.cpp");
  const std::string words = FunctionBody(page, "Glib::ustring ReferralUpdateErrorText(");
  UR_EXPECT_TRUE(Before(words, "urnet::ReferralNetworkUpdateOutcomeInvalid",
                        "T_(\"invalid_referral_code_please_try_again\""));
  UR_EXPECT_TRUE(Before(words, "urnet::ReferralNetworkUpdateOutcomeCapped",
                        "T_(\"referral_code_capped\""));
  // anything else, a transport failure among it, is no verdict on the code
  UR_EXPECT_TRUE(Before(words, "T_(\"referral_code_capped\"", "T_(\"something_went_wrong\""));
  // the invalid words are the invalid outcome's alone
  UR_EXPECT_EQ(size_t{1}, CountOf(page, "invalid_referral_code_please_try_again"));
  UR_EXPECT_TRUE(Contains(page, "balance_.UpdateReferralNetwork("));
  UR_EXPECT_TRUE(Contains(page, "ShowError(ReferralUpdateErrorText(outcome));"));
  UR_EXPECT_TRUE(Contains(page, "balance_.UnlinkReferralNetwork("));
  // an unlink's failure showed the transport error's text
  UR_EXPECT_FALSE(Contains(page, "Glib::ustring(*err)"));
}

UR_TEST(ReferralSdkState_TheSheetsGateIsTheSdks) {
  const std::string page = ReadCode("ReferralsPage.cpp");
  const std::string gate = FunctionBody(page, "void Gate()");
  UR_EXPECT_TRUE(Contains(gate, "urnet::referralCodeComplete(code_->get_text().raw())"));
  UR_EXPECT_TRUE(Contains(gate, "balance_.Referral().referral_network_updating"));
  UR_EXPECT_FALSE(Contains(page, "kMinReferralCodeLength"));
  UR_EXPECT_FALSE(Contains(page, "TrimSpace("));
}

// Item 20 on Android and Apple, kept from regressing here: a failed lookup is
// the failure, never "Add referral code".
UR_TEST(ReferralSdkState_TheReferralNetworkIsTheControllersState) {
  const std::string page = ReadCode("ReferralsPage.cpp");
  const std::string state = FunctionBody(page, "AccountFieldState ReferralNetworkFieldState(");
  UR_EXPECT_TRUE(Before(state, "urnet::ReferralNetworkStateLinked", "AccountFieldState::Loaded"));
  UR_EXPECT_TRUE(Before(state, "urnet::ReferralNetworkStateNone", "AccountFieldState::Empty"));
  UR_EXPECT_TRUE(Before(state, "urnet::ReferralNetworkStateFailed", "AccountFieldState::Failed"));
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void ReferralsPage::ApplyReferral()"),
                          "ReferralNetworkFieldState(referral, session)"));
  // the page and the sheet look it up as they open
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void ReferralsPage::Load()"),
                          "balance_.RefreshReferralNetwork();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void Open()"), "balance_.RefreshReferralNetwork();"));
}

UR_TEST(ReferralSdkState_EveryFigureIsTheSnapshots) {
  const std::string panel =
      FunctionBody(ReadCode("ReferralPanel.cpp"), "void ReferralPanel::Update(");
  UR_EXPECT_TRUE(Contains(panel, "referral.load_state == urnet::ReferralLoadFailed"));
  UR_EXPECT_TRUE(Contains(panel, "referral.capped"));
  UR_EXPECT_TRUE(Contains(panel, "referral.earned_gib_per_day"));
  const std::string account = FunctionBody(
      ReadCode("AccountPage.cpp"), "void AccountPage::ApplyBalance(const AccountBalance& snapshot)");
  UR_EXPECT_TRUE(Contains(account, "referral.earned_gib_per_day"));
  // the celebrations: fed from loaded snapshots, with the server's bonus
  const std::string read =
      FunctionBody(ReadCode("SubscriptionBalance.cpp"), "void SubscriptionBalanceStore::ReadReferral()");
  UR_EXPECT_TRUE(Before(read, "referral_.load_state == urnet::ReferralLoadLoaded",
                        "MaybeCelebrateReferrals(referral_.total_referrals);"));
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_FALSE(Contains(window, "kReferralGiBPerDay"));
  UR_EXPECT_TRUE(Contains(window, "celebration.joined, referral.bonus_gib_per_day)"));
}
