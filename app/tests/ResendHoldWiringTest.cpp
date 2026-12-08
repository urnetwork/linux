// Resend stays off for the sdk's hold after a code was sent again, the same on
// every app (owner 2026-12-08): urnet::defaultVerifyResendSettings, 15 s.
// Android held it 30 s; this app kept its own 15 s.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

UR_TEST(ResendHoldWiring_TheSdksHold) {
  using urnw::testing::wiring::ReadCode;
  const std::string views = ReadCode("AuthViews.cpp");
  UR_EXPECT_TRUE(views.find("const auto resend = urnet::defaultVerifyResendSettings();") != std::string::npos);
  UR_EXPECT_TRUE(views.find("static_cast<unsigned>(resend ? resend->resend_hold_millis : 0)") != std::string::npos);
  UR_EXPECT_TRUE(views.find("kResendCooldownSeconds") == std::string::npos);
}
