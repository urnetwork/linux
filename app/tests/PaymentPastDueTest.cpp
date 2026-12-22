// The payment failed notice (owner 2026-11-30, "Card check + Radar") as the
// Account page shows it, and the link its "Update payment method" opens
// (PaymentPastDue.hpp). Whether the notice shows, and its words' key, are the
// sdk's (urnet::SubscriptionStateTracker PaymentFailed): the balance store
// feeds the tracker every balance, no source reads payment_past_due itself,
// and the window relays the tracker's notice to Account. Account shows it by
// the sdk's key, with Retry payment while the failing invoice's page is on
// file, Update payment method (the primary action without it), and Pay with
// crypto while the sdk offers it, which opens the upgrade sheet's crypto
// payment for the yearly plan. Update payment method opens ur.io's Manage
// Subscription with the one-time auth code percent-encoded as its one
// auth_code value, as apple's manageSubscriptionOnWebURL(authCode:) builds
// it, or without a code when none could be created; its base is the app's
// constant, never a url the server supplied. The store, the window, the page
// and the sheet need GTK and the SDK, so their wiring is read as source.
//
// SPDX-License-Identifier: MPL-2.0
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "PaymentPastDue.hpp"
#include "TestHarness.hpp"
#include "WiringSource.hpp"

using urnw::past_due::EncodeQueryValue;
using urnw::past_due::kManageSubscriptionUrl;
using urnw::past_due::UpdatePaymentUrl;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

namespace {

// urnet::PaymentPastDue and the fields of urnet::SubscriptionBalanceResult
// read here, by the generated urnetwork_sdk.hpp's names and types, with its
// generated json conversions: an absent or null key leaves the field unset,
// and an unknown key is skipped.
struct PaymentPastDue {
  std::string store{};
  std::string fail_time{};
  std::string update_payment_url{};
  std::optional<std::string> payment_url;
  std::optional<bool> first_charge;
};

struct SubscriptionBalanceResult {
  int64_t start_balance_byte_count{};
  int64_t balance_byte_count{};
  int64_t open_transfer_byte_count{};
  std::string update_time{};
  std::optional<PaymentPastDue> payment_past_due;
};

template <class T>
void TakePlain(const nlohmann::json& j, const char* name, T& value) {
  if (auto it = j.find(name); it != j.end() && !it->is_null()) it->get_to(value);
}

template <class T>
void TakeOptional(const nlohmann::json& j, const char* name, std::optional<T>& value) {
  if (auto it = j.find(name); it != j.end() && !it->is_null()) value = it->get<T>();
}

void from_json(const nlohmann::json& j, PaymentPastDue& v) {
  if (!j.is_object()) return;
  TakePlain(j, "store", v.store);
  TakePlain(j, "fail_time", v.fail_time);
  TakePlain(j, "update_payment_url", v.update_payment_url);
  TakeOptional(j, "payment_url", v.payment_url);
  TakeOptional(j, "first_charge", v.first_charge);
}

void from_json(const nlohmann::json& j, SubscriptionBalanceResult& v) {
  if (!j.is_object()) return;
  TakePlain(j, "start_balance_byte_count", v.start_balance_byte_count);
  TakePlain(j, "balance_byte_count", v.balance_byte_count);
  TakePlain(j, "open_transfer_byte_count", v.open_transfer_byte_count);
  TakePlain(j, "update_time", v.update_time);
  if (auto it = j.find("payment_past_due"); it != j.end() && !it->is_null()) {
    PaymentPastDue pastDue{};
    it->get_to(pastDue);
    v.payment_past_due = std::move(pastDue);
  }
}

SubscriptionBalanceResult ParseBalance(const char* text) {
  return nlohmann::json::parse(text).get<SubscriptionBalanceResult>();
}

// A Pro network whose free trial's first charge is failing. The wire's urls
// are hosts the app must never attach a sign-in code to.
constexpr const char* kPastDueBalanceJson = R"({
  "start_balance_byte_count": 1073741824,
  "balance_byte_count": 536870912,
  "open_transfer_byte_count": 0,
  "current_subscription": {"subscription_id": "sub-test-1", "store": "stripe", "plan": "yearly"},
  "update_time": "2026-10-26T12:00:00Z",
  "payment_past_due": {
    "store": "stripe",
    "fail_time": "2026-10-20T08:00:00Z",
    "update_payment_url": "https://billing.example/update",
    "payment_url": "https://invoice.example/pay",
    "first_charge": true
  }
})";

