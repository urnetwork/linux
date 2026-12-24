// The subscription state's words (SubscriptionState.hpp) and its tracker's
// wiring (owner 2026-11-30). The sdk decides the payment failed notice, the
// free trial's status line, the trial reminder and the other-plan notice, each
// by a localizations key; each key reads as the store's English byte for byte,
// lowered for C++ ({} for one placeholder, {0} and {1} for two, the date
// first), and {price} reads as the plan cards print a price. The balance store keeps one tracker
// per session (made by Start, closed by Stop), feeds it every balance and
// reads its state on the main loop; Account shows the trial's line and asks
// the tracker to read the details again when it opens. The store, the window
// and the page need GTK and the SDK, so their wiring is read as source.
// SPDX-License-Identifier: MPL-2.0
#include <cctype>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include "SubscriptionState.hpp"
#include "TestHarness.hpp"
#include "WiringSource.hpp"

using urnw::subscription_state::BuyProAction;
using urnw::subscription_state::BuyProActionFor;
using urnw::subscription_state::BuyProLabelCopyFor;
using urnw::subscription_state::BuyProNoteCopyFor;
using urnw::subscription_state::Copy;
using urnw::subscription_state::kGuestSignInBody;
using urnw::subscription_state::kGuestSignInPutOff;
using urnw::subscription_state::kGuestSignInTitle;
using urnw::subscription_state::kGuestSignOutAnyway;
using urnw::subscription_state::kGuestSignOutBody;
using urnw::subscription_state::kGuestSignOutTitle;
using urnw::subscription_state::kOtherPlanCancel;
using urnw::subscription_state::kReminderTitle;
using urnw::subscription_state::NoticeCopyFor;
using urnw::subscription_state::OtherPlanCopyFor;
using urnw::subscription_state::PriceText;
using urnw::subscription_state::ReminderBodyCopyFor;
using urnw::subscription_state::ShowsBuyMorePro;
using urnw::subscription_state::TrialStatusCopyFor;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

namespace {

std::string Compact(const std::string& text) {
  std::string out;
  for (const char c : text) {
    if (std::isspace(static_cast<unsigned char>(c)) == 0) out += c;
  }
  return out;
}

// Each needle occurs in `text`, whitespace aside, in this order.
bool InOrder(const std::string& text, std::initializer_list<const char*> needles) {
  const std::string compact = Compact(text);
  size_t at = 0;
  for (const char* needle : needles) {
    const size_t found = compact.find(Compact(needle), at);
    if (found == std::string::npos) {
      UR_FAIL(std::string("missing or out of order: ") + needle);
      return false;
    }
    at = found + 1;
  }
  return true;
}

bool Has(const std::string& text, const std::string& needle) {
  if (Contains(Compact(text), Compact(needle))) return true;
  UR_FAIL("missing: " + needle);
  return false;
}

bool Is(const Copy& copy, const char* key, const char* english) {
  return std::string(copy.key) == key && std::string(copy.english) == english;
}

// Every .cpp, .hpp and .h under src/ with its comments blanked, by its path
// under src/; empty when src/ is not there.
std::vector<std::pair<std::string, std::string>> EverySource() {
  std::vector<std::pair<std::string, std::string>> read;
  const std::filesystem::path src(UR_SRC_DIR);
  if (!std::filesystem::is_directory(src)) return read;
  for (const auto& entry : std::filesystem::recursive_directory_iterator(src)) {
    if (!entry.is_regular_file()) continue;
    const std::string ext = entry.path().extension().string();
    if (ext != ".cpp" && ext != ".hpp" && ext != ".h") continue;
    const std::string name = std::filesystem::relative(entry.path(), src).string();
    read.emplace_back(name, ReadCode(name));
  }
  return read;
}

}  // namespace

