// The Google / Apple sign-in contract: the authorize urls the app opens, the
// returns it accepts, and the two checks (echoed state, token nonce) that keep
// a stray or replayed return from starting a login. Mirrors SsoBridge.hpp.
// Also the words for a Microsoft or X return the sdk's attempt refused, the
// server's own words for any refused sso sign-in (RefusalLine), and the single
// sign-on stack (SsoStack.hpp): its order, the buttons the sdk's rows show,
// their words and marks. The host, window, add sheet, create page and
// deep-link call sites need GTK and the SDK, so those cases read the sources
// with their comments blanked (WiringSource.hpp).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "SsoBridge.hpp"
#include "SsoStack.hpp"
#include "WiringSource.hpp"

using urnw::sso::CheckReturn;
using urnw::sso::JwtClaimString;
using urnw::sso::ParseOAuthReturn;
using urnw::sso::Return;
using urnw::sso::SimulatedIdentityToken;
using urnw::sso::AppleAuthorizeUrl;
using urnw::sso::AppleOAuthState;
using urnw::sso::ParseAppleReturn;
using urnw::sso::GoogleAuthorizeUrl;
using urnw::sso::OAuthState;
using urnw::sso::ParseGoogleReturn;
using urnw::sso::OAuthReturnProvider;
using urnw::sso::UrlPath;
using urnw::sso::BrowserFailure;
using urnw::sso::BrowserFailureFor;
using urnw::sso::BrowserFailureTextFor;
using urnw::sso::Provider;
using urnw::sso::Row;

namespace wiring = urnw::testing::wiring;

UR_TEST(returnParsesTokenAndStateAndDecodesEscapes) {
  const Return r = ParseOAuthReturn("google", "id_token=a.b.c&state=x%20y");
  UR_EXPECT_TRUE_MSG(r.provider, r.provider == "google");
  UR_EXPECT_TRUE_MSG(r.authJwt, r.authJwt == "a.b.c");
  UR_EXPECT_TRUE_MSG(r.state, r.state == "x y");
  UR_EXPECT_TRUE_MSG(r.error, r.error.empty());
  const Return e = ParseOAuthReturn("apple", "error=User%20cancelled&state=x");
  UR_EXPECT_TRUE_MSG(e.error, e.error == "User cancelled");
}

UR_TEST(nonceClaimReadsBackFromTheTokenPayload) {
  const std::string token = SimulatedIdentityToken("the-nonce", "test");
  const auto nonce = JwtClaimString(token, "nonce");
  UR_EXPECT_TRUE_MSG(nonce.value_or("<none>"), nonce && *nonce == "the-nonce");
  UR_EXPECT_TRUE_MSG(std::string("no claim"), !JwtClaimString(token, "missing"));
  UR_EXPECT_TRUE_MSG(std::string("not a jwt"), !JwtClaimString("garbage", "nonce"));
  UR_EXPECT_TRUE_MSG(std::string("bad base64"), !JwtClaimString("a.@@.c", "nonce"));
}

UR_TEST(checkAcceptsOnlyTheAttemptInFlight) {
  const std::string token = SimulatedIdentityToken("n1", "test");
  Return good{"google", token, "s1", ""};
  UR_EXPECT_TRUE_MSG(std::string("good"), CheckReturn(good, "google", "s1", "n1").ok);
  UR_EXPECT_TRUE_MSG(std::string("no attempt"), !CheckReturn(good, "google", "", "n1").ok);
  UR_EXPECT_TRUE_MSG(std::string("wrong state"), !CheckReturn(good, "google", "s2", "n1").ok);
  UR_EXPECT_TRUE_MSG(std::string("wrong provider"), !CheckReturn(good, "apple", "s1", "n1").ok);
  UR_EXPECT_TRUE_MSG(std::string("wrong nonce"), !CheckReturn(good, "google", "s1", "n2").ok);
  Return noToken{"google", "", "s1", ""};
  UR_EXPECT_TRUE_MSG(std::string("no token"), !CheckReturn(noToken, "google", "s1", "n1").ok);
  Return failed{"google", "", "s1", "denied"};
  const auto v = CheckReturn(failed, "google", "s1", "n1");
  UR_EXPECT_TRUE_MSG(v.error, !v.ok && v.error == "denied");
  // an error for ANOTHER attempt is still not this attempt's error
  Return foreignError{"google", "", "s9", "denied"};
  UR_EXPECT_TRUE_MSG(std::string("foreign error"), CheckReturn(foreignError, "google", "s1", "n1").error == "unexpected sign-in return");
}

// A log line says why a return was refused, and never the provider's text.
UR_TEST(refusedReturnLogsItsReasonNotTheProvidersText) {
  const Return failed{"google", "", "s1", "someone@example.com is not allowed"};
  UR_EXPECT_TRUE(LogReason(failed, CheckReturn(failed, "google", "s1", "n1")) ==
                 "the provider sent an error");
  // the check's own reason comes first, also when the return carries an error
  UR_EXPECT_TRUE(LogReason(failed, CheckReturn(failed, "google", "s2", "n1")) ==
                 "unexpected sign-in return");
  const Return noToken{"google", "", "s1", ""};
  UR_EXPECT_TRUE(LogReason(noToken, CheckReturn(noToken, "google", "s1", "n1")) ==
                 "sign-in returned no token");
}

