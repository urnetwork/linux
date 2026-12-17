// A new password's length is the sdk's one rule, urnet::passwordLongEnough:
// 12 characters counted as Unicode code points (owner 2026-12-08). The app
// counted UTF-8 bytes, so six Cyrillic letters passed here and failed on the
// mobile apps.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

UR_TEST(PasswordLengthWiring_TheSdksRule) {
  using urnw::testing::wiring::ReadCode;
  const std::string views = ReadCode("AuthViews.cpp");
  UR_EXPECT_TRUE(views.find("urnet::passwordLongEnough(std::string(password_->get_text()))") !=
                 std::string::npos);
  UR_EXPECT_TRUE(views.find("kMinPasswordLength") == std::string::npos);
  const std::string conversion = ReadCode("GuestConversion.hpp");
  UR_EXPECT_TRUE(conversion.find("password.size()") == std::string::npos);
  UR_EXPECT_TRUE(conversion.find("bool passwordLongEnough") != std::string::npos);
  for (const char* file : {"AccountPage.cpp", "GuestConversionSheet.cpp"}) {
    const std::string code = ReadCode(file);
    size_t calls = 0;
    for (size_t at = code.find("urnet::passwordLongEnough("); at != std::string::npos;
         at = code.find("urnet::passwordLongEnough(", at + 1)) {
      ++calls;
    }
    UR_EXPECT_TRUE_MSG(file, calls == 2);
  }
}
