// The browser sign-in contract for Google and Apple on hosts with no native
// provider flow (LOGIN_STACK_SPEC, 2026-09-02). Both providers run their own
// web flow in the browser with the api's callback as the redirect (below), and
// the api answers a redirect back through the urnetwork:// scheme:
//   urnetwork://oauth/<provider>?state=<state>&id_token=<identity token>
//   urnetwork://oauth/<provider>?state=<state>&error=<message>
// Two checks make a return usable: the echoed `state` must be the one this
// app minted (no stray or replayed return can start a login), and the identity
// token's `nonce` claim must be the one sent with it (the token was issued for
// THIS attempt, not lifted from another sign-in). Header-only and pure (no
// GTK, no SDK, no glib) so the unit test binary covers both checks anywhere.
//
// Sign in with Microsoft and Sign in with X return the same way, on
// urnetwork://oauth/microsoft and urnetwork://oauth/x, but their attempts are
// the sdk's (oauth_browser_sign_in.go: urnet::MicrosoftSignInAttempt,
// oauth_microsoft.go, and urnet::XSignInAttempt, oauth_x.go): an attempt mints
// the state and nonce, builds the api's start url (the api holds the
// provider's client) and makes both checks on the return itself. What is left
// here is the words for a return it refused (BrowserFailureFor).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cctype>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace urnw::sso {

inline constexpr const char* kProviderGoogle = "google";
inline constexpr const char* kProviderApple = "apple";
// also the auth_jwt_type of its identity token (sdk AuthJwtTypeMicrosoft)
inline constexpr const char* kProviderMicrosoft = "microsoft";
// also the auth_jwt_type of the api's identity token for an X account (sdk
// AuthJwtTypeX): X issues none, so the api's callback mints one
inline constexpr const char* kProviderX = "x";

// Sign in with Apple has no desktop SDK, so the app goes straight to Apple: it
// opens
//   https://appleid.apple.com/auth/authorize?client_id=<services id>
//       &redirect_uri=<api>/auth/apple/callback&response_type=code%20id_token
//       &response_mode=form_post&scope=name%20email&state=<attempt>&nonce=<attempt>
// in the browser, Apple posts the result to the api, and the api answers a
// redirect to
//   urnetwork://oauth/apple?state=<state>&id_token=<identity token>[&code=…&user=…]
//   urnetwork://oauth/apple?state=<state>&error=<message>
// which the same deep-link handler routes back here. The api picks the
// `urnetwork://` scheme from the `platform` claim inside `state` (base64url
// JSON {"platform":"linux","token":<random>}); the state is otherwise opaque
// and the same two checks (echoed state, token nonce) accept the return.
inline constexpr const char* kAppleAuthorizeUrl = "https://appleid.apple.com/auth/authorize";
inline constexpr const char* kAppleServicesId = "network.ur.service";  // the web client id
inline constexpr const char* kAppleCallbackPath = "/auth/apple/callback";
inline constexpr const char* kOAuthReturnHost = "oauth";   // the host of both return urls
inline constexpr const char* kAppleReturnHost = kOAuthReturnHost;
inline constexpr const char* kAppleReturnPath = "/apple";  // its path
inline constexpr const char* kPlatform = "linux";

// Sign in with Google goes to Google the same way (2026-09-03): the app opens
//   https://accounts.google.com/o/oauth2/v2/auth?client_id=<web client id>
//       &redirect_uri=<api>/auth/google/callback&response_type=code
//       &scope=openid%20email%20profile&state=<attempt>&nonce=<attempt>
//       &prompt=select_account
// Google only hands an identity token to a server, so the browser returns to
// the api with an authorization code; the api exchanges it (the web client's
// secret lives there) and answers a redirect to
//   urnetwork://oauth/google?state=<state>&id_token=<identity token>
//   urnetwork://oauth/google?state=<state>&error=<message>
// The same platform claim in `state` picks the scheme, the same two checks
// accept the return.
inline constexpr const char* kGoogleAuthorizeUrl = "https://accounts.google.com/o/oauth2/v2/auth";
// the ur.io web sign-in client (the login dialog's); the api's callback holds its secret
inline constexpr const char* kGoogleClientId =
    "338638865390-cg4m0t700mq9073smhn9do81mr640ig1.apps.googleusercontent.com";
