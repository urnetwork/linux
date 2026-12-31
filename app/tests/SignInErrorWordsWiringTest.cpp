// Every sign-in path chooses its words by the sdk's one rule,
// urnet::signInErrorText (owner, 2026-12-08: "Fix now, through the SDK"): the
// server's words for a refusal, else the screen's own line, never the call's
// own error. Only single sign-on had the rule (AuthResult::refusalText). The
// discovery, password, code, recovery phrase, create, verify, instant account
// and wallet paths showed AuthResult::error as it came: Go's words offline
// ("Post ...: dial tcp ..."), the raw body of a refusal by HTTP status ("400
// Bad Request: invalid_request"), a bare code; and the verify page dropped the
// server's words for a refused code.
//
// SdkHost and the pages need GTK and the SDK, so this reads their sources, with
// comments blanked.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <initializer_list>
#include <string>

#include "WiringSource.hpp"

namespace {

using urnw::testing::wiring::ReadCode;

// The body of `signature` (up to the next top-level definition), "" if absent.
std::string SignInWordsBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool SignInWordsHas(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

}  // namespace

// The helpers take their words from the sdk's rule.
UR_TEST(SignInErrorWordsWiring_TheHelpersApplyTheSdksRule) {
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string callFailed = SignInWordsBody(host, "AuthResult SignInCallFailed(const std::string& error) {");
  UR_EXPECT_TRUE(SignInWordsHas(callFailed, "r.apiFailed = true;"));
  UR_EXPECT_TRUE(SignInWordsHas(callFailed, "r.refusalText = urnet::signInErrorText(error, std::string());"));
  const std::string refused = SignInWordsBody(host, "AuthResult SignInRefused(const std::string& message) {");
  UR_EXPECT_TRUE(SignInWordsHas(refused, "r.apiFailed = true;"));
  UR_EXPECT_TRUE(SignInWordsHas(refused, "r.refusalText = urnet::signInErrorText(std::string(), message);"));
}

// Each sign-in path hands its failure through them, never raw.
UR_TEST(SignInErrorWordsWiring_EveryPathHandsTheSdksWords) {
  const std::string host = ReadCode("SdkHost.cpp");
  for (const char* signature :
       {"void SdkHost::LoginWithPassword(", "void SdkHost::LoginWithCode(",
        "void SdkHost::LoginWithSeedphrase(", "void SdkHost::HandleNetworkCreateResult(",
        "void SdkHost::VerifyCode(", "void SdkHost::AuthLoginWithWallet(",
        "void SdkHost::RegisterNetworkClient("}) {
    const std::string body = SignInWordsBody(host, signature);
    UR_EXPECT_TRUE_MSG(signature, !body.empty());
    // a call that failed carries the sdk's words, and since the kinds its kind
    // (SignInCallErrored, or the client step's own read of it)
    UR_EXPECT_TRUE_MSG(signature, SignInWordsHas(body, "SignInCallErrored(*err)") ||
                                      SignInWordsHas(body, "SignInCallFailed(*err)"));
    UR_EXPECT_TRUE_MSG(signature, SignInWordsHas(body, "SignInRefused(result->error->message)"));
    UR_EXPECT_TRUE_MSG(signature, !SignInWordsHas(body, "done({false, false, *err});"));
    UR_EXPECT_TRUE_MSG(signature, !SignInWordsHas(body, "done({false, false, result->error->message});"));
  }
  const std::string discovery = SignInWordsBody(host, "void SdkHost::StartLogin(");
  UR_EXPECT_TRUE(SignInWordsHas(discovery, "routing.refusalText = failed.refusalText;"));
  UR_EXPECT_TRUE(SignInWordsHas(discovery, "routing.refusalText = refused.refusalText;"));
  UR_EXPECT_TRUE(!SignInWordsHas(discovery, "routing.error = *err;"));
  const std::string instant = SignInWordsBody(host, "void SdkHost::CreateInstantAccount(");
  UR_EXPECT_TRUE(SignInWordsHas(instant, "out.refusalText = failed.refusalText;"));
  UR_EXPECT_TRUE(SignInWordsHas(instant, "out.refusalText = refused.refusalText;"));
}

// The screens show the sdk's words, or their own line.
UR_TEST(SignInErrorWordsWiring_TheScreensShowTheSdksWords) {
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(SignInWordsHas(SignInWordsBody(window, "Glib::ustring SignInFailureText(const AuthResult& r,"),
                                "r.apiFailed ? r.refusalText : r.error, screenLine);"));
  UR_EXPECT_TRUE(SignInWordsHas(SignInWordsBody(window, "void MainWindow::OnGetStarted() {"),
                                "routing.sessionLimit, routing.clientLimitPrompt, routing.refusalText,"));
  UR_EXPECT_TRUE(SignInWordsHas(SignInWordsBody(window, "void MainWindow::OnInstantSubmit() {"),
                                "account.sessionLimit, client_limit::Prompt::None, account.refusalText,"));
  const std::string views = ReadCode("AuthViews.cpp");
  // the server's words by the sdk's rule, never the call's own error nor a
  // wallet flow's own English (owner decision 5; linux audit LIN-3)
  UR_EXPECT_TRUE(SignInWordsHas(views, "const std::string& words = r.refusalText;"));
  UR_EXPECT_TRUE(!SignInWordsHas(views, "r.apiFailed ? r.refusalText : r.error;"));
  // the verify page words the sdk's kind instead (VerifyRefusalKindWiringTest)
  const std::string verify = SignInWordsBody(views, "void VerifyPage::Submit(");
  UR_EXPECT_TRUE(SignInWordsHas(verify, "r.verifyRefusalKind == urnet::VerifyRefusalKindCode"));
}

// Support inbox 10236: the api's attempt limit (a 429) read as each screen's
// generic line. A call that failed carries the sdk's sign-in kind of its
// error, read in its callback, and the email step, every AuthResult screen and
// the create page word it (SignInFailureKindLine) when the server sent no
// words of its own.
UR_TEST(SignInErrorWordsWiring_TheScreensWordTheSignInKind) {
  const std::string host = ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(SignInWordsHas(SignInWordsBody(host, "AuthResult SignInCallErrored("),
                                "r.signInFailureKind = urnet::signInFailureKindForError(err);"));
  UR_EXPECT_TRUE(SignInWordsHas(SignInWordsBody(host, "void SdkHost::StartLogin("),
                                "routing.signInFailureKind = failed.signInFailureKind;"));
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(SignInWordsHas(SignInWordsBody(window, "Glib::ustring SignInFailureText(const AuthResult& r,"),
                                "SignInFailureKindLine(r.signInFailureKind)"));
  UR_EXPECT_TRUE(SignInWordsHas(SignInWordsBody(window, "void MainWindow::OnGetStarted() {"),
                                "SignInFailureKindLine(routing.signInFailureKind)"));
  UR_EXPECT_TRUE(SignInWordsHas(ReadCode("AuthViews.cpp"), "SignInFailureKindLine(r.signInFailureKind)"));
}

// The line stands under the buttons and the field, outside a low window: the
// page moves to it and it is spoken, whoever sets it.
UR_TEST(SignInErrorWordsWiring_TheLineComesIntoView) {
  const std::string window = ReadCode("MainWindow.cpp");
  const size_t at = window.find("loginError_.property_label().signal_changed().connect(");
  UR_EXPECT_TRUE(at != std::string::npos);
  if (at == std::string::npos) return;
  const std::string shown = window.substr(at, window.find("\n  });\n", at) - at);
  UR_EXPECT_TRUE(SignInWordsHas(shown, "sidecar::Announce(loginError_, loginError_.get_text());"));
  UR_EXPECT_TRUE(SignInWordsHas(shown, "formScroller->get_vadjustment()->clamp_page("));
}