// A return is the attempt in flight's only when it echoes that attempt's
// state; another attempt's state, or any state with none in flight, is not.
UR_TEST(returnIsTheAttemptsOnlyWithItsState) {
  const Return own{"google", "", "s1", ""};
  UR_EXPECT_TRUE_MSG(std::string("own"), IsAttemptReturn(own, "s1"));
  UR_EXPECT_TRUE_MSG(std::string("another attempt's"), !IsAttemptReturn(own, "s2"));
  UR_EXPECT_TRUE_MSG(std::string("none in flight"), !IsAttemptReturn(own, ""));
  const Return stateless{"apple", "", "", "denied"};
  UR_EXPECT_TRUE_MSG(std::string("no state"), !IsAttemptReturn(stateless, ""));
}

UR_TEST(appleAuthorizeUrlCarriesClientRedirectStateAndNonce) {
  const std::string url = AppleAuthorizeUrl("https://api.bringyour.com/", "st ate", "n&once");
  UR_EXPECT_TRUE_MSG(url, url == "https://appleid.apple.com/auth/authorize?client_id=network.ur.service"
                              "&redirect_uri=https%3A%2F%2Fapi.bringyour.com%2Fauth%2Fapple%2Fcallback"
                              "&response_type=code%20id_token&response_mode=form_post&scope=name%20email"
                              "&state=st%20ate&nonce=n%26once");
}

UR_TEST(appleStateCarriesThePlatformClaim) {
  const std::string state = AppleOAuthState("tok-1");
  const auto bytes = urnw::sso::detail::Base64UrlDecode(state);
  UR_EXPECT_TRUE_MSG(state, bytes.has_value());
  const std::string json(bytes->begin(), bytes->end());
  UR_EXPECT_TRUE_MSG(json, json == "{\"platform\":\"linux\",\"token\":\"tok-1\"}");
  UR_EXPECT_TRUE_MSG(state, state.find('=') == std::string::npos && state.find('+') == std::string::npos);
}

UR_TEST(appleReturnParsesTheIdTokenAsTheIdentityToken) {
  const Return r = ParseAppleReturn("state=s1&id_token=a.b.c&code=xyz");
  UR_EXPECT_TRUE_MSG(r.provider, r.provider == "apple");
  UR_EXPECT_TRUE_MSG(r.authJwt, r.authJwt == "a.b.c");
  UR_EXPECT_TRUE_MSG(r.state, r.state == "s1");
  UR_EXPECT_TRUE_MSG(r.error, r.error.empty());
  const Return e = ParseAppleReturn("state=s1&error=user_cancelled_authorize");
  UR_EXPECT_TRUE_MSG(e.error, e.error == "user_cancelled_authorize" && e.authJwt.empty());
  // the same checks accept it
  const std::string token = SimulatedIdentityToken("n1", "test");
  const Return good = ParseAppleReturn("state=s1&id_token=" + token);
  UR_EXPECT_TRUE_MSG(std::string("good"), CheckReturn(good, "apple", "s1", "n1").ok);
  UR_EXPECT_TRUE_MSG(std::string("wrong nonce"), !CheckReturn(good, "apple", "s1", "n2").ok);
}

UR_TEST(urlPathOfAReturn) {
  UR_EXPECT_TRUE_MSG(std::string("path"), UrlPath("urnetwork://oauth/apple?state=1") == "/apple");
  UR_EXPECT_TRUE_MSG(std::string("no path"), UrlPath("urnetwork://oauth?state=1").empty());
  UR_EXPECT_TRUE_MSG(std::string("bare host"), UrlPath("urnetwork://oauth").empty());
}

UR_TEST(googleAuthorizeUrlCarriesClientRedirectStateNonceAndTheCodeFlow) {
  const std::string url = GoogleAuthorizeUrl("https://api.bringyour.com/", "st ate", "n&once");
  UR_EXPECT_TRUE(url.rfind("https://accounts.google.com/o/oauth2/v2/auth?", 0) == 0);
  UR_EXPECT_TRUE(url.find("client_id=338638865390-cg4m0t700mq9073smhn9do81mr640ig1.apps.googleusercontent.com") !=
                 std::string::npos);
  UR_EXPECT_TRUE(url.find("redirect_uri=https%3A%2F%2Fapi.bringyour.com%2Fauth%2Fgoogle%2Fcallback") !=
                 std::string::npos);
  UR_EXPECT_TRUE(url.find("response_type=code") != std::string::npos);
  UR_EXPECT_TRUE(url.find("scope=openid%20email%20profile") != std::string::npos);
  UR_EXPECT_TRUE(url.find("state=st%20ate") != std::string::npos);
  UR_EXPECT_TRUE(url.find("nonce=n%26once") != std::string::npos);
  UR_EXPECT_TRUE(url.find("prompt=select_account") != std::string::npos);
  // never an id_token response the server could not receive
  UR_EXPECT_TRUE(url.find("id_token") == std::string::npos);
}

UR_TEST(oauthStateCarriesThePlatformClaimForBothProviders) {
  const std::string state = OAuthState("tok-2");
  const auto bytes = urnw::sso::detail::Base64UrlDecode(state);
  UR_EXPECT_TRUE(bytes.has_value());
  const std::string json(bytes->begin(), bytes->end());
  UR_EXPECT_TRUE(json.find("\"platform\":\"linux\"") != std::string::npos);
  UR_EXPECT_TRUE(json.find("\"token\":\"tok-2\"") != std::string::npos);
  UR_EXPECT_TRUE(urnw::sso::AppleOAuthState("tok-2") == state);
}