// The notice reads as the sdk's key says: the first charge's or the
// renewal's; a key this app does not know reads as the renewal's.
UR_TEST(subscriptionStateNoticeWordsByKey) {
  UR_EXPECT_TRUE(Is(NoticeCopyFor("payment_failed_trial_notice"), "payment_failed_trial_notice",
                    "Your free trial has ended, but the first payment didn't go through. Retry "
                    "the payment to keep Pro."));
  UR_EXPECT_TRUE(Is(NoticeCopyFor("payment_past_due_notice"), "payment_past_due_notice",
                    "Your UR Pro payment didn't go through. Update your payment method to keep "
                    "Pro."));
  for (const char* unknown : {"", "payment_failed_some_new_kind", "PAYMENT_FAILED_TRIAL_NOTICE"}) {
    UR_EXPECT_TRUE_MSG(unknown, std::string(NoticeCopyFor(unknown).key) == "payment_past_due_notice");
  }
}

// The other-plan notice by the sdk's key, in the owner's words of 2026-12-22: we
// turned the other plan's renewal off, or it still renews, by its store. A key
// this app does not know shows no notice.
UR_TEST(subscriptionStateOtherPlanWordsByKey) {
  UR_EXPECT_TRUE(OtherPlanCopyFor("other_plan_renewal_off") != nullptr);
  UR_EXPECT_TRUE(Is(*OtherPlanCopyFor("other_plan_renewal_off"), "other_plan_renewal_off",
                    "Your crypto payment arrived. We turned off the renewal of your other Pro "
                    "plan, so you won't be charged for it again."));
  struct Case {
    const char* key;
    const char* store;
  };
  for (const Case& c : {
           Case{"other_plan_renews_apple", "App Store"},
           Case{"other_plan_renews_google", "Google Play"},
           Case{"other_plan_renews_card", "card"},
           Case{"other_plan_renews_gamma", "Gamma"},
       }) {
    const std::string english =
        std::string("You have two active payments for Pro. Your crypto payment arrived, but your ") +
        c.store + " plan still renews. Cancel it so you aren't charged again.";
    const Copy* copy = OtherPlanCopyFor(c.key);
    UR_EXPECT_TRUE_MSG(c.key, copy != nullptr && Is(*copy, c.key, english.c_str()));
  }
  // the same after a card payment
  UR_EXPECT_TRUE(OtherPlanCopyFor("other_plan_card_renewal_off") != nullptr);
  UR_EXPECT_TRUE(Is(*OtherPlanCopyFor("other_plan_card_renewal_off"), "other_plan_card_renewal_off",
                    "Your card payment arrived. We turned off the renewal of your other Pro plan, "
                    "so you won't be charged for it again."));
  for (const Case& c : {
           Case{"other_plan_card_renews_apple", "App Store"},
           Case{"other_plan_card_renews_google", "Google Play"},
           Case{"other_plan_card_renews_gamma", "Gamma"},
       }) {
    const std::string english =
        std::string("You have two active payments for Pro. Your card payment arrived, but your ") +
        c.store + " plan still renews. Cancel it so you aren't charged again.";
    const Copy* copy = OtherPlanCopyFor(c.key);
    UR_EXPECT_TRUE_MSG(c.key, copy != nullptr && Is(*copy, c.key, english.c_str()));
  }
  for (const char* unknown : {"", "other_plan", "other_plan_renews_newstore"}) {
    UR_EXPECT_TRUE_MSG(unknown, OtherPlanCopyFor(unknown) == nullptr);
  }
  UR_EXPECT_TRUE(Is(kOtherPlanCancel, "other_plan_cancel", "Cancel the other plan"));
}

