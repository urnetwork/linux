// The "running low on data" warning goes as soon as new data arrives (owner,
// 2026-12-04). The rule is the sdk's (lowDataWarningEndedForBalance, tested
// there); this reads the call sites with the comments blanked
// (WiringSource.hpp), so prose cannot satisfy a contract:
//   - SdkHost asks the sdk off the main loop, on a worker of its own, the
//     warning then its end for the same balance, and answers on the main loop
//     (the decisions wait on the sdk's auth lock: LowDataWarningRegression.py);
//   - the balance store asks both with the balance it loaded, drops an answer
//     a sign-out or a new session overtook, and calls the ended handler only
//     when that balance warned nothing;
//   - the window withdraws the notification it sent and closes the alert.
// Before, both stayed until the user closed them, and could still say "only 2%
// left" after a refill or a purchase.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

// Each needle occurs after the one before it.
bool InOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

}  // namespace

UR_TEST(LowDataWarningWiring_TheHostAsksTheSdksRule) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  const std::string decide =
      wiring::FunctionBody(host, "void SdkHost::DecideLowDataWarning(");
  UR_EXPECT_TRUE(InOrder(decide, {"lowDataDecider_.Post(", "std::scoped_lock lock(storedSignInMutex_);",
                                  "localState = storedSignInLocalState_;",
                                  "warning = LowDataWarningForBalance(*localState, result);",
                                  "ended = LowDataWarningEndedForBalance(*localState, result);",
                                  "PostToMain([done, warning, ended] { done(warning, ended); });"}));
  UR_EXPECT_FALSE(wiring::Contains(decide, "mutex_)"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(host, "std::optional<urnet::LowDataWarning> SdkHost::LowDataWarningForBalance("),
      "return urnet::lowDataWarningForBalance(localState, result);"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(host, "bool SdkHost::LowDataWarningEndedForBalance("),
      "return urnet::lowDataWarningEndedForBalance(localState, result);"));
  // the decider holds `this`: stopped before any member dies
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "SdkHost::~SdkHost() {"),
                                  "lowDataDecider_.Stop();"));
}

UR_TEST(LowDataWarningWiring_TheStoreAsksAfterTheWarning) {
  const std::string store = wiring::ReadCode("SubscriptionBalance.cpp");
  UR_EXPECT_TRUE(InOrder(store, {"host_.DecideLowDataWarning(",
                                 "*result, [this, epoch, issued](std::optional<urnet::LowDataWarning> lowDataWarning,",
                                 "if (*epoch != issued) return;", "if (lowDataWarning) {",
                                 "if (onLowDataWarning_) onLowDataWarning_(*lowDataWarning);",
                                 "} else if (lowDataWarningEnded && onLowDataWarningEnded_) {",
                                 "onLowDataWarningEnded_();", "Emit();"}));
  // the decisions are SdkHost's alone, made on its worker
  UR_EXPECT_FALSE(wiring::Contains(store, "LowDataWarningForBalance("));
  UR_EXPECT_FALSE(wiring::Contains(store, "LowDataWarningEndedForBalance("));
  const std::string header = wiring::ReadCode("SdkHost.hpp");
  const size_t privateAt = header.find(" private:", header.find("class SdkHost {"));
  const size_t declared = header.find("LowDataWarningForBalance(");
  UR_EXPECT_TRUE(privateAt != std::string::npos && declared != std::string::npos &&
                 privateAt < declared);
}

UR_TEST(LowDataWarningWiring_TheWindowTakesTheWarningAway) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(window.find("balance_.SetLowDataWarningEndedHandler([this] { "
                             "OnLowDataWarningEnded(); });") != std::string::npos);
  // the notification it sent, and the alert it opened
  const std::string warn =
      wiring::FunctionBody(window, "void MainWindow::OnLowDataWarning(const urnet::LowDataWarning& warning) {");
  UR_EXPECT_TRUE(InOrder(warn, {"app->send_notification(kLowDataWarningNoticeId, notification);",
                                "lowDataNoticePosted_ = true;", "CloseLowDataDialog();",
                                "lowDataDialog_ = dialog;",
                                "g_object_add_weak_pointer(G_OBJECT(dialog),"}));
  const std::string over = wiring::FunctionBody(window, "void MainWindow::OnLowDataWarningEnded() {");
  UR_EXPECT_TRUE(InOrder(over, {"if (lowDataNoticePosted_) {", "lowDataNoticePosted_ = false;",
                                "app->withdraw_notification(kLowDataWarningNoticeId);",
                                "CloseLowDataDialog();"}));
  const std::string close = wiring::FunctionBody(window, "void MainWindow::CloseLowDataDialog() {");
  UR_EXPECT_TRUE(InOrder(close, {"if (!lowDataDialog_) return;",
                                 "adw_message_dialog_response(ADW_MESSAGE_DIALOG(lowDataDialog_), \"close\");"}));
}