// Each needle occurs in `text`, whitespace aside, in this order.
std::string Compact(const std::string& text) {
  std::string out;
  for (const char c : text) {
    if (std::isspace(static_cast<unsigned char>(c)) == 0) out += c;
  }
  return out;
}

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

// Every .cpp, .hpp and .h under src/ with its comments blanked, by its path
// under src/, read once for the tests that scan them all; empty when src/ is
// not there.
const std::vector<std::pair<std::string, std::string>>& EverySource() {
  static const std::vector<std::pair<std::string, std::string>> sources = [] {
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
  }();
  return sources;
}

}  // namespace

UR_TEST(paymentPastDueUpdatePaymentOpensManageSubscriptionWithTheCode) {
  // the server's codes are base64url with "=" padding
  UR_EXPECT_TRUE(UpdatePaymentUrl("AbC-dEf_123=") ==
                 "https://ur.io/app/subscription?auth_code=AbC-dEf_123%3D");
  UR_EXPECT_TRUE(UpdatePaymentUrl("Zm9vYmFy") == "https://ur.io/app/subscription?auth_code=Zm9vYmFy");
}

// "&", "=", "+", "#", "?" and spaces stay inside the one value: the code adds
// no parameter and no fragment, and "+" never reads as a space
UR_TEST(paymentPastDueCodeCannotChangeTheLink) {
  const std::string url = UpdatePaymentUrl("a&next=x#y+z?w v");
  UR_EXPECT_TRUE(url ==
                 "https://ur.io/app/subscription?auth_code=a%26next%3Dx%23y%2Bz%3Fw%20v");
  UR_EXPECT_EQ(size_t{1}, CountOf(url, "?"));
  UR_EXPECT_EQ(size_t{1}, CountOf(url, "="));
  UR_EXPECT_EQ(size_t{0}, CountOf(url, "&"));
  UR_EXPECT_EQ(size_t{0}, CountOf(url, "#"));
  UR_EXPECT_EQ(size_t{0}, CountOf(url, "+"));
  UR_EXPECT_EQ(size_t{0}, CountOf(url, " "));
}

// apple's encoding, byte for byte: urlQueryAllowed without & = + # ?
UR_TEST(paymentPastDueCodeEncodesAsApple) {
  // letters, digits and these marks stay
  UR_EXPECT_TRUE(EncodeQueryValue("AZaz09") == "AZaz09");
  UR_EXPECT_TRUE(EncodeQueryValue("!$'()*,-./:;@_~") == "!$'()*,-./:;@_~");
  // every other ascii mark, "%" included, is encoded
  UR_EXPECT_TRUE(EncodeQueryValue("&=+#? %") == "%26%3D%2B%23%3F%20%25");
  UR_EXPECT_TRUE(EncodeQueryValue("\"<>[\\]^`{|}") == "%22%3C%3E%5B%5C%5D%5E%60%7B%7C%7D");
  // and so is a control byte, and each byte of a non-ascii character
  UR_EXPECT_TRUE(EncodeQueryValue(std::string("\n\t\x7f\0", 4)) == "%0A%09%7F%00");
  UR_EXPECT_TRUE(EncodeQueryValue("\xC3\xA9") == "%C3%A9");
}

// a code that could not be created (an error, or a blank answer) opens the
// page without one, and ur.io asks the user to sign in
UR_TEST(paymentPastDueBlankCodeOpensThePageWithoutOne) {
  UR_EXPECT_TRUE(UpdatePaymentUrl("") == "https://ur.io/app/subscription");
  UR_EXPECT_TRUE(UpdatePaymentUrl(" \n\t") == "https://ur.io/app/subscription");
  UR_EXPECT_FALSE(Contains(UpdatePaymentUrl(""), "auth_code"));
  // the white space around a code is not part of it
  UR_EXPECT_TRUE(UpdatePaymentUrl(" AbC_1=\n") == "https://ur.io/app/subscription?auth_code=AbC_1%3D");
}