// The button that sells someone with Pro more, in the owner's words of
// 2026-12-22, by the sdk's keys; Get Pro is the pane's own Upgrade, and a guest
// the server refuses has no button that sells.
UR_TEST(subscriptionStateBuyProWordsByKey) {
  struct Case {
    const char* key;
    const char* english;
  };
  for (const Case& c : {
           Case{"crypto_term_renew", "Renew"},
           Case{"buy_pro_add_year", "Add a year"},
           Case{"buy_pro_change_to_yearly", "Change to yearly"},
       }) {
    const Copy* copy = BuyProLabelCopyFor(c.key);
    UR_EXPECT_TRUE_MSG(c.key, copy != nullptr && Is(*copy, c.key, c.english));
    UR_EXPECT_TRUE_MSG(c.key, ShowsBuyMorePro(/*pro=*/true, /*signsInFirst=*/false, c.key));
    UR_EXPECT_FALSE(ShowsBuyMorePro(false, false, c.key));
    UR_EXPECT_FALSE(ShowsBuyMorePro(true, true, c.key));
  }
  for (const char* unknown : {"", "get_pro", "buy_pro_some_new_button"}) {
    UR_EXPECT_TRUE_MSG(unknown, BuyProLabelCopyFor(unknown) == nullptr);
    UR_EXPECT_FALSE(ShowsBuyMorePro(true, false, unknown));
  }
  UR_EXPECT_TRUE(BuyProNoteCopyFor("buy_pro_new_year_note") != nullptr);
  UR_EXPECT_TRUE(Is(*BuyProNoteCopyFor("buy_pro_new_year_note"), "buy_pro_new_year_note",
                    "Your new year starts when your current time ends."));
  UR_EXPECT_TRUE(BuyProNoteCopyFor("buy_pro_difference_note") != nullptr);
  UR_EXPECT_TRUE(Is(*BuyProNoteCopyFor("buy_pro_difference_note"), "buy_pro_difference_note",
                    "You pay only the difference today."));
  UR_EXPECT_TRUE(BuyProNoteCopyFor("buy_pro_new_plan_note") != nullptr);
  UR_EXPECT_TRUE(Is(*BuyProNoteCopyFor("buy_pro_new_plan_note"), "buy_pro_new_plan_note",
                    "Your new plan starts when your current time ends."));
  UR_EXPECT_TRUE(BuyProNoteCopyFor("") == nullptr);

  UR_EXPECT_TRUE(BuyProActionFor("add_year", false) == BuyProAction::Plans);
  UR_EXPECT_TRUE(BuyProActionFor("add_year", true) == BuyProAction::Crypto);
  UR_EXPECT_TRUE(BuyProActionFor("change_to_yearly", false) == BuyProAction::ChangeToYearly);

  UR_EXPECT_TRUE(Is(kGuestSignOutTitle, "guest_paid_sign_out_title",
                    "Sign out and lose what you paid for?"));
  UR_EXPECT_TRUE(Is(kGuestSignOutBody, "guest_paid_sign_out_body",
                    "You can't sign back in to this network yet, so you would lose what you paid "
                    "for. Add a sign-in method first."));
  UR_EXPECT_TRUE(Is(kGuestSignOutAnyway, "guest_paid_sign_out_anyway", "Sign out anyway"));
  UR_EXPECT_TRUE(Is(kGuestSignInTitle, "add_a_sign_in_method", "Add a sign-in method"));
  UR_EXPECT_TRUE(Is(kGuestSignInBody, "guest_paid_add_sign_in_body",
                    "What you paid for is tied to this device. Add a sign-in method so you don't "
                    "lose it if you lose the device."));
  UR_EXPECT_TRUE(Is(kGuestSignInPutOff, "not_now", "Not now"));
}

