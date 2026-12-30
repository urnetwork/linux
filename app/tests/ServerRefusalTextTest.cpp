// What the upgrade sheet and Manage subscription say when the server refuses
// (ServerRefusalText.hpp): a code with a line of its own reads as that line
// alone (incorrect_cvc and card_declined, the card payment report's refused
// trial cards, among them), invalid_request and start_failed as the screen's
// own line, and any
// other code or none as the screen's own line with the server's words under
// it. The screens word their refusals with it (UpgradeSheet.cpp and
// AccountPage.cpp, read as text: they need GTK and the SDK).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <cctype>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ServerRefusalText.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

// A file by its path from app/src (UR_SRC_DIR), or "" when it cannot be read.
std::string ReadFile(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

// The body of the function whose definition starts with `signature`, braces
// balanced from the first '{' after it, or "".
std::string FunctionBody(const std::string& source, const std::string& signature) {
  const size_t at = source.find(signature);
  if (at == std::string::npos) return std::string();
  const size_t open = source.find('{', at);
  if (open == std::string::npos) return std::string();
  int depth = 0;
  for (size_t i = open; i < source.size(); ++i) {
    if (source[i] == '{') ++depth;
    if (source[i] == '}' && --depth == 0) return source.substr(open, i - open + 1);
  }
  return std::string();
}

// The code without its whitespace, so a match does not depend on line breaks.
std::string Compact(const std::string& code) {
  std::string out;
  for (const char c : code) {
    if (std::isspace(static_cast<unsigned char>(c)) == 0) out += c;
  }
  return out;
}

// Where `code` starts in `body`, both compacted, or npos.
size_t Find(const std::string& body, const std::string& code) {
  return Compact(body).find(Compact(code));
}

// The line's store key, or "" without one.
std::string Key(const urnw::ServerRefusalText& text) {
  return text.line.key ? text.line.key : "";
}

// The line's English, or "" without one.
std::string English(const urnw::ServerRefusalText& text) {
  return text.line.english ? text.line.english : "";
}

// Both screens' own lines.
const std::vector<urnw::RefusalLine>& ScreenLines() {
  static const std::vector<urnw::RefusalLine> lines = {
      urnw::kUpgradeSheetRefusalLine, urnw::kCheckoutStartUnknownLine,
      urnw::kPaymentOutcomeUnknownLine, urnw::kManageSubscriptionRefusalLine};
  return lines;
}

// A code with a line of its own, and the line's key.
struct CodeLine {
  const char* code;
  const char* key;
};

// Every code with a line of its own.
const std::vector<CodeLine>& CodeLines() {
  static const std::vector<CodeLine> lines = {
      CodeLine{"already_subscribed", "site_payment_error_already_subscribed"},
      CodeLine{"plan_unavailable", "site_payment_error_plan_unavailable"},
      CodeLine{"checkout_unavailable", "checkout_error_unavailable"},
      CodeLine{"incorrect_cvc", "checkout_error_incorrect_cvc"},
      CodeLine{"card_declined", "checkout_error_card_declined"},
      CodeLine{"no_customer", "site_subscription_error_no_customer"},
      CodeLine{"store_unavailable", "site_subscription_error_store_unavailable"},
  };
  return lines;
}

}  // namespace

