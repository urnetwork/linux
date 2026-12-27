// The delete-account sheet's warning about store subscriptions (owner
// 2026-12-08: "Restore re-links + warn on delete"). A subscription keeps
// billing after its account is deleted, so before the confirmation the sheet
// draws the sdk's AccountDeletionViewController (sdk 49747186), opened on the
// Api each time the sheet opens and closed as it hides: the primary waits
// while it checks, a failed check shows the general caution, and each
// subscription that will bill the network again shows when it renews, whether
// deleting the account cancels it (the App Store's never), and a Cancel
// subscription link to the page the controller gives (a Stripe billing portal
// is made on press). The sheet deleted the account without a word about a
// subscription. The sheet needs GTK and the SDK, so this reads its source.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

namespace {

// The AccountDeleteSheet class, comments blanked.
std::string DeleteSheet() {
  const std::string page = ReadCode("AccountPage.cpp");
  const size_t start = page.find("class AccountDeleteSheet : public Gtk::Window {");
  const size_t end = page.find("AccountPage::AccountPage(SdkHost& host");
  if (start == std::string::npos || end == std::string::npos || end < start) return std::string();
  return page.substr(start, end - start);
}

}  // namespace

UR_TEST(DeleteAccountSubscriptionsWiring_TheSheetOpensTheSdksController) {
  const std::string sheet = DeleteSheet();
  UR_EXPECT_FALSE(sheet.empty());
  const std::string open = FunctionBody(sheet, "void OpenSubscriptions()");
  UR_EXPECT_TRUE(Contains(open, "host_.api().openAccountDeletionViewController();"));
  UR_EXPECT_TRUE(Contains(open, "deletionSub_.emplace(deletionVc_->addAccountDeletionListener("));
  UR_EXPECT_TRUE(Contains(open, "ApplySubscriptions(snapshot);"));
  UR_EXPECT_TRUE(Contains(open, "deletionVc_->start();"));
  // no session: the general caution, never a sheet that waits for a check
  // that never runs
  UR_EXPECT_TRUE(Before(open, "failed.check_failed = true;", "if (!CanAct()) {"));
  // each opening checks; hiding the sheet closes the controller
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void Open(bool keyNeedsBackup)"), "OpenSubscriptions();"));
  UR_EXPECT_TRUE(Contains(sheet, "signal_hide().connect([this] { CloseSubscriptions(); });"));
  const std::string close = FunctionBody(sheet, "void CloseSubscriptions()");
  UR_EXPECT_TRUE(Before(close, "deletionSub_.reset();", "deletionVc_->close();"));
  UR_EXPECT_TRUE(Contains(close, "*deletionOpen_ = false;"));
}

// The primary waits while the sdk checks, at the gate and at the commit.
UR_TEST(DeleteAccountSubscriptionsWiring_ThePrimaryWaitsForTheCheck) {
  const std::string sheet = DeleteSheet();
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void Gate()"),
                          "const bool named = !deleting_ && !checking_ && !name_.empty() && "
                          "typed == name_;"));
  // and while the sign-ins at other companies are read, or one still stands
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void Gate()"),
                          "deleteButton_->set_sensitive(named && signIns_->can_delete());"));
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void Submit()"), "if (deleting_ || checking_ || name_.empty() ||"));
  const std::string apply =
      FunctionBody(sheet, "void ApplySubscriptions(const urnet::AccountDeletionSnapshot& snapshot)");
  UR_EXPECT_TRUE(Before(apply, "checking_ = snapshot.checking;", "Gate();"));
}

