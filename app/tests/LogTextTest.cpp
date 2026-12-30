// What a log line says about a text or a link the app did not write
// (src/LogText.hpp), and that the log lines of the wallet's sources, the link
// launcher's and the calls' go through it. The addresses are generated for
// these tests; no wallet has them.
// SPDX-License-Identifier: MPL-2.0
#include <cstddef>
#include <regex>
#include <string>
#include <vector>

#include "LogText.hpp"
#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace lt = urnw::logtext;
namespace wiring = urnw::testing::wiring;

// A text comparison the harness has no macro for (UR_EXPECT_EQ prints doubles).
#define UR_EXPECT_TEXT(expected, actual)                                              \
  do {                                                                                \
    const std::string ur_t_e_ = (expected);                                           \
    const std::string ur_t_a_ = (actual);                                             \
    UR_EXPECT_TRUE_MSG(#actual ": expected \"" + ur_t_e_ + "\", got \"" + ur_t_a_ + "\"", \
                       ur_t_e_ == ur_t_a_);                                           \
  } while (0)

namespace {

const std::string kSs58 = "5TestTestTestTestTestTestTestTestTestTestTestTes";
const std::string kEvm = "0x00000000000000000000000000000000000000aa";
const std::string kSolana = "TestTestTestTestTestTestTestTestTestTestTest";
const std::string kShortest = "1TestTestTestTestTestTestT";
const std::string kSignature = "0x" + std::string(128, 'a');

// Every log call in `code` (comments blanked), from its name to its closing
// parenthesis.
std::vector<std::string> LogCalls(const std::string& code) {
  std::vector<std::string> calls;
  const std::regex name("\\b(g_message|g_warning|g_debug|g_info|g_critical|g_printerr|"
                        "std::fprintf|std::printf)\\(");
  for (std::sregex_iterator it(code.begin(), code.end(), name), stop; it != stop; ++it) {
    const size_t start = static_cast<size_t>(it->position());
    size_t at = start + it->str().size();
    int depth = 1;
    bool quoted = false;
    for (; at < code.size() && depth > 0; ++at) {
      const char c = code[at];
      if (quoted) {
        if (c == '\\') ++at;
        else if (c == '"') quoted = false;
      } else if (c == '"') {
        quoted = true;
      } else if (c == '(') {
        ++depth;
      } else if (c == ')') {
        --depth;
      }
    }
    calls.push_back(code.substr(start, at - start));
  }
  return calls;
}

// The raw texts a line must not log: an error's or a message's own words, or a
// link. Codes and kinds (error_kind, outcome.code) are this app's or the sdk's
// fixed words.
std::string RawText(const std::string& call) {
  // the literals' words are the app's own
  std::string rest = std::regex_replace(call, std::regex("\"(\\\\.|[^\"\\\\])*\""), "\"\"");
  // what goes through the helper is taken out, with its arguments
  for (const std::string helper : {"logtext::WithoutAddresses(", "logtext::LinkName("}) {
    for (size_t start = rest.find(helper); start != std::string::npos; start = rest.find(helper)) {
      size_t at = start + helper.size();
      for (int depth = 1; at < rest.size() && depth > 0; ++at) {
        if (rest[at] == '(') ++depth;
        if (rest[at] == ')') --depth;
      }
      rest.erase(start, at - start);
    }
  }
  const std::regex raw("\\b(err|epochErr|error|message|detail|uri|url|asked)"
                       "(\\.c_str\\(\\)|->c_str\\(\\)|->message)");
  std::smatch found;
  return std::regex_search(rest, found, raw) ? found.str() : std::string();
}

}  // namespace

UR_TEST(LogText_LeavesOutAddressesKeysAndSignatures) {
  UR_EXPECT_TEXT("needs_gas: the gas key <left out> has no TAO; send a little TAO to <left out>",
                 lt::WithoutAddresses("needs_gas: the gas key " + kEvm +
                                      " has no TAO; send a little TAO to " + kSs58));
  UR_EXPECT_TEXT("Get \"https://api.example/account?coldkey=<left out>&partial=true\": EOF",
                 lt::WithoutAddresses("Get \"https://api.example/account?coldkey=" + kSs58 +
                                      "&partial=true\": EOF"));
  for (const std::string& value : {kSs58, kEvm, kSolana, kShortest, kSignature}) {
    UR_EXPECT_TEXT("<left out>", lt::WithoutAddresses(value));
    UR_EXPECT_TEXT("a (<left out>), b", lt::WithoutAddresses("a (" + value + "), b"));
  }
}

