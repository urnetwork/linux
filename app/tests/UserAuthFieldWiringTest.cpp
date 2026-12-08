// The login's email or phone field reads the sdk's one rule on every app,
// urnet::classifyUserAuth (owner, 2026-12-08: "Fix now, through the SDK").
// The window kept its own, LooksLikeUserAuth: any text with an "@" (3
// characters or more), or 7 ASCII digits anywhere. So it sent
// "(555) 123-4567" to /auth/login as typed, where Android and Apple say to
// check the phone number's format, and it enabled Get started for "abc",
// which then did nothing.
//
// The window and the verify page need GTK and the SDK, so this reads their
// sources, with comments blanked.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <initializer_list>
#include <string>

#include "WiringSource.hpp"

namespace {

using urnw::testing::wiring::ReadCode;

// The body of `signature` (up to the next top-level definition), "" if absent.
std::string UserAuthFieldBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

// Whether `steps` appear in `text` in order.
bool UserAuthFieldInOrder(const std::string& text, std::initializer_list<const char*> steps) {
  size_t at = 0;
  for (const char* step : steps) {
    const size_t next = text.find(step, at);
    if (next == std::string::npos) return false;
    at = next + std::string(step).size();
  }
  return true;
}

}  // namespace

// The window's own rule is gone, and Get started is enabled by the sdk's
// canContinue wherever the window sets it.
UR_TEST(UserAuthFieldWiring_GetStartedReadsTheSdkRule) {
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(!window.empty());
  UR_EXPECT_TRUE(window.find("LooksLikeUserAuth") == std::string::npos);
  const std::string canContinue =
      UserAuthFieldBody(window, "bool UserAuthCanContinue(const std::string& userAuth) {");
  UR_EXPECT_TRUE(canContinue.find("urnet::classifyUserAuth(userAuth)") != std::string::npos);
  UR_EXPECT_TRUE(canContinue.find("return classification && classification->can_continue;") !=
                 std::string::npos);
  // the field's change and the end of a busy spell both read it
  size_t reads = 0;
  for (size_t at = window.find("UserAuthCanContinue(TrimWhitespace(email_.get_text()))");
       at != std::string::npos;
       at = window.find("UserAuthCanContinue(TrimWhitespace(email_.get_text()))", at + 1)) {
    ++reads;
  }
  UR_EXPECT_TRUE(reads == 2);
  const std::string busy = UserAuthFieldBody(window, "void MainWindow::SetLoginBusy(bool busy) {");
  UR_EXPECT_TRUE(busy.find("UserAuthCanContinue(TrimWhitespace(email_.get_text()))") !=
                 std::string::npos);
  // no Get started for any text at all
  UR_EXPECT_TRUE(window.find("!TrimWhitespace(email_.get_text()).empty()") == std::string::npos);
}

// Get started sends only what the sdk says the login sends, and says how to
// write a phone number in another format instead of sending it.
UR_TEST(UserAuthFieldWiring_GetStartedSends) {
  const std::string window = ReadCode("MainWindow.cpp");
  const std::string getStarted = UserAuthFieldBody(window, "void MainWindow::OnGetStarted() {");
  UR_EXPECT_TRUE(!getStarted.empty());
  UR_EXPECT_TRUE(UserAuthFieldInOrder(
      getStarted,
      {"const auto classification = urnet::classifyUserAuth(userAuth);",
       "if (discoveringLogin_ || !classification || !classification->can_continue) return;",
       "if (classification->continue_shows_phone_format) {",
       "SetLoginError(T_(\"user_auth_phone_format\",", "return;", "host_.StartLogin(userAuth,"}));
}

// "You've got mail" or "Check your phone" reads the same rule.
UR_TEST(UserAuthFieldWiring_VerifyHeading) {
  const std::string views = ReadCode("AuthViews.cpp");
  UR_EXPECT_TRUE(!views.empty());
  UR_EXPECT_TRUE(views.find("userAuth.find('@')") == std::string::npos);
  UR_EXPECT_TRUE(views.find("classification && classification->kind == urnet::UserAuthKindEmail") !=
                 std::string::npos);
}
