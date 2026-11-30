// The onboarding flow checks out through an UpgradeSheet of its own
// (OnboardingWindow::StartCheckout), not the main window's. The balance store
// has one changed handler, MainWindow's, and only the main window's sheet was
// in its fan-out: a purchase made from the onboarding pages stayed on
// "Processing payment", never reached its success (which reports
// purchase.completed) and never timed out. The sheet and the windows need GTK
// and the SDK, so this reads their sources.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <fstream>
#include <sstream>
#include <string>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadOnboardingCheckoutSource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

// The body of `signature` (up to the next top-level definition), "" if absent.
std::string OnboardingCheckoutFunctionBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

UR_TEST(OnboardingCheckoutWiring_TheFlowHasASheetOfItsOwn) {
  const std::string onboarding = ReadOnboardingCheckoutSource("Onboarding.cpp");
  UR_EXPECT_TRUE(!onboarding.empty());
  const std::string start =
      OnboardingCheckoutFunctionBody(onboarding, "void OnboardingWindow::StartCheckout(");
  UR_EXPECT_TRUE(!start.empty());
  UR_EXPECT_TRUE(start.find("checkout_ = std::make_unique<UpgradeSheet>(") != std::string::npos);
}

UR_TEST(OnboardingCheckoutWiring_TheStoreReachesTheFlowsSheet) {
  const std::string window = ReadOnboardingCheckoutSource("MainWindow.cpp");
  UR_EXPECT_TRUE(!window.empty());
  const size_t handler = window.find("balance_.SetChangedHandler([this] {");
  UR_EXPECT_TRUE(handler != std::string::npos);
  if (handler == std::string::npos) return;
  const size_t end = window.find("\n  });\n", handler);
  const std::string body = window.substr(handler, end == std::string::npos ? std::string::npos : end - handler);
  UR_EXPECT_TRUE(body.find("upgradeSheet_->OnBalanceChanged()") != std::string::npos);
  UR_EXPECT_TRUE(body.find("onboarding_->OnBalanceChanged()") != std::string::npos);

  const std::string onboarding = ReadOnboardingCheckoutSource("Onboarding.cpp");
  const std::string relay =
      OnboardingCheckoutFunctionBody(onboarding, "void OnboardingWindow::OnBalanceChanged(");
  UR_EXPECT_TRUE(!relay.empty());
  UR_EXPECT_TRUE(relay.find("checkout_->OnBalanceChanged()") != std::string::npos);
}

}  // namespace
