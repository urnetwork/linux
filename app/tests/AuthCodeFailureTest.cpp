// What the auth code sheet says when a create failed (AuthCodeFailure.hpp):
// the limit's line, a refusal's words, else by the sdk's kind of the call's
// error, never the call's text (linux audit LIN-9; owner decision 5). The
// sheet showed the call's text: Go's words, or a 503's "...Retry shortly with
// the same idempotency key...".
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "AuthCodeFailure.hpp"
#include "WiringSource.hpp"

namespace ac = urnw::auth_code;

UR_TEST(AuthCodeFailure_ACallsFailureIsWordedByItsKindNeverItsText) {
  const std::string callText =
      "the operation failed and may or may not have taken effect: 409 Conflict: "
      "{\"error\":\"idempotency_outcome_unknown\"}";
  const struct {
    const char* kind;
    const char* key;
  } cases[] = {
      {"outcome_unknown", "auth_code_create_outcome_unknown"},
      {"in_progress", "auth_code_create_outcome_unknown"},
      {"retry_shortly", "api_error_busy"},
      {"not_sent", "api_error_sign_in_again"},
      {"failed", "auth_code_error"},
  };
  for (const auto& c : cases) {
    const ac::FailureText text = ac::FailureTextFor(false, "", callText, c.kind);
    UR_EXPECT_TRUE_MSG(c.kind, text.words.empty());
    UR_EXPECT_TRUE_MSG(c.kind, std::string(text.line.key) == c.key);
  }
}

UR_TEST(AuthCodeFailure_TheLimitAndARefusalKeepTheirWords) {
  UR_EXPECT_TRUE(std::string(ac::FailureTextFor(true, "", "", "").line.key) ==
                 "site_app_auth_code_limit");
  const ac::FailureText refused = ac::FailureTextFor(false, "Codes are paused for this network.", "", "");
  UR_EXPECT_TRUE(refused.words == "Codes are paused for this network.");
}

// The code sign-in says a sign-in whose outcome is unknown may have used its
// code, and every sign-in screen words a busy server as busy (LIN-12).
UR_TEST(AuthCodeFailureWiring_SignInsWordTheirKind) {
  using urnw::testing::wiring::Contains;
  using urnw::testing::wiring::FunctionBody;
  using urnw::testing::wiring::ReadCode;
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(Contains(window, "kCodeSignInUnconfirmedLine"));
  UR_EXPECT_TRUE(Contains(
      FunctionBody(window, "Glib::ustring SignInFailureText(const AuthResult& r, const char* screenLine) {"),
      "ApiFailureLine(r.apiErrorKind"));
  // the auth code sheet passes the kind its callback read
  UR_EXPECT_TRUE(Contains(ReadCode("AccountPage.cpp"), "err.value_or(std::string()), callKind);"));
}