// The base is the app's constant whatever the wire says, and no source of the
// app reads a url the server supplied for it: not the wire's
// update_payment_url, not the notice's UpdatePaymentUrl. A sign-in code is
// never attached to one.
UR_TEST(paymentPastDueLinkBaseIsNeverTheWires) {
  UR_EXPECT_TRUE(std::string(kManageSubscriptionUrl) == "https://ur.io/app/subscription");
  const SubscriptionBalanceResult result = ParseBalance(kPastDueBalanceJson);
  UR_EXPECT_TRUE(result.payment_past_due->update_payment_url == "https://billing.example/update");
  UR_EXPECT_TRUE(result.payment_past_due->payment_url == std::string("https://invoice.example/pay"));
  for (const char* code : {"", "AbC-dEf_123=", "a&next=x"}) {
    const std::string url = UpdatePaymentUrl(code);
    UR_EXPECT_TRUE_MSG(code, url.rfind(kManageSubscriptionUrl, 0) == 0);
    UR_EXPECT_TRUE_MSG(code, !Contains(url, "billing.example") && !Contains(url, "invoice.example"));
  }
  UR_EXPECT_TRUE_MSG("the scan saw the sources", EverySource().size() > 10);
  for (const auto& [name, code] : EverySource()) {
    UR_EXPECT_TRUE_MSG(name + " reads the wire's update_payment_url",
                       !Contains(code, "update_payment_url"));
    UR_EXPECT_TRUE_MSG(name + " reads the notice's UpdatePaymentUrl",
                       !Contains(code, ".UpdatePaymentUrl") && !Contains(code, "->UpdatePaymentUrl"));
  }
}

// The notice is the tracker's reading of the balance: the store feeds the
// session's tracker every balance it reads, and no source decides the notice
// from payment_past_due itself.
UR_TEST(paymentPastDueNoticeIsTheTrackers) {
  const std::string store = ReadCode("SubscriptionBalance.cpp");
  UR_EXPECT_TRUE(!store.empty());
  InOrder(FunctionBody(store, "void SubscriptionBalanceStore::FetchSubscriptionBalance() {"),
          {"if (!ok) {", "} else {", "cryptoTerm_ = result->crypto_term;",
           "if (stateTracker_) {", "stateTracker_->updateBalance(result);", "FinishRead(ok);"});
  // FinishRead emits the change, after every read's answer
  InOrder(FunctionBody(store, "void SubscriptionBalanceStore::FinishRead(bool ok) {"), {"Emit();"});
  Has(ReadCode("SubscriptionBalance.hpp"), "return subscriptionState_.PaymentFailed;");
  UR_EXPECT_TRUE_MSG("the scan saw the sources", EverySource().size() > 10);
  // (the field read, not the store keys that start with its name)
  for (const auto& [name, code] : EverySource()) {
    UR_EXPECT_TRUE_MSG(name + " reads the balance's payment_past_due",
                       !Contains(code, ".payment_past_due") && !Contains(code, "->payment_past_due"));
  }
}

// The window relays it to Account with the rest of the snapshot.
UR_TEST(paymentPastDueWindowRelaysItToAccount) {
  const std::string window = ReadCode("MainWindow.cpp");
  InOrder(window, {"snapshot.paymentFailed = balance_.PaymentFailed();",
                   "accountPage_->ApplyBalance(snapshot);"});
}