UR_TEST(googleReturnParsesLikeTheAppleOne) {
  const std::string state = OAuthState("tok-3");
  const Return r = ParseGoogleReturn("state=" + state + "&id_token=a.b.c");
  UR_EXPECT_TRUE(r.provider == "google");
  UR_EXPECT_TRUE(r.authJwt == "a.b.c");
  UR_EXPECT_TRUE(r.state == state);
  UR_EXPECT_TRUE(r.error.empty());
  const Return e = ParseGoogleReturn("state=s1&error=access_denied");
  UR_EXPECT_TRUE(e.error == "access_denied");
  UR_EXPECT_TRUE(e.authJwt.empty());
  // the return path names the provider the deep-link handler hands to on_sso
  UR_EXPECT_TRUE(OAuthReturnProvider("/google") == "google");
  UR_EXPECT_TRUE(OAuthReturnProvider("/apple") == "apple");
  UR_EXPECT_TRUE(OAuthReturnProvider("/other").empty());
  UR_EXPECT_TRUE(OAuthReturnProvider("").empty());
  // and the nonce check accepts only a token minted for this attempt
  const Return good = ParseGoogleReturn("state=s1&id_token=" +
                                        urnw::sso::SimulatedIdentityToken("n1", "accounts.google.com"));
  UR_EXPECT_TRUE(CheckReturn(good, "google", "s1", "n1").ok);
  UR_EXPECT_TRUE(!CheckReturn(good, "google", "s1", "n2").ok);
  UR_EXPECT_TRUE(!CheckReturn(good, "apple", "s1", "n1").ok);
}

// A return the sdk's attempt (Microsoft's or X's) refused, by its
// BrowserSignInErrorCode*: another attempt's return keeps the attempt waiting,
// a cancel says nothing, a server without the provider's sign-in says so, and
// anything else is the sign-in's error.
UR_TEST(browserRefusalsReadInTheirOwnWords) {
  UR_EXPECT_TRUE(BrowserFailureFor("not_this_attempt") == BrowserFailure::KeepWaiting);
  UR_EXPECT_TRUE(BrowserFailureFor("cancelled") == BrowserFailure::Cancelled);
  UR_EXPECT_TRUE(BrowserFailureFor("not_configured") == BrowserFailure::Unavailable);
  for (const char* code : {"failed", "no_token", "nonce_mismatch", "expired", "", "something_new"}) {
    UR_EXPECT_TRUE_MSG(code, BrowserFailureFor(code) == BrowserFailure::Failed);
  }
  const auto unavailable = BrowserFailureTextFor("microsoft", BrowserFailure::Unavailable);
  UR_EXPECT_TRUE(unavailable && std::string(unavailable->key) == "microsoft_sign_in_unavailable");
  const auto failed = BrowserFailureTextFor("microsoft", BrowserFailure::Failed);
  UR_EXPECT_TRUE(failed && std::string(failed->key) == "error_signing_in_with_microsoft");
  for (const char* provider : {"microsoft", "x"}) {
    for (BrowserFailure silent :
         {BrowserFailure::None, BrowserFailure::KeepWaiting, BrowserFailure::Cancelled}) {
      UR_EXPECT_TRUE_MSG(provider, !BrowserFailureTextFor(provider, silent).has_value());
    }
  }
}

// An X refusal names X, never Microsoft: the same outcomes in X's words.
UR_TEST(xRefusalsNameX) {
  const auto unavailable = BrowserFailureTextFor("x", BrowserFailure::Unavailable);
  UR_EXPECT_TRUE(unavailable && std::string(unavailable->key) == "x_sign_in_unavailable");
  const std::string unavailableEnglish = unavailable ? unavailable->english : "";
  UR_EXPECT_TRUE(unavailableEnglish ==
                 "Sign in with X isn't available yet. Try another way to sign in.");
  const auto failed = BrowserFailureTextFor("x", BrowserFailure::Failed);
  UR_EXPECT_TRUE(failed && std::string(failed->key) == "error_signing_in_with_x");
  UR_EXPECT_TRUE(failed && std::string(failed->english) == "Error signing in with X");
}

// The Microsoft and X returns are no Google or Apple return: the deep-link
// handler hands them whole to the sdk's attempt, never to the checks here.
UR_TEST(apiReturnsAreNoGoogleOrAppleProvider) {
  UR_EXPECT_TRUE(UrlPath("urnetwork://oauth/microsoft?state=1") == urnw::sso::kMicrosoftReturnPath);
  UR_EXPECT_TRUE(UrlPath("urnetwork://oauth/x?state=1") == urnw::sso::kXReturnPath);
  UR_EXPECT_TRUE(OAuthReturnProvider(urnw::sso::kMicrosoftReturnPath).empty());
  UR_EXPECT_TRUE(OAuthReturnProvider(urnw::sso::kXReturnPath).empty());
  UR_EXPECT_TRUE(std::string(urnw::sso::kProviderMicrosoft) == "microsoft");
  UR_EXPECT_TRUE(std::string(urnw::sso::kProviderX) == "x");
}