UR_TEST(LogText_KeepsTheReason) {
  for (const char* const kept : {
           "",
           "invalid_challenge: the session was cancelled",
           "chain_rpc_unreachable: dial tcp 192.0.2.1:443: i/o timeout",
           "insufficient_balance_for_registration_fee",
           "01234567-89ab-cdef-0123-456789abcdef",
           "503 Service Unavailable: try again",
           "Не удалось подключить кошелёк",
       }) {
    UR_EXPECT_TEXT(kept, lt::WithoutAddresses(kept));
  }
  // one character under the shortest address stays, the shortest goes
  UR_EXPECT_EQ(lt::kShortestAddress, kShortest.size());
  UR_EXPECT_TEXT(kShortest.substr(1), lt::WithoutAddresses(kShortest.substr(1)));
}

UR_TEST(LogText_ALinkIsItsName) {
  UR_EXPECT_TEXT("https://ur.io",
                 lt::LinkName("https://ur.io/wallet-connect?address=" + kSs58 + "&message=m"));
  UR_EXPECT_TEXT("https://ur.io", lt::LinkName("https://ur.io/page#token=t"));
  UR_EXPECT_TEXT("https://ur.io", lt::LinkName("https://ur.io?code=c"));
  UR_EXPECT_TEXT("https://ur.io", lt::LinkName("https://ur.io"));
  UR_EXPECT_TEXT("https://ur.io:8443", lt::LinkName("https://ur.io:8443/short-code"));
  UR_EXPECT_TEXT("https://pay.example", lt::LinkName("https://pay.example/i/acct_1/live_a-b_c"));
  UR_EXPECT_TEXT("https://explorer.example",
                 lt::LinkName("https://explorer.example/account/" + kSs58));
  UR_EXPECT_TEXT("socks5h://proxy.example:1080",
                 lt::LinkName("socks5h://user:p@ss@proxy.example:1080/x"));
  UR_EXPECT_TEXT("https://<left out>.proxy.example",
                 lt::LinkName("https://" + kSolana + ".proxy.example/"));
  UR_EXPECT_TEXT("wallet://sign", lt::LinkName("wallet://sign?signature=s"));
  UR_EXPECT_TEXT("file://", lt::LinkName("file:///home/name/folder"));
  UR_EXPECT_TEXT("bitcoin:", lt::LinkName("bitcoin:" + kShortest + "?amount=1"));
  UR_EXPECT_TEXT("mailto:", lt::LinkName("mailto:a@example.com"));
  UR_EXPECT_TEXT("<left out>", lt::LinkName(kSs58));
}

UR_TEST(LogText_AWholeLogGoesThroughTheMask) {
  std::vector<std::string> given;
  const auto mask = [&given](const std::string& text) {
    given.push_back(text);
    return "<" + text + ">";
  };
  const std::string log("a\r\nb\0c\0\0d\n", 10);
  UR_EXPECT_TRUE(lt::MaskedLog(log, mask) == std::string("<a\r\nb>\0<c>\0\0<d\n>", 16));
  UR_EXPECT_EQ(size_t{3}, given.size());
  UR_EXPECT_TEXT("", lt::MaskedLog("", mask));
  UR_EXPECT_TEXT("<one\ntwo>", lt::MaskedLog("one\ntwo", mask));
}

// A log leaves the app as the sdk masks it, from every button that saves or copies one.
UR_TEST(LogText_ASavedLogIsTheMaskedLog) {
  const std::string saved = wiring::ReadCode("SavedLog.hpp");
  UR_EXPECT_TRUE(wiring::Contains(
      saved, "logtext::MaskedLog(log, [](const std::string& text) { return urnet::maskLogText(text); })"));
  UR_EXPECT_TRUE(wiring::Before(saved, "catch (const std::exception& e)", "return std::nullopt;"));
  const std::string save =
      wiring::FunctionBody(wiring::ReadCode("SettingsPage.cpp"), "void SettingsPage::SaveLogsToFile() {");
  UR_EXPECT_FALSE(save.empty());
  UR_EXPECT_FALSE(wiring::Contains(save, "g_file_copy"));
  UR_EXPECT_TRUE(wiring::Before(save, "g_file_load_contents(from,", "masked = LogToSave("));
  UR_EXPECT_TRUE(wiring::Before(save, "masked = LogToSave(",
                                "ok = masked && g_file_replace_contents(target, masked->data(), masked->size(),"));

  const std::string developer = wiring::ReadCode("DeveloperPage.cpp");
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(developer, "text = LogToSave(ComposeSessionLogText());"));
  // its definition and the two above
  UR_EXPECT_EQ(size_t{3}, wiring::CountOf(developer, "ComposeSessionLogText()"));
}