// A code with a line of its own reads as that line alone, on either screen,
// with the server's words left out.
UR_TEST(ServerRefusalText_CodesWithALineReadAlone) {
  const std::string words = "The server's English sentence.";
  for (const urnw::RefusalLine& screen : ScreenLines()) {
    for (const CodeLine& c : CodeLines()) {
      const urnw::ServerRefusalText text = urnw::ServerRefusalTextFor(c.code, words, screen);
      UR_EXPECT_TRUE_MSG(c.code, Key(text) == c.key);
      UR_EXPECT_TRUE_MSG(c.code, !English(text).empty() && English(text) != screen.english);
      UR_EXPECT_TRUE_MSG(c.code, text.detail.empty());
    }
  }
  // the English of each line, the msgid the catalogs key it on
  struct Source {
    const char* code;
    const char* english;
  };
  for (const Source& s : {
           Source{"already_subscribed",
                  "You already have Pro, so nothing was charged. Manage your subscription from "
                  "your account."},
           Source{"plan_unavailable", "This plan is not available right now. Try again later."},
           Source{"checkout_unavailable",
                  "Checkout isn't available right now. Please try again later."},
           Source{"incorrect_cvc",
                  "Your card's security code (CVC) didn't match. Check the card details and try "
                  "again."},
           Source{"card_declined",
                  "Your card was declined when we checked it with your bank, so the free trial "
                  "didn't start. Try another card."},
           Source{"no_customer", "This network has no Stripe billing details."},
           Source{"store_unavailable",
                  "Stripe could not be reached just now. Try again in a moment."},
       }) {
    const urnw::ServerRefusalText text =
        urnw::ServerRefusalTextFor(s.code, words, urnw::kUpgradeSheetRefusalLine);
    UR_EXPECT_TRUE_MSG(s.code, English(text) == s.english);
  }
}

// invalid_request and start_failed read as the screen's own line, with
// nothing under it.
UR_TEST(ServerRefusalText_RequestAndStartFailuresReadTheScreensLine) {
  for (const urnw::RefusalLine& screen : ScreenLines()) {
    for (const char* code : {"invalid_request", "start_failed"}) {
      const urnw::ServerRefusalText text =
          urnw::ServerRefusalTextFor(code, "Unknown plan.", screen);
      UR_EXPECT_TRUE_MSG(code, Key(text) == screen.key);
      UR_EXPECT_TRUE_MSG(code, English(text) == screen.english);
      UR_EXPECT_TRUE_MSG(code, text.detail.empty());
    }
  }
}

// Any other code, or none (a server from before the codes), reads as the
// screen's own line with the server's words under it. Codes compare exactly.
UR_TEST(ServerRefusalText_OtherRefusalsKeepTheServersWords) {
  const std::string words = "No stripe customer found";
  for (const urnw::RefusalLine& screen : ScreenLines()) {
    for (const char* code : {"", "item_unavailable", "rate_limited", "no_subscription",
                             "ALREADY_SUBSCRIBED", "Invalid_Request", " no_customer"}) {
      const urnw::ServerRefusalText text = urnw::ServerRefusalTextFor(code, words, screen);
      UR_EXPECT_TRUE_MSG(code, Key(text) == screen.key);
      UR_EXPECT_TRUE_MSG(code, English(text) == screen.english);
      UR_EXPECT_TRUE_MSG(code, text.detail == words);
    }
    // a refusal without words reads as the line alone
    const urnw::ServerRefusalText bare = urnw::ServerRefusalTextFor("", "", screen);
    UR_EXPECT_TRUE(Key(bare) == screen.key);
    UR_EXPECT_TRUE(bare.detail.empty());
  }
  // the sheet's lines say whether money moved; "Something went wrong" left the
  // reader to guess (owner 2026-12-22)
  UR_EXPECT_TRUE(std::string(urnw::kUpgradeSheetRefusalLine.key) == "payment_failed_not_charged");
  UR_EXPECT_TRUE(std::string(urnw::kCheckoutStartUnknownLine.key) ==
                 "site_payment_error_outcome_unknown");
  UR_EXPECT_TRUE(std::string(urnw::kPaymentOutcomeUnknownLine.key) == "payment_outcome_unknown");
  UR_EXPECT_TRUE(std::string(urnw::kManageSubscriptionRefusalLine.key) == "something_went_wrong");
}

// The server's words go on the line under the translated line; a line that
// stands alone is shown as it is.
UR_TEST(ServerRefusalText_TheWordsGoUnderTheLine) {
  const urnw::ServerRefusalText alone = urnw::ServerRefusalTextFor(
      "plan_unavailable", "Plan not offered.", urnw::kUpgradeSheetRefusalLine);
  UR_EXPECT_TRUE(urnw::ServerRefusalDisplay("Translated line.", alone) == "Translated line.");
  const urnw::ServerRefusalText under = urnw::ServerRefusalTextFor(
      "", "No stripe customer found", urnw::kManageSubscriptionRefusalLine);
  UR_EXPECT_TRUE(urnw::ServerRefusalDisplay("Translated line.", under) ==
                 "Translated line.\nNo stripe customer found");
}

