// The add sheet and the host it drives need GTK and the SDK, so this reads
// their sources: the sheet offers every method (AddSignInFlow.hpp), its single
// sign-on options with the sign-in screen's button as the api lists them, each
// one runs the host's add flow, and the host's add flows end in add-auth, never
// in authLogin or a new jwt.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "WiringSource.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadAddSignInSource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

// The body of `signature` (up to the next top-level definition), "" if absent.
std::string FunctionBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

std::string AddSheetSource() {
  const std::string source = ReadAddSignInSource("AccountPage.cpp");
  const size_t start = source.find("class AccountAddAuthSheet : public Gtk::Window");
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("class AccountAuthCodeSheet", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

UR_TEST(AddSignInWiring_TheSheetOffersEveryMethod) {
  const std::string sheet = AddSheetSource();
  UR_EXPECT_TRUE(!sheet.empty());
  UR_EXPECT_TRUE(sheet.find("addsignin::Methods()") != std::string::npos);
  UR_EXPECT_TRUE(sheet.find("addsignin::WalletChains()") != std::string::npos);
  UR_EXPECT_TRUE(sheet.find("host_.AddSignInWithSso(") != std::string::npos);
  UR_EXPECT_TRUE(sheet.find("host_.AddSignInWithSolana(") != std::string::npos);
  UR_EXPECT_TRUE(sheet.find("host_.AddSignInWithBittensor(") != std::string::npos);
  UR_EXPECT_TRUE(sheet.find("NewBittensorWalletChooser(") != std::string::npos);
  // the sheet never signs in
  UR_EXPECT_TRUE(sheet.find("host_.SignInWith") == std::string::npos);
  UR_EXPECT_TRUE(sheet.find("authLogin") == std::string::npos);
}

UR_TEST(AddSignInWiring_HostAddFlowsNeverSignIn) {
  const std::string host = ReadAddSignInSource("SdkHost.cpp");
  UR_EXPECT_TRUE(!host.empty());
  for (const char* signature :
       {"void SdkHost::AddSignInWithSso(", "void SdkHost::AddSignInWithSolana(",
        "void SdkHost::AddSignInWithBittensor(", "void SdkHost::AddAuthMethod("}) {
    const std::string body = FunctionBody(host, signature);
    UR_EXPECT_TRUE_MSG(signature, !body.empty());
    UR_EXPECT_TRUE_MSG(signature, body.find("authLogin") == std::string::npos);
    UR_EXPECT_TRUE_MSG(signature, body.find("setByJwt") == std::string::npos);
    UR_EXPECT_TRUE_MSG(signature, body.find("RegisterNetworkClient") == std::string::npos);
    UR_EXPECT_TRUE_MSG(signature, body.find("walletAuthDone_") == std::string::npos);
  }
  UR_EXPECT_TRUE(FunctionBody(host, "void SdkHost::AddAuthMethod(").find("api_->addAuth(") !=
                 std::string::npos);
  // the Bittensor add asks for its own purpose
  UR_EXPECT_TRUE(FunctionBody(host, "void SdkHost::AddSignInWithBittensor(")
                     .find("bittensor::kPurposeAdd") != std::string::npos);
}

// The Solana add's challenge (asked on the connect return, which a sign-in
// shares) carries the route's purpose to the request: the server issues an add
// challenge only to the network whose credential asks, and add-auth takes no
// other. A network creation still asks for a sign-in challenge.
UR_TEST(AddSignInWiring_TheSolanaAddAsksForTheAddChallenge) {
  namespace wiring = urnw::testing::wiring;
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(!host.empty());
  const std::string request = wiring::FunctionBody(host, "void SdkHost::RequestWalletChallenge(");
  UR_EXPECT_TRUE_MSG("the request sends the purpose",
                     wiring::Contains(request, "args.purpose = purpose;"));
  // each call's arguments up to its callback's capture list, less the definition
  std::vector<std::string> calls;
  const std::string call = "RequestWalletChallenge(";
  for (size_t at = host.find(call); at != std::string::npos; at = host.find(call, at + 1)) {
    if (at >= 9 && host.compare(at - 9, 9, "SdkHost::") == 0) continue;
    const size_t args = at + call.size();
    calls.push_back(host.substr(args, host.find('[', args) - args));
  }
  UR_EXPECT_TRUE_MSG("the connect return's and the creation's challenges", calls.size() >= 2);
  int adds = 0;
  for (const std::string& args : calls) {
    if (wiring::Contains(args, "ChallengePurpose(") || wiring::Contains(args, "kPurposeAdd")) {
      ++adds;
    }
  }
  UR_EXPECT_TRUE_MSG("only the connect return's challenge may ask for the add purpose", adds == 1);
  const size_t handler = host.find("wallet_.on_public_key = ");
  const size_t end = host.find("wallet_.on_signature = ", handler);
  const size_t connect = host.find(call, handler);
  UR_EXPECT_TRUE_MSG("the connect return asks for a challenge",
                     handler != std::string::npos && connect < end && end != std::string::npos);
  if (handler == std::string::npos || connect >= end || end == std::string::npos) return;
  const size_t args = connect + call.size();
  UR_EXPECT_TRUE_MSG("the connect return's challenge asks under the route's purpose",
                     wiring::Contains(host.substr(args, host.find('[', args) - args),
                                      "bridge::ChallengePurpose(route)"));
}

// The api's sso return is routed by owner: the sign-in call sits only under
// the sign-in route, and an add-owned attempt is marked so.
UR_TEST(AddSignInWiring_SsoReturnsAreRoutedByOwner) {
  const std::string host = ReadAddSignInSource("SdkHost.cpp");
  const size_t sso = host.find("wallet_.on_sso = ");
  UR_EXPECT_TRUE(sso != std::string::npos);
  if (sso == std::string::npos) return;
  const size_t end = host.find("wallet_.on_error = ", sso);
  const std::string handler = host.substr(sso, end - sso);
  const size_t route = handler.find("addsignin::RouteSso(");
  const size_t signIn = handler.find("case addsignin::SsoRoute::SignIn:");
  const size_t login = handler.find("AuthLoginWithSso(");
  UR_EXPECT_TRUE(route != std::string::npos);
  UR_EXPECT_TRUE(signIn != std::string::npos && login != std::string::npos && login > signIn);
  UR_EXPECT_TRUE(handler.find("AuthLoginWithSso(", login + 1) == std::string::npos);
  UR_EXPECT_TRUE(FunctionBody(host, "void SdkHost::AddSignInWithSso(")
                     .find("ssoOwner_ = addsignin::Owner::AddSignIn") != std::string::npos);
  UR_EXPECT_TRUE(FunctionBody(host, "void SdkHost::SignInWithSso(")
                     .find("ssoOwner_ = addsignin::Owner::SignIn") != std::string::npos);
}

// The sheet's single sign-on options (Google, Apple, Microsoft, X) start with
// the sign-in screen's own button (MakeSsoButton), and show as the sdk's
// stack has them, with no read of the api's list when the sheet opens (owner
// 2026-12-07).
UR_TEST(AddSignInWiring_TheSsoOptionsFollowTheStack) {
  namespace wiring = urnw::testing::wiring;
  const std::string account = wiring::ReadCode("AccountPage.cpp");
  const size_t start = account.find("class AccountAddAuthSheet : public Gtk::Window");
  const size_t end = account.find("class AccountAuthCodeSheet", start);
  UR_EXPECT_TRUE(start != std::string::npos && end != std::string::npos);
  if (start == std::string::npos || end == std::string::npos) return;
  const std::string sheet = account.substr(start, end - start);
  UR_EXPECT_TRUE(wiring::Contains(sheet, "Gtk::Button* start = MakeSsoButton(provider);"));
  UR_EXPECT_FALSE(wiring::Contains(sheet, "\"ur-btn-primary\""));
  for (const char* page : {"addsignin::Method::Google, sso::Provider::Google,",
                           "addsignin::Method::Apple, sso::Provider::Apple,",
                           "addsignin::Method::Microsoft, sso::Provider::Microsoft,",
                           "addsignin::Method::X, sso::Provider::X,"}) {
    UR_EXPECT_TRUE_MSG(page, wiring::Contains(sheet, page));
  }
  UR_EXPECT_TRUE(wiring::Contains(sheet, "ApplySignInStack(SdkHost::DefaultSignInStack());"));
  UR_EXPECT_FALSE(wiring::Contains(sheet, "LoadSignInStack"));
  const std::string apply = wiring::FunctionBody(
      sheet, "void ApplySignInStack(const std::vector<std::string>& stack) {");
  UR_EXPECT_TRUE(wiring::Contains(apply, "sso::StackShows(stack, *provider)"));
  // its place in the flow goes with it, so no gap is left
  UR_EXPECT_TRUE(wiring::Contains(apply, "entry.second->get_parent()->set_visible(shown);"));
  // six names in one row were wider than the sheet: two columns of radios, as
  // Windows
  UR_EXPECT_FALSE(wiring::Contains(sheet, "\"linked\""));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "kit::MakeChoiceFlow(T_(\"method\", \"Method\"));"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "methods->set_max_children_per_line(2);"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "kit::AppendChoice(*methods, *toggle);"));
  // an X add answers in X's words (sso::BrowserFailureTextFor by the method's provider)
  const std::string answer =
      wiring::FunctionBody(sheet, "std::function<void(SdkHost::AddSignInResult)> Answer(");
  UR_EXPECT_TRUE(wiring::Before(
      answer, "sso::BrowserFailureTextFor(",
      "std::string(addsignin::SsoProvider(method)), result.browserFailure)"));
}

}  // namespace