// Account's plan pane shows the notice exactly while the snapshot carries it,
// under the plan value and above the crypto year's notice, in the crypto
// notice's styling: the caption line by the sdk's key, then its actions.
// Retry payment shows while the notice has a page; without one, Update
// payment method is the primary action. Pay with crypto shows while the sdk
// offers it.
UR_TEST(paymentPastDueAccountShowsTheNotice) {
  const std::string page = ReadCode("AccountPage.cpp");
  const std::string build = FunctionBody(page, "void AccountPage::BuildPlanPane() {");
  InOrder(build,
          {"planValue_->add_controller(planTap);", "paymentFailedLine_->add_css_class(\"ur-caption\");",
           "T_(\"payment_failed_retry\", \"Retry payment\")",
           "retryPaymentButton_->add_css_class(\"ur-pane-primary\");",
           "retryPaymentButton_->signal_clicked().connect([this] { OpenRetryPayment(); });",
           "T_(\"payment_past_due_update_payment\", \"Update payment method\")",
           "updatePaymentButton_->signal_clicked().connect([this] { OpenUpdatePayment(); });",
           "T_(\"payment_failed_pay_with_crypto\", \"Pay with crypto\")",
           "payWithCryptoButton_->add_css_class(\"ur-pane-secondary\");", "on_pay_with_crypto();",
           "paymentFailedRow_->set_visible(false);", "T_(\"crypto_term_renew\", \"Renew\")"});
  const std::string apply =
      FunctionBody(page, "void AccountPage::ApplyBalance(const AccountBalance& snapshot) {");
  InOrder(apply,
          {"if (const std::optional<urnet::PaymentFailedNotice>& notice = balance_.paymentFailed) {",
           "subscription_state::NoticeCopyFor(notice->MessageKey);",
           "paymentFailedLine_->set_text(T_(copy.key, copy.english));",
           "const bool retry = !notice->RetryUrl.empty();", "retryPaymentButton_->set_visible(retry);",
           "updatePaymentButton_->remove_css_class(retry ? \"ur-pane-primary\" : \"ur-pane-secondary\");",
           "updatePaymentButton_->add_css_class(retry ? \"ur-pane-secondary\" : \"ur-pane-primary\");",
           "payWithCryptoButton_->set_visible(notice->CryptoOffered);",
           "paymentFailedRow_->set_visible(balance_.paymentFailed.has_value());"});
  // the words are the sdk's key's: no literal notice text is left in the page
  UR_EXPECT_FALSE(Contains(page, "T_(\"payment_past_due_notice\""));
}

// Retry payment opens the page the notice names in the browser, read at the
// press, and observes the launch; the page is never logged and carries no
// sign-in code.
UR_TEST(paymentPastDueRetryOpensTheInvoicePage) {
  const std::string page = ReadCode("AccountPage.cpp");
  const std::string retry = FunctionBody(page, "void AccountPage::OpenRetryPayment() {");
  InOrder(retry, {"balance_.paymentFailed ? balance_.paymentFailed->RetryUrl : std::string();",
                  "if (url.empty()) return;",
                  "ext_launch::OpenUri(url)",
                  "T_(\"something_went_wrong\", \"Something went wrong.\")"});
  UR_EXPECT_EQ(size_t{1}, CountOf(retry, "OpenUri(url)"));
  UR_EXPECT_FALSE(Contains(retry, "authCodeCreate") || Contains(retry, "UpdatePaymentUrl("));
}