// A yearly trial that didn't start (its card or its account already had one, or
// the way to pay is no card) read as a payment whose end is unknown, above the
// server's "nothing was charged". It has its own line, else the server's words
// alone, and never the unknown one (owner 2026-12-22).
UR_TEST(ServerRefusalText_ATrialThatDidNotStartNeverReadsAsUnknown) {
  const std::string words = "The server's English sentence.";
  for (const char* key : {"checkout_error_trial_used_card", "checkout_error_trial_used_account"}) {
    const urnw::ServerRefusalText text = urnw::CardReportRefusalTextFor("trial_used", words, key);
    UR_EXPECT_TRUE_MSG(key, Key(text) == key);
    UR_EXPECT_TRUE_MSG(key, English(text).find("already had a free trial, so nothing was charged.") !=
                                std::string::npos);
    UR_EXPECT_TRUE_MSG(key, text.detail.empty());
  }
  for (const char* code : {"trial_used", "trial_needs_card"}) {
    for (const char* key : {"", "a_later_key"}) {
      const urnw::ServerRefusalText alone = urnw::CardReportRefusalTextFor(code, words, key);
      UR_EXPECT_TRUE_MSG(code, Key(alone).empty() && English(alone).empty());
      UR_EXPECT_TRUE_MSG(code, alone.detail == words);
      const urnw::ServerRefusalText bare = urnw::CardReportRefusalTextFor(code, "", key);
      UR_EXPECT_TRUE_MSG(code, Key(bare) == "payment_failed_not_charged" && bare.detail.empty());
    }
  }
  // every other code of a report reads as before
  for (const char* code : {"card_declined", "incorrect_cvc", "", "invalid_request"}) {
    const urnw::ServerRefusalText other = urnw::CardReportRefusalTextFor(code, words, "");
    const urnw::ServerRefusalText before =
        urnw::ServerRefusalTextFor(code, words, urnw::kPaymentOutcomeUnknownLine);
    UR_EXPECT_TRUE_MSG(code, Key(other) == Key(before) && other.detail == before.detail);
  }
}

// Every line a refusal can read as is in the linux catalog with its English as
// the msgid, and the code lines are translated in every language the app
// ships.
UR_TEST(ServerRefusalText_StringsAreTranslated) {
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
    urnw::RefusalLine line;
    bool translatedEverywhere;
  };
  std::vector<Case> cases;
  for (const CodeLine& c : CodeLines()) {
    cases.push_back(Case{urnw::ServerRefusalTextFor(c.code, "", urnw::kUpgradeSheetRefusalLine).line,
                         true});
  }
  for (const urnw::RefusalLine& screen : ScreenLines()) cases.push_back(Case{screen, false});
  for (const urnw::RefusalLine& line :
       {urnw::kUpgradeSheetRefusalLine, urnw::kCheckoutStartUnknownLine,
        urnw::kPaymentOutcomeUnknownLine}) {
    cases.push_back(Case{line, true});
  }
  for (const urnw::RefusalLine& line : urnw::kTrialRefusalLines) cases.push_back(Case{line, true});
  for (const Case& c : cases) {
    const std::string key = c.line.key ? c.line.key : "";
    const std::string entry = "msgctxt \"" + key + "\"\nmsgid \"" +
                              std::string(c.line.english ? c.line.english : "") + "\"\nmsgstr \"";
    UR_EXPECT_TRUE_MSG(key + " in the pot", pot.find(entry) != std::string::npos);
    if (!c.translatedEverywhere) continue;
    for (const auto& language : languages) {
      const std::string po = ReadFile("../po/" + language + ".po");
      const size_t at = po.find(entry);
      UR_EXPECT_TRUE_MSG(key + " in " + language, at != std::string::npos);
      if (at == std::string::npos) continue;
      const size_t start = at + entry.size();
      const std::string translated = po.substr(start, po.find('"', start) - start);
      UR_EXPECT_TRUE_MSG(key + " translated in " + language, !translated.empty());
      if (language != "en") {
        UR_EXPECT_TRUE_MSG(key + " is English in " + language, translated != c.line.english);
      }
    }
  }
}