// Microsoft and X sign in through the api's start url, Google and Apple
// through their own authorize pages; a simulated return takes the path of
// its attempt's provider.
UR_TEST(onlyMicrosoftAndXSignInThroughTheApi) {
  UR_EXPECT_TRUE(urnw::sso::SignsInThroughApi("microsoft"));
  UR_EXPECT_TRUE(urnw::sso::SignsInThroughApi("x"));
  for (const char* other : {"google", "apple", "", "X", "twitter"}) {
    UR_EXPECT_TRUE_MSG(other, !urnw::sso::SignsInThroughApi(other));
    UR_EXPECT_TRUE_MSG(other, urnw::sso::ApiReturnPath(other).empty());
  }
  UR_EXPECT_TRUE(urnw::sso::ApiReturnPath("microsoft") == "/microsoft");
  UR_EXPECT_TRUE(urnw::sso::ApiReturnPath("x") == "/x");
}

// ---- the single sign-on stack (SsoStack.hpp) --------------------------------

// The stack's order is the sdk's (signInMethodOrder): Google, Apple, Microsoft,
// X, each by the api's name for it.
UR_TEST(ssoStackOrderIsGoogleAppleMicrosoftX) {
  std::vector<std::string> ids;
  for (const Provider provider : urnw::sso::kStackOrder) {
    ids.push_back(urnw::sso::ProviderId(provider));
  }
  UR_EXPECT_TRUE(ids == std::vector<std::string>({"google", "apple", "microsoft", "x"}));
  for (const std::string& id : ids) {
    const std::optional<Provider> provider = urnw::sso::ProviderFromId(id);
    UR_EXPECT_TRUE_MSG(id, provider.has_value() && urnw::sso::ProviderId(*provider) == id);
  }
  UR_EXPECT_TRUE(!urnw::sso::ProviderFromId("facebook").has_value());
  UR_EXPECT_TRUE(!urnw::sso::ProviderFromId("").has_value());
  UR_EXPECT_TRUE(!urnw::sso::ProviderFromId("X").has_value());  // the api's names are lower case
}

// This build runs all four, the sdk's build list, and shows them all where the
// sdk says nothing.
UR_TEST(ssoStackBuildRunsAllFour) {
  UR_EXPECT_TRUE(urnw::sso::BuildSignInMethods() ==
                 std::vector<std::string>({"google", "apple", "microsoft", "x"}));
  UR_EXPECT_TRUE(urnw::sso::BuildRows() ==
                 std::vector<Row>({{Provider::Google, false},
                                   {Provider::Apple, false},
                                   {Provider::Microsoft, false},
                                   {Provider::X, false}}));
}

// The buttons show exactly the sdk's rows, in their order. One that is off
// keeps its place. An id this build does not know shows nothing, and no
// provider shows twice.
UR_TEST(ssoStackShowsOnlyWhatTheSdkAnswers) {
  // as urnet::SignInMethodRow
  struct SdkRow {
    std::string Method;
    bool Off;
  };
  const std::vector<Row> rows = urnw::sso::RowsOf(std::vector<SdkRow>{
      {"google", false}, {"apple", true}, {"facebook", false}, {"x", false}, {"x", true}});
  UR_EXPECT_TRUE(rows == std::vector<Row>({{Provider::Google, false},
                                           {Provider::Apple, true},
                                           {Provider::X, false}}));
  UR_EXPECT_TRUE(urnw::sso::RowOf(rows, Provider::Apple) == Row({Provider::Apple, true}));
  UR_EXPECT_FALSE(urnw::sso::RowOf(rows, Provider::Microsoft).has_value());
  UR_EXPECT_TRUE(urnw::sso::RowsOf(std::vector<SdkRow>()).empty());

  // the add sheet's: the default stack, provider ids
  UR_EXPECT_TRUE(urnw::sso::StackProviders({"facebook", "x", "x", "google"}) ==
                 std::vector<Provider>({Provider::X, Provider::Google}));
  UR_EXPECT_TRUE(urnw::sso::StackShows({"google", "apple"}, Provider::Apple));
  UR_EXPECT_FALSE(urnw::sso::StackShows({"google", "apple"}, Provider::X));
  UR_EXPECT_TRUE(urnw::sso::StackProviders({}).empty());
}

// The names in the line of a service that is off: brands, never translated.
UR_TEST(ssoStackProviderNames) {
  std::vector<std::string> names;
  for (const Provider provider : urnw::sso::kStackOrder) {
    names.push_back(urnw::sso::ProviderName(provider));
  }
  UR_EXPECT_TRUE(names == std::vector<std::string>({"Google", "Apple", "Microsoft", "X"}));
}

// The four buttons' words: the store's "Sign in with <provider>" keys.
UR_TEST(ssoStackButtonsSayWhoTheySignInWith) {
  struct Case {
    Provider provider;
    const char* key;
    const char* english;
  };
  const Case cases[] = {
      {Provider::Google, "sign_in_with_google", "Sign in with Google"},
      {Provider::Apple, "sign_in_with_apple", "Sign in with Apple"},
      {Provider::Microsoft, "sign_in_with_microsoft", "Sign in with Microsoft"},
      {Provider::X, "sign_in_with_x", "Sign in with X"},
  };
  for (const Case& c : cases) {
    const urnw::sso::ButtonText text = urnw::sso::ButtonLabel(c.provider);
    UR_EXPECT_TRUE_MSG(c.key, std::string(text.key) == c.key);
    UR_EXPECT_TRUE_MSG(c.key, std::string(text.english) == c.english);
  }
}