// Account's plan pane has the one quiet button, right under the plan, from the
// sdk's decision, read again at every change of the plan, the balance and the
// details. The connect screen and the data notices have none.
UR_TEST(subscriptionStateAccountSellsProMore) {
  const std::string page = ReadCode("AccountPage.cpp");
  InOrder(FunctionBody(page, "void AccountPage::BuildPlanPane() {"),
          {"planValueBox->append(*planRetryButton_);", "buyMoreProButton_->add_css_class(\"ur-pane-action\");",
           "buyMoreProButton_->signal_clicked().connect([this] { OpenBuyMorePro(); });",
           "buyMoreProRow_->set_visible(false);", "planAccountRow_ = row.root;",
           "createAccountButton_->signal_clicked().connect([this] {", "on_create_account();"});
  InOrder(FunctionBody(page, "void AccountPage::ApplyBalance(const AccountBalance& snapshot) {"),
          {"subscription_state::ShowsBuyMorePro(planView == account_plan::PlanView::Pro,",
           "balance_.signsInFirst, buyPro->LabelKey);",
           "buyMoreProButton_->set_label(T_(label.key, label.english));",
           "buyMoreProNote_->set_visible(note != nullptr);", "buyMoreProRow_->set_visible(shows);"});
  InOrder(FunctionBody(page, "void AccountPage::OpenBuyMorePro() {"),
          {"subscription_state::BuyProActionFor(balance_.buyPro->Kind, balance_.buyPro->CryptoOnly)",
           "on_change_to_yearly();", "on_buy_with_crypto();", "on_open_upgrade();"});
  const std::string window = ReadCode("MainWindow.cpp");
  InOrder(window, {"snapshot.signsInFirst = balance_.SignsInFirst();", "snapshot.buyPro = balance_.BuyPro();",
                   "accountPage_->ApplyBalance(snapshot);"});
  Has(window, "accountPage_->on_buy_with_crypto = [this] { "
              "OpenCryptoPayment(URNET_PAYWALL_ENTRY_POINT_GET_PRO); };");
  Has(window, "accountPage_->on_change_to_yearly = [this] { OpenPlanChange(); };");
  Has(FunctionBody(ReadCode("SubscriptionBalance.cpp"),
                   "std::optional<urnet::BuyProOffer> SubscriptionBalanceStore::BuyPro() const {"),
      "return stateTracker_->getBuyProOffer(proTracker_.getShownPlan());");
  for (const char* file : {"ConnectPage.cpp", "ConnectPage.hpp", "DataPlanAlerts.hpp",
                           "InsufficientBalanceNotice.hpp"}) {
    const std::string source = ReadCode(file);
    UR_EXPECT_TRUE_MSG(file, !source.empty());
    UR_EXPECT_FALSE(Contains(source, "BuyPro") || Contains(source, "buyPro"));
  }
}

// Account shows the other-plan notice right after the payment failed notice,
// in its styling, exactly while the tracker reports it: the close only once we
// turned the renewal off, the action only while the notice has a page. The
// action opens ur.io's page signed in, from the app's own constant, and every
// other store's page as the notice names it. The close goes to the tracker,
// which keeps it.
UR_TEST(subscriptionStateAccountShowsTheOtherPlanNotice) {
  const std::string page = ReadCode("AccountPage.cpp");
  InOrder(FunctionBody(page, "void AccountPage::BuildPlanPane() {"),
          {"paymentFailedRow_->set_visible(false);", "otherPlanLine_->add_css_class(\"ur-caption\");",
           "kit::SetAccessibleLabel(*otherPlanClose_, T_(\"close\", \"Close\"));",
           "if (on_close_other_plan) on_close_other_plan();",
           "otherPlanCancelButton_->add_css_class(\"ur-pane-primary\");",
           "otherPlanCancelButton_->signal_clicked().connect([this] { OpenOtherPlan(); });",
           "otherPlanRow_->set_visible(false);", "T_(\"crypto_term_renew\", \"Renew\")"});
  InOrder(FunctionBody(page, "void AccountPage::ApplyBalance(const AccountBalance& snapshot) {"),
          {"notice ? subscription_state::OtherPlanCopyFor(notice->MessageKey) : nullptr;",
           "otherPlanLine_->set_text(T_(copy->key, copy->english));",
           "otherPlanClose_->set_visible(notice->RenewalOff);",
           "otherPlanCancelButton_->set_visible(!notice->CancelUrl.empty());",
           "otherPlanRow_->set_visible(copy != nullptr);"});
  InOrder(FunctionBody(page, "void AccountPage::OpenOtherPlan() {"),
          {"if (!balance_.otherPlan || balance_.otherPlan->CancelUrl.empty()) return;",
           "if (balance_.otherPlan->CancelOnUrIo) {", "OpenUpdatePayment();", "return;",
           "const std::string url = balance_.otherPlan->CancelUrl;", "ext_launch::OpenUri(url)"});
  const std::string window = ReadCode("MainWindow.cpp");
  InOrder(window, {"snapshot.otherPlan = balance_.OtherPlan();", "accountPage_->ApplyBalance(snapshot);"});
  Has(window, "accountPage_->on_close_other_plan = [this] { balance_.CloseOtherPlanNotice(); };");
  Has(FunctionBody(ReadCode("SubscriptionBalance.cpp"),
                   "void SubscriptionBalanceStore::CloseOtherPlanNotice() {"),
      "stateTracker_->closeOtherPlanNotice();");
}