// A call that failed before any answer passes the sdk's kind as its code
// (ApiFailureText.hpp; the crypto invoice controller's errorCode): its kind's
// line, never the call's text, which a 503 on a money route makes "...Retry
// shortly with the same idempotency key..." (linux audit LIN-8; owner
// decision 5). It used to read as any other code: the line with the text
// under it.
UR_TEST(ServerRefusalText_ACallsFailureIsWordedByItsKindNeverItsText) {
  const std::string callText =
      "the operation failed and may or may not have taken effect: Post "
      "\"https://api.example/stripe/create-checkout-session\": context deadline exceeded";
  for (const urnw::RefusalLine& screen : ScreenLines()) {
    for (const char* kind : {"outcome_unknown", "in_progress", "retry_shortly", "not_sent", "failed"}) {
      const urnw::ServerRefusalText text = urnw::ServerRefusalTextFor(kind, callText, screen);
      UR_EXPECT_TRUE_MSG(kind, text.detail.empty());
      UR_EXPECT_TRUE_MSG(kind, urnw::ServerRefusalDisplay("Line.", text) == "Line.");
    }
    UR_EXPECT_TRUE(Key(urnw::ServerRefusalTextFor("outcome_unknown", callText, screen)) == screen.key);
    UR_EXPECT_TRUE(Key(urnw::ServerRefusalTextFor("failed", callText, screen)) == screen.key);
    UR_EXPECT_TRUE(Key(urnw::ServerRefusalTextFor("retry_shortly", callText, screen)) ==
                   "api_error_busy");
    UR_EXPECT_TRUE(Key(urnw::ServerRefusalTextFor("not_sent", callText, screen)) ==
                   "api_error_sign_in_again");
  }
}

// The upgrade sheet words the hosted checkout's refusal with it, after the
// guest refusal has opened the add sign-in flow and after an embedded failure
// has fallen through to the hosted checkout; a request that got no answer
// is worded by its kind, never its text.
UR_TEST(ServerRefusalText_TheUpgradeSheetWordsTheRefusal) {
  const std::string sheet = ReadFile("UpgradeSheet.cpp");
  if (sheet.empty()) {
    UR_FAIL("could not read UpgradeSheet.cpp");
    return;
  }
  const std::string body = FunctionBody(sheet, "void UpgradeSheet::RequestSession(");
  for (const char* want : {
           "if (result->error) {",
           "const ServerRefusalText refusal = ServerRefusalTextFor("
           "result->error->code.value_or(std::string()), result->error->message, "
           "kUpgradeSheetRefusalLine);",
           "fail(ServerRefusalDisplay(T_(refusal.line.key, refusal.line.english), refusal));",
           "if (err) { FailCheckoutCall(failure.kind); return; }",
       }) {
    UR_EXPECT_TRUE_MSG(want, Find(body, want) != std::string::npos);
  }
  // no failed payment of the sheet reads "Something went wrong"
  UR_EXPECT_TRUE(sheet.find("\"something_went_wrong") == std::string::npos);
  UR_EXPECT_TRUE(Find(FunctionBody(sheet, "void UpgradeSheet::FailCheckoutCall("),
                      "kCheckoutStartUnknownLine") != std::string::npos);
  UR_EXPECT_TRUE(Find(body, "fail(result->error->message)") == std::string::npos);
  // never the call's text, nor the browser's
  UR_EXPECT_TRUE(Find(body, "fail(*err)") == std::string::npos);
  UR_EXPECT_TRUE(Find(body, "fail(message)") == std::string::npos);
  const size_t worded = Find(body, "ServerRefusalTextFor(");
  const size_t guest = Find(body, "RefuseForGuest();");
  const size_t hosted = Find(body, "RequestSession(/*embedded=*/false);");
  const size_t noAnswer = Find(body, "if (err) { FailCheckoutCall(failure.kind); return; }");
  UR_EXPECT_TRUE(worded != std::string::npos && guest != std::string::npos &&
                 hosted != std::string::npos && noAnswer != std::string::npos);
  UR_EXPECT_TRUE(guest < worded);
  UR_EXPECT_TRUE(hosted < worded);
  UR_EXPECT_TRUE(noAnswer < worded);
}