// The Microsoft mark: four 10x10 squares 1 apart in a 21x21 box, top left
// #F25022, top right #7FBA00, bottom left #00A4EF, bottom right #FFB900.
UR_TEST(ssoStackMicrosoftMarkIsFourSquares) {
  UR_EXPECT_NEAR(21, urnw::sso::kMicrosoftMarkBox, 0);
  struct Want {
    double x;
    double y;
    uint32_t rgb;
  };
  const Want want[] = {{0, 0, 0xF25022}, {11, 0, 0x7FBA00}, {0, 11, 0x00A4EF}, {11, 11, 0xFFB900}};
  for (size_t i = 0; i < 4; ++i) {
    const urnw::sso::MarkSquare& square = urnw::sso::kMicrosoftMarkSquares[i];
    UR_EXPECT_NEAR(want[i].x, square.x, 0);
    UR_EXPECT_NEAR(want[i].y, square.y, 0);
    UR_EXPECT_NEAR(10, square.side, 0);
    UR_EXPECT_TRUE(square.rgb == want[i].rgb);
    UR_EXPECT_TRUE(square.x + square.side <= urnw::sso::kMicrosoftMarkBox);
    UR_EXPECT_TRUE(square.y + square.side <= urnw::sso::kMicrosoftMarkBox);
  }
}

// ---- the stack's call sites, read as source ----------------------------------

namespace {
// Every source and header of the app, by its name under src/.
std::vector<std::string> AppSources() {
  std::vector<std::string> files;
  std::error_code error;
  for (const auto& entry : std::filesystem::directory_iterator(UR_SRC_DIR, error)) {
    const std::string extension = entry.path().extension().string();
    if (extension == ".cpp" || extension == ".hpp" || extension == ".h") {
      files.push_back(entry.path().filename().string());
    }
  }
  UR_EXPECT_TRUE(files.size() > 50);
  return files;
}
}  // namespace

// The host opens the sdk's controller on the network space in use, for the
// providers this build runs, and never waits on the lock a command holds.
UR_TEST(ssoStackWiring_TheHostOpensTheSdksController) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  // the add sheet's stack is the sdk's too, with no api list
  const std::string defaults =
      wiring::FunctionBody(host, "std::vector<std::string> SdkHost::DefaultSignInStack(");
  UR_EXPECT_TRUE(
      wiring::Contains(defaults, "urnet::signInStack(std::nullopt, sso::BuildSignInMethods())"));
  UR_EXPECT_TRUE(wiring::Contains(defaults, "return sso::BuildSignInMethods();"));

  const std::string open = wiring::FunctionBody(host, "SdkHost::OpenSignInMethods()");
  UR_EXPECT_TRUE(
      wiring::Contains(open, "openSignInMethodsViewController(sso::BuildSignInMethods())"));
  UR_EXPECT_FALSE(wiring::Contains(open, "lock(mutex_)"));
  // the space of the launch, and each one switched to
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "bool SdkHost::Initialize("),
                                  "RenewSignInSpaceLocked();"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "bool SdkHost::ApplyNetworkServer("),
                                  "RenewSignInSpaceLocked();"));
}

// Drawn at once and asked then, so the screen never waits; the changes are drawn on
// the main loop, and none of an opening that is over.
UR_TEST(ssoStackWiring_DrawnAtOnceThenFollowed) {
  const std::string feed = wiring::ReadCode("SignInMethodsFeed.cpp");
  const std::string show = wiring::FunctionBody(feed, "void SignInMethodsFeed::Show()");
  UR_EXPECT_TRUE(wiring::Before(show, "host_.OpenSignInMethods();", "DrawNow();"));
  UR_EXPECT_TRUE(wiring::Before(show, "DrawNow();", "if (!controller_) return;"));
  UR_EXPECT_TRUE(wiring::Before(show, "addSignInMethodsListener(", "controller_->start();"));
  UR_EXPECT_TRUE(wiring::Before(show, "PostToMain(", "if (*closes == seen) DrawNow();"));
  const std::string close = wiring::FunctionBody(feed, "void SignInMethodsFeed::Close()");
  UR_EXPECT_TRUE(wiring::Before(close, "++*closes_;", "controller_->close();"));
  const std::string draw = wiring::FunctionBody(feed, "void SignInMethodsFeed::DrawNow()");
  UR_EXPECT_TRUE(wiring::Before(draw, "draw_(sso::RowsOf(*snapshot->Rows));",
                                "draw_(sso::BuildRows());"));
}

