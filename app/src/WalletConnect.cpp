// SPDX-License-Identifier: MPL-2.0
#include "WalletConnect.hpp"
#include "ExternalLaunch.hpp"

#include <gio/gio.h>
#include <glibmm/main.h>

#include <cstdio>
#include <exception>
#include <map>
#include <vector>

#include <nlohmann/json.hpp>

#include "BittensorWalletFlow.hpp"
#include "I18n.hpp"
#include "LogText.hpp"
#include "SolanaWalletPresentation.hpp"
#include "SsoBridge.hpp"

namespace urnw {
namespace {

constexpr const char* kWebBridge = "https://ur.io/wallet-connect";
constexpr const char* kAppUrl = "https://ur.io";
constexpr const char* kCluster = "mainnet-beta";

std::string Esc(const std::string& s) {
  char* e = g_uri_escape_string(s.c_str(), nullptr, FALSE);
  std::string out = e ? e : s;
  if (e) g_free(e);
  return out;
}

void SplitUrl(const std::string& url, std::string& host, std::string& query) {
  auto scheme = url.find("://");
  size_t start = (scheme == std::string::npos) ? 0 : scheme + 3;
  auto q = url.find('?', start);
  auto slash = url.find('/', start);
  size_t hostEnd = std::min(q == std::string::npos ? url.size() : q,
                            slash == std::string::npos ? url.size() : slash);
  host = url.substr(start, hostEnd - start);
  query = (q == std::string::npos) ? std::string() : url.substr(q + 1);
}

std::map<std::string, std::string> ParseQuery(const std::string& query) {
  std::map<std::string, std::string> out;
  size_t i = 0;
  while (i < query.size()) {
    auto amp = query.find('&', i);
    std::string pair =
        query.substr(i, amp == std::string::npos ? std::string::npos : amp - i);
    auto eq = pair.find('=');
    if (eq != std::string::npos) {
      std::string k = pair.substr(0, eq);
      std::string v = pair.substr(eq + 1);
      char* dec = g_uri_unescape_string(v.c_str(), nullptr);
      out[k] = dec ? std::string(dec) : v;
      if (dec) g_free(dec);
    }
    if (amp == std::string::npos) break;
    i = amp + 1;
  }
  return out;
}

// The default browser opens `url`: false, with the launcher's words in
// `error`, when none would.
bool LaunchUrl(const std::string& url, std::string& error) {
  // outside the app's own scope (ExternalLaunch.hpp)
  if (ext_launch::OpenUri(url)) return true;
  error = "failed to open browser";
  return false;
}

}  // namespace

const char* WalletConnect::Host(Provider p) {
  if (p == Provider::Solflare) return "solflare";
  if (p == Provider::Bittensor) return "bittensor";
  return "phantom";
}

std::optional<WalletConnect::Provider> WalletConnect::ProviderForHost(const std::string& host) {
  if (host == "phantom-connect" || host == "phantom-sign-message") return Provider::Phantom;
  if (host == "solflare-connect" || host == "solflare-sign-message") return Provider::Solflare;
  // bittensor has no connect hop: the sign-message return carries the address
  if (host == "bittensor-sign-message") return Provider::Bittensor;
  return std::nullopt;
}

bool WalletConnect::NewKeyPair() {
  dappKeyPair_ = urnet::generateWalletKeyPair();
  return dappKeyPair_.has_value();
}

std::optional<std::string> WalletConnect::SharedSecretBase58() const {
  if (!dappKeyPair_ || !walletEncryptionPublicKey_) return std::nullopt;
  auto priv = urnet::decodeBase58(dappKeyPair_->PrivateKeyBase58);
  auto pub = urnet::decodeBase58(*walletEncryptionPublicKey_);
  if (!priv || !pub) return std::nullopt;
  auto shared = urnet::generateSharedSecret(*priv, *pub);
  if (shared.empty()) return std::nullopt;
  return urnet::encodeBase58(shared.data(), static_cast<int32_t>(shared.size()));
}

void WalletConnect::OpenUrl(const std::string& url) {
  std::string error;
  if (!LaunchUrl(url, error) && on_error) on_error(error);
}

void WalletConnect::OpenSolanaBridge(Provider p, const std::string& url) {
  std::string error;
  if (LaunchUrl(url, error)) return;
  // the wallet never saw the request, so this is no wallet failure of the
  // SDK's: the browser would not open, in the words the Windows app uses for
  // it (the launcher's own words are only logged)
  std::fprintf(stderr, "[wallet] the browser would not open the %s bridge page: %s\n",
               std::string(Host(p)).c_str(), logtext::WithoutAddresses(error).c_str());
  if (on_error) on_error(T_("sso_browser_open_failed", "Could not open the browser. Please try again."));
}

void WalletConnect::FailSolana(Provider p, const std::string& source, const std::string& code,
                               const std::string& detail) {
  // the wallet the user chose, by the id the SDK reads and by its product name
  // ("" for a provider that is not a Solana wallet: the SDK names none)
  const std::string walletId = p == Provider::Bittensor ? std::string() : std::string(Host(p));
  const char* walletName =
      p == Provider::Phantom ? "Phantom" : p == Provider::Solflare ? "Solflare" : "";
  std::optional<urnet::SolanaWalletFailure> failure;
  try {
    failure = urnet::solanaWalletFailureFor(source, code, walletId);
  } catch (const std::exception& e) {
    // no answer reads as the wallet failing
    std::fprintf(stderr, "[wallet] the SDK could not read a Solana wallet failure: %s\n",
                 e.what());
  }
  const solana::FailureMessage message = solana::FailureMessageFor(
      failure ? failure->message_key : std::string(),
      failure ? failure->wallet_name.value_or(std::string()) : std::string(), walletName);
  std::fprintf(stderr, "[wallet] a Solana wallet step failed (%s, %s %s), shown as %s: %s\n",
               walletId.empty() ? "no wallet" : walletId.c_str(), source.c_str(), code.c_str(),
               message.text.key, logtext::WithoutAddresses(detail).c_str());
  if (!on_error) return;
  // the msgid is a literal of the table, so it outlives `localized`
  const char* localized = g_dpgettext2(GETTEXT_PACKAGE, message.text.key, message.text.english);
  on_error(message.text.takesWalletName ? Format(localized, message.walletName)
                                        : std::string(localized));
}

void WalletConnect::Connect(Provider p) {
  // fresh ephemeral keypair per connection (matches macOS prepareForWalletConnection)
  connectedPublicKey_.reset();
  walletEncryptionPublicKey_.reset();
  session_.reset();
  currentProvider_ = p;
  if (!NewKeyPair()) {
    FailSolana(p, urnet::SolanaWalletFailureSourceApp, urnet::SolanaWalletFailureWallet,
               "failed to generate wallet keypair");
    return;
  }
  const std::string redirect = std::string("urnetwork://") + Host(p) + "-connect";
  std::string url = std::string(kWebBridge) +
                    "?dapp_encryption_public_key=" + Esc(dappKeyPair_->PublicKeyBase58) +
                    "&cluster=" + kCluster +
                    "&app_url=" + Esc(kAppUrl) +
                    "&redirect_link=" + Esc(redirect) +
                    "&method=connect&provider=" + Host(p);
  OpenSolanaBridge(p, url);
}

void WalletConnect::SignMessage(const std::string& message) {
  if (!dappKeyPair_ || !session_ || !walletEncryptionPublicKey_) {
    FailSolana(currentProvider_, urnet::SolanaWalletFailureSourceApp,
               urnet::SolanaWalletFailureWallet, "wallet not connected");
    return;
  }
  lastMessage_ = message;
  const std::string messageB58 = urnet::encodeBase58(
      reinterpret_cast<const uint8_t*>(message.data()), static_cast<int32_t>(message.size()));
  const std::string payload =
      nlohmann::json{{"message", messageB58}, {"session", *session_}, {"display", "utf8"}}.dump();

  auto sharedB58 = SharedSecretBase58();
  if (!sharedB58) {
    FailSolana(currentProvider_, urnet::SolanaWalletFailureSourceApp,
               urnet::SolanaWalletFailureWallet, "failed to derive shared secret");
    return;
  }
  const std::string nonce = urnet::generateNonce();
  const std::string enc = urnet::encryptData(reinterpret_cast<const uint8_t*>(payload.data()),
                                             static_cast<int32_t>(payload.size()), nonce, *sharedB58);
  if (enc.empty()) {
    FailSolana(currentProvider_, urnet::SolanaWalletFailureSourceApp,
               urnet::SolanaWalletFailureWallet, "failed to encrypt sign-message payload");
    return;
  }
  const std::string redirect =
      std::string("urnetwork://") + Host(currentProvider_) + "-sign-message";
  std::string url = std::string(kWebBridge) +
                    "?dapp_encryption_public_key=" + Esc(dappKeyPair_->PublicKeyBase58) +
                    "&cluster=" + kCluster + "&nonce=" + Esc(nonce) +
                    "&redirect_link=" + Esc(redirect) + "&payload=" + Esc(enc) +
                    "&method=signMessage&provider=" + Host(currentProvider_);
  OpenSolanaBridge(currentProvider_, url);
}

void WalletConnect::SignWithBittensor(std::shared_ptr<urnet::BittensorWalletSession> session) {
  // One hop: the bridge drives the extension AND signs in the same page load,
  // and sr25519 signatures are public -- so there is no ephemeral keypair, no
  // session, and no shared secret on this path.
  connectedPublicKey_.reset();
  walletEncryptionPublicKey_.reset();
  session_.reset();
  dappKeyPair_.reset();
  currentProvider_ = Provider::Bittensor;
  bittensorSession_ = std::move(session);
  if (!bittensorSession_) {
    if (on_error) on_error("no wallet session");
    return;
  }
  lastMessage_ = bittensorSession_->message();
  std::string url;
  try {
    // https://ur.io/wallet-connect?provider=bittensor&method=signMessage
    //   &wallet=talisman&message=…&purpose=…&redirect_link=urnetwork://bittensor-sign-message
    url = bittensorSession_->bridgeUrl();
  } catch (const std::exception& e) {
    if (on_error) on_error(e.what());
    return;
  }
  OpenUrl(url);
}

void WalletConnect::SignInWithApple(const std::string& apiUrl, const std::string& state,
                                    const std::string& nonce) {
  // Debug hook: URNETWORK_SSO_SIMULATE=1 (or =<token>) skips the browser and
  // posts the return the api's callback would send — an unsigned token
  // carrying the nonce, which the server rejects — so the whole return path
  // (state, nonce, the login call, the error surface) runs without an Apple
  // account
  if (const char* sim = g_getenv("URNETWORK_SSO_SIMULATE")) {
    const std::string given(sim);
    const std::string token = given.find('.') != std::string::npos
                                  ? given
                                  : sso::SimulatedIdentityToken(nonce, "simulated");
    const std::string uri = std::string("urnetwork://") + sso::kAppleReturnHost +
                            sso::kAppleReturnPath + "?state=" + Esc(state) +
                            "&id_token=" + Esc(token);
    Glib::signal_timeout().connect_once([this, uri] { HandleDeepLink(uri); }, 400);
    return;
  }
  if (apiUrl.empty()) {
    if (on_error) on_error("no api url for the Apple sign-in callback");
    return;
  }
  OpenUrl(sso::AppleAuthorizeUrl(apiUrl, state, nonce));
}

void WalletConnect::SignInWithGoogle(const std::string& apiUrl, const std::string& state,
                                     const std::string& nonce) {
  // the same debug hook as Apple: URNETWORK_SSO_SIMULATE posts the return the
  // api's callback would send, so the whole return path runs without a Google
  // account (the unsigned token is rejected by the server)
  if (const char* sim = g_getenv("URNETWORK_SSO_SIMULATE")) {
    const std::string given(sim);
    const std::string token = given.find('.') != std::string::npos
                                  ? given
                                  : sso::SimulatedIdentityToken(nonce, "simulated");
    const std::string uri = std::string("urnetwork://") + sso::kOAuthReturnHost +
                            sso::kGoogleReturnPath + "?state=" + Esc(state) +
                            "&id_token=" + Esc(token);
    Glib::signal_timeout().connect_once([this, uri] { HandleDeepLink(uri); }, 400);
    return;
  }
  if (apiUrl.empty()) {
    if (on_error) on_error("no api url for the Google sign-in callback");
    return;
  }
  OpenUrl(sso::GoogleAuthorizeUrl(apiUrl, state, nonce));
}

void WalletConnect::SignInThroughApi(const std::string& provider, const std::string& startUrl,
                                     const std::string& state, const std::string& nonce) {
  // the same debug hook as Apple and Google: URNETWORK_SSO_SIMULATE posts the
  // return the api's callback would send, which the sdk's attempt accepts and
  // the server rejects (the token is unsigned)
  if (const char* sim = g_getenv("URNETWORK_SSO_SIMULATE")) {
    const std::string given(sim);
    const std::string token = given.find('.') != std::string::npos
                                  ? given
                                  : sso::SimulatedIdentityToken(nonce, "simulated");
    const std::string uri = std::string("urnetwork://") + sso::kOAuthReturnHost +
                            sso::ApiReturnPath(provider) + "?state=" + Esc(state) +
                            "&id_token=" + Esc(token);
    Glib::signal_timeout().connect_once([this, uri] { HandleDeepLink(uri); }, 400);
    return;
  }
  // the attempt has no start url without an api url
  if (startUrl.empty()) {
    if (on_error) on_error("no api url for the " + provider + " sign-in");
    return;
  }
  OpenUrl(startUrl);
}

void WalletConnect::HandleOAuthReturn(const std::string& url) {
  // urnetwork://oauth/microsoft?... and urnetwork://oauth/x?...: the sdk's
  // attempt judges the whole return (its state, the token's nonce, its age),
  // so it goes to the host as it came
  if (urnet::isMicrosoftSignInReturnUrl(url)) {
    if (on_api_return) on_api_return(sso::kProviderMicrosoft, url);
    return;
  }
  // before the sign-in with X, whose return begins the same
  if (urnet::isSidecarNameReturnUrl(url)) {
    if (on_name_return) on_name_return(url);
    return;
  }
  if (urnet::isXSignInReturnUrl(url)) {
    if (on_api_return) on_api_return(sso::kProviderX, url);
    return;
  }
  // urnetwork://oauth/apple?state=…&id_token=…  (or &error=…), and the same
  // shape on urnetwork://oauth/google: the path names the provider
  const std::string provider = sso::OAuthReturnProvider(sso::UrlPath(url));
  if (provider.empty()) {
    if (on_error) on_error("unknown oauth callback");
    return;
  }
  const auto q = url.find('?');
  const sso::Return r =
      sso::ParseOAuthReturn(provider, q == std::string::npos ? std::string() : url.substr(q + 1));
  if (on_sso) on_sso(r.provider, r.authJwt, r.state, r.error);
}

bool WalletConnect::HandleDeepLink(const std::string& url) {
  std::string host, query;
  SplitUrl(url, host, query);
  if (host == sso::kOAuthReturnHost) {
    HandleOAuthReturn(url);
    return true;
  }
  auto provider = ProviderForHost(host);
  if (!provider) return false;  // not a wallet callback
  if (*provider == Provider::Bittensor) {
    HandleBittensorReturn(url);
  } else if (host.find("-connect") != std::string::npos) {
    HandleConnect(*provider, query);
  } else {
    HandleSignMessage(*provider, query);
  }
  return true;
}

// A failure comes back as ?errorCode=<code>&errorMessage=<the page's English>
// (sdk solana_wallet_bridge.go): the SDK reads the code, -1 from pages before
// the codes included, and the English is only logged.
void WalletConnect::HandleConnect(Provider p, const std::string& query) {
  auto params = ParseQuery(query);
  if (params.count("errorCode")) {
    FailSolana(p, urnet::SolanaWalletFailureSourceBridge, params["errorCode"],
               "the connect page said: " +
                   (params.count("errorMessage") ? params["errorMessage"] : std::string()));
    return;
  }
  const std::string keyParam =
      std::string(Host(p)) + "_encryption_public_key";  // phantom_/solflare_
  if (!params.count(keyParam) || !params.count("nonce") || !params.count("data") || !dappKeyPair_) {
    FailSolana(p, urnet::SolanaWalletFailureSourceApp, urnet::SolanaWalletFailureWallet,
               "missing wallet connect parameters");
    return;
  }
  walletEncryptionPublicKey_ = params[keyParam];
  auto sharedB58 = SharedSecretBase58();
  if (!sharedB58) {
    FailSolana(p, urnet::SolanaWalletFailureSourceApp, urnet::SolanaWalletFailureWallet,
               "failed to derive shared secret");
    return;
  }
  auto decrypted = urnet::decryptData(params["data"], params["nonce"], *sharedB58);
  if (decrypted.empty()) {
    FailSolana(p, urnet::SolanaWalletFailureSourceApp, urnet::SolanaWalletFailureWallet,
               "failed to decrypt wallet connection");
    return;
  }
  try {
    auto j = nlohmann::json::parse(std::string(decrypted.begin(), decrypted.end()));
    connectedPublicKey_ = j.at("public_key").get<std::string>();
    session_ = j.at("session").get<std::string>();
    currentProvider_ = p;
    if (on_public_key) on_public_key(*connectedPublicKey_, p);
  } catch (const std::exception& e) {
    FailSolana(p, urnet::SolanaWalletFailureSourceApp, urnet::SolanaWalletFailureWallet,
               std::string("bad connect response: ") + e.what());
  }
}

void WalletConnect::HandleSignMessage(Provider p, const std::string& query) {
  auto params = ParseQuery(query);
  if (params.count("errorCode")) {
    FailSolana(p, urnet::SolanaWalletFailureSourceBridge, params["errorCode"],
               "the sign page said: " +
                   (params.count("errorMessage") ? params["errorMessage"] : std::string()));
    return;
  }
  if (!params.count("nonce") || !params.count("data") || !dappKeyPair_ || !walletEncryptionPublicKey_) {
    FailSolana(p, urnet::SolanaWalletFailureSourceApp, urnet::SolanaWalletFailureWallet,
               "missing wallet signature parameters");
    return;
  }
  auto sharedB58 = SharedSecretBase58();
  if (!sharedB58) {
    FailSolana(p, urnet::SolanaWalletFailureSourceApp, urnet::SolanaWalletFailureWallet,
               "failed to derive shared secret");
    return;
  }
  auto decrypted = urnet::decryptData(params["data"], params["nonce"], *sharedB58);
  if (decrypted.empty()) {
    FailSolana(p, urnet::SolanaWalletFailureSourceApp, urnet::SolanaWalletFailureWallet,
               "failed to decrypt wallet signature");
    return;
  }
  try {
    auto j = nlohmann::json::parse(std::string(decrypted.begin(), decrypted.end()));
    const std::string signatureB58 = j.at("signature").get<std::string>();
    auto sigBytes = urnet::decodeBase58(signatureB58);
    if (!sigBytes) {
      FailSolana(p, urnet::SolanaWalletFailureSourceApp, urnet::SolanaWalletFailureWallet,
                 "failed to decode wallet signature");
      return;
    }
    // The backend expects a base64 signature (macOS parity).
    char* b64 = g_base64_encode(sigBytes->data(), sigBytes->size());
    std::string base64Signature = b64 ? b64 : "";
    if (b64) g_free(b64);
    if (on_signature) on_signature(base64Signature);
  } catch (const std::exception& e) {
    FailSolana(p, urnet::SolanaWalletFailureSourceApp, urnet::SolanaWalletFailureWallet,
               std::string("bad signature response: ") + e.what());
  }
}

// The bittensor bridge returns PLAIN query params -- no NaCl envelope, nothing to
// decrypt (mmm/ur.io react/src/components/BittensorConnect.jsx):
//   urnetwork://bittensor-sign-message?address=<ss58>&signature=<0xhex>&message=…&purpose=…
//   urnetwork://bittensor-sign-message?errorCode=<code>&errorMessage=<text>&purpose=…
// (errorCode=-1 from pages before the codes)
// The session, not this class, decides whether it is a proof for the challenge
// in flight.
void WalletConnect::HandleBittensorReturn(const std::string& url) {
  if (!bittensorSession_) {
    std::fprintf(stderr, "[wallet] a Bittensor return arrived with no session, ignoring it\n");
    return;
  }
  const urnet::BittensorWalletResult result =
      bittensorSession_->handleBridgeReturn(url, g_get_real_time() / 1000)
          .value_or(urnet::BittensorWalletResult{});
  // a return the consent session did not take, and that left it waiting (a
  // forged or mismatched hand-back), is not the consent's answer
  if (bittensor::KeepsWaiting(bittensorSession_->purpose(), bittensorSession_->state(),
                              result.Proof.has_value())) {
    std::fprintf(stderr, "[wallet] a Bittensor return the consent session did not take (%s), "
                         "still waiting\n",
                 result.ErrorCode.c_str());
    return;
  }
  DeliverBittensorResult(result);
}

void WalletConnect::DeliverBittensorResult(const urnet::BittensorWalletResult& result) {
  switch (bittensor::Classify(result.ErrorCode)) {
    case bittensor::Outcome::Ignore:
      std::fprintf(stderr, "[wallet] a Bittensor answer for another flow (%s), ignoring it\n",
                   result.ErrorCode.c_str());
      return;
    case bittensor::Outcome::Fail: {
      if (!on_error) return;
      const std::string purpose = bittensorSession_ ? bittensorSession_->purpose() : std::string();
      // a consent's expired challenge in the SDK's "code: message" form, as its
      // consent calls report it (NetworkConsent.hpp words it): the session's
      // code alone, never a return's text
      if (bittensor::ReportsCode(purpose, result.ErrorCode)) {
        on_error(result.ErrorCode + ": ");
        return;
      }
      // a return's own words only for a flow that shows them
      const bool pageText = !result.ErrorMessage.empty() && bittensor::ShowsPageText(purpose);
      switch (bittensor::FailureTextFor(result.ErrorCode, result.BridgeErrorCode, pageText)) {
        case bittensor::FailureText::Refusal: {
          const bittensor::ErrorText text = bittensor::ErrorTextFor(result.ErrorCode);
          on_error(g_dpgettext2(GETTEXT_PACKAGE, std::string(text.key).c_str(),
                                std::string(text.english).c_str()));
          return;
        }
        case bittensor::FailureText::BridgeCode: {
          // a wallet_error the bridge page handed back, in this app's words for its code
          const bittensor::BridgeErrorText text =
              bittensor::BridgeErrorTextFor(result.BridgeErrorCode);
          // g_dpgettext2 answers a string with no translation with the msgid
          // pointer it was given, so the msgid must outlive `localized`
          const std::string key(text.key);
          const std::string english(text.english);
          const char* localized = g_dpgettext2(GETTEXT_PACKAGE, key.c_str(), english.c_str());
          const std::string walletName =
              bittensorSession_ ? urnet::bittensorWalletDisplayName(bittensorSession_->walletId())
                                : std::string();
          on_error(text.takesWalletName ? Format(localized, walletName) : std::string(localized));
          return;
        }
        case bittensor::FailureText::PageText:
          on_error(result.ErrorMessage);  // the bridge page's own words
          return;
        case bittensor::FailureText::Generic:
          break;
      }
      on_error(T_("wallet_sign_in_failed", "Wallet sign-in failed"));
      return;
    }
    case bittensor::Outcome::Accept:
      break;
  }
  if (!result.Proof) {
    if (on_error) on_error(T_("wallet_sign_in_failed", "Wallet sign-in failed"));
    return;
  }
  connectedPublicKey_ = result.Proof->Address;  // ss58, the wallet_address for authLogin
  lastMessage_ = result.Proof->Message;          // the issued challenge, byte for byte
  currentProvider_ = Provider::Bittensor;
  if (on_signature) on_signature(result.Proof->Signature);  // 0x + 128 hex
}

}  // namespace urnw