// Manage subscription words the billing portal's refusal with it, and a
// request that got no answer by the sdk's kind of its error, never the call's
// words (FirstMessage keeps only the server's). The portal needs the network
// credential (sdk apiAdminRouteAccess); when the server rejects it at a
// renewal (a 401) the sdk drops it, and the portal is refused before it is
// sent (not_sent) until the person signs in again, so the row says so, as
// Windows does (owner 2026-12-17). It read "Something went wrong." for every
// call that failed.
UR_TEST(ServerRefusalText_ManageSubscriptionWordsTheRefusal) {
  const std::string page = ReadFile("AccountPage.cpp");
  if (page.empty()) {
    UR_FAIL("could not read AccountPage.cpp");
    return;
  }
  const std::string body = FunctionBody(page, "void AccountPage::OpenCustomerPortal(");
  for (const char* want : {
           "if (result && result->error) {",
           "const ServerRefusalText refusal = ServerRefusalTextFor("
           "result->error->code.value_or(std::string()), result->error->message, "
           "kManageSubscriptionRefusalLine);",
           "Snack(Glib::ustring(ServerRefusalDisplay(T_(refusal.line.key, refusal.line.english), "
           "refusal)), true);",
           "FirstMessage(result && result->error ? result->error->message : std::string(), err);",
           // the kind of the very error the callback was handed, read before
           // it posts
           "const std::string callKind = ApiFailureOf(err).kind; PostToMain([this, epoch, seen, "
           "flow, callKind,",
           "const ServerRefusalText failure = ServerRefusalTextFor(err && !callKind.empty() ? "
           "std::string_view(callKind) : std::string_view(api_error::kFailed), std::string(), "
           "kManageSubscriptionRefusalLine);",
           "Snack(Glib::ustring(ServerRefusalDisplay(T_(failure.line.key, failure.line.english), "
           "failure)), true);",
       }) {
    UR_EXPECT_TRUE_MSG(want, Find(body, want) != std::string::npos);
  }
  // no line of the row's own for a call that failed, whatever its kind
  UR_EXPECT_TRUE(Find(body, ": Glib::ustring(message),") == std::string::npos);
  // the refusal is worded before the no-answer line, and returns before it
  const size_t worded = Find(body, "ServerRefusalTextFor(result->error->code");
  const size_t noAnswer = Find(body, "const ServerRefusalText failure = ServerRefusalTextFor(");
  UR_EXPECT_TRUE(worded != std::string::npos && noAnswer != std::string::npos);
  UR_EXPECT_TRUE(worded < noAnswer);
  const size_t returned = Compact(body).find("return;", worded);
  UR_EXPECT_TRUE(returned != std::string::npos && returned < noAnswer);

  // the lines the row reads for each kind
  const urnw::RefusalLine& row = urnw::kManageSubscriptionRefusalLine;
  UR_EXPECT_TRUE(std::string(urnw::ServerRefusalTextFor("not_sent", "", row).line.key) ==
                 "api_error_sign_in_again");
  UR_EXPECT_TRUE(std::string(urnw::ServerRefusalTextFor("retry_shortly", "", row).line.key) ==
                 "api_error_busy");
  for (const char* kind : {"outcome_unknown", "in_progress", "failed"}) {
    UR_EXPECT_TRUE_MSG(kind, std::string(urnw::ServerRefusalTextFor(kind, "", row).line.key) ==
                                 row.key);
  }
}
