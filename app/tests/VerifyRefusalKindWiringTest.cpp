// The verify page shows a translated line chosen by the sdk's kind,
// urnet::verifyRefusalKindForError (owner 2026-12-08), never the server's
// English: a refused code reads verify_input_invalid, the session cap or the
// client limit their own words, a code that was not checked why
// (account_too_many_tries for a 429, site_payment_error_network for no answer,
// api_error_busy for a 503: monitor alert 202, the lines ur.io's verify screen
// uses), any other failure there_was_an_error_logging_in. The sign-in words
// rule showed the server's "Invalid code." here, and the text form of the kind
// read a 429, no answer and a 503 all as there_was_an_error_logging_in.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

UR_TEST(VerifyRefusalKindWiring_ThePageWordsTheSdksKind) {
  using urnw::testing::wiring::ReadCode;
  const std::string host = ReadCode("SdkHost.cpp");
  const size_t start = host.find("void SdkHost::VerifyCode(");
  const std::string verify = host.substr(start, host.find("\n}\n", start) - start);
  UR_EXPECT_TRUE(verify.find("urnet::verifyRefusalKindForError(callError, result.has_value(), refusalCode, "
                             "refusalMessage)") != std::string::npos);
  // the call's error as the callback was handed it, which the sdk resolves to
  // the error it handed out; no error is std::nullopt, never ""
  UR_EXPECT_TRUE(verify.find("const std::optional<std::string>& callError") != std::string::npos);
  UR_EXPECT_TRUE(verify.find("withKind(SignInCallErrored(*err), err, ") != std::string::npos);
  UR_EXPECT_TRUE(verify.find("urnet::verifyRefusalKindFor(") == std::string::npos);
  UR_EXPECT_TRUE(verify.find("SignInCallFailed(\"no result\"), std::nullopt, ") != std::string::npos);
  UR_EXPECT_TRUE(verify.find("SignInRefused(result->error->message), \"\",") == std::string::npos);
  size_t kinds = 0;
  for (size_t at = verify.find("withKind("); at != std::string::npos; at = verify.find("withKind(", at + 1)) {
    ++kinds;
  }
  UR_EXPECT_TRUE(kinds == 5);
  const std::string views = ReadCode("AuthViews.cpp");
  const size_t submit = views.find("void VerifyPage::Submit(");
  const std::string page = views.substr(submit, views.find("\n}\n", submit) - submit);
  UR_EXPECT_TRUE(page.find("r.verifyRefusalKind == urnet::VerifyRefusalKindCode") != std::string::npos);
  UR_EXPECT_TRUE(page.find("r.verifyRefusalKind == urnet::VerifyRefusalKindTooManyTries\n"
                           "                ? Glib::ustring(T_(\"account_too_many_tries\"") != std::string::npos);
  UR_EXPECT_TRUE(page.find("r.verifyRefusalKind == urnet::VerifyRefusalKindUnreachable\n"
                           "                ? Glib::ustring(T_(\"site_payment_error_network\"") != std::string::npos);
  UR_EXPECT_TRUE(page.find("r.verifyRefusalKind == urnet::VerifyRefusalKindBusy\n"
                           "                ? Glib::ustring(T_(\"api_error_busy\"") != std::string::npos);
  UR_EXPECT_TRUE(page.find("T_(\"there_was_an_error_logging_in\"") != std::string::npos);
  UR_EXPECT_TRUE(page.find("r.refusalText") == std::string::npos);
}

// Adding an email or phone to this account and converting a guest have the
// same code step, and their sheets word a failed verify by the same kind. They
// showed the server's English for a refused code and one generic line for a code
// that was not checked.
UR_TEST(VerifyRefusalKindWiring_TheAddedSignInsSheetsWordTheSdksKind) {
  using urnw::testing::wiring::ReadCode;
  for (const char* source : {"AccountPage.cpp", "GuestConversionSheet.cpp"}) {
    const std::string code = ReadCode(source);
    const size_t start = code.find("void VerifyCode(const std::string& userAuth, const std::string& code,");
    UR_EXPECT_TRUE_MSG(source, start != std::string::npos);
    if (start == std::string::npos) continue;
    const std::string verify = code.substr(start, code.find("private:", start) - start);
    UR_EXPECT_TRUE_MSG(source, verify.find("const ApiLine line = AddedSignInVerifyLine(result, err);") != std::string::npos);
    UR_EXPECT_TRUE_MSG(source, verify.find("error = T_(line.key, line.english);") != std::string::npos);
    UR_EXPECT_TRUE_MSG(source, verify.find("result->error->message") == std::string::npos);
  }
  const std::string host = ReadCode("SdkHost.hpp");
  const size_t start = host.find("inline ApiLine AddedSignInVerifyLine(");
  UR_EXPECT_TRUE(start != std::string::npos);
  if (start == std::string::npos) return;
  const std::string line = host.substr(start, host.find("\n}\n", start) - start);
  UR_EXPECT_TRUE(line.find("VerifyFailureLine(urnet::verifyRefusalKindForError(") != std::string::npos);
}
