// Compiled with actual SdkHost methods extracted by AuthSessionRegression.py.
// SDK, disk, daemon and GTK boundaries are controllable; no service is contacted.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <chrono>
#include <cstdio>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "AccountSignIn.hpp"
#include "ApiFailureText.hpp"
#include "SignUpRetryPolicy.hpp"
#include "ConnectionRegion.hpp"
#include "ClientLimitNotice.hpp"
#include "LogText.hpp"
#include "RecoveryPhraseNotice.hpp"
#include "SessionLimitNotice.hpp"
#include "TeamSignIn.hpp"

namespace region = urnw::region;
namespace client_limit = urnw::client_limit;
namespace logtext = urnw::logtext;
namespace session_limit = urnw::session_limit;
namespace account_sign_in = urnw::account_sign_in;
namespace team_sign_in = urnw::team_sign_in;
// TeamSignInHost.hpp's, which has the sdk under it
namespace urnw::team_sign_in { inline std::string RequiredText() { return "Sign in through your Team."; } }

// a token here is its network's name (SsoBridgeTest reads real ones)
namespace sso {
std::optional<std::string> JwtClaimString(const std::string& jwt, const std::string& claim) {
  return claim == "network_id" && !jwt.empty() ? std::optional<std::string>(jwt) : std::nullopt;
}
}  // namespace sso

using Task = std::function<void()>;
std::deque<Task> mainTasks, workerTasks, storageTasks, readerTasks;
void PostToMain(Task task) { mainTasks.push_back(std::move(task)); }
void Step(std::deque<Task>& tasks) {
  if (tasks.empty()) throw std::runtime_error("missing scheduled task");
  auto task = std::move(tasks.front()); tasks.pop_front(); task();
}
void Main() { while (!mainTasks.empty()) Step(mainTasks); }
void Drain() {
  while (!mainTasks.empty() || !workerTasks.empty() || !readerTasks.empty()) {
    Main();
    if (!workerTasks.empty()) Step(workerTasks); else if (!readerTasks.empty()) Step(readerTasks);
  }
}
void AsyncStorage() { while (!storageTasks.empty()) Step(storageTasks); }
void g_message(const char*, ...) {}
void g_warning(const char*, ...) {}
#ifndef GETTEXT_PACKAGE
#define GETTEXT_PACKAGE "test"
#endif
const char* g_dpgettext2(const char*, const char*, const char* english) { return english; }
// the main loop's monotonic clock, in microseconds; tests move it
long fakeMonotonicMicros = 0;
long g_get_monotonic_time() { return fakeMonotonicMicros; }
std::string UrDeviceDescription() { return "test"; }
std::string UrDeviceSpec() { return "test"; }

