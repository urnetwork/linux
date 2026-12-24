// What the upgrade sheet says when its checkout page fails
// (CheckoutBridgeError.hpp): the page's codes this app knows read in its own
// words, any other failure says whether money moved with the page's text under
// it, and the sheet uses it for the SDK's hand-back (UpgradeSheet.cpp, read as text: it needs GTK, WebKit and
// the SDK).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "CheckoutBridgeError.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadFile(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

std::string FunctionBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

std::string Key(const urnw::CheckoutFailureText& text) { return text.key ? text.key : ""; }

}  // namespace

// The page's codes (urnet::CheckoutBridgeError*) this app says in its own
// words; any other failure says whether money moved, with the page's text, when
// it has one, under it. The page's text alone didn't say it.
UR_TEST(CheckoutBridgeError_KnownCodesReadInTheAppsWords) {
  const std::string english = "The page's English text.";
  struct Case {
    const char* code;
    const char* key;
  };
  for (const Case& c : {
           Case{"checkout_unavailable", "checkout_error_unavailable"},
           Case{"stripe_unavailable", "checkout_error_payment_form_unavailable"},
       }) {
    const urnw::CheckoutFailureText text =
        urnw::CheckoutFailureTextFor(c.code, english, /*payPage=*/false);
    UR_EXPECT_TRUE_MSG(c.code, Key(text) == c.key);
    UR_EXPECT_TRUE_MSG(c.code, text.pageText.empty());
  }
  // the page's other failures, a code this app does not know, a page before
  // the codes (-1) or no code: the checkout page fails only before its form is
  // up, so nothing was charged
  for (const std::string& message : {english, std::string()}) {
    for (const char* code : {"invalid_request", "checkout_error", "checkout_paused", "-1", ""}) {
      if (std::string(code).empty() && message.empty()) continue;
      const urnw::CheckoutFailureText text =
          urnw::CheckoutFailureTextFor(code, message, /*payPage=*/false);
      UR_EXPECT_TRUE_MSG(code, Key(text) == "payment_failed_not_charged");
      UR_EXPECT_TRUE_MSG(code, text.pageText == message);
    }
    // the pay page's failure, which has no code: its form was up
    const urnw::CheckoutFailureText text =
        urnw::CheckoutFailureTextFor("", message, /*payPage=*/true);
    UR_EXPECT_TRUE(Key(text) == "payment_outcome_unknown");
    UR_EXPECT_TRUE(text.pageText == message);
  }
  // a hand-back that names no failure: this app could not read it, so it
  // cannot say that nothing was charged
  UR_EXPECT_TRUE(Key(urnw::CheckoutFailureTextFor("", "", /*payPage=*/false)) ==
                 "payment_outcome_unknown");
}

// Every key the sheet can show is in the linux catalog with its English as the
// msgid, and translated in every language the app ships.
UR_TEST(CheckoutBridgeError_StringsAreTranslated) {
  const std::string pot = ReadFile("../po/urnetwork.pot");
  const std::string linguas = ReadFile("../po/LINGUAS");
  if (pot.empty() || linguas.empty()) {
    UR_FAIL("could not read po/urnetwork.pot or po/LINGUAS");
    return;
  }
  std::vector<std::string> languages;
  std::istringstream lines(linguas);
  for (std::string line; std::getline(lines, line);) {
    if (!line.empty() && line[0] != '#') languages.push_back(line);
  }
  UR_EXPECT_TRUE(languages.size() >= 28);
  struct Case {
    const char* code;
    bool payPage;
  };
  for (const Case& c : {
           Case{"checkout_unavailable", false},
           Case{"stripe_unavailable", false},
           Case{"checkout_error", false},
           Case{"", true},
       }) {
    const urnw::CheckoutFailureText text = urnw::CheckoutFailureTextFor(c.code, "", c.payPage);
    if (text.key == nullptr) {
      UR_FAIL(std::string(c.code) + " has no string");
      continue;
    }
    const std::string entry = "msgctxt \"" + std::string(text.key) + "\"\nmsgid \"" +
                              std::string(text.english) + "\"\nmsgstr \"";
    UR_EXPECT_TRUE_MSG(std::string(text.key) + " in the pot", pot.find(entry) != std::string::npos);
    for (const auto& language : languages) {
      const std::string po = ReadFile("../po/" + language + ".po");
      const size_t at = po.find(entry);
      UR_EXPECT_TRUE_MSG(std::string(text.key) + " in " + language, at != std::string::npos);
      if (at == std::string::npos) continue;
      const size_t start = at + entry.size();
      const std::string translated = po.substr(start, po.find('"', start) - start);
      UR_EXPECT_TRUE_MSG(std::string(text.key) + " translated in " + language, !translated.empty());
      if (language != "en") {
        UR_EXPECT_TRUE_MSG(std::string(text.key) + " is English in " + language,
                           translated != text.english);
      }
    }
  }
}

// The sheet takes the page's code from the SDK's hand-back and shows its text.
UR_TEST(CheckoutBridgeError_TheCodeReachesTheSheet) {
  const std::string sheet = ReadFile("UpgradeSheet.cpp");
  if (sheet.empty()) {
    UR_FAIL("could not read UpgradeSheet.cpp");
    return;
  }
  const std::string callback = FunctionBody(sheet, "void UpgradeSheet::HandleCheckoutCallback(");
  for (const char* want : {"errorCode = redirect->ErrorCode;",
                           "CheckoutFailureTextFor(errorCode, errorMessage, /*payPage=*/!checkoutRedirect)",
                           "ServerRefusalDisplay(T_(failure.key, failure.english)",
                           "failure.pageText"}) {
    UR_EXPECT_TRUE_MSG(want, callback.find(want) != std::string::npos);
  }
}