// The reading below finds a raw text, and lets the helper's and the codes by.
UR_TEST(LogText_TheScanKnowsARawText) {
  for (const char* const caught : {
           "g_warning(\"a: %s\", err.c_str());",
           "g_warning(\"a: %s\", err ? err->c_str() : \"none\");",
           "g_message(\"a (%s)\",\n  signature.error.c_str());",
           "g_warning(\"a %lld: %s\", static_cast<long long>(n), message.c_str());",
           "std::fprintf(stderr, \"a: %s\\n\", detail.c_str());",
           "g_warning(\"a %s: %s\", logtext::LinkName(uri).c_str(), error->message);",
           "g_warning(\"open %s\", uri.c_str());",
       }) {
    const std::vector<std::string> calls = LogCalls(caught);
    UR_EXPECT_EQ(size_t{1}, calls.size());
    if (calls.size() == 1) UR_EXPECT_TRUE_MSG(caught, !RawText(calls.front()).empty());
  }
  for (const char* const letBy : {
           "g_warning(\"a: %s\", logtext::WithoutAddresses(err).c_str());",
           "g_warning(\"a: %s\", logtext::WithoutAddresses(err ? *err : \"(none)\").c_str());",
           "g_warning(\"a (%s)\", answer.errorKind.c_str());",
           "g_message(\"a (%s)\", outcome.code.c_str());",
           "g_message(\"a message.c_str() in words\");",
       }) {
    const std::vector<std::string> calls = LogCalls(letBy);
    UR_EXPECT_EQ(size_t{1}, calls.size());
    if (calls.size() == 1) UR_EXPECT_TEXT("", RawText(calls.front()));
  }
}

// No log line of the sources that show, connect or claim for a wallet, nor of
// the one that opens every link, writes such a text as it came.
UR_TEST(LogText_TheWalletSourcesLogNoRawText) {
  for (const char* const file : {"EarningsPage.cpp", "WalletConnect.cpp", "ExternalLaunch.cpp"}) {
    const std::string code = wiring::ReadCode(file);
    UR_EXPECT_FALSE(code.empty());
    const std::vector<std::string> calls = LogCalls(code);
    UR_EXPECT_TRUE(calls.size() > 5);
    for (const std::string& call : calls) {
      const std::string raw = RawText(call);
      if (!raw.empty()) UR_FAIL(std::string(file) + " logs " + raw + " as it came: " + call);
    }
  }
}

// The lines the wallet's errors reach in the sources that log much else.
UR_TEST(LogText_TheOtherLinesAWalletErrorReaches) {
  const struct {
    const char* file;
    const char* line;
    size_t count;
  } lines[] = {
      {"AccountPage.cpp", "\"account: a call failed: %s\"", 1},
      {"AccountPage.cpp", "\"account: add sign-in failed: %s\"", 1},
      {"AccountPage.cpp", "\"account: snackbar unbound; dropping message: %s\"", 1},
      {"SdkHost.cpp", "\"sdkhost: a call to URnetwork got no answer: %s\"", 1},
  };
  for (const auto& want : lines) {
    size_t found = 0;
    for (const std::string& call : LogCalls(wiring::ReadCode(want.file))) {
      if (call.find(want.line) == std::string::npos) continue;
      ++found;
      UR_EXPECT_TRUE_MSG(call, call.find("logtext::WithoutAddresses(") != std::string::npos);
    }
    UR_EXPECT_EQ(want.count, found);
  }
}