// The status line by the sdk's key, the store's English lowered for C++: a
// price's lines carry the date as {0} and the price as {1}, the others the
// date alone as {}. A key this app does not know shows no line.
UR_TEST(subscriptionStateTrialLineWordsByKey) {
  struct Case {
    const char* key;
    const char* english;
  };
  for (const Case& c : {
           Case{"trial_status_then_yearly", "Free trial ends {0}. Then {1} per year."},
           Case{"trial_status_then_monthly", "Free trial ends {0}. Then {1} per month."},
           Case{"trial_status_renews", "Free trial ends {}. Your plan renews then."},
           Case{"trial_status_no_renew",
                "Free trial ends {}. It won't renew, so you won't be charged."},
       }) {
    const Copy* copy = TrialStatusCopyFor(c.key);
    UR_EXPECT_TRUE_MSG(c.key, copy != nullptr && Is(*copy, c.key, c.english));
  }
  for (const char* unknown : {"", "trial_status", "trial_status_then_weekly"}) {
    UR_EXPECT_TRUE_MSG(unknown, TrialStatusCopyFor(unknown) == nullptr);
  }
  // positional placeholders only with two of them, the date first
  for (const Copy& copy : urnw::subscription_state::kTrialStatusCopies) {
    const std::string english = copy.english;
    const bool two = Contains(english, "{1}");
    UR_EXPECT_TRUE_MSG(copy.key, two ? english.find("{0}") < english.find("{1}") &&
                                           !Contains(english, "{}")
                                     : CountOf(english, "{}") == 1 && !Contains(english, "{0}"));
  }
}

// The reminder's one title, and its body by the sdk's key; a body key this
// app does not know reads as the body without a price.
UR_TEST(subscriptionStateReminderWordsByKey) {
  UR_EXPECT_TRUE(Is(kReminderTitle, "trial_reminder_title", "Your free trial ends {}"));
  UR_EXPECT_TRUE(Is(ReminderBodyCopyFor("trial_reminder_body_yearly"), "trial_reminder_body_yearly",
                    "UR Pro then renews at {} per year. You can cancel anytime before then."));
  UR_EXPECT_TRUE(Is(ReminderBodyCopyFor("trial_reminder_body_monthly"),
                    "trial_reminder_body_monthly",
                    "UR Pro then renews at {} per month. You can cancel anytime before then."));
  UR_EXPECT_TRUE(Is(ReminderBodyCopyFor("trial_reminder_body"), "trial_reminder_body",
                    "UR Pro renews then. You can cancel anytime before then."));
  for (const char* unknown : {"", "trial_reminder_body_weekly"}) {
    UR_EXPECT_TRUE_MSG(unknown, std::string(ReminderBodyCopyFor(unknown).key) == "trial_reminder_body");
  }
}