// The snapshot drawn: checking, the caution, each subscription's lines and
// its Cancel subscription link, all the sdk's.
UR_TEST(DeleteAccountSubscriptionsWiring_TheSnapshotIsDrawn) {
  const std::string sheet = DeleteSheet();
  const std::string apply =
      FunctionBody(sheet, "void ApplySubscriptions(const urnet::AccountDeletionSnapshot& snapshot)");
  UR_EXPECT_TRUE(Before(apply, "if (snapshot.checking) {", "} else if (snapshot.check_failed) {"));
  UR_EXPECT_TRUE(Contains(apply, "\"delete_account_subscriptions_checking\""));
  UR_EXPECT_TRUE(Contains(apply, "\"delete_account_subscriptions_check_failed\""));
  UR_EXPECT_TRUE(Contains(apply, "} else if (snapshot.show_warning && snapshot.subscriptions) {"));
  UR_EXPECT_TRUE(Contains(apply, "LocalDate(subscription.period_end_time / 1000)"));
  UR_EXPECT_TRUE(Contains(apply, "DeleteAccountSubscriptionLine(subscription.store, date)"));
  // whether deleting cancels it is the sdk's deletion_cancels
  UR_EXPECT_TRUE(Before(apply, "if (subscription.deletion_cancels) {", "\"delete_account_subscription_cancelled\""));
  UR_EXPECT_TRUE(Contains(apply, "\"delete_account_subscription_not_cancelled\""));
  UR_EXPECT_TRUE(Contains(apply, "\"site_sub_cancel\""));
  UR_EXPECT_TRUE(Contains(apply, "OpenCancelPage(store);"));

  const std::string page = ReadCode("AccountPage.cpp");
  const std::string line = FunctionBody(
      page, "std::string DeleteAccountSubscriptionLine(const std::string& store, const std::string& date)");
  UR_EXPECT_TRUE(Before(line, "urnet::SubscriptionStoreApple", "\"delete_account_subscription_app_store\""));
  UR_EXPECT_TRUE(Before(line, "urnet::SubscriptionStoreGoogle", "\"delete_account_subscription_google_play\""));
  UR_EXPECT_TRUE(Contains(line, "\"delete_account_subscription_stripe\""));
}

// The cancel page is the controller's, opened at once; one that did not open
// says so.
UR_TEST(DeleteAccountSubscriptionsWiring_TheCancelPageIsTheControllers) {
  const std::string sheet = DeleteSheet();
  const std::string page = FunctionBody(sheet, "void OpenCancelPage(const std::string& store)");
  UR_EXPECT_TRUE(Contains(page, "deletionVc_->cancelPage(store, [this, open](std::string url, std::string errorId) {"));
  UR_EXPECT_TRUE(Contains(page, "errorId == urnet::AccountDeletionCancelPageErrorNone"));
  UR_EXPECT_TRUE(Contains(page, "opened = ext_launch::OpenUri(url);"));
  UR_EXPECT_TRUE(Contains(page, "\"subscription_portal_open_failed\""));
  // the controller's sign_in_again reads the sign-in-again line, never the
  // portal's try-again line (owner 2026-12-17)
  UR_EXPECT_TRUE(Contains(page, "errorId == urnet::AccountDeletionCancelPageErrorSignInAgain"));
  UR_EXPECT_TRUE(Contains(page, "? T_(kApiSignInAgain.key, kApiSignInAgain.english)"));
  UR_EXPECT_TRUE(Before(page, "urnet::AccountDeletionCancelPageErrorSignInAgain",
                        "\"subscription_portal_open_failed\""));
  // no request of the sheet's own, and the portal's session is never logged
  UR_EXPECT_FALSE(Contains(page, "stripeCreateCustomerPortal"));
  UR_EXPECT_FALSE(Contains(page, "launchError->message"));
  UR_EXPECT_FALSE(Contains(sheet, "getSubscriptionDetails"));
}

// The sign-ins at other companies end before the account does: nothing else asks for the
// deletion, and one that still stands holds it until the person goes on without it.
UR_TEST(DeleteAccountSubscriptionsWiring_TheSignInsEndFirst) {
  const std::string sheet = DeleteSheet();
  const std::string submit = FunctionBody(sheet, "void Submit()");
  UR_EXPECT_TRUE(Before(submit, "signIns_->can_delete()", "signIns_->End(goesAnyway_,"));
  UR_EXPECT_TRUE(Before(submit, "if (mayDelete) {", "Commit();"));
  UR_EXPECT_FALSE(Contains(submit, "networkDelete("));
  UR_EXPECT_TRUE(Contains(FunctionBody(sheet, "void Commit()"), "host_.api().networkDelete("));
  UR_EXPECT_TRUE(CountOf(sheet, "Commit();") == 1);
  UR_EXPECT_TRUE(Contains(sheet, "signal_hide().connect([this] { signIns_->Close(); });"));
}
