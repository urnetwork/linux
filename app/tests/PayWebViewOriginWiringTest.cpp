// The payment web view (src/UpgradeSheet.cpp) takes the payment's word only
// from the pay pages' own top document, and loads only what the sdk's pay web
// view rules allow (sdk pay_web_view.go).
//
// The sheet registered its ur-pay message handler in the page's own script
// world, where every frame (Stripe's, a bank's 3D Secure frame) and any page
// the view reached could post to it, behind a relay that forwarded any window
// message of type ur-pay; and "decide-policy" took every urnetwork://
// navigation as the hand-back, opened every window's uri, whatever its
// scheme, through the launcher, and let everything else load. The sheet needs
// GTK, WebKit and the SDK, so its wiring is read as text.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <initializer_list>
#include <string>

#include "WiringSource.hpp"

namespace {

using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

// The code with every run of white space removed.
std::string Compact(const std::string& code) {
  std::string out;
  out.reserve(code.size());
  for (const char c : code) {
    if (c != ' ' && c != '\n' && c != '\t' && c != '\r') out += c;
  }
  return out;
}

void InOrder(const std::string& code, std::initializer_list<const char*> wants) {
  size_t at = 0;
  for (const char* want : wants) {
    const size_t next = code.find(want, at);
    if (next == std::string::npos) {
      UR_FAIL(std::string(Contains(code, want) ? "out of order: " : "missing: ") + want);
      return;
    }
    at = next + std::string(want).size();
  }
}

std::string WebViewSetup() {
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  if (sheet.empty()) UR_FAIL("could not read UpgradeSheet.cpp");
  return Compact(FunctionBody(sheet, "bool UpgradeSheet::EnsureWebView() {"));
}

}  // namespace

UR_TEST(PayWebView_MessageHandlerIsOutOfThePagesReach) {
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  const std::string setup = WebViewSetup();
  // the handler and its relay live in a script world of their own, the relay
  // in the top frame alone
  UR_EXPECT_TRUE(Contains(sheet, "constexpr const char* kPayMessageWorld = \"urnetwork-pay\";"));
  InOrder(setup, {"webkit_user_content_manager_register_script_message_handler(ucm,kPayMessageHandler,kPayMessageWorld);",
                  "conststd::stringrelay=PayMessageRelay();",
                  "webkit_user_script_new_for_world(relay.c_str(),WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,"
                  "WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START,kPayMessageWorld,nullptr,nullptr);"});
  UR_EXPECT_FALSE(Contains(setup, "register_script_message_handler(ucm,kPayMessageHandler,nullptr)"));
  UR_EXPECT_FALSE(Contains(setup, "webkit_user_script_new("));
  // the relay takes only the top window's message to itself on the pay origin
  const std::string relay = Compact(FunctionBody(sheet, "std::string PayMessageRelay() {"));
  InOrder(relay, {"conststd::stringorigin=urnet::PayWebViewOrigin;",
                  "if(!e||e.source!==window||e.origin!=='\"+origin+\"')return;",
                  "if(window.top!==window||window.location.origin!=='\"+origin+\"')return;",
                  "if(!d||d.type!=='ur-pay')return;",
                  "window.webkit.messageHandlers.urpay"});
  // and the sheet checks the top document for each message as it arrives
  InOrder(setup, {"g_signal_connect(ucm,\"script-message-received::urpay\",",
                  "constchar*shown=webkit_web_view_get_uri(WEBKIT_WEB_VIEW(self->webView_));",
                  "if(!urnet::isPayWebViewMessageSource(shown?shown:\"\"))return;",
                  "self->HandlePayMessage(json);"});
}

UR_TEST(PayWebView_NavigationsFollowTheSdkRules) {
  const std::string setup = WebViewSetup();
  const size_t start = setup.find("\"decide-policy\"");
  const size_t end = setup.find("\"load-changed\"");
  if (start == std::string::npos || end == std::string::npos || end < start) {
    UR_FAIL("no decide-policy handler before load-changed in EnsureWebView");
    return;
  }
  const std::string policy = setup.substr(start, end - start);
  InOrder(policy, {"constchar*shown=webkit_web_view_get_uri(webView);",
                   "conststd::stringdocument=shown?shown:\"\";",
                   // a window: hand-back from the pay pages, else a web or mail link to the browser
                   "if(type==WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION){",
                   "webkit_policy_decision_ignore(decision);",
                   "urnet::payWebViewNavigationFor(uri,document,true);",
                   "if(route==urnet::PayWebViewNavigationHandBack){self->HandleCheckoutCallback(uri);}",
                   "elseif(route!=urnet::PayWebViewNavigationRefuse&&urnet::isPayWebViewSystemBrowserUri(uri)){",
                   "ext_launch::OpenUri(uri);",
                   "returnTRUE;",
                   // the top document's and its frames' navigations alike
                   "conststd::stringroute=urnet::payWebViewNavigationFor(uri,document,false);",
                   "if(route==urnet::PayWebViewNavigationLoad)returnFALSE;",
                   "webkit_policy_decision_ignore(decision);",
                   "if(route==urnet::PayWebViewNavigationHandBack)self->HandleCheckoutCallback(uri);",
                   "returnTRUE;"});
  // no hand-back by the scheme alone, and no launch without the check
  UR_EXPECT_FALSE(Contains(policy, "g_str_has_prefix(uri,\"urnetwork://\")"));
  UR_EXPECT_TRUE(Contains(policy, "HandleCheckoutCallback(uri)"));
  size_t launches = 0;
  for (size_t at = policy.find("ext_launch::OpenUri("); at != std::string::npos;
       at = policy.find("ext_launch::OpenUri(", at + 1)) {
    ++launches;
  }
  UR_EXPECT_TRUE(launches == 1);
}