// The server is asked only when the sign-in screen shows: an app that is signed
// in asks nothing, and nothing when its add sheet opens. The screen closes its
// controller when it goes or the network space changes.
UR_TEST(ssoStackWiring_OnlyTheShowingSignInScreenAsks) {
  size_t shows = 0;
  for (const std::string& file : AppSources()) {
    const std::string code = wiring::ReadCode(file);
    // only the sdk's controller reads the server's list
    UR_EXPECT_TRUE_MSG(file, !wiring::Contains(code, "getSignInMethods("));
    if (file != "SdkHost.cpp" && file != "SdkHost.hpp" && file != "SignInMethodsFeed.cpp") {
      UR_EXPECT_TRUE_MSG(file, !wiring::Contains(code, "OpenSignInMethods("));
    }
    shows += wiring::CountOf(code, "signInMethods_.Show(");
  }
  UR_EXPECT_EQ(1u, shows);

  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string update =
      wiring::FunctionBody(window, "void MainWindow::UpdateSignInMethods() {");
  UR_EXPECT_TRUE(wiring::Before(update, "if (!windowVisible_ || host_.IsLoggedIn()) {",
                                "signInMethods_.Close();"));
  UR_EXPECT_TRUE(wiring::Before(update, "stack_.get_visible_child_name() == \"login\"",
                                "signInMethods_.Show();"));
  // the window's showing, each step of the flow, and another network space
  UR_EXPECT_EQ(3u, wiring::CountOf(window, "    UpdateSignInMethods();"));
  const std::string login = wiring::FunctionBody(window, "void MainWindow::BuildLogin() {");
  UR_EXPECT_TRUE(wiring::Before(login, "networkServerSheet_->on_applied = [this] {",
                                "signInMethods_.Close();"));

  const std::string account = wiring::ReadCode("AccountPage.cpp");
  const size_t start = account.find("class AccountAddAuthSheet : public Gtk::Window");
  UR_EXPECT_TRUE(start != std::string::npos);
  if (start == std::string::npos) return;
  const std::string open = wiring::FunctionBody(account.substr(start), "void Open() {");
  UR_EXPECT_TRUE(!open.empty());
  UR_EXPECT_FALSE(wiring::Contains(open, "SignInStack"));
}

// The sign-in screen: the stack's shared buttons ahead of Create Instant
// Account, every button until the sdk's rows are drawn, and no provider button
// of its own.
UR_TEST(ssoStackWiring_TheSignInScreenShowsTheSdksStack) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string login = wiring::FunctionBody(window, "void MainWindow::BuildLogin() {");
  UR_EXPECT_TRUE(wiring::Before(login, "ssoStack_ = Gtk::make_managed<SsoButtonStack>(",
                                "\"Create Instant Account\""));
  UR_EXPECT_TRUE(wiring::Contains(login, "ssoStack_->Apply(sso::BuildRows());"));
  UR_EXPECT_TRUE(wiring::Contains(login, "OnSso(sso::ProviderId(provider))"));
  // one that is off starts nothing, and says so where the sign-in errors show
  UR_EXPECT_TRUE(wiring::Contains(
      login, "ssoStack_->on_off_press = [this](sso::Provider provider) { "
             "SetLoginError(SsoOffLine(provider)); };"));
  // every button of the stack, shown or not, is a sign-in affordance
  UR_EXPECT_TRUE(wiring::Contains(login, "for (Gtk::Button* button : ssoStack_->Buttons()) "
                                         "loginAffordances_.push_back(button);"));
  for (const char* own : {"T_(\"sign_in_with_google\"", "T_(\"sign_in_with_apple\"",
                          "T_(\"sign_in_with_microsoft\"", "T_(\"sign_in_with_x\""}) {
    UR_EXPECT_TRUE_MSG(own, !wiring::Contains(window, own));
  }
  // the stack's buttons are made once each, in the stack's order
  const std::string buttons = wiring::ReadCode("SsoButtons.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(buttons, "SsoButtonStack::SsoButtonStack(int spacing)"),
      "for (const sso::Provider provider : sso::kStackOrder) {"));
  const std::string apply = wiring::FunctionBody(buttons, "void SsoButtonStack::Apply(");
  UR_EXPECT_TRUE(wiring::Contains(apply, "entry.second->set_visible(row.has_value());"));
  UR_EXPECT_TRUE(
      wiring::Contains(apply, "SetSsoOff(*entry.second, entry.first, row && row->off);"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(buttons, "SsoButtonStack::SsoButtonStack(int spacing)"),
      "row && row->off ? on_off_press : on_press;"));
  // grey, and still there to press
  const std::string off = wiring::FunctionBody(buttons, "void SetSsoOff(");
  UR_EXPECT_TRUE(wiring::Contains(off, "add_css_class(\"ur-sso-off\")"));
  UR_EXPECT_FALSE(wiring::Contains(off, "set_sensitive"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("UrTheme.cpp"), ".ur-sso-off { opacity: "));
}

// One look for the four: every button is the SECONDARY pill with .ur-sso-btn,
// its mark at one size and one gap left of the label.
UR_TEST(ssoStackWiring_TheFourButtonsShareOneLook) {
  const std::string buttons = wiring::ReadCode("SsoButtons.cpp");
  const std::string make = wiring::FunctionBody(buttons, "Gtk::Button* MakeSsoButton(");
  for (const char* want :
       {"add_css_class(\"ur-btn\")", "add_css_class(\"ur-btn-secondary\")",
        "add_css_class(\"ur-sso-btn\")", "Gtk::Orientation::HORIZONTAL, kSsoMarkGapPx",
        "set_halign(Gtk::Align::CENTER)", "MarkFor(provider), kSsoMarkPx"}) {
    UR_EXPECT_TRUE_MSG(want, wiring::Contains(make, want));
  }
  UR_EXPECT_TRUE(wiring::Before(make, "BrandIcon", "Gtk::Label"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("UrTheme.cpp"),
                                  "button.ur-btn.ur-btn-secondary.ur-sso-btn {"));
}