// Pay with crypto opens the upgrade sheet's crypto payment: the window's
// fork for a guest the server refuses, then the sheet on the yearly plan with a coin (the device's
// last while offered, else the coin a tap on the first tab chooses), or the
// payment already going on. The plans' opening is a paywall impression from
// the payment failed notice (entry point payment_failed, as android and apple
// tag it); the invoice's is none.
UR_TEST(paymentPastDuePayWithCryptoOpensTheCryptoPayment) {
  const std::string window = ReadCode("MainWindow.cpp");
  Has(window, "accountPage_->on_pay_with_crypto = [this] {");
  Has(window, "OpenCryptoPayment(URNET_PAYWALL_ENTRY_POINT_PAYMENT_FAILED);");
  InOrder(FunctionBody(window, "void MainWindow::OpenCryptoPayment(std::string entryPoint) {"),
          {"if (balance_.SignsInFirst()) {",
           "DivertGuestToConversion([this, entryPoint] { OpenCryptoPayment(entryPoint); });",
           "if (!crypto_pay::InvoiceInProgress(host_.CryptoInvoice().State())) {",
           "host_.events().PaywallShown(entryPoint, \"\", balance_.OfferActive());",
           "upgradeSheet_->OpenCrypto();"});
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  InOrder(FunctionBody(sheet, "void UpgradeSheet::OpenCrypto() {"),
          {"if (crypto_pay::InvoiceInProgress(host_.CryptoInvoice().State())) {", "OpenInvoice();",
           "Open();",
           "if (state_ != State::Options || crypto_pay::IsCoin(method_) || !refusal_.empty()) return;",
           "const std::string coin = methodRow_->FirstTabCoin();", "SelectMethod(coin);",
           "methodPicked_ = true;"});
  const std::string row = ReadCode("PaymentMethodRow.cpp");
  InOrder(FunctionBody(row, "std::string PaymentMethodRow::FirstTabCoin() const {"),
          {"for (const crypto_pay::PaymentTabView& tab : tabs_) {",
           "TabCoinFor(tab, lastChosen_.In(tab.id), remembered_);",
           "if (crypto_pay::MethodOffered(tabs_, coin)) return coin;"});
}

// The action creates a one-time auth code, then opens Manage Subscription with
// it, or without one when it could not be created: an error or a blank code.
// The create is a keyed call with no app timer (owner decision 8): past about
// 10 s the page says it is still working, and the sdk's operation ends it. An
// answer for a session that has ended opens nothing, and neither the code nor
// the link carrying it is logged.
UR_TEST(paymentPastDueUpdatePaymentSignsInWithAOneTimeCode) {
  const std::string page = ReadCode("AccountPage.cpp");
  const std::string open = FunctionBody(page, "void AccountPage::OpenUpdatePayment() {");
  InOrder(open, {"if (openingUpdatePayment_) return;", "if (!CanCallApi()) {",
                 "openingUpdatePayment_ = true;", "updatePaymentButton_->set_sensitive(false);",
                 "args.duration_minutes = kAuthCodeMinutes;", "args.uses = kAuthCodeUses;",
                 "updatePaymentFlow_.Begin(", "kStillWorking", "if (flow == 0) return;",
                 "host_.api().authCodeCreate(", "if (*epoch != seen) return;",
                 "if (!updatePaymentFlow_.Settle(flow)) return;",
                 "const std::string code = result && !err && !result->error",
                 "? result->auth_code.value_or(std::string())", ": std::string();",
                 "FinishUpdatePayment(code);"});
  UR_EXPECT_FALSE(Contains(open, "code.c_str()"));
  UR_EXPECT_FALSE(Contains(open, "kApiTimeoutMs"));
  const std::string finish =
      FunctionBody(page, "void AccountPage::FinishUpdatePayment(const std::string& authCode) {");
  InOrder(finish, {"openingUpdatePayment_ = false;", "updatePaymentButton_->set_sensitive(true);",
                   "const std::string url = past_due::UpdatePaymentUrl(authCode);",
                   "ext_launch::OpenUri(url)",
                   "T_(\"something_went_wrong\", \"Something went wrong.\")"});
  UR_EXPECT_FALSE(Contains(finish, "authCode.c_str()"));
  UR_EXPECT_EQ(size_t{1}, CountOf(finish, "OpenUri(url)"));
  // a sign-out drops the code in flight and frees the button; a reload keeps
  // a code still being created, and its button busy (owner decision 8)
  const std::string release =
      FunctionBody(page, "void AccountPage::ReleaseInFlight(bool sessionEnded) {");
  InOrder(release, {"if (sessionEnded) {", "updatePaymentFlow_.Abandon();",
                    "openingUpdatePayment_ = updatePaymentFlow_.Running();",
                    "updatePaymentButton_->set_sensitive(!openingUpdatePayment_);"});
  Has(FunctionBody(page, "AccountPage::~AccountPage() {"), "updatePaymentFlow_.Abandon();");
}
