// The "running low on data" warning goes as soon as new data arrives (owner,
// 2026-12-04). The rule is the sdk's (lowDataWarningEndedForBalance, tested
// there); this reads the call sites with the comments blanked
// (WiringSource.hpp), so prose cannot satisfy a contract:
//   - SdkHost asks the sdk under its lock, and never waits on a command's rpc
//     on the main loop;
//   - the balance store asks it after the warning, with the same balance, and
//     calls the ended handler only when that balance warned nothing;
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
  const std::string ended =
      wiring::FunctionBody(host, "bool SdkHost::LowDataWarningEndedForBalance(");
  UR_EXPECT_TRUE(InOrder(ended, {"if (OnMainLoop()) {",
                                 "if (CommandsBusy() || !lock.try_lock()) return false;",
                                 "if (!localState_) return false;",
                                 "return urnet::lowDataWarningEndedForBalance(*localState_, result);"}));
}

UR_TEST(LowDataWarningWiring_TheStoreAsksAfterTheWarning) {
  const std::string store = wiring::ReadCode("SubscriptionBalance.cpp");
  UR_EXPECT_TRUE(InOrder(store, {"lowDataWarning = host_.LowDataWarningForBalance(*result);",
                                 "lowDataWarningEnded = host_.LowDataWarningEndedForBalance(*result);",
                                 "Emit();", "if (lowDataWarning) {",
                                 "if (onLowDataWarning_) onLowDataWarning_(*lowDataWarning);",
                                 "} else if (lowDataWarningEnded && onLowDataWarningEnded_) {",
                                 "onLowDataWarningEnded_();"}));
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
