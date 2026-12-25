// The notice that an agent's result waits for the person (T71): a locked screen may show it, so
// it says nothing of the result, and a click opens what needs the person and answers nothing.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

}  // namespace

UR_TEST(SidecarDeliveryNotices_AreFollowedWhileTheShellIsOpen) {
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/BotArea.cpp"),
                                  "std::make_shared<bot::DeliveryNotices>(host, notices)"));
}

UR_TEST(SidecarDeliveryNotices_NameNothingAndAreToldOnce) {
  const std::string tell =
      wiring::FunctionBody(wiring::ReadCode("sidecar/bot/DeliveryNotices.cpp"),
                           "void DeliveryNotices::Tell(");
  UR_EXPECT_TRUE(!tell.empty());
  UR_EXPECT_TRUE(!wiring::Contains(tell, "deliveries"));
  UR_EXPECT_TRUE(wiring::Before(tell, "if (snapshot.notice_id == told_) return;", "Post("));
  UR_EXPECT_TRUE(wiring::Contains(tell, "Withdraw(kNotice)"));
}