namespace urnet {
struct NetworkPeerList {};
inline constexpr const char* AccountSignInKept = "kept";
inline constexpr const char* AccountSignInNotStored = "not_stored";
inline const std::string TAO = "tao";
inline constexpr int BittensorWalletStateSigned = 1;
inline const std::string ClientLimitPromptUpgrade = "upgrade";
inline const std::string ClientLimitPromptRemoveClient = "remove_client";
struct Error { std::string message; std::optional<std::string> code, client_limit_prompt; };
struct Network { std::string by_jwt; };
struct OptionalNetwork { std::optional<std::string> by_jwt; };
struct Verification { std::optional<std::string> send_error; };
struct WalletAuthArgs { std::optional<std::string> wallet_address, wallet_signature, wallet_message, blockchain; };
struct AuthLoginArgs { std::string user_auth, seedphrase, auth_jwt_type, auth_jwt; std::optional<WalletAuthArgs> wallet_auth; bool result_errors = false; };
struct AuthLoginResult {
  std::optional<Error> error;
  std::optional<Network> network;
  std::optional<std::string> user_auth;
  std::optional<std::vector<std::string>> auth_allowed;
  std::optional<std::string> network_name;
};
struct AuthLoginWithPasswordArgs { std::string user_auth, password; bool verify_otp_numeric = false; };
struct AuthLoginWithPasswordResult { std::optional<Error> error; std::optional<OptionalNetwork> network; std::optional<Verification> verification_required; };
struct AuthCodeLoginArgs { std::string auth_code; };
struct AuthCodeLoginResult { std::optional<Error> error; std::string by_jwt; };
struct AuthVerifyArgs { std::string user_auth, verify_code; };
struct AuthVerifyResult { std::optional<Error> error; std::optional<Network> network; std::optional<bool> password_retired = std::nullopt; };
struct NetworkCreateArgs {
  std::string user_name, user_auth, password, network_name, referral_code, auth_jwt_type, auth_jwt;
  bool terms = false, verify_use_numeric = false, result_errors = false;
  std::optional<bool> product_updates;
  std::optional<WalletAuthArgs> wallet_auth;
};
struct NetworkCreateResult { std::optional<Error> error; std::optional<OptionalNetwork> network; std::optional<Verification> verification_required; std::optional<std::string> seedphrase; };
struct AuthNetworkClientArgs { std::string description, device_spec; std::optional<bool> admin_refused; };
struct AuthNetworkClientResult { std::optional<Error> error; std::optional<std::string> by_client_jwt, client_id; std::optional<bool> admin_refused = true; };
struct RemoveNetworkClientArgs { std::string client_id; };
struct RemoveNetworkClientResult { std::optional<Error> error; };
struct SessionSignOutResult {};
// An Owner's way back in while their Team takes its provider's sign-in alone; none for others.
struct TeamRepairViewController { bool owner=false; explicit operator bool() const { return owner; } };
// the sdk's resumable sign-up (api_sign_up_resume.go): its window, and the
// recovery-phrase sign-up it keeps waiting
struct SignUpResumeSettings { int64_t resume_timeout_millis = 0; };
inline std::optional<SignUpResumeSettings> defaultSignUpResumeSettings() { return SignUpResumeSettings{240000}; }
struct PendingSignUp {
  bool seedphrase = false; int64_t remaining_millis = 0, start_time_millis = 0;
  bool product_updates_opt_out = false; std::optional<std::string> referral_code;
  bool has_balance_code = false; std::optional<std::string> user_auth, network_name;
};
// the stored jwt's claims; the fake jwt is the network id itself
struct ByJwt { std::optional<std::string> NetworkId; std::string NetworkName; bool GuestMode=false; };
template<class T> using Callback = std::function<void(std::optional<T>, std::optional<std::string>)>;
using AuthNetworkClientCallback = Callback<AuthNetworkClientResult>;
// The SDK's one can't-reach rule (sdk cant_reach.go isCantReachError), which
// NoteApiError asks, faked for the cases below: an http status answer is the
// platform answering; a dial or lookup failure got no answer.
inline bool isCantReachError(const std::string& error) {
  if (4 <= error.size() && std::isdigit(static_cast<unsigned char>(error[0])) &&
      std::isdigit(static_cast<unsigned char>(error[1])) &&
      std::isdigit(static_cast<unsigned char>(error[2])) && error[3] == ' ') {
    return false;
  }
  return error.find("dial tcp") != std::string::npos || error.find("no such host") != std::string::npos;
}
// The words a screen shows for a refused sign-in (sdk sign_in_refusal_text.go
// SignInRefusalText), faked by its rule for the cases below: the server's
// sentence with a leading HTTP status dropped, "" for nothing or a bare code.
inline std::string signInRefusalText(const std::string& message) {
  const auto trim = [](std::string text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.erase(0, 1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.pop_back();
    return text;
  };
  std::string text = trim(message);
  if (4 <= text.size() && '1' <= text[0] && text[0] <= '5' &&
      std::isdigit(static_cast<unsigned char>(text[1])) &&
      std::isdigit(static_cast<unsigned char>(text[2])) && text[3] == ' ') {
    text = trim(text.substr(4));
  }
  const bool code = std::all_of(text.begin(), text.end(), [](char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == ':' ||
           c == '/' || c == '-';
  });
  return text.empty() || code ? std::string() : text;
}
// A failed verify's kind (sdk VerifyRefusalKindForError), faked: a test's
// error text "V:<kind>" has that kind, as the sdk reads the error it handed
// out by its type; any other text is failed, and no error the result's kind.
inline constexpr const char* VerifyRefusalKindCode = "code";
inline constexpr const char* VerifyRefusalKindFailed = "failed";
inline constexpr const char* VerifyRefusalKindTooManyTries = "too_many_tries";
inline constexpr const char* VerifyRefusalKindUnreachable = "unreachable";
inline constexpr const char* VerifyRefusalKindBusy = "busy";
inline std::string verifyRefusalKindForError(const std::optional<std::string>& callError, bool hasResult,
                                             const std::string& code, const std::string& message) {
  if (callError) return callError->rfind("V:", 0) == 0 ? callError->substr(2) : VerifyRefusalKindFailed;
  if (!hasResult) return VerifyRefusalKindFailed;
  if (code == "session_limit_reached") return "session_limit";
  if (!code.empty() || !message.empty()) return VerifyRefusalKindCode;
  return std::string();
}
// A failed sign-in call's kind (sdk SignInFailureKindForError), faked: a
// test's error text "K:<kind>" has that kind, as the sdk reads the error it
// handed out by its type; any other text is failed.
inline constexpr const char* SignInFailureKindTooManyTries = "too_many_tries";
inline constexpr const char* SignInFailureKindUnreachable = "unreachable";
inline constexpr const char* SignInFailureKindBusy = "busy";
inline constexpr const char* SignInFailureKindFailed = "failed";
inline std::string signInFailureKindForError(const std::optional<std::string>& callError) {
  if (!callError) return std::string();
  return callError->rfind("K:", 0) == 0 ? callError->substr(2) : SignInFailureKindFailed;
}
// A failed sign-in call's words (sdk SignInErrorText): none for a call that
// failed, else the refusal's words.
inline std::string signInErrorText(const std::string& callError, const std::string& refusal) {
  return callError.empty() ? signInRefusalText(refusal) : std::string();
}
// The sdk's kind of a failed call's error (ApiErrorKindFor), faked: a test's
// error text "E:<kind>" or "E:<kind>:<wait ms>" has that kind and wait; any
// other text is failed, and no error none.
inline std::string apiErrorKindFor(const std::optional<std::string>& err) {
  if (!err) return std::string();
  if (err->rfind("E:", 0) != 0) return "failed";
  const size_t end = err->find(':', 2);
  return err->substr(2, end == std::string::npos ? std::string::npos : end - 2);
}
inline int64_t apiErrorRetryAfterMillisFor(const std::optional<std::string>& err) {
  if (!err || err->rfind("E:", 0) != 0) return 0;
  const size_t at = err->find(':', 2);
  return at == std::string::npos ? 0 : std::stoll(err->substr(at + 1));
}
}

// SdkHost.hpp's: the kind of the text the callback was handed.
inline urnw::ApiFailure ApiFailureOf(const std::optional<std::string>& err) {
  urnw::ApiFailure failure;
  if (!err) return failure;
  failure.kind = urnet::apiErrorKindFor(err);
  failure.retryAfterMillis = urnet::apiErrorRetryAfterMillisFor(err);
  return failure;
}
using urnw::ApiFailure;
namespace api_error = urnw::api_error;
namespace sign_in_failure = urnw::sign_in_failure;
using urnw::SignInFailureKindLine;
namespace signup = urnw::signup;

struct Api {
  std::string jwt;
  std::vector<std::string> writes;
  std::vector<std::string> removedClients, removedClientTokens, signedOutTokens;
  std::vector<urnet::Callback<urnet::AuthLoginResult>> login;
  std::vector<urnet::Callback<urnet::AuthLoginWithPasswordResult>> password;
  std::vector<urnet::Callback<urnet::AuthCodeLoginResult>> code;
  std::vector<urnet::Callback<urnet::AuthVerifyResult>> verify;
  std::vector<urnet::Callback<urnet::NetworkCreateResult>> create;
  std::vector<urnet::NetworkCreateArgs> createArgs;  // each create's request, as sent
  std::optional<urnet::PendingSignUp> waitingSeedphraseSignUp;  // what pendingSignUp(true) answers
  std::optional<urnet::PendingSignUp> pendingSignUp(bool seedphrase) const {
    return seedphrase ? waitingSeedphraseSignUp : std::nullopt;
  }
  void setByJwt(const std::string& value) { jwt = value; writes.push_back(value); }
  bool ownsTeam = false;
  uint64_t handle() const { return 1; }
  urnet::TeamRepairViewController openTeamRepairViewController() const { return {ownsTeam}; }
  void authLogin(urnet::AuthLoginArgs, urnet::Callback<urnet::AuthLoginResult> cb) { login.push_back(cb); }
  void authLoginWithPassword(urnet::AuthLoginWithPasswordArgs, urnet::Callback<urnet::AuthLoginWithPasswordResult> cb) { password.push_back(cb); }
  void authCodeLogin(urnet::AuthCodeLoginArgs, urnet::Callback<urnet::AuthCodeLoginResult> cb) { code.push_back(cb); }
  void authVerify(urnet::AuthVerifyArgs, urnet::Callback<urnet::AuthVerifyResult> cb) { verify.push_back(cb); }
  void networkCreate(urnet::NetworkCreateArgs args, urnet::Callback<urnet::NetworkCreateResult> cb) { createArgs.push_back(args); create.push_back(cb); }
  void removeNetworkClient(urnet::RemoveNetworkClientArgs args, urnet::Callback<urnet::RemoveNetworkClientResult> cb) {
    removedClients.push_back(args.client_id); removedClientTokens.push_back(jwt);
    cb(urnet::RemoveNetworkClientResult{}, std::nullopt);
  }
  void signOut(std::function<void(urnet::SessionSignOutResult, std::optional<std::string>)> cb) {
    signedOutTokens.push_back(jwt); cb({}, std::nullopt);
  }
};
struct LocalState {
  std::string jwt, client;
  Task onJwt, onClient, onLogout;
  bool failJwt = false, failClient = false;
  int clears = 0;
  void setByJwt(const std::string& value) { if (onJwt) std::exchange(onJwt, {})(); if (failJwt) throw std::runtime_error("disk"); jwt = value; }
  void setByClientJwt(const std::string& value) { if (onClient) std::exchange(onClient, {})(); if (failClient) throw std::runtime_error("disk"); client = value; }
  void logout() { if (onLogout) std::exchange(onLogout, {})(); jwt.clear(); client.clear(); ++clears; }
  struct Snapshot {
    std::string jwt, client;
    std::string getByJwt() const { return jwt; }
    std::string getByClientJwt() const { return client; }
    std::string getInstanceId() const { return client.empty() ? std::string() : client + "-instance"; }
    std::optional<urnet::ByJwt> parseByJwt() const {
      if (jwt.empty()) throw std::runtime_error("Not found.");
      return urnet::ByJwt{jwt, jwt, false};
    }
    std::optional<urnet::ByJwt> parseByClientJwt() const {
      if (client.empty()) throw std::runtime_error("Not found.");
      return urnet::ByJwt{client, client, false};
    }
  };
  // one read of the stored sign-in (SdkHost::ReadStoredSignIn)
  Snapshot getAuthStateSnapshot() const { return Snapshot{jwt, client}; }
};
namespace urnet { using LocalState = ::LocalState; using LocalAuthStateSnapshot = ::LocalState::Snapshot; }
// The stored sign-in's reader: its reads run in order on readerTasks.
struct OrderedWorker {
  bool Post(Task job) { readerTasks.push_back(std::move(job)); return true; }
  void Stop() {}
};
struct AsyncLocalState {
  std::shared_ptr<LocalState> local;
  void logout(std::function<void(bool)> done) { storageTasks.push_back([local=local,done] { local->logout(); done(true); }); }
};
// the sdk's host of the sidecar, as SdkHost tells it of a sign-out
struct Desktop { mutable int begun=0,ended=0; void beginSignOut() const { ++begun; } void signedOut() const { ++ended; } };
struct Flow { uint64_t value=0; uint64_t Begin() { return ++value; } uint64_t Latest() const { return value; } bool IsCurrent(uint64_t f) const { return value==f; } };
struct WalletSession { int state() { return urnet::BittensorWalletStateSigned; } void cancel() {} };
struct Wallet { std::string key = "A"; std::shared_ptr<WalletSession> bittensorSession() { return {}; } std::string publicKey() const { return key; } };
struct CryptoInvoiceHost { int signOuts=0; void SignOut() { ++signOuts; } };
// stop_tunnel's signature: since 2026-12-16 a sign-in change stops the session as
// the app's own restart (`hold`; owner rule, connect/CODESTYLE.md "Restarts the
// app starts on its own keep traffic held").
struct Control { void StopTunnel(std::string* = nullptr, bool = false, bool = false) {} };
struct Events { void NewSession() {} };
namespace signout { enum class Delivery { Delivered }; inline const char* ToString(Delivery) { return "done"; } }
struct Obligation { signout::Delivery Begin(int) { return signout::Delivery::Delivered; } };
struct Backoff { void NoteSuccess() {} void NoteFailure(long) {} };
struct ConnectCommandQueue { enum class Kind { Connect, Disconnect, Device }; bool signingOut=false; void BeginSignOut() { signingOut=true; } void EndSignOut() { signingOut=false; } bool SigningOut() const { return signingOut; } };
enum class DrawerEvent { DeviceLifecycle };
struct AuthResult {
  bool ok = false, verification_required = false;
  std::string error, authAllowed, networkName, refusalText;
  bool sso = false, sso_needs_network = false, wallet_needs_network = false;
  client_limit::Prompt clientLimitPrompt = client_limit::Prompt::None;
  bool sessionLimit = false;
  bool apiFailed = false;
  std::string verifyRefusalKind = {};
  bool passwordRetired = false;
  std::string apiErrorKind = {};
  std::string signInFailureKind = {};
  int64_t retryAfterMillis = 0;
  bool clientStepPending = false;
  bool teamRequired = false;
};
// The Team that a sign-in links itself to first; "" where none waits (TeamSignIn.hpp).
struct TeamLink {
  std::string teamByJwt;
  std::vector<std::string> asked;
  void LinkFirst(uint64_t, const std::string& byJwt, std::function<void(const std::string&)> next) {
    asked.push_back(byJwt); next(teamByJwt);
  }
};
struct InstantAccount { bool ok=false; std::string seedphrase, error, refusalText; bool sessionLimit=false; std::string apiErrorKind; int64_t retryAfterMillis=0; };
enum class LoginRoute { Error, Login, Password, IncorrectAuth, Create };
struct LoginRouting { LoginRoute route=LoginRoute::Error; std::string userAuth,error,authAllowed,refusalText; client_limit::Prompt clientLimitPrompt=client_limit::Prompt::None; bool sessionLimit=false; std::string apiErrorKind; int64_t retryAfterMillis=0; std::string signInFailureKind; };
struct WalletSignature { std::string error; };
AuthResult VerificationRequired(std::optional<std::string>) { return {false,true,""}; }

// The space keeps a sign-in for the account's pages (sdk NetworkSpace.KeepAccountSignIn).
struct Space {
  std::vector<std::string> asked;
  std::string answer = urnet::AccountSignInKept;
  std::string keepAccountSignIn(const std::string& byJwt) { asked.push_back(byJwt); return answer; }
};
struct SdkHost {
  std::atomic<uint64_t> signInEpoch_{0};
  std::atomic<uint64_t> accountSignIn_{0};
  uint64_t accountSignIns_ = 0;
  std::shared_ptr<Space> networkSpace_ = std::make_shared<Space>();
  void BeginAccountSignIn() { accountSignIn_.store(++accountSignIns_); }
  void EndAccountSignIn() { accountSignIn_.store(0); }
  std::mutex mutex_, authStateMutex_;
  mutable std::mutex refusedSignInMutex_;
  struct RefusedSignIn { std::string byJwt; uint64_t epoch=0; };
  std::optional<RefusedSignIn> refusedSignIn_;
  std::optional<RefusedSignIn> pendingClientStep_;
  enum class SignUpKind { Password, Sso, Wallet };
  struct WaitingSignUp {
    urnet::NetworkCreateArgs args; SignUpKind kind = SignUpKind::Password;
    std::string userAuth, ssoType, ssoJwt;
    int64_t startedAtMs = 0, failedAtMs = 0; std::string apiErrorKind; int64_t retryAfterMillis = 0;
    uint64_t epoch = 0;
  };
  mutable std::mutex pendingSignUpMutex_;
  std::optional<WaitingSignUp> pendingSignUp_;
  struct SignUpDiscovery {
    enum class Found { None, SignedIn, Password, WalletSignIn, Unknown };
    Found found = Found::None; std::string userAuth; AuthResult result;
  };
  struct PendingInstantSignUp { bool productUpdatesOptOut = false; std::string referralCode; int64_t remainingMillis = 0; };
  std::function<void(client_limit::Prompt)> onClientLimitRefusal_;
  std::function<void(AuthResult)> onRefusedSignInRetry_;
  std::vector<std::string> abandonedClientIds_;
  bool authAttemptSinceLogout_=false;
  std::atomic<bool> signedOut_{false},hasClientJwt_{true};
  std::shared_ptr<const Desktop> desktop_=std::make_shared<const Desktop>();
  ConnectCommandQueue commands_;
  std::shared_ptr<Api> api_=std::make_shared<Api>();
  std::shared_ptr<LocalState> localState_=std::make_shared<LocalState>();
  std::shared_ptr<AsyncLocalState> asyncLocalState_=std::make_shared<AsyncLocalState>(AsyncLocalState{localState_});
  std::optional<int> device_;
  Control control_;
  std::shared_ptr<Events> events_=std::make_shared<Events>();
  std::function<void(bool,uint64_t)> onAuth_;
  std::function<void(const std::string&)> onApiUnreachable_;
  std::vector<urnet::AuthNetworkClientCallback> registrations;
  std::vector<std::string> registrationTokens;
  std::vector<urnet::AuthNetworkClientArgs> registrationArgs;
  Wallet wallet_;
  std::unique_ptr<CryptoInvoiceHost> cryptoInvoice_=std::make_unique<CryptoInvoiceHost>();
  Flow walletFlows_;
  std::function<void(AuthResult)> walletAuthDone_,walletCreateDone_;
  std::function<void(WalletSignature)> walletSignDone_;
  uint64_t walletAuthEpoch_=0,pendingWalletAuthEpoch_=0,pendingSsoAuthEpoch_=0,pendingInstantAuthEpoch_=0;
  std::optional<urnet::WalletAuthArgs> pendingWalletAuth_;
  std::string pendingWalletNetworkName_,pendingWalletReferralCode_;
  bool pendingSsoAuth_=false;
  std::string pendingSsoType_,pendingSsoJwt_;
  std::optional<std::string> pendingInstantJwt_;
  Backoff signOutBackoff_,providerBackoff_;
  Obligation signOut_;
  std::atomic<bool> daemonProviderRunning_{false},daemonProviderNetworkKey_{false};
  std::atomic<int> daemonProviderMode_{0},daemonProviderClientCount_{0};
  std::optional<urnet::NetworkPeerList> daemonProviderPeers_;
  bool providerStateKnown_=false;
  bool AuthEpochCurrent(uint64_t epoch) const { return account_sign_in::Current(epoch, signInEpoch_.load(), accountSignIn_.load()); }
  void SetAuthStateHandler(std::function<void(bool,uint64_t)> cb) { onAuth_=std::move(cb); }
  void ApplySignupPreferences(urnet::NetworkCreateArgs&) {}
  void CancelRowConnect(const char*) {}
  void CancelPendingAddSignIn(const char*) {}
  void TeardownDeviceLocked() { device_.reset(); }
  void EmitDrawerEvent(DrawerEvent) {}
  void ForgetRpcSession() {}
  // Logout closes the tray menu's network rows (NetworkMenuPresentation.hpp)
  void CloseNetworkMenu() {}
  // ...and a registration retires the tray menu's session before its write
  // (sidecar DESIGN-UI.md D1, D2)
  void ResetTrayNetworkMenu(std::optional<uint64_t>) {}
  // ...and Settings' earnings email controller
  void CloseAccountPreferences() {}
  void DropDaemonProviderStatsLocked() {}
  // A published sign-in reopens the split screens over its stored rules
  // (FinishNetworkClientRegistration); the split screens are not under test.
  void ReopenStoredSplitTunnelLocked() {}
  int SignOutDaemonLocked() { return 0; }
  bool RunCommand(ConnectCommandQueue::Kind, Task work, Task apply={}) {
    workerTasks.push_back([work,apply] { work(); PostToMain([apply] { if (apply) apply(); }); }); return true;
  }
  void AuthNetworkClientWithLocale(const urnet::AuthNetworkClientArgs& args,urnet::AuthNetworkClientCallback cb) {
    registrationArgs.push_back(args); registrations.push_back(cb); registrationTokens.push_back(api_->jwt);
  }
  uint64_t CaptureAuthEpoch();
  void NoteApiError(const std::optional<std::string>&);
  static bool OnMainLoop() { return true; }
  bool NetworkServerChangeAllowed();
  void StartLogin(const std::string&,std::function<void(LoginRouting)>);
  void LoginWithPassword(const std::string&,const std::string&,std::function<void(AuthResult)>);
  void LoginWithCode(const std::string&,std::function<void(AuthResult)>);
  void LoginWithSeedphrase(const std::string&,std::function<void(AuthResult)>);
  void VerifyCode(const std::string&,const std::string&,std::function<void(AuthResult)>);
  void CreateNetwork(const std::string&,const std::string&,const std::string&,const std::string&,std::function<void(AuthResult)>);
  void CreateNetworkWithPendingSso(const std::string&,const std::string&,std::function<void(AuthResult)>);
  void FinishCreateNetworkWithWallet(const std::string&);
  void CreateInstantAccount(const std::string&,std::function<void(InstantAccount)>);
  void ConfirmInstantAccount(std::function<void(AuthResult)>);
  void HandleNetworkCreateResult(std::optional<urnet::NetworkCreateResult>,std::optional<std::string>,std::function<void(AuthResult)>,uint64_t);
  void AuthLoginWithSso(const std::string&,const std::string&);
  void AuthLoginWithWallet(const std::string&,const std::string&,const std::string&,const std::string&);
  // The Team that waits for the person's account, if any; none: their own sign-in goes on.
  std::unique_ptr<TeamLink> teamSignIn_=std::make_unique<TeamLink>();
  bool signedInToTeam_=false;
  std::function<void(urnet::TeamRepairViewController)> onTeamRepair_;
  AuthResult TeamRequired();
  void RegisterOwnSignIn(const std::string&,std::function<void(AuthResult)>,uint64_t);
  void RegisterNetworkClient(const std::string&,std::function<void(AuthResult)>,uint64_t);
  void KeepAccountSignIn(const std::string&,std::function<void(AuthResult)>,uint64_t);
  void FinishNetworkClientRegistration(const std::string&,const std::optional<std::string>&,std::function<void(AuthResult)>,uint64_t);
  void NoteAbandonedClient(const std::optional<std::string>&);
  void RemoveAbandonedClientLocked(const std::optional<std::string>&);
  void ServerSignOutLocked();
  bool HasRefusedSignIn() const;
  void RetryRefusedSignIn();
  bool HasPendingClientStep() const;
  void RetryClientStep(std::function<void(AuthResult)>);
  bool HasPendingSignUp() const;
  void RetryPendingSignUp(std::function<void(AuthResult)>);
  void SaveSignIn(const std::string&, uint64_t);
  std::function<void(const std::string&)> onSignInSaved_;
  void SendSignUp(urnet::NetworkCreateArgs, WaitingSignUp, std::function<void(AuthResult)>);
  static signup::Settings SignUpSettings();
  signup::Decision PendingSignUpDecision() const;
  void DropPendingSignUp();
  void DiscoverPendingSignUp(std::function<void(SignUpDiscovery)>);
  std::optional<PendingInstantSignUp> WaitingInstantSignUp();
  bool CanFinishSigningIn();
  void FinishSigningIn(std::function<void(AuthResult)>);
  bool IsLoggedIn() { return !signedOut_.load() && hasClientJwt_.load(); }
  void Logout();
  void LogoutNow();
  std::string StoredByJwt();
  std::string StoredClaimsJwt();
  // the network that signed in last (RecoveryPhraseNotice.hpp ShowsNewPhrase)
  void NoteSignIn(const std::string&);
  std::string LastSignInNetworkId();
  std::mutex lastSignInMutex_;
  std::string lastSignInNetworkId_;
  // @STORED_SIGN_IN_MEMBERS@
  SdkHost() { storedSignInLocalState_ = localState_; }
};
struct MainWindow {
  // Settings' Blocked locations sheet hears each verified auth epoch, so both
  // its doors open only in the session the window shows
  struct Settings {
    std::vector<uint64_t> blockedLocationsAuthEpochs;
    void SetBlockedLocationsAuthEpoch(uint64_t epoch) { blockedLocationsAuthEpochs.push_back(epoch); }
  };
  // The sidecar's host hears whose session it is, and of the end of one
  struct Sidecar {
    std::vector<std::optional<uint64_t>> signIns;
    void SetSignIn(std::optional<uint64_t> epoch) { signIns.push_back(epoch); }
  };
  // ...and the compute bar after it, so that no other person's amounts stay
  struct ComputeFeed {
    int follows=0;
    void Follow() { ++follows; }
  };
  SdkHost& host_;
  std::vector<bool> shown;
  Settings* settingsPage_ = nullptr;
  std::unique_ptr<Sidecar> sidecar_ = std::make_unique<Sidecar>();
  std::unique_ptr<ComputeFeed> computeFeed_ = std::make_unique<ComputeFeed>();
  void ApplyAuthState(bool in) { shown.push_back(in); }
  void TellSidecarSignIn(std::optional<uint64_t>);
  void InstallAuthHandler();
};

// @ACTUAL_METHODS@

int checks=0;
void Check(bool ok,const std::string& why) { ++checks; if (!ok) throw std::runtime_error(why); }
// Two creates' requests are the same, byte for byte, as the sdk compares them.
bool SameRequest(const urnet::NetworkCreateArgs& a, const urnet::NetworkCreateArgs& b) {
  const auto wallet = [](const std::optional<urnet::WalletAuthArgs>& w) {
    return w ? w->wallet_address.value_or("") + "|" + w->wallet_signature.value_or("") + "|" +
                   w->wallet_message.value_or("") + "|" + w->blockchain.value_or("")
             : std::string("-");
  };
  return a.user_name == b.user_name && a.user_auth == b.user_auth && a.password == b.password &&
         a.network_name == b.network_name && a.referral_code == b.referral_code &&
         a.auth_jwt_type == b.auth_jwt_type && a.auth_jwt == b.auth_jwt && a.terms == b.terms &&
         a.verify_use_numeric == b.verify_use_numeric && a.result_errors == b.result_errors &&
         a.product_updates == b.product_updates && wallet(a.wallet_auth) == wallet(b.wallet_auth);
}
void Fresh() { mainTasks.clear(); workerTasks.clear(); storageTasks.clear(); readerTasks.clear(); fakeMonotonicMicros = 0; }
void SignIn(SdkHost& host,const std::string& name) {
  bool done=false;
  host.RegisterNetworkClient(name,[&](AuthResult r) { Check(r.ok,"new account must sign in"); done=true; },host.CaptureAuthEpoch());
  Drain();
  Check(!host.registrations.empty(),"registration request exists");
  host.registrations.back()(urnet::AuthNetworkClientResult{std::nullopt,name+"-client"},std::nullopt);
  Drain(); Check(done,"sign-in completes");
}
void ExpectB(SdkHost& h,const std::string& why) {
  Check(h.api_->jwt=="B" && h.localState_->jwt=="B" && h.localState_->client=="B-client",why+": credentials");
  Check(h.hasClientJwt_ && !h.signedOut_,why+": flags");
}
template<class Result> void Respond(const urnet::Callback<Result>& callback,Result success,int outcome) {
  if(outcome==0) callback(success,std::nullopt);
  if(outcome==1) callback(std::nullopt,std::string("dial tcp: connection refused"));
  if(outcome==2) callback(std::nullopt,std::nullopt);
  if(outcome==3) { success.error=urnet::Error{"old API failure",std::nullopt}; callback(success,std::nullopt); }
}

int main() {
  try {
    for (const auto& prompt : {urnet::ClientLimitPromptUpgrade, urnet::ClientLimitPromptRemoveClient}) {
      Fresh(); SdkHost h; int answers=0, refusals=0, retries=0;
      const auto expected = prompt==urnet::ClientLimitPromptUpgrade ? client_limit::Prompt::Upgrade : client_limit::Prompt::RemoveClient;
      h.onClientLimitRefusal_=[&](client_limit::Prompt value) { Check(value==expected,"SDK refusal prompt reaches the window"); ++refusals; };
      h.RegisterNetworkClient("A",[&](AuthResult r) {
        Check(!r.ok && r.clientLimitPrompt==expected,"registration preserves the SDK refusal prompt"); ++answers;
      },h.CaptureAuthEpoch()); Drain();
      h.registrations.back()(urnet::AuthNetworkClientResult{urnet::Error{"limit",std::nullopt,prompt},std::nullopt,std::nullopt},std::nullopt); Drain();
      Check(answers==1 && refusals==1 && h.HasRefusedSignIn(),"refused sign-in is retained for retry");
      Check(h.refusedSignIn_->byJwt=="A","retry retains the refused credential");
      h.onRefusedSignInRetry_=[&](AuthResult r) { Check(r.ok,"freed client slot permits retry"); ++retries; };
      h.RetryRefusedSignIn(); Drain();
      Check(h.registrations.size()==2 && h.registrationTokens.back()=="A","retry reuses the refused account");
      h.registrations.back()(urnet::AuthNetworkClientResult{std::nullopt,"A-client","A-id"},std::nullopt); Drain();
      Check(retries==1 && answers==1 && !h.HasRefusedSignIn(),"successful retry clears refusal without answering original callback twice");
      h.Logout(); Drain();
      Check(h.api_->signedOutTokens==std::vector<std::string>{"A"},"server signs out before the leaving credential is cleared");
    }
    // A sign-in on the app's own pages links itself to the Team that waits for it, and then
    // signs in to the Team; without one it is the account's own.
    for (const std::string& team : {std::string(), std::string("Team")}) {
      Fresh(); SdkHost h; int answers=0; h.teamSignIn_->teamByJwt=team;
      h.LoginWithPassword("user","password",[&](AuthResult r) { Check(r.ok,"the sign-in answers"); ++answers; });
      h.api_->password.back()(urnet::AuthLoginWithPasswordResult{std::nullopt,urnet::OptionalNetwork{"A"},std::nullopt},std::nullopt); Drain();
      Check(h.teamSignIn_->asked==std::vector<std::string>{"A"},"the Team is asked with the account's token");
      Check(h.registrationTokens==std::vector<std::string>{team.empty()?"A":"Team"},"the device registers with the Team's token where there is one");
      Check(h.signedInToTeam_==!team.empty(),"and the app knows whose sign-in it is");
      h.registrations.back()(urnet::AuthNetworkClientResult{std::nullopt,"client","id"},std::nullopt); Drain();
      Check(answers==1,"once");
    }
    // One that ended meanwhile links and registers nothing.
    {
      Fresh(); SdkHost h; int superseded=0;
      h.LoginWithPassword("user","password",[&](AuthResult r) { if(!r.ok) ++superseded; });
      h.api_->password.back()(urnet::AuthLoginWithPasswordResult{std::nullopt,urnet::OptionalNetwork{"A"},std::nullopt},std::nullopt);
      h.signInEpoch_.fetch_add(1); Drain();
      Check(superseded==1 && h.teamSignIn_->asked.empty() && h.registrations.empty(),"a sign-in that ended links no Team");
    }
    // The account's cap of active sessions refuses a sign-in as the route's
    // result (sdk api_session_limit.go): every sign-in route hands its screen the
    // cap's flag with the sdk's words, registers no device client, keeps nothing
    // to retry and signs nothing in; a refusal with any other code is the
    // server's words as before (the retention cap's code included).
    {
      const urnet::Error limit{"Too many active sessions.",std::string("session_limit_reached"),std::nullopt};
      const urnet::Error retained{"Too many retained sessions.",std::string("session_retention_limit_reached"),std::nullopt};
      for (const urnet::Error& refusal : {limit, retained}) for (int kind=0;kind<9;++kind) {
        Fresh(); SdkHost h; int answers=0, unreachable=0; bool flagged=false, words=false;
        h.hasClientJwt_=false; h.signedOut_=true;
        h.onApiUnreachable_=[&](const std::string&) { ++unreachable; };
        auto done=[&](AuthResult r) { ++answers; flagged=r.sessionLimit; words=!r.ok && r.error==refusal.message && r.clientLimitPrompt==client_limit::Prompt::None; };
        if(kind==0) { h.LoginWithPassword("user","password",done); h.api_->password.back()(urnet::AuthLoginWithPasswordResult{refusal,std::nullopt,std::nullopt},std::nullopt); }
        if(kind==1) { h.LoginWithCode("code",done); h.api_->code.back()(urnet::AuthCodeLoginResult{refusal,""},std::nullopt); }
        if(kind==2) { h.LoginWithSeedphrase("a phrase",done); h.api_->login.back()(urnet::AuthLoginResult{refusal,std::nullopt,std::nullopt,std::nullopt},std::nullopt); }
        if(kind==3) { h.VerifyCode("user","code",done); h.api_->verify.back()(urnet::AuthVerifyResult{refusal,std::nullopt},std::nullopt); }
        if(kind==4) { h.CreateNetwork("name","user","password","",done); h.api_->create.back()(urnet::NetworkCreateResult{refusal,std::nullopt,std::nullopt,std::nullopt},std::nullopt); }
        if(kind==5) {
          h.StartLogin("user",[&](LoginRouting r) { ++answers; flagged=r.sessionLimit; words=r.route==LoginRoute::Error && r.error==refusal.message; });
          h.api_->login.back()(urnet::AuthLoginResult{refusal,std::nullopt,std::nullopt,std::nullopt},std::nullopt);
        }
        if(kind==6 || kind==7) {
          h.walletAuthEpoch_=h.CaptureAuthEpoch(); h.walletFlows_.Begin(); h.walletAuthDone_=done;
          if(kind==6) h.AuthLoginWithSso("google","token"); else h.AuthLoginWithWallet("A","signature","message","solana");
          h.api_->login.back()(urnet::AuthLoginResult{refusal,std::nullopt,std::nullopt,std::nullopt},std::nullopt);
        }
        if(kind==8) {
          h.CreateInstantAccount("",[&](InstantAccount a) { ++answers; flagged=a.sessionLimit; words=!a.ok && a.error==refusal.message; });
          h.api_->create.back()(urnet::NetworkCreateResult{refusal,std::nullopt,std::nullopt,std::nullopt},std::nullopt);
        }
        Drain();
        const std::string route="sign-in route "+std::to_string(kind)+" ("+*refusal.code+")";
        Check(answers==1 && words,route+": the screen gets the refusal once, with the sdk's words");
        Check(flagged==(refusal.code==limit.code),route+": only the session cap's code is the cap's refusal");
        Check(h.registrations.empty() && unreachable==0,route+": nothing registers, nothing reads as unreachable");
        Check(!h.HasRefusedSignIn() && h.signedOut_ && !h.hasClientJwt_,route+": nothing is kept to retry, nothing signs in");
      }
      // ...and the device client the sign-in then registers: no device list, no retry
      for (const urnet::Error& refusal : {limit, retained}) {
        Fresh(); SdkHost h; int answers=0, clientLimitRefusals=0; bool flagged=false, words=false;
        h.hasClientJwt_=false; h.signedOut_=true;
        h.onClientLimitRefusal_=[&](client_limit::Prompt) { ++clientLimitRefusals; };
        h.RegisterNetworkClient("A",[&](AuthResult r) { ++answers; flagged=r.sessionLimit; words=!r.ok && r.error==refusal.message && r.clientLimitPrompt==client_limit::Prompt::None; },h.CaptureAuthEpoch()); Drain();
        h.registrations.back()(urnet::AuthNetworkClientResult{refusal,std::nullopt,std::nullopt},std::nullopt); Drain();
        const std::string route="device client ("+*refusal.code+")";
        Check(answers==1 && words,route+": the screen gets the refusal once, with the sdk's words");
        Check(flagged==(refusal.code==limit.code),route+": only the session cap's code is the cap's refusal");
        Check(clientLimitRefusals==0 && !h.HasRefusedSignIn(),route+": no device list is offered and nothing is kept to retry");
        Check(h.signedOut_ && !h.hasClientJwt_ && h.localState_->client.empty(),route+": the refused sign-in does not sign in");
      }
    }
    // The person's Team takes its provider's sign-in alone: each own way says so, registers no
    // device client and keeps nothing to retry, and an Owner is shown the way back in, once.
    for (const bool owner : {false, true}) for (int kind=0;kind<4;++kind) {
      const urnet::Error refusal{"Sign in through your Team.",std::string(team_sign_in::kRequired),std::nullopt};
      Fresh(); SdkHost h; int answers=0, repairs=0, unreachable=0; bool said=false;
      h.hasClientJwt_=false; h.signedOut_=true; h.api_->ownsTeam=owner;
      h.onTeamRepair_=[&](urnet::TeamRepairViewController) { ++repairs; };
      h.onApiUnreachable_=[&](const std::string&) { ++unreachable; };
      const auto words=[](const auto& r) { return r.refusalText==team_sign_in::RequiredText() && r.apiErrorKind.empty() && !r.sessionLimit; };
      auto done=[&](AuthResult r) { ++answers; said=!r.ok && r.teamRequired && words(r); };
      if(kind==0) { h.LoginWithPassword("user","password",done); h.api_->password.back()(urnet::AuthLoginWithPasswordResult{refusal,std::nullopt,std::nullopt},std::nullopt); }
      if(kind==1) { h.LoginWithSeedphrase("a phrase",done); h.api_->login.back()(urnet::AuthLoginResult{refusal,std::nullopt,std::nullopt,std::nullopt},std::nullopt); }
      if(kind==2) { h.VerifyCode("user","code",done); h.api_->verify.back()(urnet::AuthVerifyResult{refusal,std::nullopt},std::nullopt); }
      if(kind==3) {
        h.StartLogin("user",[&](LoginRouting r) { ++answers; said=r.route==LoginRoute::Error && words(r); });
        h.api_->login.back()(urnet::AuthLoginResult{refusal,std::nullopt,std::nullopt,std::nullopt},std::nullopt);
      }
      Drain();
      const std::string route="own sign-in "+std::to_string(kind);
      Check(answers==1 && said,route+": the screen says once that the Team's sign-in is needed");
      Check(repairs==(owner ? 1 : 0),route+": an Owner alone gets the way back in");
      Check(h.registrations.empty() && !h.HasRefusedSignIn() && h.signedOut_ && unreachable==0,route+": nothing registers or is kept");
    }
    {
      Fresh(); SdkHost h; bool cancelled=false;
      h.RegisterNetworkClient("A",[&](AuthResult r) { cancelled=!r.ok; },h.CaptureAuthEpoch()); Drain();
      h.Logout();
      h.registrations.back()(urnet::AuthNetworkClientResult{std::nullopt,"A-client","abandoned-A"},std::nullopt);
      Main(); // retired callback records the client before the logout worker runs
      Check(cancelled && h.abandonedClientIds_==std::vector<std::string>{"abandoned-A"},"retired registration remembers its created client");
      Drain();
      Check(h.api_->removedClients==std::vector<std::string>{"abandoned-A"} && h.abandonedClientIds_.empty(),"logout removes and drains abandoned clients");
      Check(h.api_->removedClientTokens==std::vector<std::string>{"A"} && h.api_->signedOutTokens==std::vector<std::string>{"A"},"client removal and server sign-out use the leaving account credential");
      Check(h.api_->jwt.empty() && h.localState_->jwt.empty(),"local credential clearing follows server cleanup");
    }
    {
      Fresh(); SdkHost h;
      h.hasClientJwt_=false; h.signedOut_=true; h.localState_->failClient=true;
      h.RegisterNetworkClient("A",[](AuthResult){},h.CaptureAuthEpoch()); Drain();
      h.registrations.back()(urnet::AuthNetworkClientResult{std::nullopt,"A-client","unsaved-A"},std::nullopt); Drain();
      Check(h.api_->removedClients==std::vector<std::string>{"unsaved-A"},"failed client persistence removes its unpublished server client");
    }
    {
      Fresh(); SdkHost h; int unreachable=0; bool failed=false;
      h.onApiUnreachable_=[&](const std::string&) { ++unreachable; };
      h.LoginWithCode("current",[&](AuthResult r) { failed=!r.ok; });
      h.api_->code.back()(std::nullopt,std::string("dial tcp: connection refused"));
      Check(failed && unreachable==1,"current transport failure reports the connection-region prompt");
      h.NoteApiError(std::nullopt);
      h.NoteApiError(std::string("401 Unauthorized: sign-in refused"));
      Check(unreachable==1,"successful calls and API refusals do not report an unreachable service");
    }
    for (int kind=0;kind<6;++kind) for (int outcome=0;outcome<4;++outcome) {
      Fresh(); SdkHost h; bool cancelled=false; int unreachable=0;
      h.onApiUnreachable_=[&](const std::string&) { ++unreachable; };
      auto done=[&](AuthResult r) { cancelled=!r.ok && r.error=="superseded by signing out"; };
      if(kind==0) h.LoginWithPassword("user","password",done);
      if(kind==1) h.LoginWithCode("code",done);
      if(kind==2) h.LoginWithSeedphrase("a phrase",done);
      if(kind==3) h.VerifyCode("user","code",done);
      if(kind==4) h.StartLogin("user",[&](LoginRouting r) { cancelled=r.route==LoginRoute::Error && r.error=="superseded by signing out"; });
      if(kind==5) h.CreateNetwork("name","user","password","",done);
      h.Logout(); Drain(); SignIn(h,"B");
      if(kind==0) Respond(h.api_->password.front(),urnet::AuthLoginWithPasswordResult{std::nullopt,urnet::OptionalNetwork{std::string("A")},std::nullopt},outcome);
      if(kind==1) Respond(h.api_->code.front(),urnet::AuthCodeLoginResult{std::nullopt,"A"},outcome);
      if(kind==2 || kind==4) Respond(h.api_->login.front(),urnet::AuthLoginResult{std::nullopt,urnet::Network{"A"},std::nullopt,std::nullopt},outcome);
      if(kind==3) Respond(h.api_->verify.front(),urnet::AuthVerifyResult{std::nullopt,urnet::Network{"A"}},outcome);
      if(kind==5) Respond(h.api_->create.front(),urnet::NetworkCreateResult{std::nullopt,urnet::OptionalNetwork{std::string("A")},std::nullopt,std::nullopt},outcome);
      Drain(); ExpectB(h,"late auth API response"); Check(cancelled,"retired auth attempt answers cancellation");
      Check(unreachable==0,"retired auth failure cannot prompt a later account to change connection region");
    }
    {
      Fresh(); SdkHost h; bool cancelled=false;
      h.LoginWithCode("A",[&](AuthResult r) { cancelled=!r.ok; });
      h.api_->code.front()(urnet::AuthCodeLoginResult{std::nullopt,"A"},std::nullopt);
      h.Logout(); Drain(); SignIn(h,"B"); Drain();
      ExpectB(h,"logout between API guard and queued registration"); Check(cancelled,"queued old registration cancels");
    }
    for(int outcome=0;outcome<4;++outcome) {
      Fresh(); SdkHost h; bool cancelled=false;
      h.RegisterNetworkClient("A",[&](AuthResult r) { cancelled=!r.ok; },h.CaptureAuthEpoch()); Drain();
      auto old=h.registrations.front(); h.Logout(); Drain(); SignIn(h,"B");
      Respond(old,urnet::AuthNetworkClientResult{std::nullopt,"A-client"},outcome); Drain();
      ExpectB(h,"late network-client response"); Check(cancelled,"old client callback cancels");
    }
    for(int stage=0;stage<2;++stage) {
      Fresh(); SdkHost h; bool cancelled=false;
      if(stage==0) h.localState_->onJwt=[&] { h.Logout(); };
      else h.localState_->onClient=[&] { h.Logout(); };
      h.RegisterNetworkClient("A",[&](AuthResult r) { cancelled=!r.ok; },h.CaptureAuthEpoch()); Drain();
      if(stage==1) { h.registrations.front()(urnet::AuthNetworkClientResult{std::nullopt,"A-client"},std::nullopt); Drain(); }
      Check(cancelled && h.signedOut_ && !h.hasClientJwt_,"logout during persistence never republishes login");
      Check(h.localState_->jwt.empty() && h.localState_->client.empty(),"tail clears the retired synchronous write");
      SignIn(h,"B"); ExpectB(h,"later account survives persistence race");
    }
    {
      Fresh(); SdkHost h; bool bDone=false;
      h.Logout();
      h.RegisterNetworkClient("B",[&](AuthResult r) { bDone=r.ok; },h.CaptureAuthEpoch());
      Main();
      Check(h.registrations.empty(),"new registration waits behind local logout");
      Drain();
      Check(!h.registrations.empty(),"deferred new account is admitted after tail");
      h.registrations.back()(urnet::AuthNetworkClientResult{std::nullopt,"B-client"},std::nullopt); Drain(); AsyncStorage();
      Check(bDone,"deferred account completes"); ExpectB(h,"tail never erases a later account");
    }
    {
      Fresh(); SdkHost h; h.Logout(); size_t queued=workerTasks.size(); h.Logout();
      Check(h.cryptoInvoice_->signOuts==1,"sign-out immediately clears the invoice once, before the worker tail");
      Check(!h.NetworkServerChangeAllowed(),"space switch cannot replace the old logout's local state");
      Check(workerTasks.size()==queued,"duplicate logout joins one tail");
      bool cancelled=false; h.LoginWithCode("A",[&](AuthResult r) { cancelled=!r.ok; }); h.Logout();
      Check(workerTasks.size()==queued,"retiring a new attempt still joins the running tail");
      Check(h.cryptoInvoice_->signOuts==1,"joining a running logout never clears another invoice");
      h.api_->code.front()(urnet::AuthCodeLoginResult{std::nullopt,"A"},std::nullopt); Drain();
      Check(cancelled && h.signedOut_,"logout while signed out retires a new pending auth attempt");
      Check(h.NetworkServerChangeAllowed(),"space switch can retry after tail settles");
    }
    {
      Fresh(); SdkHost h; MainWindow ui{h,{}};
      MainWindow::Settings settings;
      ui.settingsPage_ = &settings;
      ui.InstallAuthHandler();
      h.RegisterNetworkClient("A",[](AuthResult){},h.CaptureAuthEpoch()); Drain();
      h.registrations.front()(urnet::AuthNetworkClientResult{std::nullopt,"A-client"},std::nullopt); Main();
      Step(workerTasks); Step(mainTasks); // success event is now queued for GTK
      h.Logout(); Drain();
      Check(std::find(ui.shown.begin(),ui.shown.end(),true)==ui.shown.end(),"queued old auth event cannot switch GTK back to logged in");
      Check(settings.blockedLocationsAuthEpochs == std::vector<uint64_t>{h.signInEpoch_.load()},
            "only the verified replacement epoch reaches the blocked locations sheet");
      Check(ui.sidecar_->signIns == std::vector<std::optional<uint64_t>>{std::nullopt},
            "the sidecar's host hears of the sign-out, and never of the retired sign-in");
      Check(ui.computeFeed_->follows==1,"the compute bar follows each of them");
    }
    for(int newer=0;newer<2;++newer) {
      Fresh(); SdkHost h; bool signedIn=false;
      if(newer) h.Logout();
      h.CreateInstantAccount("",[](InstantAccount){});
      h.api_->create.front()(urnet::NetworkCreateResult{std::nullopt,urnet::OptionalNetwork{std::string("instant")},std::nullopt,std::string("phrase")},std::nullopt);
      if(!newer) h.Logout();
      Drain(); h.ConfirmInstantAccount([&](AuthResult r) { signedIn=r.ok; }); Drain();
      if(newer) {
        Check(!h.registrations.empty(),"new held instant account survives old tail");
        h.registrations.back()(urnet::AuthNetworkClientResult{std::nullopt,"instant-client"},std::nullopt); Drain();
        Check(signedIn,"new held instant account confirms");
      } else Check(!signedIn && h.registrations.empty(),"retired instant token cannot register");
    }
    for(int kind=0;kind<2;++kind) {
      Fresh(); SdkHost h;
      h.walletAuthEpoch_=h.CaptureAuthEpoch(); h.walletFlows_.Begin(); h.walletAuthDone_=[](AuthResult){};
      if(kind==0) h.AuthLoginWithSso("provider","A"); else h.AuthLoginWithWallet("A","signature","message","solana");
      h.Logout(); Drain();
      bool bCalled=false; h.walletAuthEpoch_=h.CaptureAuthEpoch(); h.walletFlows_.Begin(); h.walletAuthDone_=[&](AuthResult){bCalled=true;};
      h.api_->login.front()(urnet::AuthLoginResult{std::nullopt,urnet::Network{"A"},std::nullopt,std::nullopt},std::nullopt); Drain();
      Check(!bCalled && static_cast<bool>(h.walletAuthDone_),"old wallet/SSO API callback cannot steal new callback slot");
    }
    // A new SSO identity can start with the server's suggested network name.
    const std::pair<const char*, std::optional<std::string>> newSsoAccounts[] = {
        {"x", "example_handle"},
        {"google", std::nullopt},
    };
    for (const auto& [provider, suggestedName] : newSsoAccounts) {
      Fresh();
      SdkHost h;
      h.hasClientJwt_ = false;
      h.signedOut_ = true;
      h.walletAuthEpoch_ = h.CaptureAuthEpoch();
      h.walletFlows_.Begin();
      std::optional<AuthResult> answer;
      h.walletAuthDone_ = [&](AuthResult result) { answer = std::move(result); };

      h.AuthLoginWithSso(provider, "sso-token");
      urnet::AuthLoginResult reply;
      reply.network_name = suggestedName;
      h.api_->login.back()(reply, std::nullopt);
      Drain();

      Check(answer && !answer->ok && answer->sso && answer->sso_needs_network,
            "a new SSO identity is routed to network creation");
      Check(answer->networkName == suggestedName.value_or(""),
            "SSO network creation receives the server's suggested name or an empty field");
      Check(h.pendingSsoAuth_ && h.pendingSsoType_ == provider && h.pendingSsoJwt_ == "sso-token" &&
                h.registrations.empty(),
            "SSO keeps the identity pending until the new network is created");
    }
    // A refused SSO sign-in hands its screen the server's words (sdk
    // SignInRefusalText; owner 2026-12-06, Question 90), and none for a bare
    // code, so the screen shows its own line; the raw message stays for the
    // log, and nothing signs in or is kept.
    {
      const std::string noEmail =
          "Your X account has no confirmed email address. Add one in X's settings and try again, or "
          "sign in another way.";
      const std::pair<std::string, std::string> refusals[] = {
          {noEmail, noEmail},
          {"401 " + noEmail, noEmail},
          {"invalid_request", ""},
      };
      for (const auto& refusal : refusals) {
        Fresh();
        SdkHost h;
        h.hasClientJwt_ = false;
        h.signedOut_ = true;
        h.walletAuthEpoch_ = h.CaptureAuthEpoch();
        h.walletFlows_.Begin();
        std::optional<AuthResult> answer;
        h.walletAuthDone_ = [&](AuthResult result) { answer = std::move(result); };

        h.AuthLoginWithSso("x", "sso-token");
        h.api_->login.back()(urnet::AuthLoginResult{urnet::Error{refusal.first, std::nullopt, std::nullopt},
                                                    std::nullopt, std::nullopt, std::nullopt},
                             std::nullopt);
        Drain();

        const std::string why = "refused SSO sign-in \"" + refusal.first + "\"";
        Check(answer && !answer->ok && answer->sso && !answer->sessionLimit,
              why + ": the screen gets the refusal as an SSO one");
        Check(answer->error == refusal.first, why + ": the raw message stays for the log");
        Check(answer->refusalText == refusal.second,
              why + ": the server's words, or none for a code (the screen's own line)");
        Check(h.registrations.empty() && !h.pendingSsoAuth_ && h.signedOut_,
              why + ": nothing signs in and nothing is kept");
      }
    }
    // A failed sign-in hands the screen the sdk's words (SignInErrorText,
    // owner 2026-12-08), through the production password, code and verify
    // bodies: none for a call that failed or a bare code, so the screen shows
    // its own line, and the server's words for a refusal; the raw error stays
    // for the log. They handed the screen the call's error as Go wrote it.
    {
      const std::string offline =
          "Post \"https://api.example/auth/login-with-password\": dial tcp: lookup api.example: no such host";
      const std::string wrongPassword = "Invalid user or password.";
      struct Case { std::string what; std::optional<std::string> callError; std::optional<std::string> refusal; std::string words; };
      const Case cases[] = {
          {"a password sign-in offline", offline, std::nullopt, ""},
          {"a password sign-in refused by HTTP status", std::string("400 Bad Request: invalid_request"), std::nullopt, ""},
          {"a wrong password", std::nullopt, wrongPassword, wrongPassword},
          {"a password sign-in refused with a bare code", std::nullopt, std::string("invalid_request"), ""},
      };
      for (const auto& c : cases) {
        Fresh(); SdkHost h; std::optional<AuthResult> answer;
        h.LoginWithPassword("person@example.com", "synthetic-password", [&](AuthResult r) { answer = std::move(r); });
        if (c.callError) {
          h.api_->password.back()(std::nullopt, c.callError);
        } else {
          h.api_->password.back()(urnet::AuthLoginWithPasswordResult{urnet::Error{*c.refusal, std::nullopt, std::nullopt}, std::nullopt, std::nullopt}, std::nullopt);
        }
        Drain();
        Check(answer && !answer->ok && answer->apiFailed, c.what + ": an api failure");
        Check(answer && answer->error == c.callError.value_or(c.refusal.value_or("")), c.what + ": the raw error stays for the log");
        Check(answer && answer->refusalText == c.words, c.what + ": the screen's words are the sdk's");
      }
      {
        Fresh(); SdkHost h; std::optional<AuthResult> answer;
        h.LoginWithCode("synthetic-code", [&](AuthResult r) { answer = std::move(r); });
        h.api_->code.back()(std::nullopt, offline);
        Drain();
        Check(answer && answer->apiFailed && answer->refusalText.empty(), "a code sign-in offline shows the screen's own line");
      }
      {
        Fresh(); SdkHost h; std::optional<AuthResult> answer;
        h.VerifyCode("person@example.com", "123456", [&](AuthResult r) { answer = std::move(r); });
        h.api_->verify.back()(urnet::AuthVerifyResult{urnet::Error{"Invalid code.", std::nullopt, std::nullopt}, std::nullopt}, std::nullopt);
        Drain();
        Check(answer && answer->verifyRefusalKind == urnet::VerifyRefusalKindCode,
              "a refused verify code is the code's kind, which the page words itself");
      }
      // a code that was not checked: the kind of the very error the callback
      // was handed (monitor alert 202), not one generic failure
      for (const char* kind : {urnet::VerifyRefusalKindTooManyTries, urnet::VerifyRefusalKindUnreachable,
                               urnet::VerifyRefusalKindBusy}) {
        Fresh(); SdkHost h; std::optional<AuthResult> answer;
        h.VerifyCode("person@example.com", "123456", [&](AuthResult r) { answer = std::move(r); });
        h.api_->verify.back()(std::nullopt, "V:" + std::string(kind));
        Drain();
        Check(answer && answer->verifyRefusalKind == kind,
              "a verify call's error is read by the sdk for its kind: " + std::string(kind));
      }
    }
    for(int stage=0;stage<2;++stage) {
      Fresh(); SdkHost h; bool failed=false;
      h.hasClientJwt_=false; h.signedOut_=true;
      if(stage==0) h.localState_->failJwt=true; else h.localState_->failClient=true;
      h.RegisterNetworkClient("A",[&](AuthResult r){failed=!r.ok && r.error=="could not save session";},h.CaptureAuthEpoch()); Drain();
      if(stage==1) { h.registrations.front()(urnet::AuthNetworkClientResult{std::nullopt,"A-client"},std::nullopt); Drain(); }
      Check(failed && h.signedOut_ && !h.hasClientJwt_,"persistence exception cannot publish a sign-in");
    }
    // The stored sign-in the main loop reads (SdkHost.hpp StoredSignIn): a
    // sign-in's is published before the window is told of it; a sign-out
    // answers none at once, a read asked before its wipe never shows the
    // account that left, and the wipe's read answers it; the next sign-in's
    // shows.
    {
      Fresh(); SdkHost h; std::string told="(not told)";
      h.onAuth_=[&](bool in,uint64_t) { if(in) told=h.StoredByJwt(); };
      SignIn(h,"B");
      Check(told=="B","the window is told of a sign-in once its stored sign-in is published");
      h.Logout();
      Check(h.StoredByJwt().empty(),"a sign-out answers no stored sign-in at once");
      h.ReadStoredSignInOffMain(); Step(readerTasks); // a listener's read before the wipe
      Check(h.localState_->jwt=="B" && h.StoredByJwt().empty(),"a read before the sign-out's wipe never shows the account that left");
      Drain();
      Check(h.localState_->jwt.empty() && h.StoredByJwt().empty(),"the wipe's read answers the sign-out");
      told="(not told)"; SignIn(h,"C");
      Check(told=="C" && h.StoredByJwt()=="C","the next sign-in's stored sign-in shows");
    }
    // A sign-in call that failed carries the sdk's kind of its error and the
    // server's wait (SignInCallErrored), read in the sdk's callback; a text
    // the app made is failed. The client step reads its kind in its callback,
    // before the post to the main loop, never from a text replayed later.
    {
      Fresh(); SdkHost h; std::optional<AuthResult> answer;
      h.LoginWithCode("synthetic-code", [&](AuthResult r) { answer = std::move(r); });
      h.api_->code.back()(std::nullopt, std::string("E:outcome_unknown"));
      Drain();
      Check(answer && !answer->ok && answer->apiErrorKind == api_error::kOutcomeUnknown,
            "a code sign-in whose outcome is unknown says so");
      Check(answer->refusalText.empty(), "...and shows no call text");
    }
    {
      Fresh(); SdkHost h; std::optional<AuthResult> answer;
      h.LoginWithPassword("person@example.com", "synthetic-password", [&](AuthResult r) { answer = std::move(r); });
      h.api_->password.back()(std::nullopt, std::string("E:retry_shortly:1000"));
      Drain();
      Check(answer && answer->apiErrorKind == api_error::kRetryShortly && answer->retryAfterMillis == 1000,
            "a busy server's sign-in carries its kind and wait");
      Fresh(); SdkHost g; std::optional<AuthResult> other;
      g.LoginWithPassword("person@example.com", "synthetic-password", [&](AuthResult r) { other = std::move(r); });
      g.api_->password.back()(std::nullopt, std::nullopt);
      Drain();
      Check(other && other->apiErrorKind == api_error::kFailed, "an answer with no result is failed");
    }
    {
      Fresh(); SdkHost h; std::optional<LoginRouting> routing;
      h.StartLogin("person@example.com", [&](LoginRouting r) { routing = std::move(r); });
      h.api_->login.back()(std::nullopt, std::string("E:in_progress"));
      Drain();
      Check(routing && routing->route == LoginRoute::Error && routing->apiErrorKind == api_error::kInProgress,
            "discovery carries the kind");
    }
    // Support inbox 10236: the api refused a password sign-in with its attempt
    // limit (a 429) and the screens showed their generic line. A call that
    // failed carries the sdk's sign-in kind of its error, read in its
    // callback, on the password step, the email step and a code sign-in, and
    // its line says too many tries; a text the app made carries none.
    {
      Fresh(); SdkHost h; std::optional<AuthResult> answer;
      h.LoginWithPassword("person@example.com", "synthetic-password", [&](AuthResult r) { answer = std::move(r); });
      h.api_->password.back()(std::nullopt, std::string("K:too_many_tries"));
      Drain();
      Check(answer && !answer->ok && answer->signInFailureKind == sign_in_failure::kTooManyTries,
            "a password sign-in the attempt limit refused carries too many tries");
      Check(answer->refusalText.empty() &&
                std::string(SignInFailureKindLine(answer->signInFailureKind).key) == "account_too_many_tries",
            "...and is worded too many tries, never the call's text");
      Fresh(); SdkHost g; std::optional<LoginRouting> routing;
      g.StartLogin("person@example.com", [&](LoginRouting r) { routing = std::move(r); });
      g.api_->login.back()(std::nullopt, std::string("K:unreachable"));
      Drain();
      Check(routing && routing->route == LoginRoute::Error && routing->signInFailureKind == sign_in_failure::kUnreachable,
            "discovery carries the sign-in kind");
      Fresh(); SdkHost c; std::optional<AuthResult> code;
      c.LoginWithCode("synthetic-code", [&](AuthResult r) { code = std::move(r); });
      c.api_->code.back()(std::nullopt, std::nullopt);
      Drain();
      Check(code && !code->ok && code->signInFailureKind.empty() &&
                SignInFailureKindLine(code->signInFailureKind).key[0] == '\0',
            "an answer with no result keeps the screen's line");
    }
    {
      Fresh(); SdkHost h; std::optional<AuthResult> answer;
      h.RegisterNetworkClient("A", [&](AuthResult r) { answer = std::move(r); }, h.CaptureAuthEpoch()); Drain();
      h.registrations.back()(std::nullopt, std::string("E:outcome_unknown"));
      Check(!answer, "the client step's answer waits for the main loop");
      Drain();
      Check(answer && answer->apiErrorKind == api_error::kOutcomeUnknown,
            "the client step carries the kind its callback read");
    }
    // An instant account whose client step fails after its phrase was shown
    // exists: the sign-in is kept, and only this device's client is
    // registered again, with the same token (linux audit LIN-2). It used to
    // be dropped before the client step's outcome, so the page's only way on
    // was Create, a second account with a second phrase.
    {
      Fresh(); SdkHost h; h.hasClientJwt_=false; h.signedOut_=true;
      std::optional<InstantAccount> made;
      h.CreateInstantAccount("", [&](InstantAccount a) { made = std::move(a); });
      h.api_->create.back()(urnet::NetworkCreateResult{std::nullopt,urnet::OptionalNetwork{std::string("A")},std::nullopt,std::string("phrase")},std::nullopt);
      Drain();
      Check(made && made->ok, "the instant account is made");
      std::optional<AuthResult> confirmed;
      h.ConfirmInstantAccount([&](AuthResult r) { confirmed = std::move(r); }); Drain();
      h.registrations.back()(std::nullopt, std::string("E:outcome_unknown")); Drain();
      Check(confirmed && !confirmed->ok && confirmed->apiErrorKind == api_error::kOutcomeUnknown,
            "the client step's unknown outcome reaches the page with its kind");
      Check(confirmed->clientStepPending && h.HasPendingClientStep(),
            "the account's sign-in is kept for its client step");
      std::optional<AuthResult> retried;
      h.RetryClientStep([&](AuthResult r) { retried = std::move(r); }); Drain();
      Check(h.api_->create.size() == 1 && h.registrations.size() == 2 && h.registrationTokens.back() == "A",
            "the retry registers this device with the same account and creates nothing");
      h.registrations.back()(urnet::AuthNetworkClientResult{std::nullopt,"A-client"},std::nullopt); Drain();
      Check(retried && retried->ok && !h.HasPendingClientStep() && !h.signedOut_,
            "the retry signs in, and nothing is left pending");
    }
    // After an SSO or wallet sign-up's create, or an email verify, answered
    // with the account's token, a failed client step is retried alone: no
    // second create (a new sign-up, refused for the person's own account),
    // no second verify (a spent code), and the wallet's sign-in needs no
    // pending wallet auth any more (linux audit LIN-3).
    for (int kind = 0; kind < 3; ++kind) {
      Fresh(); SdkHost h; h.hasClientJwt_=false; h.signedOut_=true;
      std::optional<AuthResult> answer;
      auto done = [&](AuthResult r) { answer = std::move(r); };
      if (kind == 0) {
        h.pendingSsoAuth_ = true; h.pendingSsoType_ = "google"; h.pendingSsoJwt_ = "sso-token";
        h.pendingSsoAuthEpoch_ = h.CaptureAuthEpoch();
        h.CreateNetworkWithPendingSso("example_network", "", done);
      } else if (kind == 1) {
        h.pendingWalletAuthEpoch_ = h.CaptureAuthEpoch();
        h.pendingWalletAuth_ = urnet::WalletAuthArgs{std::string("A"), std::nullopt, std::string("challenge"), std::string("solana")};
        h.walletCreateDone_ = done;
        h.pendingWalletNetworkName_ = "example_network";
        h.FinishCreateNetworkWithWallet("sig1");
      } else {
        h.VerifyCode("person@example.com", "123456", done);
      }
      const std::string what = kind == 0 ? "sso sign-up" : kind == 1 ? "wallet sign-up" : "verify";
      if (kind < 2) {
        h.api_->create.back()(urnet::NetworkCreateResult{std::nullopt,urnet::OptionalNetwork{std::string("A")},std::nullopt,std::nullopt},std::nullopt);
      } else {
        h.api_->verify.back()(urnet::AuthVerifyResult{std::nullopt,urnet::Network{"A"},true},std::nullopt);
      }
      Drain();
      h.registrations.back()(std::nullopt, std::string("E:retry_shortly:1000")); Drain();
      Check(answer && !answer->ok && answer->clientStepPending && answer->apiErrorKind == api_error::kRetryShortly,
            what + ": the client step's failure is the client step's, with its kind");
      Check(answer && answer->passwordRetired == (kind == 2),
            what + ": the page hears that the code ended the password, before the client step's own tries");
      Check(h.HasPendingClientStep(), what + ": the sign-in is kept for its client step");
      answer.reset();
      h.RetryClientStep(done); Drain();
      Check(h.api_->create.size() == (kind < 2 ? 1u : 0u) && h.api_->verify.size() == (kind < 2 ? 0u : 1u),
            what + ": nothing is created or verified again");
      Check(h.registrations.size() == 2 && h.registrationTokens.back() == "A",
            what + ": the client step runs again with the account's token");
      h.registrations.back()(urnet::AuthNetworkClientResult{std::nullopt,"A-client"},std::nullopt); Drain();
      Check(answer && answer->ok && !h.HasPendingClientStep(), what + ": the retry signs in");
      if (kind == 0) Check(!h.pendingSsoAuth_, what + ": the spent token is not kept");
    }
    // A new instant account's sign-in is saved as it is created, before its
    // phrase is confirmed (owner decision 10): its token is on the Api and in
    // the LocalState, and nothing is registered or signed in until the
    // confirmation. It used to be held in memory only, so a quit or a crash
    // on the phrase sheet lost the account.
    {
      Fresh(); SdkHost h; h.hasClientJwt_=false; h.signedOut_=true;
      h.CreateInstantAccount("", [](InstantAccount) {});
      h.api_->create.back()(urnet::NetworkCreateResult{std::nullopt,urnet::OptionalNetwork{std::string("A")},std::nullopt,std::string("phrase")},std::nullopt);
      Drain();
      Check(h.localState_->jwt == "A" && h.api_->jwt == "A",
            "the new account's sign-in is saved before its phrase is confirmed");
      Check(h.registrations.empty() && h.signedOut_ && h.localState_->client.empty(),
            "nothing registers or signs in before the confirmation");
      std::string marked;
      Fresh(); SdkHost m; m.hasClientJwt_=false; m.signedOut_=true;
      m.onSignInSaved_ = [&](const std::string& networkId) { marked = networkId; };
      m.CreateInstantAccount("", [](InstantAccount) {});
      m.api_->create.back()(urnet::NetworkCreateResult{std::nullopt,urnet::OptionalNetwork{std::string("C")},std::nullopt,std::string("phrase")},std::nullopt);
      Drain();
      Check(marked == "C", "the window hears the saved account's network, to mark its phrase unconfirmed");
      // ...and a sign-out before the save keeps nothing of it
      Fresh(); SdkHost g; g.hasClientJwt_=false; g.signedOut_=true;
      g.CreateInstantAccount("", [](InstantAccount) {});
      g.api_->create.back()(urnet::NetworkCreateResult{std::nullopt,urnet::OptionalNetwork{std::string("B")},std::nullopt,std::string("phrase")},std::nullopt);
      g.Logout(); Drain();
      Check(g.localState_->jwt.empty(), "a sign-out before the save keeps nothing of the account");
    }
    // A stored sign-in without this device's client, as a launch finds it
    // after a quit on the phrase sheet or a failed client step: Finish
    // signing in registers this device alone, with that token (owner
    // decision 10, audit Q6).
    {
      Fresh(); SdkHost h; h.hasClientJwt_=false; h.signedOut_=false;
      h.localState_->jwt = "A";
      h.ReadStoredSignInNow();  // the launch's read
      Check(h.CanFinishSigningIn(), "a stored sign-in without a client can be finished");
      std::optional<AuthResult> answer;
      h.FinishSigningIn([&](AuthResult r) { answer = std::move(r); }); Drain();
      Check(h.registrations.size() == 1 && h.registrationTokens.back() == "A" && h.api_->create.empty(),
            "finishing registers this device with the stored token and creates nothing");
      h.registrations.back()(urnet::AuthNetworkClientResult{std::nullopt,"A-client"},std::nullopt); Drain();
      Check(answer && answer->ok && h.IsLoggedIn() && !h.CanFinishSigningIn(),
            "...and signs in, with nothing left to finish");
      Fresh(); SdkHost none; none.hasClientJwt_=false; none.signedOut_=true;
      none.ReadStoredSignInNow();
      Check(!none.CanFinishSigningIn(), "no stored sign-in, nothing to finish");
    }
    // A sign-up whose create's outcome is unknown waits, exactly as sent, and
    // Try again sends the same request again, which the sdk resumes under its
    // first key (linux audit LIN-4; owner decision 3). It used to be dropped:
    // the page rebuilt the request from the form, a new sign-up.
    {
      Fresh(); SdkHost h; h.hasClientJwt_=false; h.signedOut_=true;
      std::optional<AuthResult> first;
      h.CreateNetwork("example_network", "person@example.com", "synthetic-password", "REF123",
                      [&](AuthResult r) { first = std::move(r); });
      h.api_->create.back()(std::nullopt, std::string("E:outcome_unknown")); Drain();
      Check(first && !first->ok && first->apiErrorKind == api_error::kOutcomeUnknown,
            "the unknown create says so");
      Check(h.HasPendingSignUp(), "the sign-up waits to resume");
      Check(h.PendingSignUpDecision().action == signup::Action::Resend, "...and resends now");
      std::optional<AuthResult> again;
      h.RetryPendingSignUp([&](AuthResult r) { again = std::move(r); });
      Check(h.api_->create.size() == 2 && SameRequest(h.api_->createArgs[0], h.api_->createArgs[1]),
            "Try again sends the same request again");
      h.api_->create.back()(urnet::NetworkCreateResult{std::nullopt,urnet::OptionalNetwork{std::string("A")},std::nullopt,std::nullopt},std::nullopt);
      Drain();
      Check(!h.HasPendingSignUp() && h.registrationTokens.back() == "A",
            "the first copy's network ends the wait, and signs this device in");
    }
    // A wallet sign-up waits with its signed request, and Try again sends it
    // again unchanged: no new challenge, no new signature (owner decision 6).
    {
      Fresh(); SdkHost h; h.hasClientJwt_=false; h.signedOut_=true;
      h.pendingWalletAuthEpoch_ = h.CaptureAuthEpoch();
      h.pendingWalletAuth_ = urnet::WalletAuthArgs{std::string("A"), std::nullopt, std::string("challenge-1"), std::string("solana")};
      std::optional<AuthResult> first;
      h.walletCreateDone_ = [&](AuthResult r) { first = std::move(r); };
      h.pendingWalletNetworkName_ = "example_network";
      h.FinishCreateNetworkWithWallet("sig1");
      h.api_->create.back()(std::nullopt, std::string("E:in_progress")); Drain();
      Check(first && first->apiErrorKind == api_error::kInProgress && h.HasPendingSignUp(),
            "the wallet sign-up waits");
      Check(h.PendingSignUpDecision().action == signup::Action::Wait, "...first for the hold");
      fakeMonotonicMicros += 3000 * 1000;
      Check(h.PendingSignUpDecision().action == signup::Action::Resend, "...then resends");
      h.RetryPendingSignUp([](AuthResult) {});
      Check(h.api_->create.size() == 2 && SameRequest(h.api_->createArgs[0], h.api_->createArgs[1]) &&
                h.api_->createArgs[1].wallet_auth &&
                h.api_->createArgs[1].wallet_auth->wallet_signature == std::string("sig1") &&
                h.api_->createArgs[1].wallet_auth->wallet_message == std::string("challenge-1"),
            "the signed request goes again, unchanged");
    }
    // Past the sdk's window a resend would be a new sign-up: the discovery
    // sign-in runs first, and an email account found goes to its password.
    {
      Fresh(); SdkHost h; h.hasClientJwt_=false; h.signedOut_=true;
      h.CreateNetwork("example_network", "person@example.com", "synthetic-password", "",
                      [](AuthResult) {});
      h.api_->create.back()(std::nullopt, std::string("E:outcome_unknown")); Drain();
      fakeMonotonicMicros += 240000LL * 1000;
      Check(h.PendingSignUpDecision().action == signup::Action::Discover, "past the window, discover");
      std::optional<SdkHost::SignUpDiscovery> found;
      h.DiscoverPendingSignUp([&](SdkHost::SignUpDiscovery d) { found = std::move(d); });
      Check(h.api_->login.size() == 1, "the discovery is a sign-in, not a create");
      urnet::AuthLoginResult allowed;
      allowed.auth_allowed = std::vector<std::string>{"password"};
      h.api_->login.back()(allowed, std::nullopt); Drain();
      Check(found && found->found == SdkHost::SignUpDiscovery::Found::Password &&
                found->userAuth == "person@example.com" && !h.HasPendingSignUp(),
            "an account found goes to its password, and nothing waits");
      Check(h.api_->create.size() == 1, "nothing is created again");
    }
    // ...and a provider's token that finds its network signs in with it.
    {
      Fresh(); SdkHost h; h.hasClientJwt_=false; h.signedOut_=true;
      h.pendingSsoAuth_ = true; h.pendingSsoType_ = "google"; h.pendingSsoJwt_ = "sso-token";
      h.pendingSsoAuthEpoch_ = h.CaptureAuthEpoch();
      h.CreateNetworkWithPendingSso("example_network", "", [](AuthResult) {});
      h.api_->create.back()(std::nullopt, std::string("E:outcome_unknown")); Drain();
      fakeMonotonicMicros += 300000LL * 1000;
      std::optional<SdkHost::SignUpDiscovery> found;
      h.DiscoverPendingSignUp([&](SdkHost::SignUpDiscovery d) { found = std::move(d); });
      h.api_->login.back()(urnet::AuthLoginResult{std::nullopt,urnet::Network{"A"},std::nullopt,std::nullopt},std::nullopt);
      Drain();
      Check(h.registrations.size() == 1 && h.registrationTokens.back() == "A", "the found network signs in");
      h.registrations.back()(urnet::AuthNetworkClientResult{std::nullopt,"A-client"},std::nullopt); Drain();
      Check(found && found->found == SdkHost::SignUpDiscovery::Found::SignedIn && found->result.ok,
            "...and the page hears it");
    }
    // A definitive answer, a plain failure and a sign-out leave nothing waiting.
    {
      Fresh(); SdkHost h; h.hasClientJwt_=false; h.signedOut_=true;
      h.CreateNetwork("example_network", "person@example.com", "synthetic-password", "", [](AuthResult) {});
      h.api_->create.back()(std::nullopt, std::string("E:retry_shortly:1000")); Drain();
      Check(h.HasPendingSignUp(), "a busy server's sign-up waits");
      h.RetryPendingSignUp([](AuthResult) {});
      h.api_->create.back()(urnet::NetworkCreateResult{urnet::Error{"Network name not available.",std::nullopt,std::nullopt},std::nullopt,std::nullopt,std::nullopt},std::nullopt);
      Drain();
      Check(!h.HasPendingSignUp(), "a refusal ends it");
      h.CreateNetwork("example_network", "person@example.com", "synthetic-password", "", [](AuthResult) {});
      h.api_->create.back()(std::nullopt, std::string("dial tcp: connection refused")); Drain();
      Check(!h.HasPendingSignUp(), "a plain failure leaves nothing waiting");
      h.CreateNetwork("example_network", "person@example.com", "synthetic-password", "", [](AuthResult) {});
      h.api_->create.back()(std::nullopt, std::string("E:outcome_unknown")); Drain();
      h.Logout(); Drain();
      Check(!h.HasPendingSignUp(), "a sign-out ends it");
    }
    // The recovery-phrase sign-up the sdk keeps across a restart, with the
    // switches it was sent with (owner decision 7, audit Q3).
    {
      Fresh(); SdkHost h;
      Check(!h.WaitingInstantSignUp(), "none waits");
      urnet::PendingSignUp waiting;
      waiting.seedphrase = true; waiting.remaining_millis = 90000;
      waiting.product_updates_opt_out = true; waiting.referral_code = std::string("REF123");
      h.api_->waitingSeedphraseSignUp = waiting;
      const auto read = h.WaitingInstantSignUp();
      Check(read && read->productUpdatesOptOut && read->referralCode == "REF123" && read->remainingMillis == 90000,
            "the waiting sign-up's switches are read");
    }
    // A sign-out ends a pending client step: nothing of the account that left
    // registers.
    {
      Fresh(); SdkHost h; h.hasClientJwt_=false; h.signedOut_=true;
      h.RegisterNetworkClient("A", [](AuthResult) {}, h.CaptureAuthEpoch()); Drain();
      h.registrations.back()(std::nullopt, std::string("E:outcome_unknown")); Drain();
      Check(h.HasPendingClientStep(), "a failed client step is kept");
      h.Logout(); Drain();
      Check(!h.HasPendingClientStep(), "a sign-out ends it");
      bool answered = false;
      h.RetryClientStep([&](AuthResult r) { answered = !r.ok; }); Drain();
      Check(answered && h.registrations.size() == 1, "nothing registers after it");
    }
    // This device's client can't administer the account (it is what a file keeps of the
    // sign-in): asked for so, and one that the server made otherwise is never stored.
    {
      Fresh(); SdkHost h; h.hasClientJwt_=false; h.signedOut_=true; std::optional<AuthResult> answer;
      h.RegisterNetworkClient("A", [&](AuthResult r) { answer = std::move(r); }, h.CaptureAuthEpoch()); Drain();
      Check(h.registrationArgs.back().admin_refused.value_or(false), "the client is asked for without the account's administration");
      h.registrations.back()(urnet::AuthNetworkClientResult{std::nullopt, "A-client", "A-id", std::nullopt}, std::nullopt); Drain();
      Check(answer && !answer->ok && answer->apiFailed && h.localState_->client.empty() && h.signedOut_,
            "a client that may administer the account is not kept");
    }
    // The account's sign-in beside this device's (AccountSignIn.hpp): the same screens, and
    // the answer is kept in the space. The device keeps its client, and nothing connects anew.
    {
      Fresh(); SdkHost h; SignIn(h,"B"); const uint64_t epoch=h.signInEpoch_.load();
      std::vector<AuthResult> answers; const auto done=[&](AuthResult r) { answers.push_back(std::move(r)); };
      h.BeginAccountSignIn();
      Check(h.AuthEpochCurrent(epoch), "the app's own sign-in is current beside it");
      h.LoginWithCode("synthetic-code", done);
      h.api_->code.back()(urnet::AuthCodeLoginResult{std::nullopt, "B-again"}, std::nullopt); Drain();
      Check(answers.size()==1 && answers.back().ok, "a kept sign-in is the screen's success");
      Check(h.networkSpace_->asked==std::vector<std::string>{"B-again"}, "the space keeps the answer");
      ExpectB(h,"a sign-in for the account's pages");
      Check(h.registrations.size()==1 && h.signInEpoch_.load()==epoch, "the device is not signed in anew");
      // another account, by the server's answer or the sdk's comparison
      h.networkSpace_->answer="other_account";
      h.LoginWithPassword("user", "password", done);
      h.api_->password.back()(urnet::AuthLoginWithPasswordResult{std::nullopt, urnet::OptionalNetwork{"A"}, std::nullopt}, std::nullopt); Drain();
      Check(answers.size()==2 && !answers.back().ok && answers.back().apiFailed &&
                answers.back().refusalText==account_sign_in::kOtherAccount.english,
            "another account is refused in the screen's words");
      for (const char* outcome : {"not_usable", "not_stored"}) {
        h.networkSpace_->answer=outcome;
        h.LoginWithCode("synthetic-code", done);
        h.api_->code.back()(urnet::AuthCodeLoginResult{std::nullopt, "B-again"}, std::nullopt); Drain();
        Check(!answers.back().ok && answers.back().refusalText==account_sign_in::kNotKept.english, "one that wasn't kept says so");
      }
      ExpectB(h,"a refused sign-in for the account's pages");
      Check(!h.authAttemptSinceLogout_, "it starts no session that a sign-out would end");
    }
    // Leaving the screen, opening it again, or signing out drops what is still out.
    for (int leave=0; leave<3; ++leave) {
      Fresh(); SdkHost h; SignIn(h,"B"); std::optional<AuthResult> answer;
      h.BeginAccountSignIn();
      h.LoginWithCode("synthetic-code", [&](AuthResult r) { answer = std::move(r); });
      h.EndAccountSignIn();
      if (leave==1) h.BeginAccountSignIn();
      if (leave==2) { h.Logout(); Drain(); }
      h.api_->code.back()(urnet::AuthCodeLoginResult{std::nullopt, "B-again"}, std::nullopt); Drain();
      Check(answer && !answer->ok && answer->error.rfind("superseded by ",0)==0, "a sign-in that was left answers nobody");
      Check(h.networkSpace_->asked.empty() && h.registrations.size()==1, "and keeps nothing");
      if (leave<2) ExpectB(h,"a sign-in that was left");
      else Check(h.signedOut_ && h.localState_->jwt.empty(), "a sign-out stays one");
    }
    // ...and an ordinary sign-in under way when the account's opens is not its
    {
      Fresh(); SdkHost h; h.hasClientJwt_=false; h.signedOut_=true;
      const uint64_t before=h.CaptureAuthEpoch();
      h.BeginAccountSignIn();
      Check(h.AuthEpochCurrent(before) && account_sign_in::AttemptOf(before)==0 &&
                account_sign_in::AttemptOf(h.CaptureAuthEpoch())!=0, "an attempt is of the screen it began in");
    }
    // A asks for a new recovery phrase and signs out before its answer. The sign-in page shows it
    // until another network signs in, also where that one's sign-in then fails or it signs out again.
    for(int since=0;since<5;++since) {
      Fresh(); SdkHost h; SignIn(h,"A");
      h.NoteSignIn(h.StoredClaimsJwt());  // AccountPage::RegenerateRecoveryPhrase
      const auto shown=[&] { return urnw::recovery_phrase::ShowsNewPhrase("A",h.LastSignInNetworkId()); };
      Check(shown(),"a new phrase is shown to the network that asked for it");
      const uint64_t before=h.CaptureAuthEpoch();
      h.Logout(); Drain();
      Check(!h.IsLoggedIn() && shown(),"and on the sign-in page after its sign-out");
      if(since==0) {
        h.RegisterNetworkClient("B",[](AuthResult) {},h.CaptureAuthEpoch());
        Check(!shown(),"not from the moment another network's sign-in is let in");
        Drain(); h.registrations.back()(std::nullopt,std::string("dial tcp: connection refused")); Drain();
        Check(!h.IsLoggedIn() && !shown(),"nor on the sign-in page after that sign-in failed");
      }
      if(since==1) {
        SignIn(h,"B"); Check(!shown(),"not while another network is signed in");
        h.Logout(); Drain();
        Check(!h.IsLoggedIn() && !shown(),"nor on the sign-in page after that one's sign-out");
      }
      if(since==2) {
        bool made=false;
        h.CreateInstantAccount("",[&](InstantAccount a) { made=a.ok; Check(!shown(),"not beside a new account's own phrase"); });
        h.api_->create.back()(urnet::NetworkCreateResult{std::nullopt,urnet::OptionalNetwork{"B"},std::nullopt,std::string("its phrase")},std::nullopt);
        Check(made && !shown(),"nor once that account was made");
      }
      if(since==3) {
        h.RegisterNetworkClient("A",[](AuthResult) {},h.CaptureAuthEpoch()); Drain();
        h.registrations.back()(std::nullopt,std::string("dial tcp: connection refused")); Drain();
        Check(shown(),"the same network's failed sign-in ends nothing");
      }
      if(since==4) {
        h.RegisterNetworkClient("B",[](AuthResult) {},before); Drain();
        Check(shown(),"a sign-in that a sign-out retired is no sign-in");
      }
    }
    std::printf("%d actual-method auth/session checks passed\n",checks);
    return 0;
  } catch(const std::exception& e) { std::fprintf(stderr,"FAIL after %d checks: %s\n",checks,e.what()); return 1; }
}