// {price}: millionths of the currency, as the plan cards print a price
// (FormatMoney); nothing without one.
UR_TEST(subscriptionStatePriceAsThePlanCardsPrintIt) {
  UR_EXPECT_TRUE(PriceText(true, 39990000, "USD") == "$39.99");
  UR_EXPECT_TRUE(PriceText(true, 40000000, "USD") == "$40");
  UR_EXPECT_TRUE(PriceText(true, 4990000, "EUR") == "4.99 EUR");
  UR_EXPECT_TRUE(PriceText(true, 500000, "USD") == "$0.50");
  UR_EXPECT_TRUE(PriceText(false, 39990000, "USD").empty());
}

// One tracker per session: Start makes it on the host's Api after the epoch
// bump, with crypto supported (this app sells crypto for Pro), and listens on
// any thread by marshalling only; Stop and the store's end close it. Its
// state is read on the main loop, and reported to the window after the
// changed handler.
UR_TEST(subscriptionStateOneTrackerPerSession) {
  const std::string store = ReadCode("SubscriptionBalance.cpp");
  UR_EXPECT_TRUE(!store.empty());
  Has(store, "constexpr bool kCryptoPaySupported = true;");
  InOrder(FunctionBody(store, "void SubscriptionBalanceStore::Start() {"),
          {"++*epoch_;", "OpenSubscriptionState();"});
  Has(FunctionBody(store, "void SubscriptionBalanceStore::Stop() {"), "CloseSubscriptionState();");
  InOrder(FunctionBody(store, "SubscriptionBalanceStore::~SubscriptionBalanceStore() {"),
          {"++*epoch_;", "CloseSubscriptionState();"});
  InOrder(FunctionBody(store, "void SubscriptionBalanceStore::OpenSubscriptionState() {"),
          {"CloseSubscriptionState();",
           "urnet::newSubscriptionStateTracker(host_.api(), kCryptoPaySupported)",
           "const uint64_t issued = *epoch;", "stateTracker_->addSubscriptionStateListener(",
           "PostToMain([this, epoch, issued] {", "if (*epoch != issued) return;",
           "ReadSubscriptionState();"});
  InOrder(FunctionBody(store, "void SubscriptionBalanceStore::CloseSubscriptionState() {"),
          {"stateTrackerSub_.reset();", "stateTracker_->close();", "stateTracker_.reset();",
           "subscriptionState_ = urnet::SubscriptionState{};"});
  InOrder(FunctionBody(store, "void SubscriptionBalanceStore::ReadSubscriptionState() {"),
          {"stateTracker_->getState().value_or(urnet::SubscriptionState{})", "Emit();",
           "if (onSubscriptionState_) onSubscriptionState_();"});
  // whether the trial is known is the tracker's (SubscriptionState.TrialKnown)
  Has(ReadCode("SubscriptionBalance.hpp"),
      "bool TrialKnown() const { return subscriptionState_.TrialKnown; }");
  Has(FunctionBody(store, "void SubscriptionBalanceStore::RefreshSubscriptionState() {"),
      "stateTracker_->refresh();");
  Has(FunctionBody(store, "std::optional<urnet::TrialReminderPlan> SubscriptionBalanceStore::ReminderPlan("),
      "return stateTracker_->trialReminderPlan(enabled, scheduledReminderId);");
}

