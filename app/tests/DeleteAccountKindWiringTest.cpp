// A failed account deletion shows the page's line chosen by the sdk's kind,
// urnet::deleteAccountErrorKindFor (owner 2026-12-08), never the call's own
// error: the page put Go's words under its line when offline.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

UR_TEST(DeleteAccountKindWiring_TheSdksKind) {
  using urnw::testing::wiring::ReadCode;
  const std::string page = ReadCode("AccountPage.cpp");
  UR_EXPECT_TRUE(page.find("urnet::deleteAccountErrorKindFor(err.value_or(std::string()), result.has_value(),") !=
                 std::string::npos);
  UR_EXPECT_TRUE(page.find("err ? &*err : nullptr, result.has_value(), serverError,") == std::string::npos);
}