// X's return reaches the host's attempt as Microsoft's does, ahead of the
// Google and Apple checks, and the host judges a return only with an attempt
// of its own provider in flight.
UR_TEST(ssoStackWiring_XReturnsReachTheApiAttempt) {
  const std::string wallet = wiring::ReadCode("WalletConnect.cpp");
  const std::string route = wiring::FunctionBody(wallet, "void WalletConnect::HandleOAuthReturn(");
  UR_EXPECT_TRUE(wiring::Before(route, "urnet::isXSignInReturnUrl(url)",
                                "on_api_return(sso::kProviderX, url)"));
  UR_EXPECT_TRUE(wiring::Before(route, "urnet::isMicrosoftSignInReturnUrl(url)",
                                "on_api_return(sso::kProviderMicrosoft, url)"));
  UR_EXPECT_TRUE(wiring::Before(route, "on_api_return(sso::kProviderX, url)",
                                "sso::OAuthReturnProvider("));
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      host, "wallet_.on_api_return = [this](std::string provider, std::string returnUrl) {"));
  const std::string finish = wiring::FunctionBody(host, "void SdkHost::FinishApiSignIn(");
  UR_EXPECT_TRUE(wiring::Contains(finish, "if (!attempt || attempt->provider != provider) {"));
  UR_EXPECT_TRUE(wiring::Contains(finish, "urnet::browserSignInErrorCodeOf(refusal)"));
  UR_EXPECT_TRUE(wiring::Contains(finish, "AuthLoginWithSso(provider, idToken);"));
  UR_EXPECT_TRUE(wiring::Contains(
      finish, "addsignin::ProviderArgs(addsignin::MethodForSsoProvider(provider), idToken)"));
  const std::string attempts =
      wiring::FunctionBody(host, "std::shared_ptr<ApiSignInAttempt> NewApiSignInAttempt(");
  UR_EXPECT_TRUE(wiring::Contains(attempts, "urnet::newXSignInAttempt(urnet::OAuthPlatformLinux)"));
  UR_EXPECT_TRUE(
      wiring::Contains(attempts, "urnet::newMicrosoftSignInAttempt(urnet::OAuthPlatformLinux)"));
  // a sign-in and an add both start X through the api
  for (const char* signature :
       {"void SdkHost::SignInWithSso(", "void SdkHost::AddSignInWithSso("}) {
    const std::string body = wiring::FunctionBody(host, signature);
    UR_EXPECT_TRUE_MSG(signature, wiring::Contains(body, "sso::SignsInThroughApi(provider)"));
    UR_EXPECT_TRUE_MSG(signature, wiring::Contains(body, "wallet_.SignInThroughApi(provider, "
                                                         "apiAttempt->startUrl("));
  }
}

// A new X account's network name: the login result's suggestion goes to the
// create page, whose name field starts with it once the form is reset (and
// stays editable, checked like a typed name).
UR_TEST(ssoStackWiring_XNetworkNameStartsTheNameField) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  const std::string login = wiring::FunctionBody(host, "void SdkHost::AuthLoginWithSso(");
  UR_EXPECT_TRUE(wiring::Before(login, "r.sso_needs_network = true;",
                                "r.networkName = result->network_name.value_or(std::string());"));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string answer =
      wiring::FunctionBody(window, "void MainWindow::OnWalletAuth(const AuthResult& result) {");
  UR_EXPECT_TRUE(wiring::Before(answer, "NavigateCreate(CreateNetworkPage::Mode::Sso,",
                                "result.networkName);"));
  const std::string views = wiring::ReadCode("AuthViews.cpp");
  const std::string configure = wiring::FunctionBody(views, "void CreateNetworkPage::Configure(");
  const std::string prefill = "if (!networkName.empty()) networkName_->set_text(networkName);";
  UR_EXPECT_TRUE(wiring::Before(configure, "networkName_->set_text(\"\");", prefill));
  UR_EXPECT_TRUE(wiring::Before(configure, "UpdateFormValid();", prefill));
}

// ---- a refused sign-in's words (owner 2026-12-06, Question 90) --------------

// X's refusal of an account without a confirmed email, as the api's callback
// sends it: the sdk's SignInRefusalText and BrowserSignInRefusalText answer
// these words, which tell the person what to do.
constexpr const char* kNoEmailRefusal =
    "Your X account has no confirmed email address. Add one in X's settings and try again, or "
    "sign in another way.";

// A screen shows the server's words when the sdk found some, and its own line
// when the sdk answered none (a bare code such as invalid_request, or
// nothing); a cancel's own line is none, so it still says nothing.
UR_TEST(refusalLineIsTheServersWordsElseTheScreens) {
  const std::string screenLine = "Error signing in with X";
  UR_EXPECT_TRUE(urnw::sso::RefusalLine(kNoEmailRefusal, screenLine) == kNoEmailRefusal);
  // the sdk's answer for "invalid_request", "access_denied" or an empty message
  UR_EXPECT_TRUE(urnw::sso::RefusalLine("", screenLine) == screenLine);
  UR_EXPECT_TRUE(urnw::sso::RefusalLine("", "").empty());
}