inline constexpr const char* kGoogleCallbackPath = "/auth/google/callback";
inline constexpr const char* kGoogleReturnPath = "/google";  // its path
// Microsoft's return path (urnetwork://oauth/microsoft), for the simulated
// return; the sdk recognizes a real one (urnet::isMicrosoftSignInReturnUrl)
inline constexpr const char* kMicrosoftReturnPath = "/microsoft";
// X's return path (urnetwork://oauth/x), likewise (urnet::isXSignInReturnUrl)
inline constexpr const char* kXReturnPath = "/x";

// Whether a provider signs in through the sdk's attempt against the api's
// start url (Microsoft, X) rather than through its own authorize url here
// (Google, Apple).
inline bool SignsInThroughApi(const std::string& provider) {
  return provider == kProviderMicrosoft || provider == kProviderX;
}

// The return path of a provider that signs in through the api, for the
// simulated return; "" for any other provider.
inline std::string ApiReturnPath(const std::string& provider) {
  if (provider == kProviderMicrosoft) return kMicrosoftReturnPath;
  if (provider == kProviderX) return kXReturnPath;
  return std::string();
}

namespace detail {

inline std::string PercentEncode(const std::string& s) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(s.size() * 3);
  for (unsigned char c : s) {
    const bool unreserved = std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~';
    if (unreserved) {
      out += static_cast<char>(c);
    } else {
      out += '%';
      out += kHex[c >> 4];
      out += kHex[c & 0xF];
    }
  }
  return out;
}

inline int HexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

inline std::string PercentDecode(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size()) {
      const int hi = HexValue(s[i + 1]);
      const int lo = HexValue(s[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out += static_cast<char>((hi << 4) | lo);
        i += 2;
        continue;
      }
    }
    out += (s[i] == '+') ? ' ' : s[i];
  }
  return out;
}

// base64url (RFC 4648 §5, unpadded or padded) -> bytes; nullopt on a bad char
inline std::optional<std::vector<uint8_t>> Base64UrlDecode(const std::string& in) {
  std::vector<uint8_t> out;
  uint32_t acc = 0;
  int bits = 0;
  for (char c : in) {
    if (c == '=') break;
    int v;
    if (c >= 'A' && c <= 'Z') v = c - 'A';
    else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
    else if (c >= '0' && c <= '9') v = c - '0' + 52;
    else if (c == '-' || c == '+') v = 62;
    else if (c == '_' || c == '/') v = 63;
    else return std::nullopt;
    acc = (acc << 6) | static_cast<uint32_t>(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<uint8_t>((acc >> bits) & 0xFF));
    }
  }
  return out;
}

inline std::string Base64UrlEncode(const std::string& in) {
  static constexpr char kAlphabet[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string out;
  uint32_t acc = 0;
  int bits = 0;
  for (unsigned char c : in) {
    acc = (acc << 8) | c;
    bits += 8;
    while (bits >= 6) {
      bits -= 6;
      out += kAlphabet[(acc >> bits) & 0x3F];
    }
  }
  if (bits > 0) out += kAlphabet[(acc << (6 - bits)) & 0x3F];
  return out;
}

}  // namespace detail

// The state of one Apple or Google attempt: base64url of
// {"platform":"linux","token":…}. Opaque to the provider; the api's callback
// reads the platform claim to pick the return scheme, the token is what makes
// it unique.
inline std::string OAuthState(const std::string& token, const std::string& platform = kPlatform) {
  const nlohmann::json claims = {{"platform", platform}, {"token", token}};
  return detail::Base64UrlEncode(claims.dump());
}
inline std::string AppleOAuthState(const std::string& token,
                                   const std::string& platform = kPlatform) {
  return OAuthState(token, platform);
}

// Google's authorize url for one attempt (the code flow); `apiUrl` is the api
// origin the callback lives on (a trailing slash is tolerated).
inline std::string GoogleAuthorizeUrl(const std::string& apiUrl, const std::string& state,
                                      const std::string& nonce) {
  std::string origin = apiUrl;
  while (!origin.empty() && origin.back() == '/') origin.pop_back();
  return std::string(kGoogleAuthorizeUrl) + "?client_id=" + detail::PercentEncode(kGoogleClientId) +
         "&redirect_uri=" + detail::PercentEncode(origin + kGoogleCallbackPath) +
         "&response_type=code" + "&scope=" + detail::PercentEncode("openid email profile") +
         "&state=" + detail::PercentEncode(state) + "&nonce=" + detail::PercentEncode(nonce) +
         "&prompt=select_account";
}