// The page of a sign-in is the person's sign-in: a line has no part of it, and none of what an
// error says of it.
UR_TEST(LogText_ASignInsPageIsInNoLine) {
  const std::string code = wiring::ReadCode("ExternalLaunch.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(code, "const Link link{url, \"a sign-in's page\", true};"));
  // an error about the link is its kind and nothing else
  UR_EXPECT_FALSE(wiring::Contains(wiring::FunctionBody(code, "std::string ErrorKind("),
                                   "error->message"));
  UR_EXPECT_FALSE(wiring::Contains(wiring::FunctionBody(code, "void OpenWithPortal("),
                                   "error->message"));
  const std::string open = wiring::FunctionBody(code, "bool OpenSignInPage(");
  for (const std::string& call : LogCalls(open)) UR_EXPECT_FALSE(wiring::Contains(call, "%s"));
  UR_EXPECT_TRUE(wiring::Before(open, "!IsSignInPage(url)", "Open("));
}

// A sign-in's and a purchase's lines say that the step ended and how: no email,
// phone number, sign-in code, token or link that carries one, and of a browser
// sign-in that failed its code, never the provider's text.
UR_TEST(LogText_TheSignInAndPurchaseLinesLogNoValueOfTheirs) {
  const std::regex value(
      "\\b(\\w*[uU]serAuth_?|user_auth|\\w*[eE]mail_?|\\w*[pP]hone\\w*|password_?|\\w*[jJ]wt|"
      "\\w*[tT]oken_?|\\w*[sS]ecret_?|authCode|payUrl|checkoutUrl|\\w*[sS]essionId_?|"
      "\\w*SubscriptionId_?|cardReportStoreId_|refusal|refusalText|returnUrl|verdict\\.error|"
      "r\\.error|state|nonce)(\\.raw\\(\\))?\\.c_str\\(\\)");
  // the reading finds such a value, and lets a code by
  const auto reads = [&value](const std::string& call) { return std::regex_search(call, value); };
  UR_EXPECT_TRUE(reads("g_message(\"to %s\", loginUserAuth_.c_str());"));
  UR_EXPECT_TRUE(reads("g_message(\"%s\", verdict.error.c_str());"));
  UR_EXPECT_FALSE(reads("g_message(\"%s\", code.c_str());"));
  for (const char* const file :
       {"SdkHost.cpp", "MainWindow.cpp", "AuthViews.cpp", "AccountPage.cpp", "Onboarding.cpp",
        "GuestConversionSheet.cpp", "UpgradeSheet.cpp", "SubscriptionBalance.cpp",
        "CryptoInvoiceHost.cpp", "CryptoInvoiceView.cpp"}) {
    const std::string code = wiring::ReadCode(file);
    UR_EXPECT_TRUE_MSG(file, !code.empty());
    for (const std::string& call : LogCalls(code)) {
      UR_EXPECT_TRUE_MSG(std::string(file) + ": " + call, !reads(call));
    }
  }
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(host, "sso::LogReason(r, verdict).c_str()"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "void SdkHost::FinishApiSignIn("),
                                  "code.empty() ? \"no code\" : code.c_str()"));
  // adding a sign-in with a provider: that it failed, without the error's text
  size_t provider = 0;
  for (const std::string& call : LogCalls(wiring::ReadCode("AccountPage.cpp"))) {
    if (call.find("add sign-in with a provider failed") == std::string::npos) continue;
    ++provider;
    UR_EXPECT_TRUE_MSG(call, call.find("result.error") == std::string::npos);
  }
  UR_EXPECT_EQ(size_t{1}, provider);
}

// systemd writes a scope's description to the journal, so the launcher names
// the link there instead of passing it whole.
UR_TEST(LogText_TheLauncherNamesTheLink) {
  const std::string code = wiring::ReadCode("ExternalLaunch.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(code, "SystemdRunArgv(systemdRun, what, command)"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(code, "SpawnInNewScope(opener, link.name, link.secret)"));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(code, "SpawnInNewScope(opener, uri)"));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(code, "SpawnInNewScope(opener, link.uri)"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(code, "Open({uri, logtext::LinkName(uri)})"));
  // the address itself goes to the portal and to the opener, and into no line
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(code, "link.uri") - wiring::CountOf(code, "IsFileUri(link.uri)"));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(code, "asked->uri"));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(code, "+ *asked"));
  // and an error about the link is its kind: its text can quote the link
  const std::string portal = wiring::FunctionBody(code, "void OpenWithPortal(");
  UR_EXPECT_TRUE(wiring::Contains(portal, "ErrorKind(error).c_str()"));
  UR_EXPECT_FALSE(wiring::Contains(portal, "error->message"));
}