// Every sso refusal reaches its screen with the server's words through the
// sdk's helpers: a refused Microsoft or X return, a Google or Apple return the
// api's callback refused, and the authLogin, add-auth and sign-up answers. The
// session cap keeps its own path ahead of them.
UR_TEST(refusalWiring_EverySsoRefusalCarriesTheServersWords) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  const std::string finish = wiring::FunctionBody(host, "void SdkHost::FinishApiSignIn(");
  UR_EXPECT_TRUE(wiring::Contains(finish, "urnet::browserSignInRefusalText(refusal)"));
  UR_EXPECT_TRUE(wiring::CountOf(finish, "r.refusalText = refusalText;") == 2);
  const size_t ssoStart = host.find("wallet_.on_sso = ");
  const size_t ssoEnd = host.find("wallet_.on_error = ", ssoStart);
  UR_EXPECT_TRUE(ssoStart != std::string::npos && ssoEnd != std::string::npos);
  if (ssoStart != std::string::npos && ssoEnd != std::string::npos) {
    const std::string onSso = host.substr(ssoStart, ssoEnd - ssoStart);
    UR_EXPECT_TRUE(wiring::Contains(onSso, "urnet::signInRefusalText(r.error)"));
    UR_EXPECT_TRUE(wiring::Contains(onSso, "refused.refusalText = refusalText;"));
    UR_EXPECT_TRUE(wiring::Contains(onSso, "FailSsoSignIn(verdict.error, refusalText);"));
  }
  const std::string failSso = wiring::FunctionBody(host, "void SdkHost::FailSsoSignIn(");
  UR_EXPECT_TRUE(wiring::Contains(failSso, "r.sso = true;"));
  UR_EXPECT_TRUE(wiring::Contains(failSso, "r.refusalText = refusalText;"));
  const std::string login = wiring::FunctionBody(host, "void SdkHost::AuthLoginWithSso(");
  UR_EXPECT_TRUE(wiring::Before(
      login, "refused.sessionLimit = true;",
      "refused.refusalText = urnet::signInRefusalText(result->error->message);"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(host, "void SdkHost::AddAuthMethod("),
      "if (sso) refused.refusalText = urnet::signInRefusalText(result->error->message);"));
  // the sso sign-up's create and its resend answer through SendSignUp
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "void SdkHost::CreateNetworkWithPendingSso("),
                                  "SendSignUp("));
  const std::string create = wiring::FunctionBody(host, "void SdkHost::SendSignUp(");
  UR_EXPECT_TRUE(wiring::Contains(create, "urnet::signInRefusalText(result->error->message)"));
  UR_EXPECT_TRUE(wiring::Contains(create, "r.refusalText = refusalText;"));
}

// A Google or Apple return that is not the attempt in flight's is dropped
// before anything is failed, judged by the attempt's state read under the
// lock. It used to compare the return's state with itself, which never
// differed, so a stray return failed the sign-in in flight.
UR_TEST(returnWiring_AStrayReturnNeverFailsTheAttemptInFlight) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  const size_t ssoStart = host.find("wallet_.on_sso = ");
  const size_t ssoEnd = host.find("wallet_.on_error = ", ssoStart);
  UR_EXPECT_TRUE(ssoStart != std::string::npos && ssoEnd != std::string::npos);
  if (ssoStart == std::string::npos || ssoEnd == std::string::npos) return;
  const std::string onSso = host.substr(ssoStart, ssoEnd - ssoStart);
  UR_EXPECT_TRUE(!wiring::Contains(onSso, "r.state != state"));
  UR_EXPECT_TRUE(wiring::Before(onSso, "std::scoped_lock lock(mutex_);",
                                "attemptReturn = sso::IsAttemptReturn(r, ssoState_);"));
  UR_EXPECT_TRUE(wiring::Before(onSso, "attemptReturn = sso::IsAttemptReturn(r, ssoState_);",
                                "ssoState_.clear();"));
  UR_EXPECT_TRUE(wiring::Before(onSso, "if (!attemptReturn) {", "FailSsoSignIn("));
  UR_EXPECT_TRUE(wiring::Before(onSso, "if (!attemptReturn) {", "FailWalletOperation("));
  UR_EXPECT_TRUE(wiring::Before(onSso, "if (!attemptReturn) {", "addDone(refused);"));
}

// The screens show those words, and their own line only for none: the sign-in
// screen (a refused Microsoft or X return, any other sso refusal), the add
// sheet's sso options and the sso sign-up's create page. A wallet's refusal
// reads as before.
UR_TEST(refusalWiring_TheScreensShowTheWordsElseTheirLine) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string answer =
      wiring::FunctionBody(window, "void MainWindow::OnWalletAuth(const AuthResult& result) {");
  UR_EXPECT_TRUE(
      wiring::Before(answer, "const std::string line = sso::RefusalLine(", "SetLoginError(line);"));
  UR_EXPECT_TRUE(wiring::Contains(
      answer, "result.sessionLimit, result.clientLimitPrompt, result.refusalText,"));
  UR_EXPECT_TRUE(wiring::Before(answer, "} else if (!result.ok && result.sso) {",
                                "} else if (!result.ok) {"));
  const std::string account = wiring::ReadCode("AccountPage.cpp");
  const std::string sheet =
      wiring::FunctionBody(account, "std::function<void(SdkHost::AddSignInResult)> Answer(");
  UR_EXPECT_TRUE(wiring::CountOf(sheet, "sso::RefusalLine(") == 2);
  UR_EXPECT_TRUE(wiring::Before(sheet, "} else if (addsignin::IsSso(method)) {",
                                "result.refusalText, std::string(T_(\"something_went_wrong\""));
  const std::string views = wiring::ReadCode("AuthViews.cpp");
  const std::string create = wiring::FunctionBody(
      views, "void CreateNetworkPage::ApplyAnswer(const std::string& userAuth, const AuthResult& r) {");
  UR_EXPECT_TRUE(wiring::Before(create, "SignInRefusalText(r)",
                                "const std::string& words = r.refusalText;"));
}