// Apple's authorize url for one attempt; `apiUrl` is the api origin the
// callback lives on (a trailing slash is tolerated).
inline std::string AppleAuthorizeUrl(const std::string& apiUrl, const std::string& state,
                                     const std::string& nonce) {
  std::string origin = apiUrl;
  while (!origin.empty() && origin.back() == '/') origin.pop_back();
  return std::string(kAppleAuthorizeUrl) + "?client_id=" + detail::PercentEncode(kAppleServicesId) +
         "&redirect_uri=" + detail::PercentEncode(origin + kAppleCallbackPath) +
         "&response_type=" + detail::PercentEncode("code id_token") +
         "&response_mode=form_post" + "&scope=" + detail::PercentEncode("name email") +
         "&state=" + detail::PercentEncode(state) + "&nonce=" + detail::PercentEncode(nonce);
}

// The path of a url (between the host and the query), "" when there is none.
inline std::string UrlPath(const std::string& url) {
  const auto scheme = url.find("://");
  const size_t start = (scheme == std::string::npos) ? 0 : scheme + 3;
  const auto q = url.find('?', start);
  const auto slash = url.find('/', start);
  if (slash == std::string::npos || (q != std::string::npos && q < slash)) return std::string();
  return url.substr(slash, q == std::string::npos ? std::string::npos : q - slash);
}

inline std::map<std::string, std::string> ParseQuery(const std::string& query) {
  std::map<std::string, std::string> out;
  size_t i = 0;
  while (i <= query.size()) {
    const auto amp = query.find('&', i);
    const std::string pair =
        query.substr(i, amp == std::string::npos ? std::string::npos : amp - i);
    const auto eq = pair.find('=');
    if (eq != std::string::npos) {
      out[detail::PercentDecode(pair.substr(0, eq))] = detail::PercentDecode(pair.substr(eq + 1));
    }
    if (amp == std::string::npos) break;
    i = amp + 1;
  }
  return out;
}

// What the api's callback sent back (ParseOAuthReturn below)
struct Return {
  std::string provider;
  std::string authJwt;
  std::string state;
  std::string error;
};

// The query of urnetwork://oauth/<provider>?...: the identity token arrives
// as `id_token`, the provider is the one the path names.
inline Return ParseOAuthReturn(const std::string& provider, const std::string& query) {
  auto params = ParseQuery(query);
  Return r;
  r.provider = provider;
  r.authJwt = params.count("id_token") ? params["id_token"] : std::string();
  r.state = params.count("state") ? params["state"] : std::string();
  r.error = params.count("error") ? params["error"] : std::string();
  return r;
}
inline Return ParseAppleReturn(const std::string& query) {
  return ParseOAuthReturn(kProviderApple, query);
}
inline Return ParseGoogleReturn(const std::string& query) {
  return ParseOAuthReturn(kProviderGoogle, query);
}

// The provider a return path names, "" for any other path.
inline std::string OAuthReturnProvider(const std::string& path) {
  if (path == kAppleReturnPath) return kProviderApple;
  if (path == kGoogleReturnPath) return kProviderGoogle;
  return std::string();
}

// One string claim of a JWT payload — decoded, never verified: the server
// verifies the signature; the app only reads the nonce it minted back.
inline std::optional<std::string> JwtClaimString(const std::string& jwt,
                                                 const std::string& claim) {
  const auto first = jwt.find('.');
  if (first == std::string::npos) return std::nullopt;
  const auto second = jwt.find('.', first + 1);
  const std::string payload =
      jwt.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1);
  const auto bytes = detail::Base64UrlDecode(payload);
  if (!bytes) return std::nullopt;
  const auto json = nlohmann::json::parse(bytes->begin(), bytes->end(), nullptr, false);
  if (json.is_discarded() || !json.is_object()) return std::nullopt;
  const auto it = json.find(claim);
  if (it == json.end() || !it->is_string()) return std::nullopt;
  return it->get<std::string>();
}

struct Verdict {
  bool ok = false;
  std::string error;
};

// Whether a return is the attempt in flight's: it echoes the attempt's
// state. Any other return (another attempt's, a replay, or one with no
// attempt in flight) is dropped and never fails anything; the attempt keeps
// waiting for its own, as the sdk's browser sign-ins do (not_this_attempt).
inline bool IsAttemptReturn(const Return& r, const std::string& attemptState) {
  return !attemptState.empty() && r.state == attemptState;
}

