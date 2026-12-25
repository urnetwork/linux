// The notice that a model provider charged past a budget (T60): a locked screen may show it,
// so it names no amount and no agent, and a click opens the page and answers nothing.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

constexpr const char* kNotices = "sidecar/bot/compute/ProviderNotices.cpp";

}  // namespace

UR_TEST(SidecarProviderNotices_AreFollowedWhileTheShellIsOpen) {
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/compute/ComputeArea.cpp"),
                                  "std::make_shared<ProviderNotices>(host, notices)"));
}

UR_TEST(SidecarProviderNotices_NameNoAmountAndNoAgent) {
  const std::string code = wiring::ReadCode(kNotices);
  UR_EXPECT_TRUE(!wiring::Contains(code, "MoneyText"));
  UR_EXPECT_TRUE(!wiring::Contains(code, "BudgetWords"));
  UR_EXPECT_TRUE(!wiring::Contains(code, "overrun->"));
}

UR_TEST(SidecarProviderNotices_AnswerNothingAndGoOnceNothingWaits) {
  const std::string code = wiring::ReadCode(kNotices);
  UR_EXPECT_TRUE(wiring::Contains(code, "ProvidersRoute(notice.provider)"));
  UR_EXPECT_TRUE(!wiring::Contains(code, ".ask("));
  UR_EXPECT_TRUE(!wiring::Contains(code, ".answer("));
  const size_t read = code.find("snapshot.read->state != urnet::SidecarReadContent");
  const size_t gone = code.find("notices_.Withdraw(");
  UR_EXPECT_TRUE(read != std::string::npos && gone != std::string::npos && read < gone);
}