// Every balance the app reads reaches the tracker: the store's read is the
// app's only one, and it feeds each answer that arrived (a failed read is no
// balance), the background poll's included.
UR_TEST(subscriptionStateEveryBalanceReachesTheTracker) {
  const std::vector<std::pair<std::string, std::string>> sources = EverySource();
  UR_EXPECT_TRUE_MSG("the scan saw the sources", sources.size() > 10);
  size_t reads = 0;
  size_t feeds = 0;
  for (const auto& [name, code] : sources) {
    const size_t read = CountOf(code, "subscriptionBalanceForStorefront(") +
                        CountOf(code, ".subscriptionBalance(");
    if (0 < read) UR_EXPECT_TRUE_MSG(name + " reads a balance", name == "SubscriptionBalance.cpp");
    reads += read;
    feeds += CountOf(code, "updateBalance(");
  }
  UR_EXPECT_EQ(size_t{1}, reads);
  UR_EXPECT_EQ(size_t{1}, feeds);
  const std::string store = ReadCode("SubscriptionBalance.cpp");
  InOrder(FunctionBody(store, "void SubscriptionBalanceStore::FetchSubscriptionBalance() {"),
          {"host_.api().subscriptionBalanceForStorefront(", "if (*epoch != issued) return;",
           "if (!ok) {", "} else {", "stateTracker_->updateBalance(result);"});
}

// Account shows the trial's line under the plan's account, by the sdk's key,
// with the day it ends as the app prints a date and the price as the plan
// cards print one; the window relays the trial with the snapshot and asks the
// tracker to read the details again when Account opens.
UR_TEST(subscriptionStateAccountShowsTheTrialLine) {
  const std::string page = ReadCode("AccountPage.cpp");
  InOrder(FunctionBody(page, "void AccountPage::BuildPlanPane() {"),
          {"planAccountRow_->set_visible(false);", "trialStatusLine_ = row.line;",
           "trialStatusRow_->set_visible(false);", "paymentFailedLine_ ="});
  InOrder(FunctionBody(page, "void AccountPage::ApplyBalance(const AccountBalance& snapshot) {"),
          {"ApplyPlanAccount();", "subscription_state::TrialStatusCopyFor(balance_.trial->MessageKey)",
           "T_(copy->key, copy->english), LocalDate(trial.EndTimeMillis / 1000),",
           "subscription_state::PriceText(trial.HasPrice, trial.PriceAmountMicros,",
           "trialStatusRow_->set_visible(copy != nullptr);"});
  const std::string window = ReadCode("MainWindow.cpp");
  InOrder(window, {"snapshot.trial = balance_.Trial();", "accountPage_->ApplyBalance(snapshot);"});
  InOrder(window, {"if (tag == \"account\" && accountPage_) {", "accountPage_->Load();",
                   "balance_.RefreshSubscriptionState();", "host_.CryptoInvoice().Resume();"});
}

// The tables are checked against the sdk's keys where both are in reach: every
// notice, status line and reminder key the sdk names has its words here.
UR_TEST(subscriptionStateTablesMatchTheSdksKeys) {
  const std::string page = ReadCode("AccountPage.cpp");
  for (const char* key : {"urnet::PaymentFailedMessageFirstCharge", "urnet::PaymentFailedMessageRenewal",
                          "urnet::OtherPlanMessageRenewalOff", "urnet::OtherPlanMessageRenewsApple",
                          "urnet::OtherPlanMessageRenewsGoogle", "urnet::OtherPlanMessageRenewsCard",
                          "urnet::OtherPlanMessageRenewsGamma", "urnet::OtherPlanActionCancel",
                          "urnet::TrialStatusMessageThenYearly", "urnet::TrialStatusMessageThenMonthly",
                          "urnet::TrialStatusMessageRenews", "urnet::TrialStatusMessageNoRenew"}) {
    UR_EXPECT_TRUE_MSG(key, Contains(page, std::string("static_assert(")) && Contains(page, key));
  }
  const std::string window = ReadCode("MainWindow.cpp");
  for (const char* key : {"urnet::TrialReminderTitle", "urnet::TrialReminderBodyYearly",
                          "urnet::TrialReminderBodyMonthly", "urnet::TrialReminderBody)",
                          "urnet::TrialReminderActionNone", "urnet::TrialReminderActionSchedule",
                          "urnet::TrialReminderActionCancel"}) {
    UR_EXPECT_TRUE_MSG(key, Contains(window, key));
  }
}