// Accept a return only for the attempt in flight: same provider, the minted
// state echoed, a token present, and the token minted for this nonce.
inline Verdict CheckReturn(const Return& r, const std::string& provider,
                           const std::string& state, const std::string& nonce) {
  if (state.empty()) return {false, "no sign-in in progress"};
  if (r.state != state) return {false, "unexpected sign-in return"};
  if (!r.error.empty()) return {false, r.error};
  if (r.provider != provider) return {false, "unexpected sign-in provider"};
  if (r.authJwt.empty()) return {false, "sign-in returned no token"};
  const auto claim = JwtClaimString(r.authJwt, "nonce");
  if (!claim || *claim != nonce) return {false, "sign-in token did not match this attempt"};
  return {true, std::string()};
}

// What a log line says of a return CheckReturn refused: the check's own reason,
// or that the provider sent an error. Its text stays out of the log, because it
// is the provider's free text.
inline std::string LogReason(const Return& r, const Verdict& verdict) {
  if (!r.error.empty() && verdict.error == r.error) return "the provider sent an error";
  return verdict.error;
}

// A token shaped like an identity token, for the simulated round trip
// (URNETWORK_SSO_SIMULATE) and the tests: unsigned, the server rejects it.
inline std::string SimulatedIdentityToken(const std::string& nonce, const std::string& issuer) {
  const std::string header = detail::Base64UrlEncode(R"({"alg":"none","typ":"JWT"})");
  const nlohmann::json payload = {{"iss", issuer}, {"sub", "simulated"}, {"nonce", nonce}};
  return header + "." + detail::Base64UrlEncode(payload.dump()) + ".";
}

// How a return the sdk's attempt (Microsoft's or X's) refused ends, by the
// code its error starts with (urnet::browserSignInErrorCodeOf, the sdk's
// BrowserSignInErrorCode*, which the MicrosoftSignInErrorCode* codes equal).
enum class BrowserFailure {
  None,         // not a refusal
  KeepWaiting,  // another attempt's return (not_this_attempt): the attempt waits on
  Cancelled,    // the person backed out on the provider's page: nothing to say
  Unavailable,  // the server has no sign-in for the provider yet (not_configured)
  Failed,       // any other refusal
};

inline BrowserFailure BrowserFailureFor(const std::string& code) {
  if (code == "not_this_attempt") return BrowserFailure::KeepWaiting;
  if (code == "cancelled") return BrowserFailure::Cancelled;
  if (code == "not_configured") return BrowserFailure::Unavailable;
  return BrowserFailure::Failed;
}

// A line a sign-in screen shows: a store key and its English (the gettext
// msgid).
struct FailureText {
  const char* key;
  const char* english;
};

// What the sign-in screen and the add sign-in sheet say for a return the
// attempt of `provider` (kProviderMicrosoft or kProviderX) refused; nothing
// for a cancel, nor for the outcomes no screen sees.
inline std::optional<FailureText> BrowserFailureTextFor(const std::string& provider,
                                                        BrowserFailure failure) {
  const bool x = provider == kProviderX;
  switch (failure) {
    case BrowserFailure::Unavailable:
      if (x) {
        return FailureText{"x_sign_in_unavailable",
                           "Sign in with X isn't available yet. Try another way to sign in."};
      }
      return FailureText{"microsoft_sign_in_unavailable",
                         "Sign in with Microsoft isn't available yet. Try another way to sign in."};
    case BrowserFailure::Failed:
      if (x) return FailureText{"error_signing_in_with_x", "Error signing in with X"};
      return FailureText{"error_signing_in_with_microsoft", "Error signing in with Microsoft"};
    case BrowserFailure::None:
    case BrowserFailure::KeepWaiting:
    case BrowserFailure::Cancelled:
      break;
  }
  return std::nullopt;
}

// What a screen shows for a refused sso sign-in, sign-up or add (owner
// 2026-12-06, Question 90): the server's own words, `refusalText` (the sdk's
// SignInRefusalText or BrowserSignInRefusalText, "" when the server sent none
// a person can read, such as a bare code), and `screenLine`, the screen's own,
// only when there are none. A cancel's screen line is "": it says nothing.
inline std::string RefusalLine(const std::string& refusalText, const std::string& screenLine) {
  return refusalText.empty() ? screenLine : refusalText;
}

}  // namespace urnw::sso
