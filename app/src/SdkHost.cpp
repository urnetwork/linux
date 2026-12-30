// SPDX-License-Identifier: MPL-2.0
#include "SdkHost.hpp"
#include "MainRead.hpp"
#include "ConnectionRegion.hpp"

#include <urnetwork_sdk.h>

#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <future>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <glib/gstdio.h>

#include "AppLaunchers.hpp"
#include "AppPrefs.hpp"
#include "Config.hpp"
#include "CryptoInvoiceHost.hpp"
#include "CryptoInvoiceStorage.hpp"
#include "DnsMirror.hpp"
#include "DnsSettingsEqual.hpp"
#include "ExitLocationEdit.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "LocationSelection.hpp"
#include "LogText.hpp"
#include "NetworkSpaceConfig.hpp"
#include "PeerLocation.hpp"
// The Secret Service backend for the remembered rpc session. GUI-ONLY: this is
// the one translation unit that links libsecret, and urnetworkd (which builds
// in a container that has no libsecret at all) never sees this header.
#include "RuntimePaths.hpp"
#include "SecretServiceRpcSessionStore.hpp"
#include "SessionDestination.hpp"
#include "SsoBridge.hpp"
#include "SsoStack.hpp"
#include "TeamSignInHost.hpp"
#include "Ui.hpp"  // PostToMain — the only UI dependency here, and only to marshal
#include "WalletBridgeRoute.hpp"

// The release version, threaded in via the -Dapp_version meson option (the
// pipeline passes $VERSION); the fallback matches the option's default.
#ifndef UR_APP_VERSION
#define UR_APP_VERSION "0.0.0"
#endif

namespace urnw {
namespace {

// The tray menu's network rows (sidecar DESIGN-UI.md D1 to D3): the sdk can
// already have copied a listener when its Sub is removed, so the listener
// carries no host pointer. A notification reaches, on the main loop, the hosts
// whose controller is subscribed now, each reading its own state. The map has
// its own lock: a controller can close on the command queue's worker (the
// server switch).
std::mutex& TrayMenuRefreshersMutex() {
  static std::mutex mutex;
  return mutex;
}

std::unordered_map<SdkHost*, std::function<void()>>& TrayMenuRefreshers() {
  static std::unordered_map<SdkHost*, std::function<void()>> refreshers;
  return refreshers;
}

void SetTrayMenuRefresher(SdkHost* host, std::function<void()> refresh) {
  std::scoped_lock lock(TrayMenuRefreshersMutex());
  if (refresh) {
    TrayMenuRefreshers()[host] = std::move(refresh);
  } else {
    TrayMenuRefreshers().erase(host);
  }
}

void TrayMenuChanged(void*, const char*) noexcept {
  static std::atomic<bool> queued{false};
  if (queued.exchange(true)) return;
  try {
    PostToMain([] {
      queued.store(false);
      std::unordered_map<SdkHost*, std::function<void()>> active;
      {
        std::scoped_lock lock(TrayMenuRefreshersMutex());
        active = TrayMenuRefreshers();
      }
      for (const auto& [host, refresh] : active) {
        bool current = false;
        {
          std::scoped_lock lock(TrayMenuRefreshersMutex());
          current = TrayMenuRefreshers().count(host) != 0;
        }
        if (current) refresh();
      }
    });
  } catch (...) {
    queued.store(false);
  }
}

// A sign-in call that failed: offline, a timeout, a refusal by HTTP status, or
// an answer with no usable result. `error` keeps the call's own words for the
// log; refusalText is what the sign-in screens show, by the sdk's one rule for
// a failed sign-in's words on every app (urnet::signInErrorText): nothing, so
// the screen shows its own line, never Go's words or a raw response body
// (owner 2026-12-08: "Fix now, through the SDK").
AuthResult SignInCallFailed(const std::string& error) {
  AuthResult r{false, false, error};
  r.apiFailed = true;
  r.refusalText = urnet::signInErrorText(error, std::string());
  r.apiErrorKind = api_error::kFailed;
  return r;
}

// A sign-in call that failed with the sdk's error `err`: as SignInCallFailed,
// with the sdk's kind of that very error and the server's wait
// (ApiFailureOf), and its sign-in kind (urnet::signInFailureKindForError),
// read here, in the callback, before anything posts it. A screen words an
// unknown outcome as "couldn't confirm", busy as busy, the api's attempt limit
// as too many tries and no answer as could not connect.
AuthResult SignInCallErrored(const std::string& err) {
  AuthResult r = SignInCallFailed(err);
  const ApiFailure failure = ApiFailureOf(err);
  r.apiErrorKind = failure.kind;
  r.retryAfterMillis = failure.retryAfterMillis;
  // why it failed, for the screen's line: too many tries, no answer, busy
  r.signInFailureKind = urnet::signInFailureKindForError(err);
  return r;
}

// A sign-in route's refusal, in the server's message: the server's words for
// the screens by the same rule, "" for a bare code or none.
AuthResult SignInRefused(const std::string& message) {
  AuthResult r{false, false, message};
  r.apiFailed = true;
  r.refusalText = urnet::signInErrorText(std::string(), message);
  return r;
}

// Device identity strings (hostname device description, "linux amd64/arm64"
// spec) and the network-space values are shared with urnetworkd through
// NetworkSpaceConfig.hpp — the two binaries must agree on them.
constexpr const char* kAppVersion = UR_APP_VERSION;

// The GUI's memory bound. The data plane's budget now lives in urnetworkd
// (TunnelHost); this only scales the GUI-side SDK (api + DeviceRemote).
constexpr int64_t kMemoryLimit = 64ll * 1024 * 1024;
// AuthLogin{wallet_auth} blockchain ids. The server matches case-insensitively:
// "solana" -> ed25519, urnet::TAO ("TAO") -> sr25519 (bittensor).
constexpr const char* kSolanaBlockchain = "solana";

// Sign in with Microsoft and with X: the app's provider id is its identity
// token's auth_jwt_type, and the attempt's platform claim is the one the Google
// and Apple states carry (the api returns to urnetwork://).
static_assert(std::string_view(sso::kProviderMicrosoft) == urnet::AuthJwtTypeMicrosoft,
              "the Microsoft provider id is the sdk's auth_jwt_type");
static_assert(std::string_view(sso::kProviderX) == urnet::AuthJwtTypeX,
              "the X provider id is the sdk's auth_jwt_type");
static_assert(std::string_view(sso::kPlatform) == urnet::OAuthPlatformLinux,
              "the api attempts' platform claim");
// The kinds the screens word (ApiFailureText.hpp) are the sdk's
// (urnet::ApiErrorKind*, API-FOR-APPS.md section 1).
static_assert(std::string_view(urnet::ApiErrorKindOutcomeUnknown) == api_error::kOutcomeUnknown &&
                  std::string_view(urnet::ApiErrorKindInProgress) == api_error::kInProgress &&
                  std::string_view(urnet::ApiErrorKindNotSent) == api_error::kNotSent &&
                  std::string_view(urnet::ApiErrorKindRetryShortly) == api_error::kRetryShortly &&
                  std::string_view(urnet::ApiErrorKindFailed) == api_error::kFailed,
              "the app's api error kinds are the sdk's");
// The sign-in kinds the screens word (ApiFailureText.hpp) are the sdk's
// (urnet::SignInFailureKind*).
static_assert(std::string_view(urnet::SignInFailureKindTooManyTries) == sign_in_failure::kTooManyTries &&
                  std::string_view(urnet::SignInFailureKindUnreachable) == sign_in_failure::kUnreachable &&
                  std::string_view(urnet::SignInFailureKindBusy) == sign_in_failure::kBusy &&
                  std::string_view(urnet::SignInFailureKindFailed) == sign_in_failure::kFailed,
              "the app's sign-in failure kinds are the sdk's");
// ...and so are the kinds of a failed verify (urnet::VerifyRefusalKind*).
static_assert(std::string_view(urnet::VerifyRefusalKindCode) == kVerifyCodeRefusedKind &&
                  std::string_view(urnet::VerifyRefusalKindTooManyTries) == sign_in_failure::kTooManyTries &&
                  std::string_view(urnet::VerifyRefusalKindUnreachable) == sign_in_failure::kUnreachable &&
                  std::string_view(urnet::VerifyRefusalKindBusy) == sign_in_failure::kBusy,
              "the app's verify refusal kinds are the sdk's");
// The single sign-on stack's ids are the api's (sdk SignInMethod*).
static_assert(std::string_view(sso::kProviderGoogle) == urnet::SignInMethodGoogle &&
                  std::string_view(sso::kProviderApple) == urnet::SignInMethodApple &&
                  std::string_view(sso::kProviderMicrosoft) == urnet::SignInMethodMicrosoft &&
                  std::string_view(sso::kProviderX) == urnet::SignInMethodX,
              "the stack's provider ids are the sdk's sign-in methods");

// The sdk's attempt (MicrosoftSignInAttempt or XSignInAttempt) as one
// ApiSignInAttempt for `provider`.
template <typename Attempt>
std::shared_ptr<ApiSignInAttempt> WrapApiSignInAttempt(const std::string& provider,
                                                       std::shared_ptr<Attempt> attempt) {
  auto out = std::make_shared<ApiSignInAttempt>();
  out->provider = provider;
  out->state = attempt->getState();
  out->nonce = attempt->getNonce();
  out->startUrl = [attempt](const std::string& apiUrl) { return attempt->startUrl(apiUrl); };
  out->finish = [attempt](const std::string& returnUrl) {
    const auto result = attempt->finish(returnUrl);
    return result ? result->IdToken : std::string();
  };
  return out;
}

// A Microsoft or X attempt for this platform (sdk NewMicrosoftSignInAttempt,
// NewXSignInAttempt), or nullptr with the sdk's words in `error`.
std::shared_ptr<ApiSignInAttempt> NewApiSignInAttempt(const std::string& provider,
                                                      std::string& error) {
  try {
    if (provider == sso::kProviderMicrosoft) {
      auto attempt = std::make_shared<urnet::MicrosoftSignInAttempt>(
          urnet::newMicrosoftSignInAttempt(urnet::OAuthPlatformLinux));
      return WrapApiSignInAttempt(provider, std::move(attempt));
    }
    if (provider == sso::kProviderX) {
      auto attempt = std::make_shared<urnet::XSignInAttempt>(
          urnet::newXSignInAttempt(urnet::OAuthPlatformLinux));
      return WrapApiSignInAttempt(provider, std::move(attempt));
    }
    error = "not a provider that signs in through the api";
  } catch (const std::exception& e) {
    error = e.what();
  }
  return nullptr;
}

// One rpc, guarded: a throwing getter costs its OWN field (which then reads as
// UNKNOWN), not the whole snapshot. The failure is logged because the two bool
// fields have no unknown state to carry — false is all they can say.
template <typename T, typename Fn>
T ReadGuarded(const char* what, Fn&& fn, T fallback) {
  try {
    return fn();
  } catch (const std::exception& e) {
    g_warning("sdkhost: %s threw: %s", what, e.what());
  } catch (...) {
    g_warning("sdkhost: %s threw", what);
  }
  return fallback;
}

// ---- the client limit, out of the sdk's types (ClientLimitNotice.hpp) -------

// The sdk's prompt (ClientLimitStatus.Prompt, AuthNetworkClientError.
// ClientLimitPrompt), by its exported values. Anything else, or none, is no
// prompt: a device process too old to send one included.
client_limit::Prompt ToClientLimitPrompt(const std::string& prompt) {
  if (prompt == urnet::ClientLimitPromptUpgrade) return client_limit::Prompt::Upgrade;
  if (prompt == urnet::ClientLimitPromptRemoveClient) return client_limit::Prompt::RemoveClient;
  return client_limit::Prompt::None;
}

client_limit::Prompt ToClientLimitPrompt(const std::optional<std::string>& prompt) {
  return prompt ? ToClientLimitPrompt(*prompt) : client_limit::Prompt::None;
}

// The device's ClientLimitStatus; none reads as no hold.
client_limit::Status ToClientLimitStatus(const std::optional<urnet::ClientLimitStatus>& status) {
  client_limit::Status out;
  if (!status) return out;
  out.exceeded = status->Status == urnet::ClientLimitStatusExceeded;
  out.retryTimeMillis = out.exceeded ? status->RetryTime : 0;
  out.prompt = out.exceeded ? ToClientLimitPrompt(status->Prompt) : client_limit::Prompt::None;
  return out;
}

// ---- the remembered device-rpc session -------------------------------------
// UPSTREAM'S MODEL, ADOPTED. What is kept, and where:
//
//   $XDG_STATE_HOME/urnetwork/rpc/rpc_session.json  — NON-SECRET METADATA ONLY.
//     version, state, instance_id, rpc_session_id, host_port. 0600, in the
//     STATE dir rather than the config dir AppPrefs.hpp uses (this is a session
//     credential, not a preference, and must not land in a synced or backed-up
//     config tree), and in its OWN subdirectory rather than
//     $XDG_STATE_HOME/urnetwork itself: main.cpp hands that exact directory to
//     the SDK as its log dir and the SDK prunes it, so it is enumerated and
//     deleted from by another component and swept up wholesale by any "send us
//     your logs" flow.
//
//   the desktop Secret Service                      — THE TWO SECRETS.
//     client_pem (this GUI's mTLS private key) and server_cert_pem (the cert
//     it pins). RpcSessionStore.hpp's contract, and the reason this file no
//     longer writes a private key to disk at all.
//
// THE FILE THAT USED TO BE HERE. Our fork wrote all six fields — including
// BOTH private keys — as plaintext JSON at the same path, so that a relaunch
// could re-present the whole pinning triple and be adopted by
// TunnelHost::CanAdopt. That format has no `version` key, so RpcSessionStore
// reads it as "corrupt", which lands on the Unreadable disposition and gets it
// DELETED on the next launch. That deletion is not incidental: it is how two
// private keys finally leave the disk of every machine that ever ran the old
// build.
//
// BLOCKING D-BUS ON THE MAIN LOOP, deliberately and boundedly. Every call
// below is a synchronous libsecret round trip made from the GTK main loop with
// mutex_ held. That is upstream's shape, and it is the same trade StartTunnel
// already makes for a synchronous start_tunnel (up to 180 s). What is NOT
// acceptable, and what the callers below are built to guarantee, is a keyring
// failure of any kind stopping the user connecting: every one of them falls
// back to a fresh start_tunnel and reports the reason in the journal.

RpcSessionSecretStore& SessionSecretStore() {
  static SecretServiceRpcSessionStore store;
  return store;
}

std::string RpcSessionPath() {
  std::string dir = std::string(g_get_user_state_dir()) + "/urnetwork/rpc";
  g_mkdir_with_parents(dir.c_str(), 0700);
  return dir + "/rpc_session.json";
}

// Where the session file used to live, before it was moved out of the SDK's
// log dir. Only ever deleted, never read: adopting one costs nothing to skip,
// and leaving private keys behind in a directory that gets collected does.
std::string LegacyRpcSessionPath() {
  return std::string(g_get_user_state_dir()) + "/urnetwork/rpc_session.json";
}

// Best-effort removal of the metadata file itself, for the one disposition
// RemoveRpcSessionRecord cannot serve: a file it cannot PARSE (the old
// plaintext blob, a truncated write, a file that is not ours) never reaches
// its unlink, so it would otherwise sit on disk forever. There is no keyring
// item to orphan in that case — an unparseable file references nothing.
void UnlinkRpcSessionFile(const char* why) {
  const std::string path = RpcSessionPath();
  if (g_unlink(path.c_str()) == 0) {
    g_message("sdkhost: discarded the stored rpc session (%s)", why);
  } else if (errno != ENOENT) {
    g_warning("sdkhost: could not discard the stored rpc session (%s): %s", why,
              g_strerror(errno));
  }
}

// Drop the remembered session, both halves. Called when the session it names is
// over (Shutdown, Logout, a bind that never synced) and when the stored record
// is one that can never load again.
void ForgetRpcSession() {
  std::string diagnostic;
  if (!RemoveRpcSessionRecord(RpcSessionPath(), SessionSecretStore(), &diagnostic)) {
    // Two very different failures land here and only one of them may be
    // resolved by deleting the file. If the metadata could not be PARSED there
    // is no keyring item to strand, so the file must go. If the keyring itself
    // refused, the reference is the only way a later run can still clean the
    // item up, so it stays.
    const auto fault = rpcsession::FaultFromDiagnostic(diagnostic);
    if (fault == rpcsession::StoredSessionFault::Unreadable) {
      UnlinkRpcSessionFile(rpcsession::Explain(fault));
    } else {
      g_warning("sdkhost: could not forget the stored rpc session (%s); leaving the "
                "reference so a later run can still clean it up",
                diagnostic.empty() ? "no detail" : diagnostic.c_str());
    }
  }
  // The pre-Secret-Service file, unconditionally and every time: it holds two
  // private keys and nothing reads it.
  if (g_unlink(LegacyRpcSessionPath().c_str()) != 0 && errno != ENOENT) {
    g_warning("sdkhost: could not remove the legacy rpc session file: %s", g_strerror(errno));
  }
}

// The remembered session, or nullopt with the reason logged and the stored
// record disposed of per rpcsession::ShouldForget. NEVER throws and never
// blocks the caller from connecting: nullopt simply means "start a fresh
// session", which is always available.
std::optional<RpcSessionRecord> LoadRpcSession() {
  std::string diagnostic;
  auto record = LoadRpcSessionRecord(RpcSessionPath(), SessionSecretStore(), &diagnostic);
  if (record) {
    // Shape, separately from readability: the store proves the fields are
    // present, rpcsession::IsUsableRecord proves they are dialable (two
    // pairable uuids, two PEMs, and a port in our own draw range that is not
    // the 12025 this process holds).
    if (!rpcsession::IsUsableRecord(*record)) {
      g_warning("sdkhost: the stored rpc session is not in a usable shape; discarding it and "
                "starting a fresh session");
      ForgetRpcSession();
      return std::nullopt;
    }
    g_message("sdkhost: loaded the stored rpc session (%s)", diagnostic.c_str());
    return record;
  }

  const auto fault = rpcsession::FaultFromDiagnostic(diagnostic);
  if (fault == rpcsession::StoredSessionFault::Absent) return std::nullopt;
  if (rpcsession::ShouldForget(fault)) {
    g_message("sdkhost: %s; discarding it and starting a fresh session",
              rpcsession::Explain(fault));
    ForgetRpcSession();
  } else {
    // The credential may well still be good — a locked keyring at login is the
    // ordinary case — so it is KEPT and simply not used this time. Retaining it
    // costs one failed lookup next launch; discarding it would throw away a
    // working credential and orphan its keyring item.
    g_message("sdkhost: %s; keeping it and starting a fresh session this time",
              rpcsession::Explain(fault));
  }
  return std::nullopt;
}

// Persist a session that has DEMONSTRABLY SYNCED. See the call site
// (SdkHost::RememberSyncedSessionLocked): nothing is written until the pinned
// DeviceRemote reports remote_connected, so a record on disk always describes a
// pairing that really worked — which is the whole value of remembering one.
// A failure here is logged and otherwise ignored: the tunnel is up and
// carrying, and all that is lost is the ability to reattach to it next launch.
void SaveRpcSession(const RpcSessionRecord& record) {
  if (!rpcsession::IsUsableRecord(record)) {
    // Refuse to write what LoadRpcSession would refuse to read: a record that
    // cannot come back is worse than none, because we would have spent a
    // keyring write on it for nothing.
    g_warning("sdkhost: not persisting an unusable rpc session record (the next launch will "
              "start a fresh session)");
    return;
  }
  std::string diagnostic;
  if (!SaveRpcSessionRecord(RpcSessionPath(), record, SessionSecretStore(), &diagnostic)) {
    g_warning("sdkhost: could not remember this rpc session (%s); the tunnel is unaffected, "
              "the next launch will start a fresh session instead of reattaching",
              diagnostic.empty() ? "no detail" : diagnostic.c_str());
    return;
  }
  g_message("sdkhost: remembered this rpc session for reattachment (%s)", diagnostic.c_str());
}

// The name of ONE credential generation, minted by this GUI because this GUI
// owns half the material (client_pem and server_cert_pem never reach the
// daemon). g_uuid_string_random draws from the CSPRNG, which is the property
// StartTunnelRequest::rpc_session_id asks of the mint and that no wire check
// can verify; the canonical dashed form then satisfies both the daemon's
// ctl::LooksLikeRpcSessionId and our own tighter rpcsession::IsPairableId.
std::string MintRpcSessionId() {
  gchar* raw = g_uuid_string_random();
  std::string id = raw ? raw : "";
  g_free(raw);
  return id;
}

// A fresh loopback listener per session, drawn from [kRpcPortMin, kRpcPortMax]
// — a closed range that deliberately EXCLUDES ctl::kDeviceRpcPort (12025), so
// the daemon echoing our port back can never be a coincidence against a peer
// that ignored the pinning triple.
std::string RandomLoopbackRpcHostPort() {
  static std::mt19937 rng(std::random_device{}());
  std::uniform_int_distribution<int> pick(ctl::kRpcPortMin, ctl::kRpcPortMax);
  return "127.0.0.1:" + std::to_string(pick(rng));
}

// How long a freshly pinned DeviceRemote gets to report remote_connected
// before the session is declared broken. This is the ONLY detector for a
// well-formed but MISMATCHED pair: nothing throws on either side, both ends
// bind and dial, the TLS handshake fails at connect time, and the symptom is
// every screen empty forever. Tune against a real bring-up.
constexpr int kRpcBindDeadlineSeconds = 8;
// Re-establish tries of a service link that never agreed (OnRpcBindDeadline)
// before the app leaves the daemon's session carrying without it.
constexpr int kMaxRpcRebinds = 2;

// The verify page's notice for a server that was asked to send a code.
VerifySendNotice SendErrorNotice(const std::optional<urnet::AuthVerifySendError>& sendError) {
  if (!sendError) return DecideVerifySendNotice(false, "", "", 0);
  return DecideVerifySendNotice(false, sendError->code, sendError->message,
                                sendError->retry_after_seconds.value_or(0));
}

// A verification_required answer, carrying whether the code was sent.
AuthResult VerificationRequired(const std::optional<urnet::AuthVerifySendError>& sendError) {
  AuthResult r{false, true, ""};
  r.sendNotice = SendErrorNotice(sendError);
  return r;
}

// Present while a sign-out is owed to the daemon (SignOut.hpp): beside the
// app's preferences (AppPrefs.hpp), where no local logout reaches.
std::string SignOutOwedPath() {
  const std::string dir = std::string(g_get_user_config_dir()) + "/urnetwork";
  g_mkdir_with_parents(dir.c_str(), 0700);
  return dir + "/sign_out_owed";
}

// This process's own log files for the daemon's log upload (PassedLogFiles.hpp):
// its glog files and its Go crash file (LooksLikeGuiLogFileName):
// the newest the sdk's upload would take from this process (its inventory,
// within the upload's cap), at most logupload::kMaxGuiLogFiles, each opened
// here with this process's rights. glog is flushed first, so the lines written
// up to the feedback are on disk. A file that cannot be opened is left out.
logupload::PassedLogFiles OpenGuiLogFiles() {
  logupload::PassedLogFiles files;
  try {
    urnet::flushGlog();
    const std::optional<urnet::LogFileInfoList> inventory = urnet::uploadLogsInventory();
    if (!inventory) return files;
    for (const urnet::LogFileInfo& info : *inventory) {
      if (files.Size() >= logupload::kMaxGuiLogFiles) break;
      if (!logupload::LooksLikeGuiLogFileName(info.Name)) continue;
      // non-blocking for the open only, so that nothing but a regular file can
      // hold this thread, and blocking again for the reads
      const int fd = ::open(info.Path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
      if (fd < 0) continue;
      struct stat fileStat{};
      if (::fstat(fd, &fileStat) != 0 || !S_ISREG(fileStat.st_mode)) {
        ::close(fd);
        continue;
      }
      const int flags = ::fcntl(fd, F_GETFL);
      if (flags >= 0) ::fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
      files.Add(info.Name, fd);
    }
  } catch (const std::exception& e) {
    g_warning("support: listing this app's log files failed: %s", e.what());
  }
  return files;
}

static_assert(std::string_view(session_limit::kRefusalCode) ==
                  std::string_view(urnet::SessionErrorCodeLimitReached),
              "the sign-in screens read the sdk's session cap refusal");

}  // namespace

bool SdkHost::OnMainLoop() { return g_main_context_is_owner(g_main_context_default()) != FALSE; }

template <typename T>
T SdkHost::ReadOnMain(const char* key, const std::function<T()>& readLocked) {
  if (!OnMainLoop()) {
    std::scoped_lock lock(mutex_);
    return readLocked();
  }
  const auto epoch = signInEpoch_.load();
  const bool busy = CommandsBusy();
  std::unique_lock<std::mutex> lock(mutex_, std::defer_lock);
  const bool lockFree = !busy && lock.try_lock();
  if (main_read::SourceFor(/*onMainLoop=*/true, busy, lockFree) == main_read::Source::Snapshot) {
    return mainReads_.Get<T>(key, epoch);
  }
  T value = readLocked();
  if (epoch != signInEpoch_.load()) return T{};
  mainReads_.Keep<T>(key, epoch, value);
  return value;
}

template <typename T>
void SdkHost::KeepOnMain(const char* key, T value) {
  mainReads_.Keep<T>(key, signInEpoch_.load(), std::move(value));
}

// ---- the stored sign-in (StoredSignIn in the header) -------------------------

SdkHost::StoredSignIn SdkHost::ReadStoredSignIn(const urnet::LocalState& localState) {
  StoredSignIn read;
  try {
    // one read of the envelope under the sdk's auth lock: the tokens, the
    // instance and the claims are of one generation
    const urnet::LocalAuthStateSnapshot snapshot = localState.getAuthStateSnapshot();
    read.byJwt = snapshot.getByJwt();
    read.byClientJwt = snapshot.getByClientJwt();
    read.instanceId = snapshot.getInstanceId();
    if (!read.byJwt.empty() || !read.byClientJwt.empty()) {
      try {
        // the account's sign-in isn't stored beside a client (AccountSignIn.hpp)
        read.claims = read.byJwt.empty() ? snapshot.parseByClientJwt() : snapshot.parseByJwt();
      } catch (const std::exception& e) {
        std::fprintf(stderr, "[sdk] parse by jwt failed: %s\n", e.what());
      }
    }
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] read stored sign-in failed: %s\n", e.what());
    read = StoredSignIn{};
  }
  read.known = true;
  return read;
}

SdkHost::StoredSignInAsk SdkHost::AskStoredSignInLocked() {
  // requires storedSignInMutex_
  StoredSignInAsk ask;
  ask.revision = ++storedSignInRevision_;
  ask.epoch = signInEpoch_.load();
  ask.localState = storedSignInLocalState_;
  return ask;
}

void SdkHost::PublishStoredSignIn(const StoredSignInAsk& ask, StoredSignIn read, bool wipe) {
  std::scoped_lock lock(storedSignInMutex_);
  // a read asked for after this one has published, or this one is of a
  // replaced space or from before a sign-out: retired
  if (ask.revision <= storedSignInShownRevision_) return;
  // a sign-out holds the value until its wipe's read
  if (storedSignInHeld_ && !wipe) return;
  if (wipe) storedSignInHeld_ = false;
  storedSignInShownRevision_ = ask.revision;
  storedSignInEpoch_ = ask.epoch;
  storedSignIn_ = std::move(read);
}

SdkHost::StoredSignIn SdkHost::ReadStoredSignInNow(bool wipe) {
  StoredSignInAsk ask;
  {
    std::scoped_lock lock(storedSignInMutex_);
    ask = AskStoredSignInLocked();
  }
  StoredSignIn read = ask.localState ? ReadStoredSignIn(*ask.localState) : StoredSignIn{};
  PublishStoredSignIn(ask, read, wipe);
  return read;
}

void SdkHost::ReadStoredSignInOffMain(std::function<void()> then) {
  StoredSignInAsk ask;
  {
    std::scoped_lock lock(storedSignInMutex_);
    ask = AskStoredSignInLocked();
  }
  // refused only once ~SdkHost stopped the reader: nothing is told then
  storedSignInReader_.Post([this, ask, then = std::move(then)] {
    StoredSignIn read = ask.localState ? ReadStoredSignIn(*ask.localState) : StoredSignIn{};
    PublishStoredSignIn(ask, std::move(read), /*wipe=*/false);
    if (then) then();
  });
}

SdkHost::StoredSignIn SdkHost::PublishedStoredSignIn() {
  const uint64_t epoch = signInEpoch_.load();
  StoredSignIn published;
  StoredSignInAsk ask;
  bool asked = false;
  {
    std::scoped_lock lock(storedSignInMutex_);
    if (storedSignInEpoch_ == epoch) published = storedSignIn_;
    // Another read, for the next call: a network token renewal, or the
    // account credential a server rejects, changes the stored sign-in with
    // nothing told here. One at a time, and none while a sign-out holds it.
    if (!storedSignInRefreshAsked_ && !storedSignInHeld_) {
      storedSignInRefreshAsked_ = true;
      ask = AskStoredSignInLocked();
      asked = true;
    }
  }
  if (asked) {
    const bool posted = storedSignInReader_.Post([this, ask] {
      StoredSignIn read = ask.localState ? ReadStoredSignIn(*ask.localState) : StoredSignIn{};
      PublishStoredSignIn(ask, std::move(read), /*wipe=*/false);
      std::scoped_lock lock(storedSignInMutex_);
      storedSignInRefreshAsked_ = false;
    });
    if (!posted) {
      std::scoped_lock lock(storedSignInMutex_);
      storedSignInRefreshAsked_ = false;
    }
  }
  return published;
}

SdkHost::StoredSignIn SdkHost::StoredSignInLocked() {
  // requires mutex_
  if (OnMainLoop()) return PublishedStoredSignIn();
  return ReadStoredSignInNow();
}

void SdkHost::AdoptStoredSignInLocalStateLocked() {
  // requires mutex_ (asyncLocalState_ is mutex_'s)
  std::shared_ptr<urnet::LocalState> localState;
  if (asyncLocalState_) {
    localState = std::make_shared<urnet::LocalState>(asyncLocalState_->getLocalState());
  }
  std::scoped_lock lock(storedSignInMutex_);
  storedSignInLocalState_ = std::move(localState);
  // a read of the replaced one, asked for before, never publishes; what was
  // published stands until a read of this one does
  storedSignInShownRevision_ = ++storedSignInRevision_;
}

void SdkHost::HoldStoredSignIn() {
  std::scoped_lock lock(storedSignInMutex_);
  storedSignInHeld_ = true;
  // nothing asked for before the sign-out shows after it; until the wipe is
  // read the sign-in now has none, as the wipe will read
  storedSignInShownRevision_ = ++storedSignInRevision_;
  storedSignInEpoch_ = signInEpoch_.load();
  storedSignIn_ = StoredSignIn{};
  storedSignIn_.known = true;
}

void SdkHost::EndStoredSignInHold() {
  // the wipe's read ended it already, unless the tail threw before it; then
  // the next call asks for a read of what the tail left
  std::scoped_lock lock(storedSignInMutex_);
  storedSignInHeld_ = false;
}

SdkHost::SdkHost()
    : commands_([](ConnectCommandQueue::Apply apply) { PostToMain(std::move(apply)); }) {
  // the crypto invoice holds nothing until a sign-in opens its controller
  cryptoInvoice_ = std::make_unique<CryptoInvoiceHost>(*this);
  // ...nor a Team's sign-in before an address is entered
  teamSignIn_ = std::make_unique<team_sign_in::TeamSignIn>(
      [this]() -> std::optional<team_sign_in::Server> {
        std::scoped_lock lock(mutex_);
        if (!api_ || !networkSpace_) return std::nullopt;
        const auto handle = api_->handle();
        return team_sign_in::Server{
            static_cast<uint64_t>(handle), networkSpace_->getApiUrl(),
            [this, handle]() -> std::unique_ptr<team_sign_in::Calls> {
              std::scoped_lock lock(mutex_);
              if (!api_ || api_->handle() != handle) return nullptr;
              return team_sign_in::OpenCalls(*api_);
            }};
      },
      team_sign_in::MakeStore(), [](std::function<void()> run) { PostToMain(std::move(run)); },
      [] { return g_get_real_time() / 1000; });
  // The queue settled: the tap's held state hands back to the device's word,
  // read on the worker after the last command. A reading from before a
  // sign-out describes the account that left, so the default one goes instead.
  commands_.SetSettledHandler([this] {
    if (!onCommandsSettled_) return;
    onCommandsSettled_(lastCommandReadingEpoch_ == signInEpoch_.load() ? lastCommandReading_
                                                                       : SignedOutReading());
  });
  // The last connect or disconnect applied: the tap's state ends there, not
  // after the device work queued behind it.
  commands_.SetTapSettledHandler([this] {
    if (!onTapSettled_) return;
    onTapSettled_(lastCommandReadingEpoch_ == signInEpoch_.load() ? lastCommandReading_
                                                                  : SignedOutReading());
  });
}

SdkHost::~SdkHost() {
  // the tray hears no more, and the menu's controller goes first
  networkMenuSession_ = {};
  ResetTrayNetworkMenu(std::nullopt);
  // A quit's teardown first: it holds `this` and takes mutex_, which a
  // command may still hold. Unbounded, the trade the joins below make too.
  if (shutdownWorker_.joinable()) shutdownWorker_.join();
  // The sidecar daemon's end holds nothing of this, and is bounded.
  if (sidecarEnder_.joinable()) sidecarEnder_.join();
  // Then the connect commands' worker: its work holds `this` and takes
  // mutex_. Queued commands are dropped, and the one running finishes.
  commands_.Stop();
  // The stored sign-in's reads hold `this` and tell the window's handlers;
  // the ones queued still run, and the reader takes no lock but its leaf.
  storedSignInReader_.Stop();
  // So are the low-data warning's decisions: the ones asked still run, and
  // their answers land nowhere once the main loop is gone.
  lowDataDecider_.Stop();
  // The provider statistics' poll holds `this` and takes mutex_, which no
  // command holds once the queue stopped; a tick after this posts nothing.
  providerStatsPoller_.Stop();
  // Leg 3 of the kill switch runs here and holds `this`. Stop it before any
  // member dies; it never takes mutex_ while the joiner holds it, so the join
  // cannot deadlock.
  StopKillSwitchWorker();
  // The extender reset's worker holds `this` too (control_ and the marshal),
  // and never takes extenderResetWorkerMutex_. Unbounded like the join below,
  // for the same reason: a daemon that holds the verb holds quit.
  {
    std::scoped_lock resetLock(extenderResetWorkerMutex_);
    if (extenderResetWorker_.joinable()) extenderResetWorker_.join();
  }
  // So does the log upload's ask (control_ and the marshal); unbounded for the
  // same reason, and bounded in practice by the control client's receive
  // timeout.
  logUploadAsk_.Join();
  // The worker holds `this` and calls back into ReadReliability, so it must be
  // finished before any member dies. It never takes reliabilityWorkerMutex_,
  // so joining under that lock cannot deadlock. The join is NOT bounded — a
  // read blocked on mutex_ (held across a slow StartTunnel) or on a hung
  // daemon rpc can hold quit for seconds. That is the same trade the Developer
  // page's bridge makes, and it is the right one against a use-after-free.
  std::scoped_lock lock(reliabilityWorkerMutex_);
  if (reliabilityWorker_.joinable()) reliabilityWorker_.join();
  // The health poll's status read holds `this` too; unbounded for the same
  // reason, and it never takes daemonStatusWorkerMutex_.
  {
    std::scoped_lock statusLock(daemonStatusWorkerMutex_);
    if (daemonStatusWorker_.joinable()) daemonStatusWorker_.join();
  }
  // The Top 200 fleet worker holds `this` too; unbounded for the same reason,
  // and it never takes snFleetWorkerMutex_.
  {
    std::scoped_lock fleetLock(snFleetWorkerMutex_);
    if (snFleetWorker_.joinable()) snFleetWorker_.join();
  }
  // The provider_stats poll's timeout holds `this` as well.
  if (providerStatsPollId_ != 0) {
    g_source_remove(providerStatsPollId_);
    providerStatsPollId_ = 0;
  }
  // ...and so does a settling row click's.
  if (rowConnectTimerId_ != 0) {
    g_source_remove(rowConnectTimerId_);
    rowConnectTimerId_ = 0;
  }
  // Last, and unconditionally: the reservation is the only member that is a
  // kernel resource rather than an SDK handle, and leaking it would keep the
  // address held by a zombie fd for the rest of the process.
  ReleaseDeviceRpcDefaultPort();
}

// See the contract on the declaration (SdkHost.hpp) for WHY this exists: the
// binding gives no already-pinned DeviceRemote constructor, so the unpinned
// first dial cannot be prevented — only aimed at a dead address.
bool SdkHost::HoldDeviceRpcDefaultPortLocked(std::string* error) {
  if (deviceRpcDefaultPortFd_ >= 0) return true;
  const int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0) {
    if (error) *error = std::string("socket: ") + std::strerror(errno);
    return false;
  }
  // NO SO_REUSEADDR and NO SO_REUSEPORT, on purpose: the exclusive reservation
  // IS the mitigation, and either option would let a second process share the
  // address with us.
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<uint16_t>(ctl::kDeviceRpcPort));
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (::bind(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
    const int err = errno;
    ::close(fd);
    if (error) {
      *error = std::string("bind 127.0.0.1:") + std::to_string(ctl::kDeviceRpcPort) + ": " +
               std::strerror(err);
    }
    return false;
  }
  // Deliberately no listen(): bound-but-not-listening holds the address AND
  // makes every connect() to it fail instantly with ECONNREFUSED, which is
  // exactly what the SDK's plaintext dialer must be given.
  deviceRpcDefaultPortFd_ = fd;
  return true;
}

void SdkHost::ReleaseDeviceRpcDefaultPort() {
  if (deviceRpcDefaultPortFd_ < 0) return;
  ::close(deviceRpcDefaultPortFd_);
  deviceRpcDefaultPortFd_ = -1;
}

// Every Api the GUI takes from its space comes through here, right after the
// assignment (Initialize, ApplyNetworkServer): a freshly
// derived Api reports the unknown client until it is told what it is, and
// the account's Sessions list would then show this machine's uses as
// "Unknown device".
void SdkHost::AdoptSpaceApiLocked() {
  // requires mutex_
  ReportClientInfo(*api_, kAppVersion);
  // The device's zone and the user's languages ride on sign-up, sign-in and
  // auth-client (the sdk fills them into each request's args): the campaign
  // emails are placed in the reader's day and written in their language
  // (server controller/mail_context.go).
  api_->setMailLocale(LocalTimeZoneId(), DeviceLanguages());
}

std::string SdkHost::SdkVersion() { return urnet::version(); }

bool SdkHost::Initialize(const std::string& storageDir, const std::string& logDir) {
  std::scoped_lock lock(mutex_);
  initializeError_.clear();
  // A sign-out an earlier run could not deliver: the first reconcile (the
  // health poll's) or a Connect delivers it before anything starts.
  signOut_.Load();
  if (signOut_.Owed()) {
    g_message("sdkhost: a sign-out is still owed to the daemon from an earlier run; it is "
              "delivered before anything starts");
  }
  // before the sdk's log opens there: it clears old files away, crash files too
  TakeCrashReports(storageDir, logDir);
  try {
    urnet::setLogDir(logDir);
    urnet::setMemoryLimit(kMemoryLimit);
    spaceManager_ = urnet::newNetworkSpaceManager(storageDir);
    // moves a space stored under the retired ur.network key first, then
    // builds the bundled space, then binds the space the user last chose in
    // the network sheet -- the manager persisted it as active -- so a custom
    // server survives a relaunch, its jwt with it (NetworkSpaceBootstrap.hpp).
    // URNETWORK_NETWORK_HOST binds a test network instead, for this process.
    // Nothing below may take a NetworkSpace from the manager before this.
    const LaunchOverride launchOverride = LaunchOverrideFromEnvironment();
    if (launchOverride.Active()) {
      g_warning("sdkhost: NETWORK OVERRIDE host=%s env=%s. This client is NOT talking to "
                "production.",
                launchOverride.host.c_str(), launchOverride.env.c_str());
    }
    networkSpace_ = LaunchUrNetworkSpace(*spaceManager_, launchOverride);
    if (const std::string hostName = networkSpace_->getHostName();
        !launchOverride.Active() && hostName != kUrHostName) {
      g_message("sdkhost: restored the network space this client was last pointed at: '%s'",
                hostName.c_str());
    }
    // where the crypto invoice is saved (CryptoInvoiceStorageDir); Initialize
    // runs on the main loop, before any window
    storageRoot_ = storageDir;
    activeSpaceHost_ = networkSpace_->getHostName();
    api_ = networkSpace_->getApi();
    AdoptSpaceApiLocked();
    asyncLocalState_ = networkSpace_->getAsyncLocalState();
    localState_ = asyncLocalState_->getLocalState();
    AdoptStoredSignInLocalStateLocked();
    AdoptAppearanceLocalStateLocked();
    // the split screens over the space's stored rules, before any device, and
    // the Advanced panel over its saved settings
    OpenStoredSplitTunnelLocked();
    OpenAdvancedPanelLocked();
    // The launch's one read of the stored sign-in, published for the main
    // loop's reads (StoredSignIn): on this thread, before any window, as the
    // launch decides on it whether it is signed in. Nothing in this process
    // writes the stored sign-in yet, and the space just made read the same
    // file here. Every later read is off the main loop.
    const StoredSignIn launch = ReadStoredSignInNow();
    hasClientJwt_.store(!launch.byClientJwt.empty());
    // the SDK's client event queue over this network space: it persists,
    // batches and sends the product events (ClientEvents.hpp)
    events_ = std::make_unique<ClientEventQueue>(networkSpace_->handle(), UR_APP_VERSION,
                                                 ClientEventLocale());
    // ...and beside it the space's in-app re-engagement rules, which record
    // on that queue (Reengage)
    RenewReengageLocked();
    // and the space's start gate, which every connect entry point asks
    // (StartGate)
    RenewStartGateLocked();
    // ...and the space the sign-in buttons open on
    RenewSignInSpaceLocked();
    // RESTORE THE API'S AUTHORIZATION FROM THE PERSISTED SESSION.
    //
    // Otherwise the Api gets a credential from a fresh sign-in
    // (RegisterNetworkClient), by the space re-derivation
    // (ApplyNetworkServer), by RestoreApiAuthorizationLocked
    // after a device teardown that leaves the person signed in, and by
    // Logout's clear, so the token otherwise lives only in the Api of the
    // process that did the login. A relaunch rebuilds
    // the Api with no token while the app still LOOKS signed in (the client jwt
    // is on disk, so IsLoggedIn() is true and every page runs its loads), and
    // the SDK only re-authorizes the Api as a side effect of creating a
    // DeviceRemote — which needs urnetworkd to be up. With no daemon, or before
    // the tunnel is started, every authenticated read 401s and each page
    // renders that as its own failure state. The Windows host already carries
    // this restore (urnetwork-windows/app/src/App/SdkHost.cpp:353-357).
    //
    // It is this device's client, and the account's sign-in only where an older
    // version stored it: the account's pages ask for one (AccountSignIn.hpp).
    networkSpace_->restoreApiAuthorization();
    // the sidecar's host, which reads that sign-in from the Api
    StartDesktopLocked();
    // sign-up name availability rides the SDK's shared view controller (the
    // apple CreateNetworkViewModel binds the same one)
    OpenNetworkNameVcLocked();
    // our SDK build, exact-match checked against the daemon's at hello: the
    // gob device rpc has no version negotiation of its own
    control_.SetLocalSdkVersion(urnet::version());
    SetupWalletCallbacks();
    return true;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] initialize failed: %s\n", e.what());
    initializeError_ = e.what();
    return false;
  }
}

std::shared_ptr<urnet::ReengageInApp> SdkHost::Reengage() {
  std::scoped_lock lock(reengageMutex_);
  return reengage_;
}

void SdkHost::RenewReengageLocked() {
  // requires mutex_ (networkSpace_). The previous space's rules go once their
  // last caller lets go of them; their state stays in that space's dir.
  std::shared_ptr<urnet::ReengageInApp> reengage;
  if (networkSpace_ && events_) {
    if (const uint64_t handle = events_->NewReengageInApp(networkSpace_->handle())) {
      reengage = std::make_shared<urnet::ReengageInApp>(handle);
    } else {
      g_warning("sdkhost: the sdk made no re-engagement rules for this network space");
    }
  }
  std::scoped_lock lock(reengageMutex_);
  reengage_ = std::move(reengage);
}

std::shared_ptr<urnet::ConnectStartGate> SdkHost::StartGate() {
  std::scoped_lock lock(startGateMutex_);
  return startGate_;
}

void SdkHost::RenewStartGateLocked() {
  // requires mutex_ (networkSpace_). The space keeps one gate for its life, so
  // the same space gives the same gate back, and its latch outlives every
  // device the daemon's sessions bind.
  std::shared_ptr<urnet::ConnectStartGate> gate;
  if (networkSpace_) {
    try {
      gate = std::make_shared<urnet::ConnectStartGate>(networkSpace_->getConnectStartGate());
    } catch (const std::exception& e) {
      g_warning("sdkhost: the sdk gave no start gate for this network space: %s", e.what());
    }
  }
  std::scoped_lock lock(startGateMutex_);
  startGate_ = std::move(gate);
}

void SdkHost::RenewSignInSpaceLocked() {
  std::shared_ptr<urnet::NetworkSpace> space;
  if (spaceManager_ && networkSpace_) {
    try {
      space = std::make_shared<urnet::NetworkSpace>(
          spaceManager_->getNetworkSpace(networkSpace_->getKey()));
    } catch (const std::exception& e) {
      g_warning("sdkhost: the sign-in buttons have no network space: %s", e.what());
    }
  }
  std::scoped_lock lock(signInSpaceMutex_);
  signInSpace_ = std::move(space);
}

// ---- the tray menu's network rows (NetworkMenuPresentation.hpp) -------------
//
// See NetworkMenuOpened in the header. The decisions are the sdk's
// (NetworkMenuViewController): what is listed and in what order, what a row
// copies, and when the network is read. These run on the main loop. They take
// networkMenuMutex_, and reach the Api, mutex_'s, only when mutex_ is free
// (OpenNetworkMenuController); the rows belong to one signed-in session
// (sidecar DESIGN-UI.md D1 to D3), and every change of it closes the
// controller (ResetTrayNetworkMenu).

void SdkHost::NetworkMenuOpened() {
  networkMenuOpen_ = true;
  // signed out, or a session the menu no longer belongs to: no rows, and no
  // controller left from the last account
  if (!IsLoggedIn() || !trayMenuEpoch_ || !TrayNetworkMenuAuthCurrent(*trayMenuEpoch_)) {
    CloseNetworkMenu();
    return;
  }
  OpenNetworkMenuController();
}

void SdkHost::OpenNetworkMenuController() {
  if (trayMenuStartRetry_) {
    g_source_remove(trayMenuStartRetry_);
    trayMenuStartRetry_ = 0;
  }
  if (!networkMenuOpen_ || !trayMenuEpoch_ || !TrayNetworkMenuAuthCurrent(*trayMenuEpoch_)) return;
  bool opened = false;
  try {
    // The Api is mutex_'s, and a connection command holds mutex_ through its
    // rpcs: the main loop never waits on it. Creating the controller makes no
    // request; while a command holds the lock the rows read Loading, and the
    // controller opens a moment later.
    std::unique_lock apiLock(mutex_, std::try_to_lock);
    if (!apiLock.owns_lock()) {
      if (trayMenuSettings_.controllerRetryMs > 0) {
        trayMenuStartRetry_ = g_timeout_add(
            trayMenuSettings_.controllerRetryMs, +[](gpointer user) -> gboolean {
              auto& host = *static_cast<SdkHost*>(user);
              host.trayMenuStartRetry_ = 0;
              host.OpenNetworkMenuController();
              return G_SOURCE_REMOVE;
            }, this);
      }
      return;
    }
    if (!api_ || !localState_) return;
    const uint64_t apiHandle = api_->handle();
    std::scoped_lock lock(networkMenuMutex_);
    // the network space changed, and its Api with it: a controller on the new one
    if (networkMenuVc_ && networkMenuApi_ != apiHandle) {
      SetTrayMenuRefresher(this, {});
      networkMenuSub_.reset();
      networkMenuVc_->close();
      networkMenuVc_.reset();
    }
    if (!networkMenuVc_) {
      networkMenuVc_.emplace(api_->openNetworkMenuViewControllerWithDaemon(*localState_));
      networkMenuApi_ = apiHandle;
      // on an sdk thread: the listener carries no host pointer and only
      // marshals (TrayMenuChanged); on the main loop the handler hears it
      networkMenuSub_.emplace(urnet_network_menu_view_controller_add_network_menu_change_listener(
          networkMenuVc_->handle(), &TrayMenuChanged, nullptr));
      SetTrayMenuRefresher(this, [this] {
        if (onNetworkMenuChanged_) onNetworkMenuChanged_();
      });
      opened = true;
    }
    networkMenuVc_->menuOpened();
  } catch (const std::exception& e) {
    g_warning("sdkhost: the tray menu's network rows did not open: %s", e.what());
  }
  // the rows read Loading until now: read them again from the new controller
  if (opened && onNetworkMenuChanged_) onNetworkMenuChanged_();
}

void SdkHost::NetworkMenuClosed() {
  networkMenuOpen_ = false;
  if (trayMenuStartRetry_) {
    g_source_remove(trayMenuStartRetry_);
    trayMenuStartRetry_ = 0;
  }
  try {
    std::scoped_lock lock(networkMenuMutex_);
    if (networkMenuVc_) networkMenuVc_->menuClosed();
  } catch (const std::exception& e) {
    g_warning("sdkhost: the tray menu's network rows did not close: %s", e.what());
  }
}

void SdkHost::CloseNetworkMenu() {
  try {
    std::scoped_lock lock(networkMenuMutex_);
    if (!networkMenuVc_) return;
    SetTrayMenuRefresher(this, {});
    networkMenuSub_.reset();
    networkMenuVc_->close();
    networkMenuVc_.reset();
    networkMenuApi_ = 0;
  } catch (const std::exception& e) {
    g_warning("sdkhost: the tray menu's network controller did not close: %s", e.what());
  }
}

networkmenu::Snapshot SdkHost::NetworkMenu() {
  networkmenu::Snapshot plain;
  if (!IsLoggedIn()) return plain;
  // signed in, the rows show: Loading until the controller has read
  plain.active = true;
  std::optional<urnet::NetworkMenuSnapshot> snapshot;
  try {
    std::scoped_lock lock(networkMenuMutex_);
    if (!networkMenuVc_) return plain;
    snapshot = networkMenuVc_->getSnapshot();
  } catch (const std::exception& e) {
    // This runs inside a D-Bus method call or a main-loop idle, where an
    // exception would end the app: a readout that does not read is a failed
    // load instead.
    g_warning("sdkhost: the tray menu's network rows did not read: %s", e.what());
    snapshot.reset();
  }
  if (!snapshot) {
    plain.errorId = URNET_NETWORK_MENU_ERROR_LOAD_FAILED;
    return plain;
  }
  const auto deviceOf = [](const urnet::NetworkMenuDevice& device) {
    networkmenu::Device plainDevice;
    plainDevice.name = device.Name;
    plainDevice.platform = device.Platform;
    plainDevice.online = device.Online;
    plainDevice.paired = device.Paired;
    plainDevice.copyText = device.CopyText;
    return plainDevice;
  };
  if (snapshot->ThisDevice) {
    plain.hasThisDevice = true;
    plain.thisDevice = deviceOf(*snapshot->ThisDevice);
  }
  if (snapshot->Peers) {
    for (const urnet::NetworkMenuDevice& peer : *snapshot->Peers) plain.peers.push_back(deviceOf(peer));
  }
  plain.peerOverflowCount = snapshot->PeerOverflowCount;
  plain.loaded = snapshot->Loaded;
  plain.errorId = snapshot->ErrorId;
  plain.showPairDevice = snapshot->ShowPairDevice;
  plain.showSyncStatus = snapshot->ShowSyncStatus;
  plain.syncHolder = snapshot->SyncHolder;
  plain.syncOffline = snapshot->SyncOffline;
  plain.syncWaitingCount = snapshot->SyncWaitingCount;
  plain.listenersState = snapshot->ListenersState;
  if (snapshot->ListenerGroups) {
    for (const urnet::NetworkMenuListenerGroup& group : *snapshot->ListenerGroups) {
      networkmenu::ListenerGroup plainGroup;
      plainGroup.deviceName = group.DeviceName;
      plainGroup.thisDevice = group.ThisDevice;
      plainGroup.badge = group.Badge;
      plainGroup.reviewInApp = group.ReviewInApp;
      if (group.Entries) {
        for (const urnet::NetworkMenuListenerEntry& entry : *group.Entries) {
          networkmenu::ListenerEntry plainEntry;
          plainEntry.kind = entry.Kind;
          plainEntry.address = entry.Address;
          plainEntry.description = entry.ListenerDescription;
          plainEntry.badge = entry.Badge;
          plainEntry.rule = entry.Rule;
          plainEntry.copyText = entry.CopyText;
          plainGroup.entries.push_back(std::move(plainEntry));
        }
      }
      plain.listenerGroups.push_back(std::move(plainGroup));
    }
  }
  plain.listenerOverflowCount = snapshot->ListenerOverflowCount;
  plain.programsState = snapshot->ProgramsState;
  plain.programOverflowCount = snapshot->ProgramOverflowCount;
  plain.threadsState = snapshot->ThreadsState;
  plain.threadQuestions = snapshot->ThreadQuestions;
  plain.threadWork = snapshot->ThreadWork;
  plain.threadProblems = snapshot->ThreadProblems;
  plain.threadAmber = snapshot->ThreadAmber;
  plain.threadVersion = snapshot->ThreadVersion;
  plain.threadKept = snapshot->KeptId;
  plain.threadNothingLeft = snapshot->NothingLeft;
  if (snapshot->Programs) {
    for (const urnet::NetworkMenuProgram& program : *snapshot->Programs) {
      networkmenu::Program row;
      row.id = program.ProgramId;
      row.name = program.Name;
      row.busy = program.Busy;
      row.needsYouCount = program.NeedsYouCount;
      row.progressKind = program.ProgressKind;
      row.finished = program.ProgressFinished;
      row.failed = program.ProgressFailed;
      row.open = program.ProgressOpen;
      row.total = program.ProgressTotal;
      row.unit = program.ProgressUnit;
      row.done24h = program.ProgressDone24h;
      row.hasDone24h = program.HasProgressDone24h;
      row.timeLeftSeconds = program.TimeLeftSeconds;
      row.hasTimeLeft = program.HasTimeLeft;
      row.ended = program.Ended;
      if (program.Counts) row.counts = RunCountsOf(*program.Counts);
      plain.programs.push_back(std::move(row));
    }
  }
  return plain;
}

bool SdkHost::IsLoggedIn() {
  // A sign-out is the answer at once: the stored jwt outlives it until the
  // queued logout tail clears the local state (Logout). No lock: both halves are
  // atomics, so the main loop never waits here on a command holding mutex_.
  return !signedOut_.load() && hasClientJwt_.load();
}

void SdkHost::SetAuthStateHandler(AuthStateHandler h) {
  onAuth_ = [this, handler = std::move(h)](bool signedIn, uint64_t epoch) {
    if (AuthEpochCurrent(epoch)) {
      ResetTrayNetworkMenu(signedIn ? std::optional<uint64_t>(epoch) : std::nullopt);
    }
    if (handler) handler(signedIn, epoch);
  };
}

void SdkHost::SetNetworkMenuSessionHandler(std::function<void(std::optional<uint64_t>)> session) {
  networkMenuSession_ = std::move(session);
  ResetTrayNetworkMenu(IsLoggedIn() ? std::optional<uint64_t>(signInEpoch_.load()) : std::nullopt);
}

urnet::Sidecar SdkHost::OpenDesktopSidecar(uint64_t epoch) {
  urnet::Api api;
  urnet::LocalState local;
  {
    std::scoped_lock lock(mutex_);
    if (!AuthEpochCurrent(epoch) || !IsLoggedIn() || !networkSpace_ || !asyncLocalState_) return {};
    api = networkSpace_->getApi();
    local = asyncLocalState_->getLocalState();
  }
  auto owner = api.openDesktopSidecar(local);
  if (!AuthEpochCurrent(epoch) || !IsLoggedIn()) {
    if (owner) owner.close();
    return {};
  }
  return owner;
}

namespace {

// Where the AppImage and the Flatpak ship what the sidecar daemon runs besides itself:
// ur-engine, for local models, and go-apps, the compiler of a person's Go app
// (packaging/lib/common.sh stage_app_helpers). Beside the program that runs and never
// from the environment, which is not to name a program. "" where there is none, as in a
// build tree.
std::string SidecarHelperDirectory() {
  const std::string programs = ExecutableDir();
  if (programs.empty()) return {};
  gchar* path = g_canonicalize_filename("../lib/urnetwork", programs.c_str());
  std::string directory = path;
  g_free(path);
  return g_file_test(directory.c_str(), G_FILE_TEST_IS_DIR) ? directory : std::string();
}

}  // namespace

void SdkHost::StartDesktopLocked() {
  if (desktop_) return;
  // Burner, Bot and Storage run in this process: the app starts no `ur` (sidecar
  // owner decisions 1226 and 1227)
  urnet::SidecarDesktopHostSettings settings;
  if (const auto defaults = urnet::defaultSidecarDesktopHostSettings()) settings = *defaults;
  if (const std::string helpers = SidecarHelperDirectory(); !helpers.empty()) {
    if (!settings.daemon) settings.daemon = urnet::SidecarDaemonSettings{};
    settings.daemon->in_app = true;
    settings.daemon->helper_directory = helpers;
  }
#ifdef UR_DEVELOPER_SHELL
  settings.developer_switch_allowed = true;
#endif
  // no presence signer: on Linux the daemon's own authenticator holds the key
  auto host = std::make_shared<urnet::SidecarDesktopHost>(urnet::newSidecarDesktopHost(settings, {}));
  if (!*host) return;
  // The page of a sign-in that ur runs, on one of the sdk's threads. Without it no service,
  // cloud or plan can be connected.
  host->setPageOpener(
      [](const std::string& url) { return !url.empty() && ext_launch::OpenSignInPage(url); });
  // the notices come in the person's language
  host->setLocale(ClientEventLocale());
  host->setNetworkSpace(*networkSpace_);
  desktop_ = std::move(host);
}

urnet::Api SdkHost::ApiFor(uint64_t epoch) {
  std::scoped_lock lock(mutex_);
  if (!AuthEpochCurrent(epoch) || !IsLoggedIn() || !networkSpace_) return {};
  return networkSpace_->getApi();
}

urnet::Api SdkHost::ApiInUse() {
  std::scoped_lock lock(mutex_);
  return networkSpace_ ? networkSpace_->getApi() : urnet::Api();
}

bool SdkHost::TrayNetworkMenuAuthCurrent(uint64_t epoch) {
  return trayMenuEpoch_ == epoch && AuthEpochCurrent(epoch) && IsLoggedIn();
}

void SdkHost::ResetTrayNetworkMenu(std::optional<uint64_t> epoch) {
  // the opening was the old session's: the tray opens the menu again for the new one
  networkMenuOpen_ = false;
  if (trayMenuStartRetry_) {
    g_source_remove(trayMenuStartRetry_);
    trayMenuStartRetry_ = 0;
  }
  CloseNetworkMenu();
  trayMenuEpoch_ = epoch;
  if (networkMenuSession_) networkMenuSession_(epoch);
}

// ---- auth (mirrors the Windows SdkHost) -----------------------------------

uint64_t SdkHost::CaptureAuthEpoch() {
  std::scoped_lock lock(authStateMutex_);
  const uint64_t attempt = accountSignIn_.load();
  // one for the account's pages starts no session that a sign-out would end
  if (attempt == 0) authAttemptSinceLogout_ = true;
  return account_sign_in::WithAttempt(signInEpoch_.load(), attempt);
}

// Account discovery for the email-first login flow (Windows SdkHost::StartLogin,
// macOS LoginInitialViewModel + UrApiService.authLogin): authLogin{user_auth}
// answers with the sign-in methods the auth is registered under. password ->
// the password step; another method only (e.g. SSO) -> IncorrectAuth with the
// allowed list; nothing -> Create (sign-up).
void SdkHost::StartLogin(const std::string& userAuth, std::function<void(LoginRouting)> done) {
  const uint64_t authEpoch = CaptureAuthEpoch();
  urnet::AuthLoginArgs args;
  args.user_auth = userAuth;
  api_->authLogin(args, [this, userAuth, done, authEpoch](std::optional<urnet::AuthLoginResult> result,
                                               std::optional<std::string> err) {
    LoginRouting routing;  // route defaults to Error
    routing.userAuth = userAuth;
    if (!AuthEpochCurrent(authEpoch)) { routing.error = "superseded by signing out"; done(routing); return; }
    NoteApiError(err);
    if (err || !result) {
      const AuthResult failed = err ? SignInCallErrored(*err) : SignInCallFailed("no result");
      routing.error = failed.error;
      routing.refusalText = failed.refusalText;
      routing.apiErrorKind = failed.apiErrorKind;
      routing.retryAfterMillis = failed.retryAfterMillis;
      routing.signInFailureKind = failed.signInFailureKind;
      done(routing);
      return;
    }
    if (result->user_auth && !result->user_auth->empty()) {
      routing.userAuth = *result->user_auth;  // the normalized echo
    }
    if (result->error && team_sign_in::Required(result->error->code)) {
      const AuthResult refused = TeamRequired();
      routing.error = refused.error;
      routing.refusalText = refused.refusalText;
      done(routing);
      return;
    }
    // the account's cap of active sessions: the screen says where to sign
    // sessions out (SessionLimitNotice.hpp), not the server's words
    if (result->error && session_limit::Refused(result->error->code)) {
      routing.error = result->error->message;
      routing.sessionLimit = true;
      done(routing);
      return;
    }
    if (result->error && !result->error->message.empty()) {
      // the server's words for the screen (SignInRefused)
      const AuthResult refused = SignInRefused(result->error->message);
      routing.error = refused.error;
      routing.refusalText = refused.refusalText;
      done(routing);
      return;
    }
    // a jwt straight from discovery (not the user-auth path, but handle it)
    if (result->network && !result->network->by_jwt.empty()) {
      RegisterOwnSignIn(result->network->by_jwt, [done](AuthResult r) {
        LoginRouting routed;
        routed.route = r.ok ? LoginRoute::Login : LoginRoute::Error;
        routed.error = r.error;
        routed.refusalText = r.refusalText;
        routed.clientLimitPrompt = r.clientLimitPrompt;
        routed.sessionLimit = r.sessionLimit;
        done(routed);
      }, authEpoch);
      return;
    }
    if (result->auth_allowed && !result->auth_allowed->empty()) {
      const auto& allowed = *result->auth_allowed;
      if (std::find(allowed.begin(), allowed.end(), "password") != allowed.end()) {
        routing.route = LoginRoute::Password;
      } else {
        // the account exists under another sign-in method (e.g. a wallet)
        routing.route = LoginRoute::IncorrectAuth;
        for (const auto& method : allowed) {
          if (!routing.authAllowed.empty()) routing.authAllowed += ", ";
          routing.authAllowed += method;
        }
      }
      done(routing);
      return;
    }
    // unknown user auth: create a new network
    routing.route = LoginRoute::Create;
    done(routing);
  });
}

void SdkHost::LoginWithPassword(const std::string& userAuth, const std::string& password,
                                std::function<void(AuthResult)> done) {
  const uint64_t authEpoch = CaptureAuthEpoch();
  urnet::AuthLoginWithPasswordArgs args;
  args.user_auth = userAuth;
  args.password = password;
  // an unverified account gets a NUMERIC code (the verify page's OTP entry),
  // matching the apple LoginPasswordViewModel
  args.verify_otp_numeric = true;
  api_->authLoginWithPassword(args, [this, done, authEpoch](std::optional<urnet::AuthLoginWithPasswordResult> result,
                                                 std::optional<std::string> err) {
    if (!AuthEpochCurrent(authEpoch)) { done({false, false, "superseded by signing out"}); return; }
    NoteApiError(err);
    if (err) { done(SignInCallErrored(*err)); return; }
    if (!result) { done(SignInCallFailed("no result")); return; }
    if (result->error && team_sign_in::Required(result->error->code)) { done(TeamRequired()); return; }
    // the account's cap of active sessions: not an incorrect password
    if (result->error && session_limit::Refused(result->error->code)) {
      AuthResult refused = SignInRefused(result->error->message);
      refused.sessionLimit = true;
      done(refused);
      return;
    }
    if (result->error && !result->error->message.empty()) { done(SignInRefused(result->error->message)); return; }
    if (result->verification_required) {
      done(VerificationRequired(result->verification_required->send_error));
      return;
    }
    if (result->network && result->network->by_jwt) {
      RegisterOwnSignIn(*result->network->by_jwt, done, authEpoch);
      return;
    }
    done(SignInCallFailed("login returned no network"));
  });
}

void SdkHost::LoginWithCode(const std::string& authCode, std::function<void(AuthResult)> done) {
  const uint64_t authEpoch = CaptureAuthEpoch();
  urnet::AuthCodeLoginArgs args;
  args.auth_code = authCode;
  api_->authCodeLogin(args, [this, done, authEpoch](std::optional<urnet::AuthCodeLoginResult> result,
                                         std::optional<std::string> err) {
    if (!AuthEpochCurrent(authEpoch)) { done({false, false, "superseded by signing out"}); return; }
    NoteApiError(err);
    if (err) { done(SignInCallErrored(*err)); return; }
    if (!result) { done(SignInCallFailed("no result")); return; }
    // the account's cap of active sessions (a code sign-in is a session of its own)
    if (result->error && session_limit::Refused(result->error->code)) {
      AuthResult refused = SignInRefused(result->error->message);
      refused.sessionLimit = true;
      done(refused);
      return;
    }
    if (result->error && !result->error->message.empty()) { done(SignInRefused(result->error->message)); return; }
    if (!result->by_jwt.empty()) { RegisterNetworkClient(result->by_jwt, done, authEpoch); return; }
    done(SignInCallFailed("code login returned no jwt"));
  });
}

namespace {
// lowercase, trimmed, single-spaced — the normalization every client applies
// before sending a seedphrase, so a phrase pasted with newlines or double
// spaces authenticates (windows SdkHost / macOS LoginSeedphraseViewModel).
std::string NormalizeSeedphrase(const std::string& raw) {
  std::string out;
  out.reserve(raw.size());
  bool pendingSpace = false;
  for (unsigned char c : raw) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      pendingSpace = !out.empty();
      continue;
    }
    if (pendingSpace) {
      out.push_back(' ');
      pendingSpace = false;
    }
    out.push_back(static_cast<char>(std::tolower(c)));
  }
  return out;
}
}  // namespace

void SdkHost::LoginWithSeedphrase(const std::string& seedphrase,
                                  std::function<void(AuthResult)> done) {
  const uint64_t authEpoch = CaptureAuthEpoch();
  urnet::AuthLoginArgs args;
  args.seedphrase = NormalizeSeedphrase(seedphrase);
  // NOTE: nothing on any path below may echo the args — an error log that
  // included the request would put the credential in a file on disk.
  api_->authLogin(args, [this, done, authEpoch](std::optional<urnet::AuthLoginResult> result,
                                     std::optional<std::string> err) {
    if (!AuthEpochCurrent(authEpoch)) { done({false, false, "superseded by signing out"}); return; }
    NoteApiError(err);
    if (err) { done(SignInCallErrored(*err)); return; }
    if (!result) { done(SignInCallFailed("no result")); return; }
    if (result->error && team_sign_in::Required(result->error->code)) { done(TeamRequired()); return; }
    // the account's cap of active sessions: not a wrong phrase
    if (result->error && session_limit::Refused(result->error->code)) {
      AuthResult refused = SignInRefused(result->error->message);
      refused.sessionLimit = true;
      done(refused);
      return;
    }
    if (result->error && !result->error->message.empty()) {
      // a wrong phrase is a form error, not a session error
      done(SignInRefused(result->error->message));
      return;
    }
    if (result->network && !result->network->by_jwt.empty()) {
      RegisterOwnSignIn(result->network->by_jwt, done, authEpoch);
      return;
    }
    done({false, false, "seedphrase login returned no network"});
  });
}

void SdkHost::CreateInstantAccount(const std::string& referralCode,
                                   std::function<void(InstantAccount)> done) {
  const uint64_t authEpoch = CaptureAuthEpoch();
  // NO user_auth, password, auth_jwt or wallet_auth: that combination is what
  // makes the server mint a seedphrase-secured network and return the phrase.
  urnet::NetworkCreateArgs args;
  ApplySignupPreferences(args);
  args.terms = true;  // the form's button is gated on the terms consent
  if (!referralCode.empty()) args.referral_code = referralCode;
  api_->networkCreate(args, [this, done, authEpoch](std::optional<urnet::NetworkCreateResult> result,
                                         std::optional<std::string> err) {
    InstantAccount out;
    if (!AuthEpochCurrent(authEpoch)) { out.error = "superseded by signing out"; if (done) done(out); return; }
    NoteApiError(err);
    if (err || !result) {
      const AuthResult failed = err ? SignInCallErrored(*err) : SignInCallFailed("no result");
      out.error = failed.error;
      out.refusalText = failed.refusalText;
      out.apiErrorKind = failed.apiErrorKind;
      out.retryAfterMillis = failed.retryAfterMillis;
      if (done) done(out);
      return;
    }
    // the account's cap of active sessions
    if (result->error && session_limit::Refused(result->error->code)) {
      out.error = result->error->message;
      out.sessionLimit = true;
      if (done) done(out);
      return;
    }
    if (result->error && !result->error->message.empty()) {
      // the server's words for the screen (SignInRefused)
      const AuthResult refused = SignInRefused(result->error->message);
      out.error = refused.error;
      out.refusalText = refused.refusalText;
      if (done) done(out);
      return;
    }
    if (result->verification_required) {
      // an instant account carries no user auth: nothing could take a code
      out.error = "the server asked to verify an account with no user auth";
      if (done) done(out);
      return;
    }
    if (!result->seedphrase || result->seedphrase->empty()) {
      // Refuse to register: a network whose only credential never reached the
      // user is an account nobody can ever get back into.
      out.error = "instant account returned no seedphrase";
      if (done) done(out);
      return;
    }
    if (!result->network || !result->network->by_jwt || result->network->by_jwt->empty()) {
      out.error = "instant account returned no network";
      if (done) done(out);
      return;
    }
    {
      std::scoped_lock lock(mutex_);
      if (!AuthEpochCurrent(authEpoch)) {
        out.error = "superseded by signing out";
      } else {
        pendingInstantJwt_ = *result->network->by_jwt;
        pendingInstantAuthEpoch_ = authEpoch;
      }
    }
    if (!out.error.empty()) { if (done) done(out); return; }
    // The account exists from here: its sign-in is saved now, before the
    // phrase is confirmed (owner decision 10), so a quit, a crash or a failed
    // client step leaves it to finish (FinishSigningIn), never to create
    // again. The phrase itself is never written.
    SaveSignIn(*result->network->by_jwt, authEpoch);
    out.ok = true;
    out.seedphrase = *result->seedphrase;
    if (done) done(out);
  });
}

void SdkHost::ConfirmInstantAccount(std::function<void(AuthResult)> done) {
  std::string jwt;
  uint64_t authEpoch = 0;
  {
    std::scoped_lock lock(mutex_);
    if (!pendingInstantJwt_) {
      if (done) done({false, false, "no instant account is pending"});
      return;
    }
    jwt = *pendingInstantJwt_;
    authEpoch = pendingInstantAuthEpoch_;
    pendingInstantJwt_.reset();
  }
  RegisterOwnSignIn(jwt, done, authEpoch);
}

void SdkHost::DiscardInstantAccount() {
  std::scoped_lock lock(mutex_);
  pendingInstantJwt_.reset();
}

// ---- Advanced Mode (the windows D5 standing-state contract) -----------------

bool SdkHost::CurrentAdvancedMode() {
  if (!advancedModeLoaded_) {
    advancedMode_.store(prefs::Get<bool>("advanced_mode", false), std::memory_order_release);
    advancedModeLoaded_ = true;
  }
  return advancedMode_.load(std::memory_order_acquire);
}

void SdkHost::SetAdvancedMode(bool on) {
  // persist FIRST, publish second: a crash between the two must lose the
  // publish, never the preference
  prefs::Set("advanced_mode", on);
  advancedMode_.store(on, std::memory_order_release);
  advancedModeLoaded_ = true;
  if (onAdvancedMode_) onAdvancedMode_(on);
}

void SdkHost::SetAdvancedModeHandler(std::function<void(bool)> h) {
  onAdvancedMode_ = std::move(h);
}

void SdkHost::RefreshAdvancedMode() {
  if (onAdvancedMode_) onAdvancedMode_(CurrentAdvancedMode());
}

// ---- Appearance (owner 2026-12-07) -------------------------------------------

theme::Appearance SdkHost::CurrentAppearance() {
  return theme::ParseAppearance(
      ReadOnMain<std::string>("CurrentAppearance", [&]() -> std::string {
        // no local state yet (the launch's first frame): the default, dark
        return localState_ ? localState_->getAppearance()
                           : std::string(theme::AppearanceName(theme::kDefaultAppearance));
      }));
}

void SdkHost::SetAppearance(theme::Appearance appearance) {
  const std::string name = theme::AppearanceName(appearance);
  // the main loop's reads answer the tap at once; the write queues behind the
  // commands, which may hold mutex_ across a daemon rpc
  KeepOnMain<std::string>("CurrentAppearance", name);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, name] {
    std::scoped_lock lock(mutex_);
    if (!localState_) return;
    try {
      localState_->setAppearance(name);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] setAppearance failed: %s\n", e.what());
    }
  });
  // the theme follows the tap, not the queue
  RefreshAppearance();
}

void SdkHost::SetAppearanceHandler(std::function<void(theme::Appearance)> handler) {
  onAppearance_ = std::move(handler);
}

void SdkHost::RefreshAppearance() {
  if (onAppearance_) onAppearance_(CurrentAppearance());
}

void SdkHost::AdoptAppearanceLocalStateLocked() {
  // requires mutex_
  appearanceSub_.reset();
  advancedSub_.reset();
  if (localState_) {
    // a signal only: the main loop reads the value again
    appearanceSub_.emplace(localState_->addAppearanceChangeListener(
        [this](std::string) { PostToMain([this] { RefreshAppearance(); }); }));
    // and the advanced settings, which the same local state keeps
    advancedSub_.emplace(localState_->addAdvancedProviderSettingsChangeListener(
        [this] { EmitDrawerEvent(DrawerEvent::AdvancedSettings); }));
  }
  // a space keeps its own appearance; at the launch no handler is bound yet
  PostToMain([this] { RefreshAppearance(); });
}

// ---- Advanced provider settings (owner 2026-12-07; sdk b01066b9) -------------

bool SdkHost::CanBeFixedIpBackup(const urnet::ConnectLocation& location) {
  return urnet::canBeFixedIpBackup(location);
}

void SdkHost::SetConnectOptions(const std::string& windowType, bool fixedIp, bool allowDirect) {
  // The built profile answers the main loop's reads once it is saved; until
  // then the window's drawer events wait for the queue to settle, so the
  // options never read back an older profile over the one being built. Only
  // the last build asked for answers them: an earlier one, saved while a
  // later one waits, would show the options as they no longer stand.
  const uint64_t generation = ++connectOptionsGeneration_;
  auto built = std::make_shared<std::optional<urnet::PerformanceProfile>>();
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, windowType, fixedIp, allowDirect, built] {
        std::scoped_lock lock(mutex_);
        // a sign-out's wipe of the account's settings tells the advanced
        // settings' listeners too: the leaving account's options are never
        // saved over it
        if (!localState_ || signedOut_.load()) return;
        // built with the advanced settings and saved to local state in one step
        // of the sdk's, so a change of them made meanwhile is never saved over
        // (DeviceLocal does not persist the profile itself), then applied live
        std::optional<urnet::PerformanceProfile> profile;
        try {
          profile = localState_->saveConnectOptionsPerformanceProfile(windowType, fixedIp, allowDirect);
        } catch (const std::exception& e) {
          std::fprintf(stderr, "[sdk] saveConnectOptionsPerformanceProfile failed: %s\n", e.what());
          return;
        }
        if (device_) device_->setPerformanceProfile(profile);
        *built = std::move(profile);
      },
      [this, built, generation] {
        if (*built && generation == connectOptionsGeneration_) {
          KeepOnMain<std::optional<urnet::PerformanceProfile>>("GetPerformanceProfile", *built);
        }
      });
}

void SdkHost::TurnOffPostQuantum() {
  RunCommand(ConnectCommandQueue::Kind::Device, [this] {
    std::scoped_lock lock(mutex_);
    if (!localState_ || signedOut_.load()) return;
    try {
      localState_->setPostQuantumEncryption(false);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] setPostQuantumEncryption failed: %s\n", e.what());
    }
  });
}

bool SdkHost::IsFixedIpProfile(const std::optional<urnet::PerformanceProfile>& profile) {
  return urnet::isFixedIpPerformanceProfile(profile);
}

bool SdkHost::CanUseFixedIp(const std::string& windowType) {
  return urnet::canUseFixedIp(windowType);
}

void SdkHost::OpenAdvancedPanelLocked() {
  if (advancedPanelVc_ || (!device_ && (!api_ || !localState_))) return;
  // with no device it is over the space's saved settings, which the next
  // device takes, so they can be changed before a connect
  advancedPanelStored_ = !device_;
  // its first snapshot is loaded as it opens, with the stored settings, their
  // bounds and the chips (the row and the editor draw it at once, at the
  // presentation's DeviceLifecycle); it asks the api for nothing until the
  // editor's picker wants the carriers
  advancedPanelVc_ = device_ ? device_->openAdvancedSettingsViewController()
                             : api_->openAdvancedSettingsViewController(*localState_);
  // AdvancedSettingsChanged(snapshot): the row and the editor read the
  // snapshot again on the main loop (AdvancedPanel)
  advancedPanelSub_.emplace(advancedPanelVc_->addListener(
      [this](std::optional<urnet::AdvancedSettingsSnapshot>) { EmitDrawerEvent(DrawerEvent::AdvancedPanel); }));
  // no presentation tells of this one
  if (advancedPanelStored_) EmitDrawerEvent(DrawerEvent::AdvancedPanel);
}

void SdkHost::CloseAdvancedPanelLocked() {
  // the listener goes first, so nothing fires for a controller being closed
  advancedPanelSub_.reset();
  if (advancedPanelVc_) advancedPanelVc_->close();
  advancedPanelVc_.reset();
  advancedPanelStored_ = false;
}

urnet::AdvancedSettingsSnapshot SdkHost::AdvancedPanel() {
  return ReadOnMain<urnet::AdvancedSettingsSnapshot>(
      "AdvancedPanel", [&]() -> urnet::AdvancedSettingsSnapshot {
        if (!advancedPanelVc_) return {};
        return advancedPanelVc_->getSnapshot().value_or(urnet::AdvancedSettingsSnapshot{});
      });
}

void SdkHost::AdvancedPanelAction(
    std::function<void(const urnet::AdvancedSettingsViewController&)> action) {
  if (!action) return;
  RunCommand(ConnectCommandQueue::Kind::Device, [this, action] {
    std::scoped_lock lock(mutex_);
    if (advancedPanelVc_) action(*advancedPanelVc_);
  });
}

void SdkHost::OpenOptimizeLocked() {
  if (!device_ || optimizeVc_) return;
  optimizeVc_ = device_->openOptimizeViewController();
  // OptimizeChanged(snapshot): the row draws what was told on the main loop
  // (Optimize), so a command in flight never leaves it a step behind
  const uint64_t bind = toldOptimize_.Bind();
  optimizeSub_.emplace(
      optimizeVc_->addListener([this, bind](std::optional<urnet::OptimizeSnapshot> snapshot) {
        if (!snapshot) return;
        toldOptimize_.Tell(bind, std::move(*snapshot));
        EmitDrawerEvent(DrawerEvent::Optimize);
      }));
}

void SdkHost::CloseOptimizeLocked() {
  // the listener goes first, so nothing fires for a controller being closed;
  // a run goes on in the device
  optimizeSub_.reset();
  toldOptimize_.Drop();
  if (optimizeVc_) optimizeVc_->close();
  optimizeVc_.reset();
}

urnet::OptimizeSnapshot SdkHost::Optimize() {
  return toldOptimize_.LastOr([this] {
    return ReadOnMain<urnet::OptimizeSnapshot>("Optimize", [&]() -> urnet::OptimizeSnapshot {
      if (!optimizeVc_) return {};
      return optimizeVc_->getSnapshot().value_or(urnet::OptimizeSnapshot{});
    });
  });
}

void SdkHost::StartOptimize() {
  RunCommand(ConnectCommandQueue::Kind::Device, [this] {
    std::scoped_lock lock(mutex_);
    if (optimizeVc_) optimizeVc_->optimize();
  });
}

// ---- split tunnel (sdk SPLIT-TUNNEL.md) ----------------------------------------
// With no device the two screens' controllers are the space's, over its stored
// rules, open from the space's first read on. While a device is there they and
// the launcher adapter open with the presentation and close with it. Their
// listeners only tell the handler; the screens read the snapshots again on the
// main loop. The adapter's plans, or with no device the stored rules' plan,
// reach the main loop, where the copies are made to follow them.

urnet::SplitTunnelCapabilities SdkHost::SplitCapabilitiesLocked() const {
  auto capabilities = urnet::newSplitTunnelCapabilities(urnet::SplitPlatformLinux, 0)
                          .value_or(urnet::SplitTunnelCapabilities{});
  // the daemon's answer (its nftables probe) and this GUI's own: an app rule
  // takes effect only through a launcher, which needs urnetwork-exclude and
  // the unified hierarchy here
  if (!launchers::HostCanExcludeApps()) {
    capabilities.AppSplitAvailability = urnet::SplitAvailabilityUnavailable;
    capabilities.AppSplitUnavailableReason = appsplit::ToString(appsplit::Reason::NotCgroupV2);
  } else if (appSplitState_.availability == appsplit::Availability::Available) {
    capabilities.AppSplitAvailability = urnet::SplitAvailabilityAvailable;
  } else if (appSplitState_.availability == appsplit::Availability::Unavailable) {
    capabilities.AppSplitAvailability = urnet::SplitAvailabilityUnavailable;
    capabilities.AppSplitUnavailableReason = appsplit::ToString(appSplitState_.reason);
  }
  // URnetwork itself is always outside its own tunnel
  capabilities.SelfAppIds = urnet::StringList{exclude::kOwnDesktopId};
  return capabilities;
}

void SdkHost::OpenSplitTunnelLocked() {
  if (!device_ || splitSource_ == SplitTunnelSource::Device) return;
  // the device keeps the rules in memory: the stored rules' controllers go
  CloseSplitTunnelLocked();
  splitSource_ = SplitTunnelSource::Device;
  const urnet::SplitTunnelCapabilities capabilities = SplitCapabilitiesLocked();
  splitRulesVc_ = device_->openSplitRulesViewController();
  splitRulesVc_->setCapabilities(capabilities);
  splitRulesSub_.emplace(splitRulesVc_->addListener(
      [this](std::optional<urnet::SplitRulesSnapshot>) { EmitDrawerEvent(DrawerEvent::SplitRules); }));
  appSplitVc_ = device_->openAppSplitViewController();
  appSplitVc_->setCapabilities(capabilities);
  if (installedApps_) appSplitVc_->setInstalledApps(installedApps_);
  appSplitSub_.emplace(appSplitVc_->addListener(
      [this](std::optional<urnet::AppSplitSnapshot>) { EmitDrawerEvent(DrawerEvent::AppSplit); }));
  // the adapter: the current plan at once, then each change, on an sdk thread
  splitEnforcement_ = device_->openSplitTunnelEnforcement();
  splitEnforcement_->setCapabilities(capabilities);
  splitEnforcement_->setAdapter([this](std::optional<urnet::SplitTunnelPlan> plan) {
    if (!plan) return;
    PostToMain([this, plan = std::move(*plan)] { ReconcileLaunchers(plan); });
  });
  // the screens read the device's snapshots
  EmitDrawerEvent(DrawerEvent::SplitRules);
  EmitDrawerEvent(DrawerEvent::AppSplit);
}

void SdkHost::OpenStoredSplitTunnelLocked() {
  if (device_ || !localState_ || splitSource_ != SplitTunnelSource::None) return;
  // the pre-sdk launcher copies come in first, as before a device (dropped
  // while signed out; a sign-in reopens these)
  MigrateSplitTunnelRulesLocked();
  try {
    const urnet::SplitTunnelCapabilities capabilities = SplitCapabilitiesLocked();
    splitRulesVc_ = localState_->openSplitRulesViewController();
    splitRulesVc_->setCapabilities(capabilities);
    splitRulesSub_.emplace(splitRulesVc_->addListener([this](std::optional<urnet::SplitRulesSnapshot>) {
      EmitDrawerEvent(DrawerEvent::SplitRules);
    }));
    appSplitVc_ = localState_->openAppSplitViewController();
    appSplitVc_->setCapabilities(capabilities);
    if (installedApps_) appSplitVc_->setInstalledApps(installedApps_);
    // a write tells this inline, under mutex_: the copies follow on the main
    // loop, the plan read behind the commands
    appSplitSub_.emplace(appSplitVc_->addListener([this](std::optional<urnet::AppSplitSnapshot>) {
      EmitDrawerEvent(DrawerEvent::AppSplit);
      PostToMain([this] { ReconcileStoredLaunchers(); });
    }));
  } catch (const std::exception& e) {
    g_warning("sdkhost: the split rules could not be opened: %s", e.what());
    CloseSplitTunnelLocked();
    return;
  }
  splitSource_ = SplitTunnelSource::Stored;
  EmitDrawerEvent(DrawerEvent::SplitRules);
  EmitDrawerEvent(DrawerEvent::AppSplit);
}

void SdkHost::ReopenStoredSplitTunnelLocked() {
  if (splitSource_ == SplitTunnelSource::Stored) CloseSplitTunnelLocked();
  OpenStoredSplitTunnelLocked();
}

void SdkHost::ReconcileStoredLaunchers() {
  auto plan = std::make_shared<std::optional<urnet::SplitTunnelPlan>>();
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, plan] {
        std::scoped_lock lock(mutex_);
        if (splitSource_ != SplitTunnelSource::Stored || !localState_) return;
        *plan = urnet::newSplitTunnelPlan(localState_->getBlockActionOverrides(),
                                          SplitCapabilitiesLocked());
      },
      [this, plan] {
        if (*plan) ReconcileLaunchers(**plan);
      });
}

void SdkHost::ApplySplitCapabilitiesLocked() {
  const urnet::SplitTunnelCapabilities capabilities = SplitCapabilitiesLocked();
  if (splitRulesVc_) splitRulesVc_->setCapabilities(capabilities);
  if (appSplitVc_) appSplitVc_->setCapabilities(capabilities);
  if (splitEnforcement_) splitEnforcement_->setCapabilities(capabilities);
}

void SdkHost::CloseSplitTunnelLocked() {
  // the listeners go first, so nothing fires for a controller being closed
  splitRulesSub_.reset();
  appSplitSub_.reset();
  if (splitEnforcement_) splitEnforcement_->close();
  splitEnforcement_.reset();
  if (appSplitVc_) appSplitVc_->close();
  appSplitVc_.reset();
  if (splitRulesVc_) splitRulesVc_->close();
  splitRulesVc_.reset();
  splitSource_ = SplitTunnelSource::None;
}

void SdkHost::MigrateSplitTunnelRulesLocked() {
  if (!localState_) return;
  // the desktop ids of the "(outside VPN)" copies, imported once per space
  urnet::StringList legacy;
  for (const auto& [appId, mode] : launchers::ScanCopies().modes) {
    if (mode == exclude::CopyMode::Exclude) legacy.push_back(appId);
  }
  try {
    localState_->migrateSplitTunnelRules(SplitCapabilitiesLocked(), legacy);
  } catch (const std::exception& e) {
    // the device reads the rules as they were; the import runs at the next one
    g_warning("sdkhost: split tunnel rules migration failed: %s", e.what());
  }
}

void SdkHost::ReconcileLaunchers(const urnet::SplitTunnelPlan& plan) {
  const auto bypass = plan.BypassAppIds.value_or(urnet::StringList{});
  const auto tunnel = plan.TunnelAppIds.value_or(urnet::StringList{});
  const auto wanted = exclude::WantedCopies(bypass, tunnel,
                                            plan.AppMode == urnet::SplitAppModeAllowlist);
  const launchers::CopiesOnDisk onDisk = launchers::ScanCopies();
  const std::vector<launchers::InstalledApp> apps = launchers::ScanInstalledApps();
  std::set<std::string> installed;
  for (const auto& app : apps) installed.insert(app.id);
  // while app rules cannot take effect here no launcher is made, and the ones
  // made stay for when they can (AppSplitPresentation.hpp)
  const bool canWrite = launchers::HostCanExcludeApps() &&
                        appSplitStateMain_.availability != appsplit::Availability::Unavailable;
  const exclude::CopyPlan copyPlan = exclude::PlanCopies(wanted, onDisk.modes, installed, canWrite);
  if (copyPlan.write.empty() && copyPlan.remove.empty()) return;
  if (!launchers::ApplyCopyPlan(copyPlan, onDisk, apps)) {
    g_warning("sdkhost: some app rule launchers could not be written or removed");
  }
}

urnet::SplitRulesSnapshot SdkHost::SplitRules() {
  return ReadOnMain<urnet::SplitRulesSnapshot>("SplitRules", [&]() -> urnet::SplitRulesSnapshot {
    if (!splitRulesVc_) return {};
    return splitRulesVc_->getSnapshot().value_or(urnet::SplitRulesSnapshot{});
  });
}

urnet::AppSplitSnapshot SdkHost::AppSplit() {
  return ReadOnMain<urnet::AppSplitSnapshot>("AppSplit", [&]() -> urnet::AppSplitSnapshot {
    if (!appSplitVc_) return {};
    return appSplitVc_->getSnapshot().value_or(urnet::AppSplitSnapshot{});
  });
}

std::optional<urnet::SplitHostValidation> SdkHost::ValidateSplitHost(
    const std::string& raw, const urnet::StringList& existing) {
  return ReadOnMain<std::optional<urnet::SplitHostValidation>>(
      "ValidateSplitHost", [&]() -> std::optional<urnet::SplitHostValidation> {
        if (!splitRulesVc_) return std::nullopt;
        return splitRulesVc_->validateHost(raw, existing);
      });
}

std::optional<urnet::SplitEditorChoices> SdkHost::SplitEditorChoicesFor(
    const urnet::BlockAction& action) {
  return ReadOnMain<std::optional<urnet::SplitEditorChoices>>(
      "SplitEditorChoicesFor", [&]() -> std::optional<urnet::SplitEditorChoices> {
        if (!splitRulesVc_) return std::nullopt;
        return splitRulesVc_->editorChoicesFor(action);
      });
}

std::optional<urnet::SplitQuickActions> SdkHost::SplitQuickActionsFor(
    const urnet::BlockAction& action) {
  return ReadOnMain<std::optional<urnet::SplitQuickActions>>(
      "SplitQuickActionsFor", [&]() -> std::optional<urnet::SplitQuickActions> {
        if (!splitRulesVc_) return std::nullopt;
        return splitRulesVc_->quickActionsFor(action);
      });
}

void SdkHost::RunSplitQuickAction(const urnet::BlockAction& action, const std::string& kind,
                                  std::function<void(std::string)> done) {
  auto created = std::make_shared<std::string>();
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, action, kind, created] {
        std::scoped_lock lock(mutex_);
        if (splitRulesVc_) *created = splitRulesVc_->runQuickAction(action, kind);
      },
      [created, done] {
        if (done) done(*created);
      });
}

void SdkHost::SplitRulesAction(
    std::function<void(const urnet::SplitRulesViewController&)> action) {
  if (!action) return;
  RunCommand(ConnectCommandQueue::Kind::Device, [this, action] {
    std::scoped_lock lock(mutex_);
    if (splitRulesVc_) action(*splitRulesVc_);
  });
}

void SdkHost::SetSplitAppMode(const std::string& appId, const std::string& mode) {
  RunCommand(ConnectCommandQueue::Kind::Device, [this, appId, mode] {
    std::scoped_lock lock(mutex_);
    if (appSplitVc_) appSplitVc_->setAppMode(appId, mode);
  });
}

void SdkHost::SetInstalledApps(const std::vector<launchers::InstalledApp>& scanned) {
  urnet::SplitInstalledAppList apps;
  for (const auto& app : scanned) {
    urnet::SplitInstalledApp installed;
    installed.AppId = app.id;
    installed.Name = app.name;
    apps.push_back(std::move(installed));
  }
  RunCommand(ConnectCommandQueue::Kind::Device, [this, apps = std::move(apps)] {
    std::scoped_lock lock(mutex_);
    installedApps_ = apps;
    if (appSplitVc_) appSplitVc_->setInstalledApps(apps);
  });
}

void SdkHost::SetAppSplitAvailability(const appsplit::State& state) {
  if (state == appSplitStateMain_) return;  // every health poll hands it on
  appSplitStateMain_ = state;
  RunCommand(ConnectCommandQueue::Kind::Device, [this, state] {
    std::scoped_lock lock(mutex_);
    appSplitState_ = state;
    ApplySplitCapabilitiesLocked();
  });
}

// ---- Settings' earnings email row (sdk earnings_email.go) -------------------
// The controller is opened on the account api, so the row draws while signed
// in, connected or not: at a sign-in's first refresh (Settings loaded), again
// for a new Api, and closed at the sign-out (Logout) and as the Api is
// replaced (ApplyNetworkServer). Its listener only tells the handler, which
// marshals; the page reads the row again on the main loop. These take
// accountPreferencesMutex_ alone, never mutex_; on the main loop they reach
// the Api as the pages and the tray menu's rows do (api_). A signed-out app
// reads none and changes nothing.

void SdkHost::OpenAccountPreferences() {
  // signed out: none, and none left from the last account
  if (!IsLoggedIn() || !api_) {
    CloseAccountPreferences();
    return;
  }
  const uint64_t apiHandle = api_->handle();
  {
    std::scoped_lock lock(accountPreferencesMutex_);
    if (accountPreferencesVc_ && accountPreferencesApi_ == apiHandle) return;
  }
  // the network space changed, and its Api with it: a controller on the new one
  CloseAccountPreferences();
  try {
    auto controller = std::make_shared<urnet::AccountPreferencesViewController>(
        api_->openAccountPreferencesViewController());
    if (!*controller) {
      g_warning("sdkhost: the api opened no earnings email controller");
      return;
    }
    // a signal only: the page reads the row again
    urnet::Sub sub = controller->addEarningsEmailViewListener(
        [this](std::optional<urnet::EarningsEmailView>, std::string) {
          if (onEarningsEmail_) onEarningsEmail_();
        });
    {
      std::scoped_lock lock(accountPreferencesMutex_);
      accountPreferencesVc_ = controller;
      accountPreferencesApi_ = apiHandle;
      accountPreferencesSub_.emplace(std::move(sub));
    }
    // reads the setting, with the preferences beside it: the row shows once
    // the server answers
    controller->start();
  } catch (const std::exception& e) {
    g_warning("sdkhost: the earnings email controller did not open: %s", e.what());
  }
}

void SdkHost::CloseAccountPreferences() {
  std::shared_ptr<urnet::AccountPreferencesViewController> controller;
  std::optional<urnet::Sub> sub;
  {
    std::scoped_lock lock(accountPreferencesMutex_);
    controller = std::move(accountPreferencesVc_);
    accountPreferencesApi_ = 0;
    if (accountPreferencesSub_) {
      sub.emplace(std::move(*accountPreferencesSub_));
      accountPreferencesSub_.reset();
    }
  }
  // the listener goes first, so nothing fires for a controller being closed
  sub.reset();
  if (!controller) return;
  // it closes itself; a main-loop call still holding a reference finishes on
  // the closed controller
  controller->stop();
  controller->close();
  // the row goes with it
  if (onEarningsEmail_) onEarningsEmail_();
}

std::shared_ptr<urnet::AccountPreferencesViewController> SdkHost::AccountPreferencesController() {
  if (!api_) return nullptr;
  const uint64_t apiHandle = api_->handle();
  std::scoped_lock lock(accountPreferencesMutex_);
  // one on a replaced Api answers nothing; the next refresh opens another
  if (accountPreferencesApi_ != apiHandle) return nullptr;
  return accountPreferencesVc_;
}

SdkHost::EarningsEmailRow SdkHost::CurrentEarningsEmail() {
  if (!IsLoggedIn()) return {};
  const auto controller = AccountPreferencesController();
  if (!controller) return {};
  EarningsEmailRow row;
  try {
    row.view = controller->getEarningsEmailView();
    row.error = controller->getEarningsEmailError();
  } catch (const std::exception& e) {
    g_warning("sdkhost: the earnings email row could not be read: %s", e.what());
    return {};
  }
  return row;
}

void SdkHost::UpdateEarningsEmail(bool checked) {
  if (!IsLoggedIn()) return;
  // the row says Updating before this returns, and the answer moves it
  if (const auto controller = AccountPreferencesController()) controller->updateEarningsEmail(checked);
}

void SdkHost::RefreshEarningsEmail() {
  if (!IsLoggedIn()) return;
  if (const auto controller = AccountPreferencesController()) {
    controller->refresh();
    return;
  }
  // a sign-in's first, or a new Api's: its start reads
  OpenAccountPreferences();
}

// ---- network server (iOS NetworkServerSheet / windows parity) ---------------

SdkHost::NetworkServer SdkHost::CurrentNetworkServer() {
  return ReadOnMain<SdkHost::NetworkServer>("CurrentNetworkServer", [&]() -> SdkHost::NetworkServer {
    NetworkServer out;
    out.managerAvailable = spaceManager_.has_value();
    // the same resolution the launch uses, so "Use default network" means the
    // network this process was started against — never silently production
    const LaunchOverride launchOverride = LaunchOverrideFromEnvironment();
    out.defaultHostName = launchOverride.Active() ? launchOverride.host : std::string(kUrHostName);
    if (!networkSpace_) return out;
    try {
      out.hostName = networkSpace_->getHostName();
      out.apiUrl = networkSpace_->getApiUrl();
      out.connectUrl = networkSpace_->getPlatformUrl();
      out.configuredApiUrl = networkSpace_->getConfiguredApiUrl();
      out.configuredConnectUrl = networkSpace_->getConfiguredPlatformUrl();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] read network space failed: %s\n", e.what());
    }
    return out;
  });
}

bool SdkHost::NetworkServerChangeAllowed() {
  // The sheet runs on GTK. Keep the old space in place until its logout tail
  // has cleared that space's credentials; a later retry can choose the new one.
  return !OnMainLoop() || !commands_.SigningOut();
}

bool SdkHost::ApplyNetworkServer(const std::string& hostName, const std::string& apiUrl,
                                 const std::string& connectUrl, std::function<void(bool ok)> done) {
  if (!NetworkServerChangeAllowed()) return false;
  if (hostName.empty()) return false;
  // The switch tears the device down, stops the daemon's tunnel, writes the
  // space and reads its stored sign-in, under mutex_: on the command queue,
  // after the commands made before it, never on the main loop. What it comes
  // to reaches the window on the main loop.
  struct Switched {
    bool ok = false;
    bool loggedIn = false;
    uint64_t authEpoch = 0;
  };
  auto switched = std::make_shared<Switched>();
  // a sign-in or sign-out made meanwhile is the newer choice: the switch
  // asked for before it switches nothing
  const uint64_t askedEpoch = signInEpoch_.load();
  const bool queued = RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, hostName, apiUrl, connectUrl, switched, askedEpoch] {
        bool ok = false;
        bool loggedIn = false;
        uint64_t authEpoch = 0;
        {
          std::scoped_lock lock(mutex_);
          if (!spaceManager_ || !AuthEpochCurrent(askedEpoch)) return;

          // A different space is a different LocalState and so a different stored
          // jwt: a running session belongs to the OLD server and cannot survive it.
          TeardownDeviceLocked();
          // Best effort — signed-out screens have none. The app's own restart,
          // not the user's stop: a session that was up keeps the user's traffic
          // held until the new space's session starts (owner rule 2026-12-16,
          // connect/CODESTYLE.md "Restarts the app starts on its own keep traffic
          // held"); the health poll reconnects on held_for_reconnect once the new
          // space is signed in, and the user's Disconnect lifts it.
          control_.StopTunnel(nullptr, /*disconnect=*/false, /*hold=*/true);
          pendingWalletAuth_.reset();
          pendingInstantJwt_.reset();

          try {
            // the override's own host is keyed under the override's env, as the
            // launch built it (NetworkSpaceBootstrap.hpp)
            const LaunchOverride launchOverride = LaunchOverrideFromEnvironment();
            const std::string envName = EnvNameFor(launchOverride, hostName);
            const bool official = hostName == kUrHostName && envName == kUrEnvName;
            const bool explicitUrls = !apiUrl.empty() || !connectUrl.empty();

            urnet::NetworkSpaceKey key;
            key.host_name = hostName;
            key.env_name = envName;

            // The same host values BuildUrNetworkSpace writes, with the
            // host-dependent parts varied (iOS DeviceManager.applyNetworkSpace
            // parity), written OVER what the space already stores under this key --
            // nothing for a server this client never used. updateNetworkSpaceValues
            // replaces the whole set, and a set built from nothing dropped what the
            // user had saved in the space (its VLESS server, its private extender)
            // whenever the sheet re-applied the server in force. Only what this
            // sheet decides changes: the host's values and the url overrides.
            // `bundled` is true only for the official host with no overrides: a
            // bundled space carries pinned endpoints a custom deployment does not
            // have.
            urnet::NetworkSpaceValues values = UrNetworkSpaceValuesOver(
                StoredNetworkSpaceValues(*spaceManager_, key), official, hostName);
            values.bundled = official && !explicitUrls;
            values.api_url = apiUrl;
            values.platform_url = connectUrl;

            networkSpace_ = spaceManager_->updateNetworkSpaceValues(key, values);
            // the user's choice persists, but the override's space stays bound for
            // this process only
            if (!IsLaunchOverrideSpace(launchOverride, hostName, envName)) {
              spaceManager_->setActiveNetworkSpace(*networkSpace_);
            }

            // the earnings email controller goes with the Api it was opened on;
            // the next refresh opens one on the new Api
            CloseAccountPreferences();
            // ...and so does the tray menu's network controller (its own lock,
            // after mutex_); the auth report on the main loop below tells the
            // tray the new space's session, and the menu's next opening opens
            // one on the new Api
            CloseNetworkMenu();
            // everything derived from the space re-derives: the Api talks to the
            // new host, the LocalState holds the new host's jwt
            api_ = networkSpace_->getApi();
            AdoptSpaceApiLocked();
            // the split screens go with the old space's rules, and the Advanced
            // panel with its settings...
            CloseAdvancedPanelLocked();
            CloseSplitTunnelLocked();
            asyncLocalState_ = networkSpace_->getAsyncLocalState();
            localState_ = asyncLocalState_->getLocalState();
            AdoptStoredSignInLocalStateLocked();
            AdoptAppearanceLocalStateLocked();
            // ...and open over the new space's
            OpenStoredSplitTunnelLocked();
            OpenAdvancedPanelLocked();
            // One read of the new space's stored sign-in: the Api's token, whether
            // it is signed in, and what the main loop answers once the switch is
            // published (StoredSignIn), for the sign-in the switch starts.
            const StoredSignIn stored = ReadStoredSignIn(*localState_);
            // ...INCLUDING the Api's authorization. Same defect as Initialize(): a
            // freshly derived Api carries no token, so switching to a space this
            // device is ALREADY signed in to would leave every authenticated read
            // 401ing while the app still looked signed in.
            networkSpace_->restoreApiAuthorization();
            // renewed in the local state from here on, session or not
            if (!stored.byJwt.empty()) api_->setNetworkCredentialStore(*localState_);
            OpenNetworkNameVcLocked();
            // a crash report goes to the network space in use
            OpenCrashReportVcLocked();
            // the new space's re-engagement rules, over its own state (Reengage)
            RenewReengageLocked();
            // and its start gate (StartGate)
            RenewStartGateLocked();
            RenewSignInSpaceLocked();
            loggedIn = !stored.byClientJwt.empty();
            std::scoped_lock authLock(authStateMutex_);
            authEpoch = signInEpoch_.fetch_add(1) + 1;
            // asked for once the switch's sign-in is the one now, so a read asked
            // for in the space before never shows over it
            StoredSignInAsk storedAsk;
            {
              std::scoped_lock storedLock(storedSignInMutex_);
              storedAsk = AskStoredSignInLocked();
            }
            PublishStoredSignIn(storedAsk, stored, /*wipe=*/false);
            authAttemptSinceLogout_ = false;
            hasClientJwt_.store(loggedIn);
            if (loggedIn) NoteSignIn(stored.byJwt.empty() ? stored.byClientJwt : stored.byJwt);
            // the new space's stored credential is the answer, not a sign-out made
            // in another space
            signedOut_.store(!loggedIn);
            // the sidecar's host follows the new space, and hears nothing of the old one's any more
            if (desktop_) desktop_->setNetworkSpace(*networkSpace_);
            ok = true;
          } catch (const std::exception& e) {
            std::fprintf(stderr, "[sdk] switch network space to '%s' failed: %s\n",
                         hostName.c_str(), e.what());
            ok = false;
          }
        }
        switched->ok = ok;
        switched->loggedIn = loggedIn;
        switched->authEpoch = authEpoch;
      },
      [this, hostName, switched, done] {
        if (!switched->ok) {
          if (done) done(false);
          return;
        }
        const bool loggedIn = switched->loggedIn;
        const uint64_t authEpoch = switched->authEpoch;
        // the crypto invoice of the new server is saved apart from the old
        // one's (CryptoInvoiceStorageDir); the main loop is its only reader
        activeSpaceHost_ = hostName;
        // The new space's stored auth decides what the window shows. Almost
        // always LoggedOut — a fresh server has no jwt — and saying so is the
        // point: the old session is genuinely gone.
        if (onAuth_) onAuth_(loggedIn, authEpoch);
        EmitDrawerEvent(DrawerEvent::DeviceLifecycle);
        // stop_tunnel retired the old server's provider-only device with the
        // rest; a space this device is already signed in to provides again on
        // its own.
        ReconcileProviderAfterSpaceChange("network server changed");
        if (done) done(true);
      });
  return queued;
}

std::string SdkHost::CryptoInvoiceStorageDir() const {
  return crypto_pay::StorageDir(storageRoot_, activeSpaceHost_);
}

std::string SdkHost::NetworkSpaceJson() {
  std::scoped_lock lock(mutex_);
  if (!networkSpace_) return "";
  try {
    return networkSpace_->toJson();
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] network space toJson failed: %s\n", e.what());
    return "";
  }
}

// ---- VLESS (sdk vless_settings_ui.go) ----------------------------------------
// Nothing here logs the settings: the user id is the server's credential.

std::optional<urnet::VlessSettings> SdkHost::GetVlessSettings() {
  return ReadOnMain<std::optional<urnet::VlessSettings>>("GetVlessSettings", [&]() -> std::optional<urnet::VlessSettings> {
    if (!networkSpace_) return std::nullopt;
    try {
      return networkSpace_->getVlessSettings();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] getVlessSettings failed: %s\n", e.what());
      return std::nullopt;
    }
  });
}

void SdkHost::SetVlessSettings(const urnet::VlessSettings& settings, VlessSaveDone done) {
  // An edit (the editors' writes): the space persists it and tells the bound
  // device, under mutex_, on the command queue; the answer and what was
  // stored reach `done` on the main loop.
  auto answer = std::make_shared<std::optional<std::string>>();
  auto stored = std::make_shared<std::optional<urnet::VlessSettings>>();
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, settings, answer, stored] {
        std::scoped_lock lock(mutex_);
        if (!networkSpace_) return;
        try {
          // The SDK persists through the space's manager and applies the
          // change IN PLACE (sdk updateInPlaceValues): the manager keeps this
          // same space, so networkSpace_ and the Api, LocalState and device
          // derived from it all stay valid -- nothing to re-derive, unlike
          // ApplyNetworkServer.
          *answer = networkSpace_->setVlessSettings(settings);
        } catch (const std::exception& e) {
          std::fprintf(stderr, "[sdk] setVlessSettings failed: %s\n", e.what());
          return;
        }
        // "" is a save; a provider-only device takes the new space now.
        if (!*answer || !(*answer)->empty()) return;
        ReconcileProviderAfterSpaceChange("VLESS settings saved");
        try {
          *stored = networkSpace_->getVlessSettings();
        } catch (const std::exception& e) {
          std::fprintf(stderr, "[sdk] getVlessSettings failed: %s\n", e.what());
        }
      },
      [this, answer, stored, done] {
        // the main loop's reads until the queue settles say what was saved
        if (*answer && (*answer)->empty()) {
          KeepOnMain<std::optional<urnet::VlessSettings>>("GetVlessSettings", *stored);
        }
        if (done) done(*answer, *stored);
      });
}

std::optional<urnet::VlessLinkResult> SdkHost::ParseVlessLink(const std::string& link) {
  try {
    return urnet::parseVlessLink(link);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] parseVlessLink failed: %s\n", e.what());
    return std::nullopt;
  }
}

std::string SdkHost::VlessSettingsLink(const urnet::VlessSettings& settings) {
  try {
    return urnet::vlessSettingsLink(settings);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] vlessSettingsLink failed: %s\n", e.what());
    return "";
  }
}

std::string SdkHost::ValidateVlessSettings(const urnet::VlessSettings& settings) {
  try {
    return urnet::validateVlessSettings(settings);
  } catch (const std::exception& e) {
    // a check that could not run is not a pass, and no refusal of the
    // settings either: the C ABI's own answer for a call that could not run,
    // from its header, the id's one source in this app
    std::fprintf(stderr, "[sdk] validateVlessSettings failed: %s\n", e.what());
    return URNET_ERROR_ID_INTERNAL;
  }
}

// ---- bootstrap DNS-over-HTTPS servers (sdk control_doh_ui.go) ---------------
// Nothing here logs the servers: which resolver a user can reach says where
// they are.

std::optional<std::vector<std::string>> SdkHost::GetControlDohUrls() {
  return ReadOnMain<std::optional<std::vector<std::string>>>("GetControlDohUrls", [&]() -> std::optional<std::vector<std::string>> {
    if (!networkSpace_) return std::nullopt;
    try {
      return networkSpace_->getControlDohUrls().value_or(urnet::StringList());
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] getControlDohUrls failed: %s\n", e.what());
      return std::nullopt;
    }
  });
}

void SdkHost::SetControlDohUrls(const std::vector<std::string>& urls, ControlDohSaveDone done) {
  // An edit (the editors' writes), as the VLESS server's (SetVlessSettings).
  auto answer = std::make_shared<std::optional<std::string>>();
  auto stored = std::make_shared<std::optional<std::vector<std::string>>>();
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, urls, answer, stored] {
        std::scoped_lock lock(mutex_);
        if (!networkSpace_) return;
        try {
          // Through the space's own setter, not a values write: the setter
          // validates every line (an
          // https url on an ip literal), drops repeats, normalizes and answers
          // the error id, and it applies in place (sdk updateInPlaceValues) --
          // the strategy's DoH cache is swapped and networkSpace_, with
          // everything derived from it, stays valid.
          *answer = networkSpace_->setControlDohUrls(urnet::StringList(urls));
        } catch (const std::exception& e) {
          std::fprintf(stderr, "[sdk] setControlDohUrls failed: %s\n", e.what());
          return;
        }
        // "" is a save. The tunnel takes the servers at the next connect (the
        // section's note); a provider-only device takes them now.
        if (!*answer || !(*answer)->empty()) return;
        ReconcileProviderAfterSpaceChange("DoH servers saved");
        try {
          *stored = networkSpace_->getControlDohUrls().value_or(urnet::StringList());
        } catch (const std::exception& e) {
          std::fprintf(stderr, "[sdk] getControlDohUrls failed: %s\n", e.what());
        }
      },
      [this, answer, stored, done] {
        // the main loop's reads until the queue settles say what was saved
        if (*answer && (*answer)->empty() && *stored) {
          KeepOnMain<std::optional<std::vector<std::string>>>("GetControlDohUrls", *stored);
        }
        if (done) done(*answer, *stored);
      });
}

std::vector<std::string> SdkHost::RegionalControlDohUrls(const std::string& countryCode) {
  try {
    return urnet::regionalControlDohUrls(countryCode).value_or(urnet::StringList());
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] regionalControlDohUrls failed: %s\n", e.what());
    return {};
  }
}

// ---- connection region (ingress country) ------------------------------------

std::string SdkHost::GetIngressCountryCode() {
  return ReadOnMain<std::string>("GetIngressCountryCode", [&]() -> std::string {
    if (!networkSpace_) return std::string();
    try {
      return networkSpace_->getIngressCountryCode();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] getIngressCountryCode failed: %s\n", e.what());
      return std::string();
    }
  });
}

std::string SdkHost::SetIngressCountryCode(const std::string& countryCode) {
  // An edit (the editors' writes): the space persists it and tells the bound
  // device, under mutex_, on the command queue. What it stores is the sdk's
  // rule (control_doh.go spaceIngressCountryCode): a code it recommends no
  // resolvers for is undisclosed, "". That answers at once and the main
  // loop's reads until the write applied, and then what it stored.
  const std::vector<std::string> recommended = IngressCountryCodes();
  const std::string stored =
      std::find(recommended.begin(), recommended.end(), countryCode) != recommended.end()
          ? countryCode
          : std::string();
  KeepOnMain<std::string>("GetIngressCountryCode", stored);
  auto written = std::make_shared<std::optional<std::string>>();
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, countryCode, written] {
        std::scoped_lock lock(mutex_);
        if (!networkSpace_) return;
        try {
          // The space's own setter: it normalizes and applies in place (sdk
          // updateInPlaceValues), so api_ and everything else derived from
          // networkSpace_ stay valid and take the region at their next
          // lookup. The egress dns is not touched.
          *written = networkSpace_->setIngressCountryCode(countryCode);
        } catch (const std::exception& e) {
          std::fprintf(stderr, "[sdk] setIngressCountryCode failed: %s\n", e.what());
        }
      },
      [this, written] {
        if (*written) KeepOnMain<std::string>("GetIngressCountryCode", **written);
      });
  return stored;
}

namespace {
std::vector<std::string> StringsOrEmpty(const char* name,
                                        const std::function<std::optional<urnet::StringList>()>& read) {
  try {
    return read().value_or(urnet::StringList());
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] %s failed: %s\n", name, e.what());
    return {};
  }
}
}  // namespace

std::vector<std::string> SdkHost::IngressCountryCodes() {
  return StringsOrEmpty("ingressCountryCodes", [] { return urnet::ingressCountryCodes(); });
}

std::vector<std::string> SdkHost::ConnectionRegionOrder(const std::vector<std::string>& codes,
                                                        const std::vector<std::string>& names,
                                                        const std::string& languageTag) {
  return StringsOrEmpty("connectionRegionOrder",
                        [&] { return urnet::connectionRegionOrder(codes, names, languageTag); });
}

std::vector<std::string> SdkHost::IngressDohUrls(const std::string& countryCode) {
  return StringsOrEmpty("ingressDohUrls", [&] { return urnet::ingressDohUrls(countryCode); });
}

std::vector<std::string> SdkHost::IngressPlainDnsServers(const std::string& countryCode) {
  return StringsOrEmpty("ingressPlainDnsServers",
                        [&] { return urnet::ingressPlainDnsServers(countryCode); });
}

void SdkHost::NoteApiError(const std::optional<std::string>& err) {
  // the SDK's one rule for every app (sdk cant_reach.go)
  if (!err || !urnet::isCantReachError(*err)) return;
  g_message("sdkhost: a call to URnetwork got no answer: %s",
            logtext::WithoutAddresses(*err).c_str());
  if (onApiUnreachable_) onApiUnreachable_(*err);
}

// ---- sign-up / verify / password reset (Phase 3) ----------------------------

// NetworkCreateResult routing shared by the password and wallet sign-ups:
// by_jwt -> RegisterNetworkClient; verification_required -> the verify page.
void SdkHost::HandleNetworkCreateResult(std::optional<urnet::NetworkCreateResult> result,
                                        std::optional<std::string> err,
                                        std::function<void(AuthResult)> done,
                                        uint64_t authEpoch) {
  if (!AuthEpochCurrent(authEpoch)) { done({false, false, "superseded by signing out"}); return; }
  NoteApiError(err);
  if (err) { done(SignInCallErrored(*err)); return; }
  if (!result) { done(SignInCallFailed("no result")); return; }
  // the account's cap of active sessions, which the sdk reads on every route
  // that starts one
  if (result->error && session_limit::Refused(result->error->code)) {
    AuthResult refused = SignInRefused(result->error->message);
    refused.sessionLimit = true;
    done(refused);
    return;
  }
  if (result->error && !result->error->message.empty()) {
    done(SignInRefused(result->error->message));
    return;
  }
  if (result->verification_required) {
    done(VerificationRequired(result->verification_required->send_error));
    return;
  }
  if (result->network && result->network->by_jwt) {
    {
      std::scoped_lock lock(mutex_);
      if (pendingWalletAuthEpoch_ == authEpoch) pendingWalletAuth_.reset();  // consumed (only set on the wallet path)
    }
    RegisterOwnSignIn(*result->network->by_jwt, done, authEpoch);
    return;
  }
  done({false, false, "network create returned no network"});
}

void SdkHost::CreateNetwork(const std::string& networkName, const std::string& userAuth,
                            const std::string& password, const std::string& referralCode,
                            std::function<void(AuthResult)> done) {
  const uint64_t authEpoch = CaptureAuthEpoch();
  urnet::NetworkCreateArgs args;
  ApplySignupPreferences(args);
  args.user_name = std::string();  // mac parity: always empty
  args.user_auth = userAuth;
  args.password = password;
  args.network_name = networkName;
  args.terms = true;  // the page's continue button is gated on the terms switch
  args.verify_use_numeric = true;
  if (!referralCode.empty()) args.referral_code = referralCode;
  // a new sign-up: it replaces any that waits (SendSignUp)
  WaitingSignUp waiting;
  waiting.kind = SignUpKind::Password;
  waiting.userAuth = userAuth;
  waiting.startedAtMs = g_get_monotonic_time() / 1000;
  waiting.epoch = authEpoch;
  SendSignUp(std::move(args), std::move(waiting), std::move(done));
}

void SdkHost::CreateNetworkWithPendingWallet(const std::string& networkName,
                                             const std::string& referralCode,
                                             std::function<void(AuthResult)> done) {
  std::optional<urnet::WalletAuthArgs> walletAuth;
  uint64_t flow = 0;
  {
    std::scoped_lock lock(mutex_);
    flow = walletFlows_.Begin();  // this flow signs through the bridge too
    walletAuth = pendingWalletAuth_;
  }
  if (!walletAuth) {
    done({false, false, "no wallet sign-in pending"});
    return;
  }

  if (walletAuth->blockchain.value_or(std::string()) == urnet::TAO) {
    // the second signature, over a challenge bound to the signed-in address,
    // from the same wallet the sign-in used
    std::string walletId;
    {
      std::scoped_lock lock(mutex_);
      walletId = bittensorWalletId_;
    }
    auto shared = std::make_shared<std::function<void(AuthResult)>>(std::move(done));
    StartBittensorSession(
        walletId, std::string(bittensor::kPurposeCreate),
        walletAuth->wallet_address.value_or(std::string()), flow,
        [this, networkName, referralCode, shared](const std::string& message) {
          if (!*shared) return false;
          std::scoped_lock lock(mutex_);
          if (!pendingWalletAuth_) {
            (*shared)({false, false, "no wallet sign-in pending"});
            return false;
          }
          pendingWalletAuth_->wallet_message = message;
          pendingWalletAuth_->wallet_signature = std::string();
          pendingWalletNetworkName_ = networkName;
          pendingWalletReferralCode_ = referralCode;
          walletCreateDone_ = std::move(*shared);
          *shared = nullptr;
          return true;
        },
        [shared](const std::string& error) {
          // before the flow's slot is set: answer it here, once
          if (!*shared) return;
          auto done = std::move(*shared);
          *shared = nullptr;
          done({false, false, error});
        });
    return;
  }

  RequestWalletChallenge(walletAuth->blockchain.value_or(std::string()),
                         walletAuth->wallet_address.value_or(std::string()), std::string(),
                         [this, flow, networkName, referralCode, done = std::move(done)](
                             std::optional<std::string> message, std::string error) mutable {
    if (!message) {
      done({false, false, error.empty() ? "could not fetch wallet challenge" : error});
      return;
    }

    PostToMain([this, flow, networkName, referralCode, message = *message,
                done = std::move(done)]() mutable {
      WalletConnect::Provider provider;
      {
        std::scoped_lock lock(mutex_);
        if (!walletFlows_.IsCurrent(flow)) {
          // another wallet flow took the bridge while the challenge was fetched
          done({false, false, "superseded by another wallet flow"});
          return;
        }
        if (!pendingWalletAuth_) {
          done({false, false, "no wallet sign-in pending"});
          return;
        }
        pendingWalletAuth_->wallet_message = message;
        pendingWalletAuth_->wallet_signature = std::string();
        pendingWalletNetworkName_ = networkName;
        pendingWalletReferralCode_ = referralCode;
        walletCreateDone_ = std::move(done);
        provider = wallet_.provider();
      }

      (void)provider;
      wallet_.SignMessage(message);  // solana (bittensor takes the session path above)
    });
  });
}

bool SdkHost::HasPendingWalletAuth() {
  return ReadOnMain<bool>("HasPendingWalletAuth", [&]() -> bool {
    return pendingWalletAuth_.has_value();
  });
}

void SdkHost::VerifyCode(const std::string& userAuth, const std::string& code,
                         std::function<void(AuthResult)> done) {
  const uint64_t authEpoch = CaptureAuthEpoch();
  urnet::AuthVerifyArgs args;
  args.user_auth = userAuth;
  args.verify_code = code;
  api_->authVerify(args, [this, done, authEpoch](std::optional<urnet::AuthVerifyResult> result,
                                      std::optional<std::string> err) {
    if (!AuthEpochCurrent(authEpoch)) { done({false, false, "superseded by signing out"}); return; }
    NoteApiError(err);
    // the sdk's kind of a failed verify, which the verify page words itself:
    // the call's error is the text this callback was handed, which the sdk
    // reads by the error it handed out (a 429, no answer, a 503); none is
    // std::nullopt, never "" (an error with no text)
    const auto withKind = [&result](AuthResult r, const std::optional<std::string>& callError,
                                    const std::string& refusalCode,
                                    const std::string& refusalMessage) {
      r.verifyRefusalKind =
          urnet::verifyRefusalKindForError(callError, result.has_value(), refusalCode, refusalMessage);
      return r;
    };
    if (err) { done(withKind(SignInCallErrored(*err), err, "", "")); return; }
    if (!result) { done(withKind(SignInCallFailed("no result"), std::nullopt, "", "")); return; }
    if (result->error && team_sign_in::Required(result->error->code)) { done(TeamRequired()); return; }
    // the account's cap of active sessions: the code itself was good
    if (result->error && session_limit::Refused(result->error->code)) {
      AuthResult refused = withKind(SignInRefused(result->error->message), std::nullopt,
                                    result->error->code.value_or(""), result->error->message);
      refused.sessionLimit = true;
      done(refused);
      return;
    }
    if (result->error && !result->error->message.empty()) { done(withKind(SignInRefused(result->error->message), std::nullopt, result->error->code.value_or(""), result->error->message)); return; }
    if (result->network && !result->network->by_jwt.empty()) {
      const bool passwordRetired = result->password_retired.value_or(false);
      RegisterOwnSignIn(result->network->by_jwt, [done, passwordRetired](AuthResult r) {
        r.passwordRetired = passwordRetired;
        done(r);
      }, authEpoch);
      return;
    }
    done(withKind(SignInCallFailed("verify returned no network"), std::string("verify returned no network"), "", ""));
  });
}

void SdkHost::DropSignUpPassword() {
  if (api_) api_->dropSignUpPassword();
}

void SdkHost::ResendVerifyCode(const std::string& userAuth,
                               std::function<void(VerifySendNotice notice)> done) {
  urnet::AuthVerifySendArgs args;
  args.user_auth = userAuth;
  args.use_numeric = true;  // the verify page's OTP entry is numeric
  // a rate limit or failed send comes back as result->error (with the retry
  // time) instead of an HTTP 429 / 502
  args.result_errors = true;
  api_->authVerifySend(args, [this, done](std::optional<urnet::AuthVerifySendResult> result,
                                    std::optional<std::string> err) {
    NoteApiError(err);
    if (err || !result) {
      VerifySendNotice notice = DecideVerifySendNotice(true, "", "", 0);
      // the kind of the very error this callback was handed (LIN-13)
      notice.apiErrorKind = ApiFailureOf(err).kind;
      done(notice);
      return;
    }
    done(SendErrorNotice(result->error));
  });
}

void SdkHost::SendPasswordResetLink(const std::string& userAuth,
                                    std::function<void(VerifySendNotice notice)> done) {
  urnet::AuthPasswordResetArgs args;
  args.user_auth = userAuth;
  // a rate limit or failed send comes back as result->error (with the retry
  // time) instead of an HTTP 429 / 502; it used to be read as sent
  args.result_errors = true;
  api_->authPasswordReset(args, [this, done](std::optional<urnet::AuthPasswordResetResult> result,
                                       std::optional<std::string> err) {
    NoteApiError(err);
    if (err || !result) {
      VerifySendNotice notice = DecideVerifySendNotice(true, "", "", 0);
      notice.apiErrorKind = ApiFailureOf(err).kind;
      done(notice);
      return;
    }
    done(SendErrorNotice(result->error));
  });
}

void SdkHost::OpenNetworkNameVcLocked() {
  auto vc = urnet::newNetworkNameValidationViewController(*api_);
  // the form reads the state itself (CreateNetworkNameCheck) when it hears of
  // a change; the listener reads only networkNameChanged_, under its own lock
  auto sub = vc.addNetworkNameCheckListener(
      [this](std::optional<urnet::NetworkNameCheckSnapshot>) {
        std::function<void()> changed;
        {
          std::scoped_lock lock(networkNameListenerMutex_);
          changed = networkNameChanged_;
        }
        if (changed) changed();
      });
  std::scoped_lock nameLock(networkNameVcMutex_);
  networkNameSub_.reset();
  if (networkNameVc_) {
    try {
      networkNameVc_->close();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] network name check close failed: %s\n", e.what());
    }
  }
  networkNameVc_ = std::move(vc);
  networkNameSub_ = std::move(sub);
}

void SdkHost::TakeCrashReports(const std::string& storageDir, const std::string& logDir) {
  try {
    urnet::CrashReportFacts facts;
    facts.AppVersion = kAppVersion;
    // such as "ubuntu 24.04": the ids are plain words, where the pretty name
    // can hold a slash, which the sdk takes for no version
    for (const char* key : {G_OS_INFO_KEY_ID, G_OS_INFO_KEY_VERSION_ID}) {
      if (char* value = g_get_os_info(key)) {
        if (!facts.OsVersion.empty()) facts.OsVersion += ' ';
        facts.OsVersion += value;
        g_free(value);
      }
    }
    crashReports_ =
        urnet::newCrashReportStore(storageDir + "/crash-reports", urnet::EventPlatformLinux);
    if (const auto count = crashReports_->takeCrashFiles(logDir, facts); 0 < count) {
      g_message("sdkhost: %lld crash reports of a former run are kept",
                static_cast<long long>(count));
    }
  } catch (const std::exception& e) {
    g_warning("sdkhost: the crash files were not taken: %s", e.what());
  }
}

void SdkHost::CrashReportsChanged() {
  std::function<void()> changed;
  {
    std::scoped_lock lock(crashReportsChangedMutex_);
    changed = crashReportsChanged_;
  }
  if (changed) PostToMain(std::move(changed));
}

void SdkHost::OpenCrashReportVcLocked() {
  {
    std::scoped_lock lock(crashReportsChangedMutex_);
    if (!crashReportsChanged_) return;  // no screen shows yet
  }
  // the one before first: two of them would send a report twice
  CloseCrashReportVc();
  if (!crashReports_ || !api_) return;
  try {
    auto vc = api_->openCrashReportViewController(*crashReports_);
    auto sub = vc.addCrashReportListener(
        [this](std::optional<urnet::CrashReportSnapshot>) { CrashReportsChanged(); });
    vc.start();
    std::scoped_lock vcLock(crashReportVcMutex_);
    crashReportVc_ = std::move(vc);
    crashReportSub_ = std::move(sub);
  } catch (const std::exception& e) {
    g_warning("sdkhost: the crash reports did not open: %s", e.what());
  }
  // a question of the one before goes, or stays with this one's word
  CrashReportsChanged();
}

void SdkHost::CloseCrashReportVc() {
  std::scoped_lock vcLock(crashReportVcMutex_);
  crashReportSub_.reset();
  if (!crashReportVc_) return;
  try {
    crashReportVc_->close();
  } catch (const std::exception& e) {
    g_warning("sdkhost: the crash reports did not close: %s", e.what());
  }
  crashReportVc_.reset();
}

void SdkHost::StartCrashReports(std::function<void()> changed) {
  {
    std::scoped_lock lock(crashReportsChangedMutex_);
    if (crashReportsChanged_) return;
    crashReportsChanged_ = std::move(changed);
  }
  // the controller is made under mutex_, which a command may hold: on the
  // commands' worker, never here
  RunCommand(ConnectCommandQueue::Kind::Device, [this] {
    std::scoped_lock lock(mutex_);
    OpenCrashReportVcLocked();
  });
}

bool SdkHost::CrashReportPromptShows() {
  std::scoped_lock vcLock(crashReportVcMutex_);
  if (!crashReportVc_) return false;
  try {
    const auto snapshot = crashReportVc_->getSnapshot();
    return snapshot && snapshot->ShowPrompt;
  } catch (const std::exception& e) {
    g_warning("sdkhost: the crash reports could not be read: %s", e.what());
    return false;
  }
}

void SdkHost::AnswerCrashReportPrompt(bool send) {
  std::scoped_lock vcLock(crashReportVcMutex_);
  if (!crashReportVc_) return;
  try {
    if (send) {
      crashReportVc_->send();
    } else {
      crashReportVc_->dontSend();
    }
  } catch (const std::exception& e) {
    g_warning("sdkhost: the answer to the crash reports was refused: %s", e.what());
  }
}

void SdkHost::SetCreateNetworkName(const std::string& networkName) {
  std::scoped_lock nameLock(networkNameVcMutex_);
  if (!networkNameVc_) return;
  try {
    networkNameVc_->setNetworkName(networkName);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] network name check edit failed: %s\n", e.what());
  }
}

urnet::NetworkNameCheckSnapshot SdkHost::CreateNetworkNameCheck() {
  // before Initialize there is no check: the form shows an empty name
  urnet::NetworkNameCheckSnapshot empty;
  empty.state = urnet::NetworkNameCheckStateEmpty;
  std::scoped_lock nameLock(networkNameVcMutex_);
  if (!networkNameVc_) return empty;
  try {
    return networkNameVc_->getNetworkNameCheck().value_or(empty);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] network name check read failed: %s\n", e.what());
    return empty;
  }
}

void SdkHost::SetCreateNetworkNameListener(std::function<void()> changed) {
  std::scoped_lock lock(networkNameListenerMutex_);
  networkNameChanged_ = std::move(changed);
}

// ---- balance plumbing --------------------------------------------------------

std::optional<urnet::ByJwt> SdkHost::ParseByJwt() {
  // the main loop never reads the stored sign-in (StoredSignIn)
  if (OnMainLoop()) return PublishedStoredSignIn().claims;
  return ReadStoredSignInNow().claims;
}

std::string SdkHost::StoredByJwt() {
  if (OnMainLoop()) return PublishedStoredSignIn().byJwt;
  return ReadStoredSignInNow().byJwt;
}

std::string SdkHost::StoredClaimsJwt() {
  const StoredSignIn stored = OnMainLoop() ? PublishedStoredSignIn() : ReadStoredSignInNow();
  return stored.byJwt.empty() ? stored.byClientJwt : stored.byJwt;
}

void SdkHost::NoteSignIn(const std::string& byJwt) {
  std::string networkId = sso::JwtClaimString(byJwt, "network_id").value_or(std::string());
  std::scoped_lock lock(lastSignInMutex_);
  lastSignInNetworkId_ = std::move(networkId);
}

std::string SdkHost::LastSignInNetworkId() {
  if (IsLoggedIn()) {
    const std::string networkId =
        sso::JwtClaimString(StoredClaimsJwt(), "network_id").value_or(std::string());
    if (!networkId.empty()) return networkId;
  }
  std::scoped_lock lock(lastSignInMutex_);
  return lastSignInNetworkId_;
}

// ---- the account's sign-in beside this device's (AccountSignIn.hpp) ----------

void SdkHost::KeepAccountSignIn(const std::string& byJwt, std::function<void(AuthResult)> done,
                                uint64_t authEpoch) {
  // The sdk compares it with the device's client and changes the stored sign-in
  // under its auth lock: on the command queue, as every write of a sign-in.
  auto outcome = std::make_shared<std::string>();
  PostToMain([this, byJwt, done = std::move(done), authEpoch, outcome] {
    RunCommand(
        ConnectCommandQueue::Kind::Device,
        [this, byJwt, authEpoch, outcome] {
          std::scoped_lock lock(mutex_);
          if (!AuthEpochCurrent(authEpoch) || !networkSpace_) return;
          try {
            *outcome = networkSpace_->keepAccountSignIn(byJwt);
          } catch (const std::exception& e) {
            g_warning("sdkhost: the account's sign-in was not kept: %s", e.what());
            *outcome = urnet::AccountSignInNotStored;
          }
        },
        [this, done, authEpoch, outcome] {
          if (!AuthEpochCurrent(authEpoch)) {
            done({false, false, "superseded by closing the sign-in"});
            return;
          }
          AuthResult answer;
          answer.ok = *outcome == urnet::AccountSignInKept;
          if (!answer.ok) {
            const account_sign_in::Text text = account_sign_in::RefusalText(*outcome);
            answer.error = *outcome;
            answer.apiFailed = true;
            answer.refusalText = g_dpgettext2(GETTEXT_PACKAGE, text.key, text.english);
          }
          done(answer);
        });
  });
}

void SdkHost::DecideLowDataWarning(urnet::SubscriptionBalanceResult result,
                                   LowDataWarningDecided done) {
  const bool posted = lowDataDecider_.Post([this, result = std::move(result), done] {
    // the space's LocalState, by the stored sign-in's handle of its own, so
    // the decisions wait on neither mutex_ nor a command
    std::shared_ptr<urnet::LocalState> localState;
    {
      std::scoped_lock lock(storedSignInMutex_);
      localState = storedSignInLocalState_;
    }
    std::optional<urnet::LowDataWarning> warning;
    bool ended = false;
    if (localState) {
      // in this order for the same balance: a warning it just returned is
      // not over
      warning = LowDataWarningForBalance(*localState, result);
      ended = LowDataWarningEndedForBalance(*localState, result);
    }
    if (done) PostToMain([done, warning, ended] { done(warning, ended); });
  });
  // refused only once ~SdkHost stopped the worker
  if (!posted) g_message("sdkhost: a low data warning decision dropped: the app is quitting");
}

std::optional<urnet::LowDataWarning> SdkHost::LowDataWarningForBalance(
    const urnet::LocalState& localState, const urnet::SubscriptionBalanceResult& result) {
  try {
    return urnet::lowDataWarningForBalance(localState, result);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] low data warning failed: %s\n", e.what());
    return std::nullopt;
  }
}

bool SdkHost::LowDataWarningEndedForBalance(const urnet::LocalState& localState,
                                            const urnet::SubscriptionBalanceResult& result) {
  try {
    return urnet::lowDataWarningEndedForBalance(localState, result);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] low data warning end failed: %s\n", e.what());
    return false;
  }
}

void SdkHost::RefreshJwt() {
  // device_ is mutex_'s: on the command queue, never on the main loop
  RunCommand(ConnectCommandQueue::Kind::Device, [this] {
    std::scoped_lock lock(mutex_);
    if (!device_) return;  // refreshed on the next device creation anyway
    try {
      device_->refreshToken(0);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] refresh token failed: %s\n", e.what());
    }
  });
}

// ---- Sign in with a wallet (Solana / Bittensor via ur.io/wallet-connect) ----

void SdkHost::SetupWalletCallbacks() {
  // Every return goes to the flow waiting for it (WalletBridgeRoute.hpp), and
  // one nobody waits for is dropped. The bridge page keeps "Return to
  // URnetwork" on screen after its automatic redirect and the key pair lives
  // until the next Connect, so a second delivery of a connect return decrypts
  // again: it must never become a wallet sign-in in a signed-in app. A wallet
  // sign-in is waiting exactly when walletAuthDone_ is set.
  //
  // Solana signs in in two hops: connect first, then ask the wallet to sign the
  // challenge. (Bittensor never fires this — it signs in a single hop.)
  wallet_.on_public_key = [this](std::string publicKey, WalletConnect::Provider provider) {
    bridge::PublicKeyRoute route = bridge::PublicKeyRoute::Drop;
    uint64_t flow = 0;
    {
      std::scoped_lock lock(mutex_);
      flow = walletFlows_.Latest();
      route = bridge::RoutePublicKey(provider == WalletConnect::Provider::Bittensor,
                                     static_cast<bool>(walletAuthDone_),
                                     static_cast<bool>(walletAddDone_));
    }
    switch (route) {
      case bridge::PublicKeyRoute::Drop:
        std::fprintf(stderr,
                     "[wallet] a connect return arrived with no flow in flight, ignoring it\n");
        return;
      case bridge::PublicKeyRoute::SignIn:
      case bridge::PublicKeyRoute::AddSignIn:
        // both sign a fresh challenge; the signature route decides where it goes
        break;
    }
    // a wallet being added asks under the add purpose: the server issues an add
    // challenge only to the network whose credential asks, and add-auth takes no other
    RequestWalletChallenge(kSolanaBlockchain, publicKey,
                           std::string(bridge::ChallengePurpose(route)),
                           [this, flow](std::optional<std::string> message, std::string error) {
      if (!message) {
        // a newer wallet flow owns the slots now: it is not failed for this one
        if (!WalletFlowIsCurrent(flow)) return;
        FailWalletOperation(error.empty() ? "could not fetch wallet challenge" : error);
        return;
      }
      PostToMain([this, flow, message = *message] {
        if (!WalletFlowIsCurrent(flow)) return;  // a newer flow owns the bridge now
        wallet_.SignMessage(message);
      });
    });
  };
  // Either way the wallet address is on the WalletConnect by now: solana set it
  // on the connect callback, bittensor returns it alongside the signature.
  wallet_.on_signature = [this](std::string signature) {
    // A plain signing request (SignBittensorConnect) never authenticates: the
    // signature goes back to the caller with the address and the message. A
    // signature nobody waits for (a superseded or abandoned tab) is dropped: it
    // must not reach AuthLoginWithWallet, which would move the session.
    // A wallet being added (AddSignInWithSolana / AddSignInWithBittensor) goes
    // to add-auth on this session, ahead of any sign-in.
    std::function<void(WalletSignature)> signDone;
    std::function<void(AddSignInResult)> addDone;
    addsignin::WalletChain addChain = addsignin::WalletChain::Solana;
    bridge::SignatureRoute route = bridge::SignatureRoute::Drop;
    {
      std::scoped_lock lock(mutex_);
      route = bridge::RouteSignature(static_cast<bool>(walletSignDone_),
                                     static_cast<bool>(walletCreateDone_),
                                     static_cast<bool>(walletAuthDone_),
                                     static_cast<bool>(walletAddDone_));
      if (route == bridge::SignatureRoute::AnswerRequest) {
        signDone = std::move(walletSignDone_);
        walletSignDone_ = nullptr;
      } else if (route == bridge::SignatureRoute::AnswerAdd) {
        addDone = std::move(walletAddDone_);
        walletAddDone_ = nullptr;
        addChain = walletAddChain_;
      }
    }
    switch (route) {
      case bridge::SignatureRoute::Drop:
        std::fprintf(stderr,
                     "[wallet] a wallet signature arrived with no flow in flight, ignoring it\n");
        return;
      case bridge::SignatureRoute::AnswerRequest: {
        WalletSignature out;
        out.ok = true;
        out.address = wallet_.publicKey();
        out.signature = std::move(signature);
        out.message = wallet_.message();
        signDone(std::move(out));
        return;
      }
      case bridge::SignatureRoute::AnswerAdd:
        AddAuthMethod(addsignin::WalletArgs(addChain, wallet_.publicKey(), signature,
                                            wallet_.message()),
                      std::move(addDone));
        return;
      case bridge::SignatureRoute::FinishCreate:
        FinishCreateNetworkWithWallet(signature);
        return;
      case bridge::SignatureRoute::SignIn:
        break;
    }
    const bool bittensor = wallet_.provider() == WalletConnect::Provider::Bittensor;
    AuthLoginWithWallet(wallet_.publicKey(), signature, wallet_.message(),
                        bittensor ? urnet::TAO : kSolanaBlockchain);
  };
  // The sign-in return (the api's oauth callback): only the attempt in flight is accepted (echoed
  // state, token minted for the nonce), then the identity token signs in.
  wallet_.on_sso = [this](std::string provider, std::string jwt, std::string state,
                          std::string error) {
    sso::Return r;
    r.provider = provider;
    r.authJwt = jwt;
    r.state = state;
    r.error = error;
    sso::Verdict verdict;
    bool attemptReturn = false;
    addsignin::Owner owner = addsignin::Owner::None;
    std::function<void(AddSignInResult)> addDone;
    {
      std::scoped_lock lock(mutex_);
      verdict = sso::CheckReturn(r, ssoProvider_, ssoState_, ssoNonce_);
      // a return that echoes the state ends the attempt either way; a stray
      // one (no attempt, another state) leaves a live attempt untouched
      attemptReturn = sso::IsAttemptReturn(r, ssoState_);
      if (attemptReturn) {
        owner = ssoOwner_;
        if (owner == addsignin::Owner::AddSignIn) {
          addDone = std::move(ssoAddDone_);
          ssoAddDone_ = nullptr;
        }
        ssoOwner_ = addsignin::Owner::None;
        ssoProvider_.clear();
        ssoState_.clear();
        ssoNonce_.clear();
      }
    }
    // a stray return (another attempt's state, or none in flight) is
    // dropped: it never fails the attempt in flight nor a wallet operation,
    // and the attempt keeps waiting for its own return. The state compared
    // is the attempt's, read under the lock (it compared the return's state
    // with itself, which never differed, so a stray return failed the
    // sign-in in flight).
    if (!attemptReturn) {
      std::fprintf(stderr, "[sso] ignored a return that is not the attempt in flight's (%s)\n",
                   sso::LogReason(r, verdict).c_str());
      return;
    }
    if (!verdict.ok) {
      std::fprintf(stderr, "[sso] rejected return for %s: %s\n", provider.c_str(),
                   sso::LogReason(r, verdict).c_str());
      // the attempt's own return carried the refusal of the api's callback:
      // its words for the screen, "" for none a person can read, such as a
      // bare code (sdk SignInRefusalText)
      const std::string refusalText = owner != addsignin::Owner::None && !r.error.empty()
                                          ? urnet::signInRefusalText(r.error)
                                          : std::string();
      if (owner == addsignin::Owner::AddSignIn) {
        if (addDone) {
          AddSignInResult refused{false, verdict.error};
          refused.refusalText = refusalText;
          addDone(refused);
        }
        return;
      }
      if (owner == addsignin::Owner::SignIn) {
        FailSsoSignIn(verdict.error, refusalText);
        return;
      }
      FailWalletOperation(verdict.error);
      return;
    }
    switch (addsignin::RouteSso(owner)) {
      case addsignin::SsoRoute::AddSignIn: {
        // the identity token is added to this network; it never signs in
        const addsignin::Method method = provider == sso::kProviderApple
                                             ? addsignin::Method::Apple
                                             : addsignin::Method::Google;
        AddAuthMethod(addsignin::ProviderArgs(method, jwt), std::move(addDone));
        return;
      }
      case addsignin::SsoRoute::SignIn:
        AuthLoginWithSso(provider, jwt);
        return;
      case addsignin::SsoRoute::Drop:
        std::fprintf(stderr, "[sso] a return with no owner, ignoring it\n");
        return;
    }
  };
  wallet_.on_error = [this](std::string err) {
    // walletAuthDone_ is set on the UI thread and consumed on wallet/SDK
    // callback threads: take it under the lock, invoke it outside
    std::function<void(WalletSignature)> signDone;
    std::function<void(AddSignInResult)> addDone;
    std::function<void(AuthResult)> done;
    {
      std::scoped_lock lock(mutex_);
      signDone = std::move(walletSignDone_);
      walletSignDone_ = nullptr;
      if (!signDone) {
        addDone = std::move(walletAddDone_);
        walletAddDone_ = nullptr;
      }
      if (walletCreateDone_) {
        done = std::move(walletCreateDone_);
        pendingWalletNetworkName_.clear();
        pendingWalletReferralCode_.clear();
      } else {
        done = std::move(walletAuthDone_);
      }
      walletAuthDone_ = nullptr;
      walletCreateDone_ = nullptr;
    }
    if (signDone) {
      WalletSignature out;
      out.error = err;
      signDone(std::move(out));
      return;
    }
    if (addDone) {
      addDone({false, err});
      return;
    }
    if (done) done({false, false, err});
  };
  // The Microsoft and X returns (the api's oauth callback): the sdk's attempt
  // in flight judges a return of its own provider whole (FinishApiSignIn).
  wallet_.on_api_return = [this](std::string provider, std::string returnUrl) {
    FinishApiSignIn(provider, returnUrl);
  };
}

bool SdkHost::WalletFlowIsCurrent(uint64_t flow) {
  {
    std::scoped_lock lock(mutex_);
    if (walletFlows_.IsCurrent(flow)) return true;
  }
  std::fprintf(stderr, "[wallet] a challenge arrived for a superseded wallet flow; the bridge "
                       "stays with the newer one\n");
  return false;
}

void SdkHost::SignInWithSolana(WalletConnect::Provider provider,
                               std::function<void(AuthResult)> done) {
  CancelPendingAddSignIn("superseded by a wallet sign-in");
  {
    std::scoped_lock lock(mutex_);
    walletFlows_.Begin();
    pendingWalletAuth_.reset();
    walletAuthEpoch_ = CaptureAuthEpoch();
    walletAuthDone_ = std::move(done);
  }
  wallet_.Connect(provider);  // opens the browser; the rest continues on the deep-link callback
}

void SdkHost::SignInWithBittensor(const std::string& walletId,
                                  std::function<void(AuthResult)> done) {
  CancelPendingAddSignIn("superseded by a wallet sign-in");
  uint64_t flow = 0;
  {
    std::scoped_lock lock(mutex_);
    flow = walletFlows_.Begin();
    pendingWalletAuth_.reset();
    walletAuthEpoch_ = CaptureAuthEpoch();
    walletAuthDone_ = std::move(done);
    bittensorWalletId_ = walletId;
  }
  // one hop: the wallet signs the challenge and the rest continues on the
  // urnetwork://bittensor-sign-message callback
  StartBittensorSession(walletId, std::string(bittensor::kPurposeLogin), std::string(), flow,
                        nullptr);
}

void SdkHost::StartBittensorSession(
    const std::string& walletId, const std::string& purpose, const std::string& expectedAddress,
    uint64_t flow, std::function<bool(const std::string& message)> prepare,
    std::function<void(const std::string& error)> fail,
    std::optional<urnet::SnNetworkConsentChallengeResult> consent,
    std::optional<std::string> fleetMessage) {
  if (!fail) fail = [this](const std::string& error) { FailWalletOperation(error); };
  if (!api_) {
    fail("no api");
    return;
  }
  std::shared_ptr<urnet::BittensorWalletSession> session;
  std::optional<urnet::AuthWalletChallengeArgs> args;
  try {
    session = std::make_shared<urnet::BittensorWalletSession>(urnet::newBittensorWalletSession(
        walletId, std::string(bittensor::kPlatform), purpose,
        std::string(bittensor::kRedirectLink)));
    // the WalletConnect page pairs with this build's project id (empty: the
    // page's own); the other wallets' pages never see it
    if (bittensor::SendsWalletConnectProjectId(walletId)) {
      session->setWalletConnectProjectId(kWalletConnectProjectId);
    }
    if (consent) {
      // a consent brings the challenge SnNetworkConsentChallenge issued: the
      // session keeps its message verbatim and binds its coldkey and its
      // expiry, refusing one already past (challenge_expired)
      session->setNetworkConsentChallenge(consent, g_get_real_time() / 1000);
    } else if (fleetMessage) {
      // ...and so does a spot's key approval: the claim's own message, bound to
      // the coldkey that has to sign it
      session->setFleetAuthorization(*fleetMessage, expectedAddress, g_get_real_time() / 1000);
    } else {
      // blockchain TAO, the purpose, and the typed address when there is one
      args = session->challengeArgs(expectedAddress);
    }
  } catch (const std::exception& e) {
    fail(e.what());
    return;
  }
  const bool ownsAnswer = static_cast<bool>(prepare);
  // the wallet transport, on the main loop once the session holds its challenge
  auto open = [this, flow, session, prepare = std::move(prepare), fail] {
    // A Solana sign-in or add that started while this challenge was fetched
    // owns the bridge now: opening a Bittensor tab would also reset its keypair,
    // so its Phantom or Solflare return could no longer be read.
    if (!WalletFlowIsCurrent(flow)) {
      if (prepare) fail("superseded by another wallet flow");
      return;
    }
    const std::string message = session->message();
    if (prepare && !prepare(message)) return;
    wallet_.SignWithBittensor(session);
  };
  if (consent || fleetMessage) {
    PostToMain(std::move(open));
    return;
  }
  if (!args) {
    fail("could not fetch wallet challenge");
    return;
  }
  api_->authWalletChallenge(*args, [this, flow, session, ownsAnswer, fail, open = std::move(open)](
                                       std::optional<urnet::AuthWalletChallengeResult> result,
                                       std::optional<std::string> err) mutable {
    std::string error;
    NoteApiError(err);
    if (err) {
      error = *err;
    } else if (!result) {
      error = "wallet challenge returned no result";
    } else if (result->error && !result->error->message.empty()) {
      error = result->error->message;
    } else {
      try {
        // checks the message is a well formed challenge; starts its expiry
        session->setChallenge(result, g_get_real_time() / 1000);
      } catch (const std::exception& e) {
        error = e.what();
      }
    }
    if (!error.empty()) {
      // a newer wallet flow owns the slots now: it is not failed for this one
      // (a flow with its own `prepare` still owns its answer, though)
      if (!WalletFlowIsCurrent(flow)) {
        if (ownsAnswer) fail("superseded by another wallet flow");
        return;
      }
      fail(error);
      return;
    }
    PostToMain(std::move(open));
  });
}

void SdkHost::SignInWithSso(const std::string& provider, std::function<void(AuthResult)> done) {
  CancelPendingAddSignIn("superseded by a wallet sign-in");
  // a fresh state + nonce per attempt, never reused: the return is accepted
  // exactly once and only for this attempt
  std::string state;
  std::string nonce;
  if (char* s = g_uuid_string_random()) { state = s; g_free(s); }
  if (char* n = g_uuid_string_random()) { nonce = n; g_free(n); }
  // Google and Apple run their own web flow: the state carries the platform
  // claim the api's callback reads to redirect back to this app
  // (urnetwork://oauth/<provider>). Microsoft's and X's attempts are the sdk's:
  // each mints the state and nonce, builds the api's start url and judges the
  // return (FinishApiSignIn). No other provider signs in this way.
  const bool apple = provider == sso::kProviderApple;
  const bool google = provider == sso::kProviderGoogle;
  const bool throughApi = sso::SignsInThroughApi(provider);
  if (!apple && !google && !throughApi) {
    AuthResult r;
    r.error = "unknown sign-in provider";
    if (done) done(r);
    return;
  }
  std::shared_ptr<ApiSignInAttempt> apiAttempt;
  if (throughApi) {
    std::string error;
    apiAttempt = NewApiSignInAttempt(provider, error);
    if (!apiAttempt) {
      AuthResult r;
      r.error = error;
      r.sso = true;
      if (done) done(r);
      return;
    }
    state = apiAttempt->state;
    nonce = apiAttempt->nonce;
  } else {
    state = sso::OAuthState(state);
  }
  std::string apiUrl;
  {
    std::scoped_lock lock(mutex_);
    const uint64_t flow = walletFlows_.Begin();
    pendingWalletAuth_.reset();
    pendingSsoAuth_ = false;
    pendingSsoType_.clear();
    pendingSsoJwt_.clear();
    ssoProvider_ = provider;
    ssoState_ = state;
    ssoNonce_ = nonce;
    ssoOwner_ = addsignin::Owner::SignIn;
    apiAttempt_ = apiAttempt;  // none for Google and Apple
    apiAttemptFlow_ = flow;
    walletAuthEpoch_ = CaptureAuthEpoch();
    walletAuthDone_ = std::move(done);
    if (networkSpace_) apiUrl = networkSpace_->getApiUrl();
  }
  // opens the browser; the rest continues on the deep-link callback
  if (apple) {
    wallet_.SignInWithApple(apiUrl, state, nonce);
  } else if (google) {
    wallet_.SignInWithGoogle(apiUrl, state, nonce);
  } else {
    wallet_.SignInThroughApi(provider, apiAttempt->startUrl(apiUrl), state, nonce);
  }
}

// ---- the single sign-on stack (SsoStack.hpp) --------------------------------

std::vector<std::string> SdkHost::DefaultSignInStack() {
  try {
    // no api list: the sdk's DefaultSignInMethods, as this build runs them
    if (const std::optional<urnet::StringList> stack =
            urnet::signInStack(std::nullopt, sso::BuildSignInMethods())) {
      return *stack;
    }
  } catch (const std::exception& e) {
    g_warning("sdkhost: the default sign-in stack threw: %s", e.what());
  }
  // should the call answer nothing, every provider this build runs
  return sso::BuildSignInMethods();
}

std::optional<urnet::SignInMethodsViewController> SdkHost::OpenSignInMethods() {
  std::shared_ptr<urnet::NetworkSpace> space;
  {
    std::scoped_lock lock(signInSpaceMutex_);
    space = signInSpace_;
  }
  if (!space || !*space) return std::nullopt;
  try {
    return space->openSignInMethodsViewController(sso::BuildSignInMethods());
  } catch (const std::exception& e) {
    g_warning("sdkhost: the sign-in buttons did not open: %s", e.what());
    return std::nullopt;
  }
}

// ---- add a sign-in method (AddSignInFlow.hpp) -------------------------------
// The login's own flows, ending in add-auth on this session instead of
// authLogin: the jwt is never replaced and the app never becomes the added
// identity.

void SdkHost::CancelPendingAddSignIn(const std::string& reason) {
  std::function<void(AddSignInResult)> walletDone;
  std::function<void(AddSignInResult)> ssoDone;
  {
    std::scoped_lock lock(mutex_);
    walletDone = std::move(walletAddDone_);
    walletAddDone_ = nullptr;
    ssoDone = std::move(ssoAddDone_);
    ssoAddDone_ = nullptr;
    if (ssoOwner_ == addsignin::Owner::AddSignIn) {
      // its return, if it still comes, matches no attempt and is dropped
      ssoOwner_ = addsignin::Owner::None;
      ssoProvider_.clear();
      ssoState_.clear();
      ssoNonce_.clear();
      apiAttempt_.reset();
    }
  }
  if (walletDone) walletDone({false, reason});
  if (ssoDone) ssoDone({false, reason});
}

void SdkHost::CancelPendingWalletSign(const std::string& reason) {
  std::function<void(WalletSignature)> signDone;
  {
    std::scoped_lock lock(mutex_);
    signDone = std::move(walletSignDone_);
    walletSignDone_ = nullptr;
  }
  if (!signDone) return;
  WalletSignature out;
  out.error = reason;
  signDone(std::move(out));
}

void SdkHost::CancelAddSignIn() {
  bool cancelSession = false;
  {
    std::scoped_lock lock(mutex_);
    cancelSession = static_cast<bool>(walletAddDone_);
    walletAddDone_ = nullptr;
    ssoAddDone_ = nullptr;
    if (ssoOwner_ == addsignin::Owner::AddSignIn) {
      ssoOwner_ = addsignin::Owner::None;
      ssoProvider_.clear();
      ssoState_.clear();
      ssoNonce_.clear();
      apiAttempt_.reset();
    }
    // a challenge still being fetched for the add opens no tab
    if (cancelSession) walletFlows_.Begin();
  }
  if (!cancelSession) return;
  if (auto session = wallet_.bittensorSession()) {
    if (session->purpose() == bittensor::kPurposeAdd && session->state() != "signed") {
      session->cancel();
    }
  }
}

void SdkHost::AddSignInWithSso(const std::string& provider,
                               std::function<void(AddSignInResult)> done) {
  CancelPendingAddSignIn("superseded by another sign-in method");
  const bool apple = provider == sso::kProviderApple;
  const bool google = provider == sso::kProviderGoogle;
  const bool throughApi = sso::SignsInThroughApi(provider);
  if (!apple && !google && !throughApi) {
    if (done) done({false, "unknown sign-in provider"});
    return;
  }
  // a fresh state + nonce per attempt, as for a sign-in (Microsoft's and X's
  // the sdk's)
  std::string state;
  std::string nonce;
  if (char* s = g_uuid_string_random()) { state = s; g_free(s); }
  if (char* n = g_uuid_string_random()) { nonce = n; g_free(n); }
  std::shared_ptr<ApiSignInAttempt> apiAttempt;
  if (throughApi) {
    std::string error;
    apiAttempt = NewApiSignInAttempt(provider, error);
    if (!apiAttempt) {
      if (done) done({false, error});
      return;
    }
    state = apiAttempt->state;
    nonce = apiAttempt->nonce;
  } else {
    state = sso::OAuthState(state);
  }
  std::string apiUrl;
  {
    std::scoped_lock lock(mutex_);
    const uint64_t flow = walletFlows_.Begin();
    ssoProvider_ = provider;
    ssoState_ = state;
    ssoNonce_ = nonce;
    apiAttempt_ = apiAttempt;  // none for Google and Apple
    apiAttemptFlow_ = flow;
    // the verified return goes to add-auth and never signs in (on_sso)
    ssoOwner_ = addsignin::Owner::AddSignIn;
    ssoAddDone_ = std::move(done);
    if (networkSpace_) apiUrl = networkSpace_->getApiUrl();
  }
  if (apple) {
    wallet_.SignInWithApple(apiUrl, state, nonce);
  } else if (google) {
    wallet_.SignInWithGoogle(apiUrl, state, nonce);
  } else {
    wallet_.SignInThroughApi(provider, apiAttempt->startUrl(apiUrl), state, nonce);
  }
}

// The Microsoft or X return (urnetwork://oauth/<microsoft|x>?...): the sdk's
// attempt in flight judges a return of its own provider (finish: the echoed
// state, the token's nonce, the attempt's age). Another attempt's return
// (not_this_attempt), or another provider's, leaves it waiting. Any other
// answer ends it: a verified identity token goes to the attempt's owner as a
// Google or Apple one does (on_sso), a sign-in to authLogin and an add to
// add-auth, and a refusal goes to the owner as a sso::BrowserFailure its screen
// words. A return that lands after a newer wallet or sso flow started is
// dropped: that flow owns the slots now.
void SdkHost::FinishApiSignIn(const std::string& provider, const std::string& returnUrl) {
  std::shared_ptr<ApiSignInAttempt> attempt;
  {
    std::scoped_lock lock(mutex_);
    attempt = apiAttempt_;
  }
  if (!attempt || attempt->provider != provider) {
    std::fprintf(stderr, "[sso] a %s return with no attempt of its own in flight, ignoring it\n",
                 provider.c_str());
    return;
  }
  std::string idToken;
  std::string refusal;
  try {
    idToken = attempt->finish(returnUrl);
    if (idToken.empty()) refusal = "the return carried no identity token";
  } catch (const std::exception& e) {
    refusal = e.what();
  }
  sso::BrowserFailure failure = sso::BrowserFailure::None;
  if (!refusal.empty()) {
    // the code alone is logged: the text after it can be the provider's own
    const std::string code = urnet::browserSignInErrorCodeOf(refusal);
    failure = sso::BrowserFailureFor(code);
    std::fprintf(stderr, "[sso] the %s return was refused (%s)\n", provider.c_str(),
                 code.empty() ? "no code" : code.c_str());
    // a stray or replayed return: the attempt waits on for its own
    if (failure == sso::BrowserFailure::KeepWaiting) return;
  }
  addsignin::Owner owner = addsignin::Owner::None;
  std::function<void(AddSignInResult)> addDone;
  std::function<void(AuthResult)> signInDone;
  {
    std::scoped_lock lock(mutex_);
    if (apiAttempt_ != attempt || !walletFlows_.IsCurrent(apiAttemptFlow_)) {
      std::fprintf(stderr, "[sso] a %s return for a superseded attempt, ignoring it\n",
                   provider.c_str());
      return;
    }
    owner = ssoOwner_;
    if (owner == addsignin::Owner::AddSignIn) {
      addDone = std::move(ssoAddDone_);
      ssoAddDone_ = nullptr;
    } else if (owner == addsignin::Owner::SignIn && failure != sso::BrowserFailure::None) {
      // a verified token's sign-in takes its completion itself (AuthLoginWithSso)
      signInDone = std::move(walletAuthDone_);
      walletAuthDone_ = nullptr;
    }
    apiAttempt_.reset();
    ssoOwner_ = addsignin::Owner::None;
    ssoProvider_.clear();
    ssoState_.clear();
    ssoNonce_.clear();
  }
  if (failure != sso::BrowserFailure::None) {
    // the server's or the provider's words for a refused return (code failed),
    // "" for every other code and for none a person can read (sdk
    // BrowserSignInRefusalText): the screen shows them or its own line
    const std::string refusalText = urnet::browserSignInRefusalText(refusal);
    if (addDone) {
      AddSignInResult r;
      r.error = refusal;
      r.browserFailure = failure;
      r.refusalText = refusalText;
      addDone(r);
    }
    if (signInDone) {
      AuthResult r;
      r.error = refusal;
      r.sso = true;
      r.browserFailure = failure;
      r.browserProvider = provider;
      r.refusalText = refusalText;
      signInDone(r);
    }
    return;
  }
  switch (addsignin::RouteSso(owner)) {
    case addsignin::SsoRoute::AddSignIn:
      // the identity token is added to this network; it never signs in
      AddAuthMethod(addsignin::ProviderArgs(addsignin::MethodForSsoProvider(provider), idToken),
                    std::move(addDone));
      return;
    case addsignin::SsoRoute::SignIn:
      // the provider id is the token's auth_jwt_type (the static_asserts above)
      AuthLoginWithSso(provider, idToken);
      return;
    case addsignin::SsoRoute::Drop:
      std::fprintf(stderr, "[sso] a %s return with no owner, ignoring it\n", provider.c_str());
      return;
  }
}

void SdkHost::AddSignInWithSolana(WalletConnect::Provider provider,
                                  std::function<void(AddSignInResult)> done) {
  if (provider == WalletConnect::Provider::Bittensor) {
    if (done) done({false, "not a solana wallet provider"});
    return;
  }
  CancelPendingAddSignIn("superseded by another sign-in method");
  std::function<void(WalletSignature)> signDone;
  {
    std::scoped_lock lock(mutex_);
    walletFlows_.Begin();
    // a waiting signature request would take this wallet's signature first
    signDone = std::move(walletSignDone_);
    walletSignDone_ = nullptr;
    walletAddChain_ = addsignin::WalletChain::Solana;
    walletAddDone_ = std::move(done);
  }
  if (signDone) {
    WalletSignature out;
    out.error = "superseded by another sign-in method";
    signDone(std::move(out));
  }
  // connect, then the challenge is signed (on_public_key, AddSignIn) and the
  // signature goes to add-auth (on_signature, AnswerAdd)
  wallet_.Connect(provider);
}

void SdkHost::AddSignInWithBittensor(const std::string& walletId,
                                     std::function<void(AddSignInResult)> done) {
  CancelPendingAddSignIn("superseded by another sign-in method");
  std::function<void(WalletSignature)> signDone;
  uint64_t flow = 0;
  {
    std::scoped_lock lock(mutex_);
    flow = walletFlows_.Begin();
    signDone = std::move(walletSignDone_);
    walletSignDone_ = nullptr;
    walletAddChain_ = addsignin::WalletChain::Bittensor;
    walletAddDone_ = std::move(done);
  }
  if (signDone) {
    WalletSignature out;
    out.error = "superseded by another sign-in method";
    signDone(std::move(out));
  }
  // purpose "add": a login or create session refuses this return, and the
  // proof (on_signature, AnswerAdd) goes to add-auth
  StartBittensorSession(walletId, std::string(bittensor::kPurposeAdd), std::string(), flow,
                        nullptr);
}

void SdkHost::AddAuthMethod(const addsignin::Args& in, std::function<void(AddSignInResult)> done) {
  if (!done) done = [](AddSignInResult) {};
  if (!addsignin::SuppliesMethod(in)) {
    done({false, "no auth method supplied"});
    return;
  }
  if (!api_) {
    done({false, "no api"});
    return;
  }
  urnet::AddAuthArgs args{};
  if (!in.userAuth.empty()) args.user_auth = in.userAuth;
  if (!in.password.empty()) args.password = in.password;
  if (!in.authJwt.empty()) args.auth_jwt = in.authJwt;
  if (!in.authJwtType.empty()) args.auth_jwt_type = in.authJwtType;
  if (!in.walletAddress.empty()) {
    urnet::WalletAuthArgs wallet{};
    wallet.wallet_address = in.walletAddress;  // base58 (solana) | ss58 (TAO)
    wallet.wallet_signature = in.walletSignature;
    wallet.wallet_message = in.walletMessage;
    wallet.blockchain = in.blockchain;
    args.wallet_auth = wallet;
  }
  // an sso identity's refusal carries the server's words for the sheet
  const bool sso = !in.authJwtType.empty();
  // add-auth answers no jwt: the session's own stays installed
  api_->addAuth(std::optional<urnet::AddAuthArgs>(args),
                [done, sso](std::optional<urnet::AddAuthResult> result,
                            std::optional<std::string> err) {
                  if (err) {
                    done({false, *err});
                    return;
                  }
                  if (!result) {
                    done({false, std::string()});
                    return;
                  }
                  if (result->error) {
                    // the server's words, "" for none a person can read (sdk
                    // SignInRefusalText): the sheet shows them or its own line
                    AddSignInResult refused{false, result->error->message};
                    if (sso) refused.refusalText = urnet::signInRefusalText(result->error->message);
                    done(refused);
                    return;
                  }
                  done({true, std::string()});
                });
}

void SdkHost::AuthLoginWithSso(const std::string& provider, const std::string& jwt) {
  uint64_t authEpoch = 0;
  uint64_t flow = 0;
  {
    std::scoped_lock lock(mutex_);
    authEpoch = walletAuthEpoch_;
    flow = walletFlows_.Latest();
  }
  if (!AuthEpochCurrent(authEpoch)) return;
  urnet::AuthLoginArgs args;
  args.auth_jwt_type = provider;
  args.auth_jwt = jwt;
  api_->authLogin(args, [this, provider, jwt, authEpoch, flow](std::optional<urnet::AuthLoginResult> result,
                                              std::optional<std::string> err) {
    std::function<void(AuthResult)> done;
    {
      std::scoped_lock lock(mutex_);
      if (!AuthEpochCurrent(authEpoch) || !walletFlows_.IsCurrent(flow)) return;
      done = std::move(walletAuthDone_);
      walletAuthDone_ = nullptr;
    }
    auto fail = [&done](const std::string& message, const ApiFailure& failure) {
      AuthResult r;
      r.error = message;
      r.sso = true;
      r.apiErrorKind = failure.kind;
      r.retryAfterMillis = failure.retryAfterMillis;
      if (done) done(r);
    };
    NoteApiError(err);
    if (err) { fail(*err, ApiFailureOf(err)); return; }
    if (!result) { fail("no result", ApiFailure{api_error::kFailed, 0}); return; }
    if (result->error && team_sign_in::Required(result->error->code)) {
      AuthResult refused = TeamRequired();
      refused.sso = true;
      if (done) done(refused);
      return;
    }
    // the account's cap of active sessions: the screen says where to sign
    // sessions out, not the sso attempt's generic line
    if (result->error && session_limit::Refused(result->error->code)) {
      AuthResult refused;
      refused.error = result->error->message;
      refused.sso = true;
      refused.sessionLimit = true;
      if (done) done(refused);
      return;
    }
    if (result->error && !result->error->message.empty()) {
      // the server's words, "" for none a person can read (sdk
      // SignInRefusalText): the screen shows them or its own line
      AuthResult refused;
      refused.error = result->error->message;
      refused.sso = true;
      refused.refusalText = urnet::signInRefusalText(result->error->message);
      if (done) done(refused);
      return;
    }
    if (result->network && !result->network->by_jwt.empty()) {
      RegisterOwnSignIn(result->network->by_jwt, done ? done : [](AuthResult) {}, authEpoch);
      return;
    }
    if (result->auth_allowed && !result->auth_allowed->empty()) {
      // the account exists under other sign-in methods
      AuthResult r;
      r.sso = true;
      for (const auto& method : *result->auth_allowed) {
        if (!r.authAllowed.empty()) r.authAllowed += ", ";
        r.authAllowed += method;
      }
      if (done) done(r);
      return;
    }
    // Authenticated identity with no network yet: keep the token and route
    // into the create-network page (the web's ssoCreateNetworkView), its name
    // field starting with the name the server suggests (an X sign-in's handle,
    // AuthLoginResult.network_name; none for the other providers).
    {
      std::scoped_lock lock(mutex_);
      if (!AuthEpochCurrent(authEpoch) || !walletFlows_.IsCurrent(flow)) return;
      pendingSsoAuthEpoch_ = authEpoch;
      pendingSsoAuth_ = true;
      pendingSsoType_ = provider;
      pendingSsoJwt_ = jwt;
    }
    if (done) {
      AuthResult r;
      r.sso = true;
      r.sso_needs_network = true;
      r.networkName = result->network_name.value_or(std::string());
      done(r);
    }
  });
}

void SdkHost::CreateNetworkWithPendingSso(const std::string& networkName,
                                          const std::string& referralCode,
                                          std::function<void(AuthResult)> done) {
  std::string type;
  std::string jwt;
  uint64_t authEpoch = 0;
  {
    std::scoped_lock lock(mutex_);
    if (!pendingSsoAuth_) {
      done({false, false, "no sign-in pending"});
      return;
    }
    type = pendingSsoType_;
    jwt = pendingSsoJwt_;
    authEpoch = pendingSsoAuthEpoch_;
  }
  if (!AuthEpochCurrent(authEpoch)) { done({false, false, "superseded by signing out"}); return; }
  urnet::NetworkCreateArgs args;
  ApplySignupPreferences(args);
  args.user_name = std::string();  // mac parity: always empty
  args.auth_jwt_type = type;
  args.auth_jwt = jwt;
  args.network_name = networkName;
  args.terms = true;  // the page's continue button is gated on the terms switch
  if (!referralCode.empty()) args.referral_code = referralCode;
  WaitingSignUp waiting;
  waiting.kind = SignUpKind::Sso;
  waiting.ssoType = type;
  waiting.ssoJwt = jwt;
  waiting.startedAtMs = g_get_monotonic_time() / 1000;
  waiting.epoch = authEpoch;
  SendSignUp(std::move(args), std::move(waiting), std::move(done));
}

// The create of an email, phone, sign-in provider or wallet sign-up, sent
// first or again. Its kind is read in the sdk's callback: an unknown outcome
// or a busy server keeps the request waiting, exactly as sent, for
// RetryPendingSignUp; anything else ends it (linux audit LIN-4).
void SdkHost::SendSignUp(urnet::NetworkCreateArgs args, WaitingSignUp waiting,
                         std::function<void(AuthResult)> done) {
  const uint64_t authEpoch = waiting.epoch;
  waiting.args = args;
  api_->networkCreate(args, [this, waiting, done, authEpoch](
                                std::optional<urnet::NetworkCreateResult> result,
                                std::optional<std::string> err) mutable {
    const ApiFailure failure = ApiFailureOf(err);
    {
      std::scoped_lock lock(pendingSignUpMutex_);
      if (err && signup::Waits(failure.kind) && AuthEpochCurrent(authEpoch)) {
        waiting.failedAtMs = g_get_monotonic_time() / 1000;
        waiting.apiErrorKind = failure.kind;
        waiting.retryAfterMillis = failure.retryAfterMillis;
        pendingSignUp_ = waiting;
      } else {
        // a definitive answer, or a failure that leaves nothing waiting
        pendingSignUp_.reset();
      }
    }
    if (waiting.kind != SignUpKind::Sso) {
      HandleNetworkCreateResult(std::move(result), std::move(err), std::move(done), authEpoch);
      return;
    }
    // a refused sso sign-up's server words, "" for none a person can read
    // (sdk SignInRefusalText): the create page shows them or its own line
    const std::string refusalText =
        result && result->error ? urnet::signInRefusalText(result->error->message) : std::string();
    HandleNetworkCreateResult(
        std::move(result), std::move(err),
        [this, done, authEpoch, refusalText](AuthResult r) {
          // the network exists once its client step ran: the token is spent,
          // and RetryClientStep finishes the sign-in
          if (r.ok || r.clientStepPending) {
            std::scoped_lock lock(mutex_);
            if (pendingSsoAuthEpoch_ == authEpoch) {
              pendingSsoAuth_ = false;
              pendingSsoType_.clear();
              pendingSsoJwt_.clear();
            }
          } else {
            r.refusalText = refusalText;
          }
          done(r);
        },
        authEpoch);
  });
}

bool SdkHost::HasPendingSsoAuth() {
  return ReadOnMain<bool>("HasPendingSsoAuth", [&]() -> bool {
    return pendingSsoAuth_;
  });
}

void SdkHost::RequestWalletChallenge(
    const std::string& blockchain, const std::string& walletAddress,
    const std::string& purpose,
    std::function<void(std::optional<std::string> message, std::string error)> done) {
  urnet::AuthWalletChallengeArgs args;
  args.blockchain = blockchain;
  if (!walletAddress.empty()) args.wallet_address = walletAddress;
  if (!purpose.empty()) args.purpose = purpose;
  api_->authWalletChallenge(args, [done = std::move(done)](
                                      std::optional<urnet::AuthWalletChallengeResult> result,
                                      std::optional<std::string> err) mutable {
    if (err) {
      done(std::nullopt, *err);
      return;
    }
    if (!result) {
      done(std::nullopt, "wallet challenge returned no result");
      return;
    }
    if (result->error && !result->error->message.empty()) {
      done(std::nullopt, result->error->message);
      return;
    }
    if (!result->message_template || result->message_template->empty()) {
      done(std::nullopt, "wallet challenge returned no message");
      return;
    }
    done(*result->message_template, std::string());
  });
}

void SdkHost::FailWalletOperation(const std::string& error) {
  std::function<void(WalletSignature)> signDone;
  std::function<void(AddSignInResult)> addDone;
  std::function<void(AuthResult)> done;
  {
    std::scoped_lock lock(mutex_);
    signDone = std::move(walletSignDone_);
    walletSignDone_ = nullptr;
    if (!signDone) {
      addDone = std::move(walletAddDone_);
      walletAddDone_ = nullptr;
    }
    if (walletCreateDone_) {
      done = std::move(walletCreateDone_);
      pendingWalletNetworkName_.clear();
      pendingWalletReferralCode_.clear();
    } else {
      done = std::move(walletAuthDone_);
    }
    walletAuthDone_ = nullptr;
    walletCreateDone_ = nullptr;
  }
  if (signDone) {
    WalletSignature out;
    out.error = error;
    signDone(std::move(out));
    return;
  }
  if (addDone) {
    addDone({false, error});
    return;
  }
  if (done) done({false, false, error});
}

void SdkHost::FailSsoSignIn(const std::string& error, const std::string& refusalText) {
  std::function<void(AuthResult)> done;
  {
    std::scoped_lock lock(mutex_);
    done = std::move(walletAuthDone_);
    walletAuthDone_ = nullptr;
  }
  if (!done) return;
  AuthResult r;
  r.error = error;
  r.sso = true;
  r.refusalText = refusalText;
  done(r);
}

void SdkHost::SignBittensorConnect(const std::string& walletId,
                                   const std::string& walletAddress,
                                   std::function<void(WalletSignature)> done) {
  CancelPendingAddSignIn("superseded by a wallet signature request");
  CancelPendingWalletSign("superseded by a wallet signature request");
  uint64_t flow = 0;
  {
    std::scoped_lock lock(mutex_);
    flow = walletFlows_.Begin();
    walletSignDone_ = std::move(done);
  }
  // the challenge is bound to the typed address when there is one, so a wallet
  // that signs for a different account is refused by the session (address
  // mismatch) before anything is sent; purpose "connect"
  StartBittensorSession(walletId, std::string(bittensor::kPurposeConnect), walletAddress, flow,
                        nullptr);
}

void SdkHost::SignBittensorConsent(const std::string& walletId,
                                   const urnet::SnNetworkConsentChallengeResult& challenge,
                                   std::function<void(WalletSignature)> done) {
  CancelPendingAddSignIn("superseded by a wallet signature request");
  CancelPendingWalletSign("superseded by a wallet signature request");
  uint64_t flow = 0;
  {
    std::scoped_lock lock(mutex_);
    flow = walletFlows_.Begin();
    walletSignDone_ = std::move(done);
  }
  // the session binds the message's coldkey, so only that account signs: the
  // bridge pins its address; purpose "consent"
  StartBittensorSession(walletId, std::string(bittensor::kPurposeConsent), challenge.coldkey_ss58,
                        flow, nullptr, nullptr, challenge);
}

void SdkHost::SignFleetAuthorization(const std::string& walletId, const std::string& message,
                                     const std::string& coldkeySs58,
                                     std::function<void(WalletSignature)> done) {
  CancelPendingAddSignIn("superseded by a wallet signature request");
  CancelPendingWalletSign("superseded by a wallet signature request");
  uint64_t flow = 0;
  {
    std::scoped_lock lock(mutex_);
    flow = walletFlows_.Begin();
    walletSignDone_ = std::move(done);
  }
  StartBittensorSession(walletId, std::string(bittensor::kPurposeFleet), coldkeySs58, flow, nullptr,
                        nullptr, std::nullopt, message);
}

// ---- the one-tap Top 200 spot and Convert to TAO ----------------------------

std::shared_ptr<urnet::SnFleetClaimViewController> SdkHost::FleetClaim() {
  std::scoped_lock lock(fleetClaimMutex_);
  return fleetClaim_;
}

void SdkHost::OpenFleetClaim(
    urnet::SnFleetClaimStore store,
    std::function<void(std::shared_ptr<urnet::SnFleetClaimViewController>)> opened) {
  const uint64_t authEpoch = signInEpoch_.load();
  auto made = std::make_shared<std::shared_ptr<urnet::SnFleetClaimViewController>>();
  const bool queued = RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, authEpoch, store = std::move(store), made] {
        std::scoped_lock lock(mutex_);
        if (!networkSpace_ || !AuthEpochCurrent(authEpoch)) return;
        try {
          auto claim = std::make_shared<urnet::SnFleetClaimViewController>(
              urnet::newSnFleetClaimViewControllerForNetworkSpace(*networkSpace_, store));
          if (!*claim) return;
          if (device_) claim->setDevice(*device_);
          {
            std::scoped_lock claimLock(fleetClaimMutex_);
            fleetClaim_ = claim;
          }
          *made = std::move(claim);
        } catch (const std::exception& e) {
          g_warning("sdkhost: the Top 200 claim could not be opened: %s", e.what());
        }
      },
      [made, opened] {
        if (opened) opened(std::move(*made));
      });
  if (!queued && opened) opened(nullptr);
}

void SdkHost::CloseFleetClaim(const std::shared_ptr<urnet::SnFleetClaimViewController>& claim) {
  if (!claim) return;
  {
    std::scoped_lock lock(fleetClaimMutex_);
    if (fleetClaim_ == claim) fleetClaim_.reset();
  }
  claim->close();
}

void SdkHost::KeepClosed(std::shared_ptr<void> closed) {
  if (closed) closed_.push_back(std::move(closed));
}

void SdkHost::OpenBittensorConvert(
    urnet::BittensorLocalKeyStore store,
    std::function<void(std::shared_ptr<urnet::BittensorConvertViewController>)> opened) {
  const uint64_t authEpoch = signInEpoch_.load();
  auto made = std::make_shared<std::shared_ptr<urnet::BittensorConvertViewController>>();
  const bool queued = RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, authEpoch, store = std::move(store), made] {
        std::scoped_lock lock(mutex_);
        if (!networkSpace_ || !AuthEpochCurrent(authEpoch)) return;
        try {
          auto convert = std::make_shared<urnet::BittensorConvertViewController>(
              urnet::newBittensorConvertViewControllerForNetworkSpace(*networkSpace_, store));
          if (*convert) *made = std::move(convert);
        } catch (const std::exception& e) {
          g_warning("sdkhost: the conversion could not be opened: %s", e.what());
        }
      },
      [made, opened] {
        if (opened) opened(std::move(*made));
      });
  if (!queued && opened) opened(nullptr);
}

void SdkHost::FinishCreateNetworkWithWallet(const std::string& signature) {
  std::function<void(AuthResult)> done;
  std::optional<urnet::WalletAuthArgs> walletAuth;
  std::string networkName;
  std::string referralCode;
  uint64_t authEpoch = 0;
  {
    std::scoped_lock lock(mutex_);
    authEpoch = pendingWalletAuthEpoch_;
    done = std::move(walletCreateDone_);
    walletCreateDone_ = nullptr;
    if (!done || !pendingWalletAuth_) return;
    if (wallet_.publicKey() != pendingWalletAuth_->wallet_address.value_or(std::string())) {
      pendingWalletNetworkName_.clear();
      pendingWalletReferralCode_.clear();
      walletAuth.reset();
    } else {
      pendingWalletAuth_->wallet_signature = signature;
      walletAuth = pendingWalletAuth_;
      networkName = std::move(pendingWalletNetworkName_);
      referralCode = std::move(pendingWalletReferralCode_);
      pendingWalletNetworkName_.clear();
      pendingWalletReferralCode_.clear();
    }
  }
  if (!AuthEpochCurrent(authEpoch)) { if (done) done({false, false, "superseded by signing out"}); return; }
  if (!walletAuth) {
    done({false, false, "wallet account changed; use the same account to create the network"});
    return;
  }

  urnet::NetworkCreateArgs args;
  ApplySignupPreferences(args);
  args.user_name = std::string();
  args.network_name = networkName;
  args.terms = true;
  args.verify_use_numeric = true;
  if (!referralCode.empty()) args.referral_code = referralCode;
  // a signature from another account than the address comes back as
  // result.error, in the server's words (a 401 error otherwise)
  args.result_errors = true;
  args.wallet_auth = walletAuth;
  // the signed request is kept as sent if it waits, and sent again unchanged
  // (owner decision 6): a new challenge would be a new sign-up
  WaitingSignUp waiting;
  waiting.kind = SignUpKind::Wallet;
  waiting.startedAtMs = g_get_monotonic_time() / 1000;
  waiting.epoch = authEpoch;
  SendSignUp(std::move(args), std::move(waiting), std::move(done));
}

void SdkHost::SetProductUpdatesOptOut(bool optOut) {
  productUpdatesOptOut_ = optOut;
  if (optOut && events_) events_->SignupOptoutChanged(false);
}

void SdkHost::ApplySignupPreferences(urnet::NetworkCreateArgs& args) const {
  if (productUpdatesOptOut_) args.product_updates = false;
}

void SdkHost::AuthNetworkClientWithLocale(const urnet::AuthNetworkClientArgs& args,
                                          urnet::AuthNetworkClientCallback callback) {
  nlohmann::json json = args;
  json["time_zone"] = LocalTimeZoneId();
  // the user's first language; the sdk adds the whole list (setMailLocale).
  // An unknown one is left out, never sent as "en".
  const std::string locale = ClientEventLocale();
  if (!locale.empty()) json["locale"] = locale;
  const std::string body = json.dump();
  auto* fn = new urnet::AuthNetworkClientCallback(std::move(callback));
  urnet_api_auth_network_client(api_->handle(), body.c_str(),
                                &urnet::detail::oneshot_auth_network_client, fn);
}

void SdkHost::HandleDeepLink(const std::string& url) {
  // the way back from a cloud's own console, before all else. It is a secret of a few
  // minutes: it goes to the sidecar alone, and into no log
  if (url.rfind("ur://cloud", 0) == 0) {
    if (onCloudLink_) onCloudLink_(url);
    return;
  }
  if (url.rfind("urnetwork://onboarding/", 0) == 0) {
    if (onOnboardingLink_) onOnboardingLink_(url);
    return;
  }
  if (url.rfind("urnetwork://top200/", 0) == 0) {
    if (onTop200Link_) onTop200Link_(url);
    return;
  }
  // before any other reader of returns: it is the sdk's own attempt's
  if (urnet::isTeamSignInReturnUrl(url)) {
    if (!IsLoggedIn()) teamSignIn_->Returned(url);
    return;
  }
  wallet_.HandleDeepLink(url);  // returns false for non-wallet links (future: OAuth)
}

void SdkHost::AuthLoginWithWallet(const std::string& address, const std::string& signature,
                                  const std::string& message, const std::string& blockchain) {
  uint64_t authEpoch = 0;
  uint64_t flow = 0;
  {
    std::scoped_lock lock(mutex_);
    authEpoch = walletAuthEpoch_;
    flow = walletFlows_.Latest();
  }
  if (!AuthEpochCurrent(authEpoch)) return;
  urnet::WalletAuthArgs w;
  w.wallet_address = address;  // base58 public key (solana) | ss58 address (TAO)
  w.wallet_signature = signature;
  w.wallet_message = message;
  w.blockchain = blockchain;
  urnet::AuthLoginArgs args;
  args.wallet_auth = w;
  // a signature from another account than the address comes back as
  // result.error, in the server's words (a 401 error otherwise)
  args.result_errors = true;
  api_->authLogin(args, [this, w, authEpoch, flow](std::optional<urnet::AuthLoginResult> result,
                                                     std::optional<std::string> err) {
    // SDK callback thread: consume walletAuthDone_ under the lock (it is set
    // on the UI thread; the wallet on_error path races this same slot)
    std::function<void(AuthResult)> done;
    {
      std::scoped_lock lock(mutex_);
      if (!AuthEpochCurrent(authEpoch) || !walletFlows_.IsCurrent(flow)) return;
      done = std::move(walletAuthDone_);
      walletAuthDone_ = nullptr;
    }
    NoteApiError(err);
    if (err) { if (done) done(SignInCallErrored(*err)); return; }
    if (!result) { if (done) done(SignInCallFailed("no result")); return; }
    if (result->error && team_sign_in::Required(result->error->code)) {
      if (done) done(TeamRequired());
      return;
    }
    // the account's cap of active sessions: not the wallet's proof
    if (result->error && session_limit::Refused(result->error->code)) {
      AuthResult refused = SignInRefused(result->error->message);
      refused.sessionLimit = true;
      if (done) done(refused);
      return;
    }
    if (result->error && !result->error->message.empty()) {
      if (done) done(SignInRefused(result->error->message));
      return;
    }
    if (result->network && !result->network->by_jwt.empty()) {
      RegisterOwnSignIn(result->network->by_jwt, done ? done : [](AuthResult) {}, authEpoch);
      return;
    }
    // Wallet authenticated but isn't linked to a network yet. Keep the signed
    // wallet_auth we sent and route into the create-network page (android/
    // apple do the same): NetworkCreate{wallet_auth} works for solana AND TAO.
    {
      std::scoped_lock lock(mutex_);
      if (!AuthEpochCurrent(authEpoch) || !walletFlows_.IsCurrent(flow)) return;
      pendingWalletAuthEpoch_ = authEpoch;
      pendingWalletAuth_ = w;
    }
    if (done) {
      AuthResult r;
      r.wallet_needs_network = true;
      done(r);
    }
  });
}

AuthResult SdkHost::TeamRequired() {
  PostToMain([this] {
    if (!api_ || !onTeamRepair_) return;
    urnet::TeamRepairViewController repair = api_->openTeamRepairViewController();
    // for an Owner alone, and once for each refusal
    if (repair) onTeamRepair_(std::move(repair));
  });
  AuthResult refused = SignInCallFailed("the Team takes its provider's sign-in alone");
  refused.apiErrorKind.clear();
  refused.refusalText = team_sign_in::RequiredText();
  refused.teamRequired = true;
  return refused;
}

void SdkHost::RegisterOwnSignIn(const std::string& byJwt, std::function<void(AuthResult)> done,
                                uint64_t authEpoch) {
  if (account_sign_in::AttemptOf(authEpoch) != 0) {
    // for the account's pages, where no Team's sign-in waits
    RegisterNetworkClient(byJwt, std::move(done), authEpoch);
    return;
  }
  PostToMain([this, byJwt, done = std::move(done), authEpoch] {
    if (!AuthEpochCurrent(authEpoch) || !api_) {
      done({false, false, "superseded by signing out"});
      return;
    }
    teamSignIn_->LinkFirst(
        static_cast<uint64_t>(api_->handle()), byJwt,
        [this, byJwt, done, authEpoch](const std::string& teamByJwt) {
          signedInToTeam_ = !teamByJwt.empty();
          RegisterNetworkClient(signedInToTeam_ ? teamByJwt : byJwt, done, authEpoch);
        });
  });
}

void SdkHost::RegisterNetworkClient(const std::string& byJwt, std::function<void(AuthResult)> answer,
                                    uint64_t authEpoch) {
  if (account_sign_in::AttemptOf(authEpoch) != 0) {
    // for the account's pages: this device has its client
    KeepAccountSignIn(byJwt, std::move(answer), authEpoch);
    return;
  }
  // before anything of it can fail: the sign-in page shows no other network's
  // new recovery phrase from here on
  if (AuthEpochCurrent(authEpoch)) NoteSignIn(byJwt);
  // The account answered with its token, so it exists: a client step that
  // fails keeps the token to register this device again (RetryClientStep),
  // never to create or verify the account again (linux audit LIN-2, LIN-3).
  // Not a sign-in a sign-out retired, nor one the account's cap of active
  // sessions refused, which nothing here frees. Main loop.
  auto done = [this, byJwt, authEpoch, answer = std::move(answer)](AuthResult r) {
    if (!r.ok && !r.sessionLimit && AuthEpochCurrent(authEpoch)) {
      {
        std::scoped_lock lock(refusedSignInMutex_);
        pendingClientStep_ = RefusedSignIn{byJwt, authEpoch};
      }
      r.clientStepPending = true;
    }
    answer(r);
  };
  // The callback keeps the epoch from before its first auth request. Queueing
  // on GTK orders all credential writes after any logout already admitted.
  PostToMain([this, byJwt, done, authEpoch] {
    if (!AuthEpochCurrent(authEpoch)) {
      done({false, false, "superseded by signing out"});
      return;
    }
    // The worker writes the new Api credential before registration publishes
    // its auth epoch. Retire the old controller before that write can start.
    ResetTrayNetworkMenu(std::nullopt);
    auto failure = std::make_shared<std::optional<AuthResult>>();
    RunCommand(ConnectCommandQueue::Kind::Device, [this, byJwt, done, authEpoch, failure] {
      std::scoped_lock lock(mutex_);
      if (!AuthEpochCurrent(authEpoch)) {
        *failure = AuthResult{false, false, "superseded by signing out"};
        return;
      }
      try {
        if (device_) {
          TeardownDeviceLocked();
          // Another sign-in's session is replaced by the app itself: the user's
          // traffic stays held until the new sign-in's session starts (owner
          // rule 2026-12-16), and the health poll reconnects on
          // held_for_reconnect.
          control_.StopTunnel(nullptr, /*disconnect=*/false, /*hold=*/true);
          EmitDrawerEvent(DrawerEvent::DeviceLifecycle);
        }
        if (!AuthEpochCurrent(authEpoch)) {
          *failure = AuthResult{false, false, "superseded by signing out"};
          return;
        }
        api_->setByJwt(byJwt);
        // Synchronous on the command worker: logout's later command cannot
        // finish before this write, or erase a later account after its tail.
        localState_->setByJwt(byJwt);
        // ...and read here, for the main loop's reads (StoredSignIn)
        ReadStoredSignInNow();
        if (!AuthEpochCurrent(authEpoch)) {
          *failure = AuthResult{false, false, "superseded by signing out"};
          return;
        }
        urnet::AuthNetworkClientArgs args;
        args.description = UrDeviceDescription();
        args.device_spec = UrDeviceSpec();
        // what is stored of the sign-in is this client, which another program of
        // the person may read: it can't administer the account
        args.admin_refused = true;
        AuthNetworkClientWithLocale(args, [this, byJwt, done, authEpoch](
            std::optional<urnet::AuthNetworkClientResult> result, std::optional<std::string> err) {
          // the kind of the very error the sdk handed this callback, read
          // here, on the sdk's thread (ApiFailureOf)
          const ApiFailure failure = ApiFailureOf(err);
          PostToMain([this, byJwt, done, authEpoch, result, err, failure] {
            if (!AuthEpochCurrent(authEpoch)) {
              // a client the server created for a sign-in signed out meanwhile:
              // the next sign-out tail removes it (the main loop takes no mutex_)
              if (result) NoteAbandonedClient(result->client_id);
              done({false, false, "superseded by signing out"});
              return;
            }
            NoteApiError(err);
            if (err) {
              AuthResult failed = SignInCallFailed(*err);
              failed.apiErrorKind = failure.kind;
              failed.retryAfterMillis = failure.retryAfterMillis;
              done(failed);
              return;
            }
            if (!result) { done(SignInCallFailed("no result")); return; }
            // The network's concurrent client limit refused this device: the
            // sdk decided what it offers (an upgrade, or a freed slot), and the
            // sign-in screens say that instead of the server's words, the 402's
            // payment terms included (client_limit::SignInRefusalBody).
            if (result->error) {
              AuthResult refused = SignInRefused(result->error->message);
              refused.clientLimitPrompt = ToClientLimitPrompt(result->error->client_limit_prompt);
              if (refused.clientLimitPrompt != client_limit::Prompt::None) {
                g_message("sign-in: refused by the network's client limit");
                // Kept, so the device list the window offers can register it
                // again once a removal frees a slot (OpenManageDevices,
                // forSignIn); the window offers it from here, whichever screen
                // signed in.
                {
                  std::scoped_lock lock(refusedSignInMutex_);
                  refusedSignIn_ = RefusedSignIn{byJwt, authEpoch};
                }
                if (onClientLimitRefusal_) onClientLimitRefusal_(refused.clientLimitPrompt);
                done(refused);
                return;
              }
              // The account's cap of active sessions refused this device's
              // client: no plan and no device removal frees it, so nothing is
              // kept to register again, and the sign-in screens say where to
              // sign sessions out (session_limit::SignInRefusalBody).
              if (session_limit::Refused(result->error->code)) {
                g_message("sign-in: refused by the account's cap of active sessions");
                refused.sessionLimit = true;
                done(refused);
                return;
              }
            }
            if (result->error && !result->error->message.empty()) {
              done(SignInRefused(result->error->message));
              return;
            }
            if (!result->by_client_jwt) { done(SignInCallFailed("no client jwt")); return; }
            if (!result->admin_refused.value_or(false)) {
              // never stored: whoever read it could administer the account
              NoteAbandonedClient(result->client_id);
              done(SignInCallFailed("the client may administer the account"));
              return;
            }
            FinishNetworkClientRegistration(*result->by_client_jwt, result->client_id, done,
                                            authEpoch);
          });
        });
      } catch (const std::exception&) {
        *failure = AuthResult{false, false, "could not save session"};
      }
    }, [this, done, authEpoch, failure] {
      if (!*failure) return;
      done(AuthEpochCurrent(authEpoch) ? **failure
                                      : AuthResult{false, false, "superseded by signing out"});
    });
  });
}

void SdkHost::FinishNetworkClientRegistration(const std::string& byClientJwt,
                                               const std::optional<std::string>& clientId,
                                               std::function<void(AuthResult)> done,
                                               uint64_t authEpoch) {
  auto answer = std::make_shared<AuthResult>(AuthResult{false, false, "superseded by signing out"});
  auto publishedEpoch = std::make_shared<uint64_t>(authEpoch);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, byClientJwt, clientId, authEpoch, answer,
                                                 publishedEpoch] {
    std::scoped_lock lock(mutex_);
    // A sign-in that does not publish leaves the client the server created for
    // it. It goes under mutex_, which the tail clearing the credential it needs
    // takes too, and outside authStateMutex_, which takes no sdk call.
    if (!AuthEpochCurrent(authEpoch)) {
      RemoveAbandonedClientLocked(clientId);
      return;
    }
    try {
      localState_->setByClientJwt(byClientJwt);
    } catch (const std::exception&) {
      *answer = AuthResult{false, false, "could not save session"};
      RemoveAbandonedClientLocked(clientId);
      return;
    }
    // Logout's UI half takes only this short lock. A logout during the disk
    // write wins; its queued tail clears the old write before a new sign-in.
    bool published = false;
    {
      std::scoped_lock authLock(authStateMutex_);
      if (AuthEpochCurrent(authEpoch)) {
        *publishedEpoch = signInEpoch_.fetch_add(1) + 1;
        authAttemptSinceLogout_ = false;
        hasClientJwt_.store(true);
        signedOut_.store(false);
        *answer = AuthResult{true, false, ""};
        published = true;
      }
    }
    if (!published) RemoveAbandonedClientLocked(clientId);
    // The new sign-in's stored sign-in, read here, before the apply tells the
    // window, so its first reads on the main loop answer it (StoredSignIn).
    if (published) ReadStoredSignInNow();
    // the split screens over the new sign-in's stored rules, its launcher
    // copies imported first (signed out, the import was dropped)
    if (published) ReopenStoredSplitTunnelLocked();
    // A sign-in the client limit refused earlier, or whose client step
    // failed, has nothing left to retry.
    if (published) {
      std::scoped_lock refusedLock(refusedSignInMutex_);
      refusedSignIn_.reset();
      pendingClientStep_.reset();
    }
  }, [this, done, answer, publishedEpoch] {
    if (!AuthEpochCurrent(*publishedEpoch)) {
      done({false, false, "superseded by signing out"});
      return;
    }
    if (answer->ok && onAuth_) onAuth_(true, *publishedEpoch);
    done(*answer);
  });
}

// ---- tunnel ---------------------------------------------------------------
// The split point (linux/MIGRATION.md). Everything privileged that used to
// happen here — DeviceLocal construction with persisted key material, the tun
// open/route/DNS setup, the IoLoop — now lives in urnetworkd (daemon
// TunnelHost). This side: control-channel handshake, then a DeviceRemote
// against the daemon's loopback mTLS device RPC. All the listeners and view
// controllers below are on the shared Device interface and run against the
// remote unchanged.

TunnelStartResult SdkHost::StartTunnel(const char* reason,
                                       const std::optional<urnet::ConnectLocation>& destination,
                                       ctl::Prompt prompt) {
  std::scoped_lock lock(mutex_);
  return StartTunnelLocked(reason, destination, prompt);
}

std::string SdkHost::StartDestinationJsonLocked(
    const std::optional<urnet::ConnectLocation>& target) {
  std::optional<urnet::ConnectLocationList> excluded;
  try {
    if (localState_) excluded = localState_->getExcludedExitLocations();
  } catch (const std::exception& e) {
    // the connect view controller's own connect stamps them a moment later
    g_warning("connect: the excluded exit locations could not be read for the start: %s",
              e.what());
  }
  const urnet::ConnectLocation destination =
      session_destination::ForSelection(target, excluded);
  try {
    return nlohmann::json(destination).dump();
  } catch (const std::exception& e) {
    // A display field that is not valid UTF-8 (nlohmann refuses to write one).
    // The destination is its ids, which the SDK connects by.
    g_warning("connect: the start's destination did not serialize whole (%s); sending its ids",
              e.what());
  }
  urnet::ConnectLocation ids;
  ids.connect_location_id = destination.connect_location_id;
  ids.exclude_location_ids = destination.exclude_location_ids;
  try {
    return nlohmann::json(ids).dump();
  } catch (const std::exception& e) {
    // Empty is best available at the daemon (session_destination::ForStart);
    // the connect after the start still goes where the user chose.
    g_warning("connect: the start's destination did not serialize (%s); the service starts on "
              "best available until the connect",
              e.what());
  }
  return std::string();
}

TunnelStartResult SdkHost::StartTunnelLocked(const char* reason,
                                             const std::optional<urnet::ConnectLocation>& destination,
                                             ctl::Prompt prompt) {
  lastTunnelError_.clear();
  // A new start makes any previous "the daemon stopped it" verdict obsolete.
  // This is the ONLY thing that clears the latch.
  daemonTunnelGone_.store(false);
  // EVERY outcome of this function is logged. It used to be silent on all of
  // them, so a Connect that failed here left NOTHING to read: not in the app,
  // not in the journal, not in the daemon (which is never reached on most of
  // these paths). "Pressing Connect does nothing" was unanswerable as a result.
  g_message("connect: start_tunnel requested (%s)", reason);
  // An owed sign-out first, at once: a Connect is a person asking (SignOut.hpp).
  SettleSignOutLocked("connect", /*userInitiated=*/true);
  // Signed out reads as no jwt: the stored one outlives a sign-out until its
  // queued logout tail clears the local state.
  const std::string clientJwt = signedOut_.load() ? std::string() : localState_->getByClientJwt();
  if (clientJwt.empty()) {
    lastTunnelError_ = "not signed in";
    g_warning("connect: refused — no client jwt (not signed in)");
    return TunnelStartResult::Failed;
  }
  const std::string instanceId = localState_->getInstanceId();
  // FROM UPSTREAM (556dca7). The daemon's ValidateStartTunnelRequest already
  // refuses an empty instance_id, so this is not the enforcing check — it is
  // the one that fails FAST and legibly. Without it an empty id costs a daemon
  // connect, a hello and a version negotiation before coming back as a generic
  // "instance_id is required" attributed to the daemon, which reads like a
  // protocol fault rather than what it is: this process has no local device
  // identity yet. instance_id is the DEVICE PAIRING KEY, so an empty one can
  // never succeed and there is nothing to gain by putting it on the wire.
  if (instanceId.empty()) {
    lastTunnelError_ = "local device instance is missing";
    g_warning("connect: refused — the local state has no instance id");
    return TunnelStartResult::Failed;
  }

  // 1) daemon session: connect + hello. The protocol version is enforced in
  //    BOTH directions here (APPIMAGE.md §11b) — each failure mode is a
  //    distinct, renderable state, never a silent false.
  std::string error;
  switch (control_.EnsureSession(&error)) {
    case DaemonSessionState::Ok:
      break;
    case DaemonSessionState::Unreachable:
      lastTunnelError_ = error;
      g_warning("connect: daemon unreachable: %s", error.c_str());
      return TunnelStartResult::DaemonUnreachable;
    case DaemonSessionState::DaemonTooOld:
      lastTunnelError_ = error;
      g_warning("connect: daemon too old: %s", error.c_str());
      return TunnelStartResult::DaemonTooOld;
    case DaemonSessionState::ClientTooOld:
      lastTunnelError_ = error;
      g_warning("connect: app too old for this daemon: %s", error.c_str());
      return TunnelStartResult::AppTooOld;
    case DaemonSessionState::SdkMismatch:
      lastTunnelError_ = error;
      g_warning("connect: app/daemon SDK build mismatch: %s", error.c_str());
      return TunnelStartResult::SdkMismatch;
    case DaemonSessionState::Error:
      lastTunnelError_ = error;
      g_warning("connect: control session error: %s", error.c_str());
      return TunnelStartResult::Failed;
  }
  // A sign-out the daemon has not done yet: what it runs may still be the
  // account's that left. Nothing is attached or started until it has been;
  // the delivery above tried, and the health poll keeps trying.
  if (signOut_.Owed()) {
    lastTunnelError_ =
        "the URnetwork system service has not yet stopped what the previous sign-in ran";
    g_warning("connect: refused — a sign-out is still owed to the daemon");
    return TunnelStartResult::Failed;
  }

  // 2) the device-RPC mTLS material.
  //
  //    REATTACH when the daemon still has a tunnel up AND we remember the
  //    exact triple it was started with: TunnelHost::CanAdopt compares the
  //    three rpc fields byte for byte, so generating fresh material on every
  //    launch would tear down a working tunnel and rebuild it every single
  //    time the app starts — the precise regression CanAdopt exists to
  //    prevent. Otherwise generate.
  //
  //    The GUI is the generator (not the daemon) because the VERIFIER must
  //    choose its own pin: if the daemon generated, this side would pin
  //    whatever value arrived on the reply, and pinning to a value the peer
  //    chose is not pinning. The private half that crosses the socket is
  //    server_pem, travelling UP to a peer that has already authenticated us
  //    via SO_PEERCRED — and the same request already carries by_jwt, which is
  //    strictly more valuable than a per-session loopback server key.
  //    ONE status read serves both decisions below (is our bound device still
  //    real, and can this start be adopted instead of rebuilt) — it used to be
  //    two round trips on the same lock.
  std::string statusError;
  const std::optional<ctl::StatusReply> status = control_.Status(&statusError);
  if (!status) {
    // Not fatal here: the start below reports the transport failure with a
    // mapped, renderable state. But it must not pass unremarked, because every
    // decision that follows is now being made on no information.
    g_warning("connect: the daemon did not answer `status` (%s); continuing with a fresh start",
              statusError.empty() ? "no detail" : statusError.c_str());
  }
  const bool daemonTunnelUp = status && status->tunnel_state == ctl::TunnelState::Up;

  // 2a) IS THE DEVICE WE ALREADY HOLD STILL REAL?
  //
  //     A urnet::DeviceRemote handle is NOT proof of a live tunnel. The handle
  //     belongs to this process and NOTHING invalidates it when the
  //     daemon-side half disappears — a service restart or reinstall, another
  //     client's stop_tunnel, the IoLoop ending. This function used to
  //     `return Started` on `device_` alone, without one byte of daemon
  //     traffic, which stranded the GUI permanently: the caller then drove
  //     ConnectBestAvailable into a dead rpc, no start_tunnel was ever sent,
  //     and no error was ever produced. "Press Connect, nothing happens", with
  //     an empty daemon journal to match.
  if (device_) {
    const bool sameSession = deviceControlGeneration_ == control_.SessionGeneration();
    if (daemonTunnelUp && status->rpc_pinned && sameSession) {
      g_message("connect: the daemon still holds our tunnel (rpc pinned, same control "
                "session); reusing the bound device");
      return TunnelStartResult::Started;
    }
    g_warning("connect: the bound device is STALE (daemon tunnel_state=%s, rpc_pinned=%s, "
              "same control session=%s); dropping it and starting a new session",
              status ? ctl::ToString(status->tunnel_state) : "unknown",
              status && status->rpc_pinned ? "yes" : "no", sameSession ? "yes" : "no");
    // Drop it before anything else can use it, and tell the UI, so the pages
    // that fold on hasDevice() stop rendering a session that does not exist.
    TeardownDeviceLocked();
    RestoreApiAuthorizationLocked();
    EmitDrawerEvent(DrawerEvent::DeviceLifecycle);
    PublishConnectReading();
  }

  // ---- 2b) THE TWO DOORS ----------------------------------------------------
  // A relaunch that finds a tunnel already up can either NAME the running
  // session or DESCRIBE a new one, and the division between them is structural
  // rather than a matter of which is tried first (RpcSession.hpp spells the
  // whole argument out):
  //
  //   attach_tunnel — THE EXPLICIT DOOR, below. The stored record names the
  //     live session by (instance_id, rpc_session_id); the client key and the
  //     pinned cert come back out of the Secret Service; nothing crosses the
  //     socket but the two identifiers.
  //
  //   start_tunnel  — THE FALLBACK, and the answer to EVERY failure of the
  //     first: no record, a locked keyring, a stale entry, a session that has
  //     since stopped, a tunnel belonging to another uid, a daemon that does
  //     not persist sessions at all. It always exists, so no failure above can
  //     leave the user unable to connect. The daemon may still absorb it
  //     through TunnelHost::CanAdopt — that guard is the daemon's own
  //     idempotency contract for any client re-sending an identical request,
  //     and it is no longer something THIS side aims at: two thirds of the
  //     triple CanAdopt compares are the daemon's half of the material, which
  //     upstream's record deliberately does not keep.
  if (daemonTunnelUp) {
    if (auto attached = TryAttachRememberedSessionLocked(clientJwt, *status, prompt)) {
      return *attached;
    }
  }

  // ---- 2c) a FRESH session --------------------------------------------------
  // One act mints all of it: the mTLS material, the loopback port, and the
  // rpc_session_id that NAMES the three together. They are stored together too,
  // or not at all.
  RpcSessionRecord session;
  // "confirmed" because nothing is written until the pairing has demonstrably
  // worked — see RememberSyncedSessionLocked. ("pending" survives only for
  // records migrated out of the pre-Secret-Service format, whose state this
  // process never chose.)
  session.state = "confirmed";
  session.instance_id = instanceId;
  session.rpc_session_id = MintRpcSessionId();
  session.host_port = RandomLoopbackRpcHostPort();
  std::string rpcServerPem;      // the daemon's half: sent, never stored
  std::string rpcClientCertPem;  // the daemon's half: sent, never stored
  if (!rpcsession::IsPairableId(session.rpc_session_id)) {
    // Cannot happen (g_uuid_string_random is infallible), and is refused here
    // anyway: the daemon's ValidateStartTunnelRequest now REQUIRES a session id
    // alongside the pinning triple, so a blank one would come back as a generic
    // rpc_pin_required and read like a key-material fault instead of what it is.
    lastTunnelError_ = "a device rpc session name could not be generated";
    g_warning("connect: refused — %s", lastTunnelError_.c_str());
    return TunnelStartResult::Failed;
  }
  try {
    urnet::DeviceRpcKeyMaterial km = urnet::generateDeviceRpcKeyMaterial();
    // THE HANDLE-0 TRAP: urnet_generate_device_rpc_key_material can return
    // handle 0 with NO error, and the binding maps a NULL char* to an empty
    // string rather than throwing — so the four getters would hand back four
    // empty PEMs silently and the session would end up unpinned. The
    // explicit handle check plus the per-string shape gate below is the only
    // thing standing between that and a root rpc listener anyone can drive.
    if (!km) {
      lastTunnelError_ = "the device rpc key material could not be generated";
      g_warning("connect: refused — %s (the SDK returned a null key-material handle "
                "with no error)",
                lastTunnelError_.c_str());
      return TunnelStartResult::Failed;
    }
    rpcServerPem = km.getServerPem();
    rpcClientCertPem = km.getClientCertPem();
    session.client_pem = km.getClientPem();
    session.server_cert_pem = km.getServerCertPem();
  } catch (const std::exception& e) {
    lastTunnelError_ = std::string("the device rpc key material could not be generated: ") +
                       e.what();
    g_warning("connect: refused — %s", lastTunnelError_.c_str());
    return TunnelStartResult::Failed;
  }
  if (!ctl::LooksLikePem(rpcServerPem) || !ctl::LooksLikePem(rpcClientCertPem) ||
      !ctl::LooksLikePem(session.client_pem) || !ctl::LooksLikePem(session.server_cert_pem)) {
    lastTunnelError_ = "the device rpc key material is not usable";
    // The four lengths are the whole diagnosis (a handle-0 generate yields
    // four zeroes; a truncated one yields a short odd man out) and they leak
    // nothing — never log the PEMs themselves, two of them are private keys.
    g_warning("connect: refused — %s (server=%zu client_cert=%zu client=%zu "
              "server_cert=%zu bytes)",
              lastTunnelError_.c_str(), rpcServerPem.size(), rpcClientCertPem.size(),
              session.client_pem.size(), session.server_cert_pem.size());
    return TunnelStartResult::Failed;
  }

  // 3) start_tunnel: the daemon builds the DeviceLocal (rpc enabled, pinned to
  //    the material above), opens the tun and wires the IoLoop. First
  //    authenticated client wins; a tunnel owned by another live client comes
  //    back as a plain error. The active network space rides along (windows
  //    StartTunnel's network_space_json): the daemon must build its DeviceLocal
  //    in the SAME space, or a custom-server session would sync against a
  //    device registered on production. (mutex_ is held: read the space
  //    directly.)
  std::string spaceJson;
  try {
    if (networkSpace_) spaceJson = networkSpace_->toJson();
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] network space toJson failed: %s\n", e.what());
  }
  ControlClient::StartTunnelOptions options;
  options.by_jwt = clientJwt;
  // Local state's CURRENT id. The reattach path no longer comes through here —
  // it goes through attach_tunnel above, which names the id the session was
  // STARTED with — so there is nothing left to prefer over this one. What the
  // daemon is ACTUALLY paired with still comes back on the reply and overrides
  // it below, because the daemon may adopt a session started under an earlier
  // id (RpcSession.hpp's instance-id trap).
  options.instance_id = instanceId;
  options.app_version = kAppVersion;
  options.network_space_json = spaceJson;
  // The kill switch the user has standing. The daemon reports back what it
  // ACTUALLY installed; nothing here assumes the request took.
  options.kill_switch = KillSwitchRequestedLocked();
  options.prompt = prompt;
  options.rpc_server_pem = rpcServerPem;
  options.rpc_client_cert_pem = rpcClientCertPem;
  options.rpc_listen_hostport = session.host_port;
  options.rpc_session_id = session.rpc_session_id;
  // WHERE THE SESSION GOES, BEFORE ITS FIRST PACKET (owner rule 2026-12-16;
  // connect/CODESTYLE.md "Connected apps hold traffic until a provider is
  // available"). The daemon sets this on its device before the tun and its
  // capture routes exist (TunnelHost::RunStart step 4b). The connect after
  // this start, to the same place, is still ours (StartAndConnect).
  options.connect_location_json = StartDestinationJsonLocked(destination);

  // StartTunnelEx is fail-closed by construction: it validates the triple
  // before a frame is sent, and on a synchronous start that comes back Up it
  // requires rpc_pinned AND an echoed port equal to the one we chose —
  // otherwise it fails the outcome and stops the daemon-side tunnel, because a
  // running tunnel whose ROOT rpc listener is unauthenticated is worse than no
  // tunnel. So there is no plaintext fallback to write here.
  g_message("connect: sending start_tunnel (fresh session, rpc %s, kill switch %s)",
            session.host_port.c_str(), options.kill_switch ? "on" : "off");
  const ControlClient::StartTunnelOutcome outcome = control_.StartTunnelEx(options);
  if (!outcome.ok) {
    lastTunnelError_ = outcome.error;
    // Whether the refusal was local (the fail-closed validator, before a byte
    // was sent) or the daemon's own answer, it is named here — this return
    // used to carry the reason no further than a notice the user may not have
    // been looking at.
    g_warning("connect: start_tunnel failed (code=%s): %s",
              outcome.code.empty() ? "none" : outcome.code.c_str(),
              outcome.error.empty() ? "no detail" : outcome.error.c_str());
    // The material never bound to anything, and any PREVIOUSLY remembered
    // session is equally not what is running now.
    ForgetRpcSession();
    switch (outcome.session) {
      case DaemonSessionState::Unreachable:
        return TunnelStartResult::DaemonUnreachable;
      case DaemonSessionState::DaemonTooOld:
        return TunnelStartResult::DaemonTooOld;
      case DaemonSessionState::ClientTooOld:
        return TunnelStartResult::AppTooOld;
      case DaemonSessionState::SdkMismatch:
        return TunnelStartResult::SdkMismatch;
      default:
        return TunnelStartResult::Failed;
    }
  }

  // WHAT THE DAEMON IS ACTUALLY PAIRED WITH, which is not always what we asked
  // for: on its adoption path the live identity is the FIRST start's. Both the
  // DeviceRemote we build and the record we remember must use the daemon's
  // answer, or the rpc sync pairs against an id the DeviceLocal never had and
  // the remote connects and never populates. Empty means a daemon predating the
  // echo; fall back to what we sent, which then simply cannot be reattached to.
  if (!outcome.instance_id.empty() && outcome.instance_id != session.instance_id) {
    g_message("connect: the service adopted a session started under a different instance id; "
              "pairing with the service's");
    session.instance_id = outcome.instance_id;
  }
  if (!outcome.rpc_session_id.empty()) session.rpc_session_id = outcome.rpc_session_id;

  // Remember it only once it SYNCS (RememberSyncedSessionLocked). A daemon that
  // does not echo an rpc_session_id has no session to name, so there is nothing
  // that could be attached to later and nothing worth writing to the keyring.
  const bool attachableLater = !outcome.rpc_session_id.empty();
  if (!attachableLater) {
    g_message("connect: the service did not name this rpc session; it will be rebuilt rather "
              "than reattached on the next launch");
    // A previously remembered session is not this one. Drop it rather than
    // leave a record that can only fail to match.
    ForgetRpcSession();
  }
  return BindRemoteDeviceLocked(clientJwt, session, attachableLater);
}

// ---- door 1: attach_tunnel -------------------------------------------------
// nullopt means THE DOOR DID NOT OPEN and the caller must fall back to a fresh
// start_tunnel — which is the answer to every failure here, so none of them can
// leave the user unable to connect. A value means the door was taken and this
// is the whole result of StartTunnel.
//
// The failure inventory this is built around, each landing on a fallback:
//   * no record at all, or one this build cannot read      -> LoadRpcSession
//   * a locked or absent keyring                           -> LoadRpcSession
//   * a stale entry, or one for a session that has stopped -> rpcsession::CanAttach
//   * an entry for a tunnel owned by ANOTHER uid           -> the daemon, which
//     charges kActionTakeOverTunnel for it and refuses with auth_not_tunnel_owner
//     when that is not granted
//   * a daemon that does not persist rpc sessions          -> the daemon, with
//     kCodeRpcSessionNotPersisted
std::optional<TunnelStartResult> SdkHost::TryAttachRememberedSessionLocked(
    const std::string& clientJwt, const ctl::StatusReply& status, ctl::Prompt prompt) {
  auto remembered = LoadRpcSession();
  if (!remembered) return std::nullopt;  // LoadRpcSession has already said why

  // IS IT THE TUNNEL THAT IS RUNNING? Asked HERE, before a frame is sent, and
  // asked again by the daemon. A record that names a session other than the
  // live one is exactly the stale/foreign case: it must fall back to a fresh
  // start, never attach to whatever happens to be up.
  if (!rpcsession::CanAttach(*remembered, status)) {
    g_message("connect: the remembered rpc session is not the one the service is running "
              "(remembered port %s, live rpc port %d); starting a fresh session",
              remembered->host_port.c_str(), status.rpc_port);
    // NOT forgotten. The record may still be perfectly good and simply describe
    // a session that has ended; the fresh start below overwrites it, and if
    // that start fails the user keeps whatever they had.
    return std::nullopt;
  }

  g_message("connect: a tunnel is already up and this app remembers its rpc session; "
            "attaching to it instead of rebuilding it");
  const ControlClient::StartTunnelOutcome outcome = control_.AttachTunnel(
      remembered->instance_id, remembered->rpc_session_id,
      ctl::RpcPortFromHostPort(remembered->host_port), prompt);
  if (!outcome.ok) {
    g_warning("connect: attach_tunnel was refused (code=%s): %s; starting a fresh session",
              outcome.code.empty() ? "none" : outcome.code.c_str(),
              outcome.error.empty() ? "no detail" : outcome.error.c_str());
    // WHICH REFUSALS KILL THE RECORD. A mismatch means the daemon does not have
    // the session this record names, so it can never match again and keeping it
    // only costs a failed attach every launch. Everything else — a daemon that
    // does not persist sessions, a take-over that was not authorized, a
    // transport failure, a polkit prompt the user dismissed — says nothing
    // about whether the credential is good, and discarding it there would
    // destroy a working credential over a temporary answer.
    if (outcome.code == ctl::kCodeRpcSessionMismatch) ForgetRpcSession();
    // Deliberately NOT surfaced as lastTunnelError_ and NOT returned: this is
    // not a failure the user has to see or act on. The fresh start below is the
    // answer, and it reports its own outcome.
    return std::nullopt;
  }

  // Attached. From here the failure mode changes: we now OWN the daemon's
  // tunnel and a local bind failure means nobody is driving it, so
  // BindRemoteDeviceLocked's teardown (which stops the daemon-side tunnel) is
  // the right ending — and this returns that result rather than falling back,
  // because a bind failure is LOCAL (the 12025 reservation, setRpcServer) and a
  // fresh start would meet it again.
  //
  // rememberOnSync is false: this record is already in the Secret Service, and
  // re-writing it would cost a keyring round trip to store what is already
  // there.
  return BindRemoteDeviceLocked(clientJwt, *remembered, /*rememberOnSync=*/false);
}

// ---- the DeviceRemote half, shared by BOTH doors ---------------------------
// Everything from here on is identical whether the session was just created or
// just attached to, which is the point of factoring it: one pinned
// construction, one set of listeners, one watchdog, one teardown-and-stop
// failure path. Requires mutex_.
TunnelStartResult SdkHost::BindRemoteDeviceLocked(const std::string& clientJwt,
                                                  const RpcSessionRecord& session,
                                                  bool rememberOnSync) {
  try {
    // 4) the remote face of the daemon's device, PINNED to the other half of
    //    the material the daemon is listening with. Same instanceId on both
    //    sides: the rpc sync pairs on it and the daemon side rejects a
    //    mismatch.
    //
    //    FIRST, THE WINDOW THIS SIDE CANNOT CLOSE. newDeviceRemoteWithDefaults
    //    is the only DeviceRemote constructor the binding has, and it dials
    //    127.0.0.1:12025 in PLAIN ws — no TLS, no pin — from a goroutine it
    //    starts before it returns; setRpcServer below cannot run any earlier
    //    and is itself blocked behind the constructor's 1 s initial lock. An
    //    occupant of that address is handed this device's rpc sync and then
    //    proxies the Api's authenticated HTTP, i.e. the account bearer token.
    //    The binding has no already-pinned path (see the declaration of
    //    HoldDeviceRpcDefaultPortLocked for the symbol evidence), so the next
    //    best guarantee is that the address is DEAD while we use it: we hold
    //    it ourselves, or we do not build the DeviceRemote at all.
    //
    //    The throw is the point — it lands in the catch below, which is the
    //    one path that already tears down every partial resource AND stops the
    //    daemon-side tunnel we just started.
    if (std::string holdError; !HoldDeviceRpcDefaultPortLocked(&holdError)) {
      // Deliberately does not name a cause it did not measure: EADDRINUSE
      // (something is squatting the address) and any other errno are the same
      // decision here, because both leave the unpinned first dial able to
      // reach a peer we have not authenticated. holdError carries the errno.
      throw std::runtime_error(
          std::string("the device rpc cannot be started safely: this app could not "
                      "reserve 127.0.0.1:") +
          std::to_string(ctl::kDeviceRpcPort) +
          ", the address its SDK dials unencrypted and unauthenticated before it can "
          "present its certificate (" +
          holdError + ")");
    }
    deviceBound_.store(false);
    deviceSynced_.store(false);
    // the device seeds its rules from the local state: the pre-sdk launcher
    // copies come in first (sdk SPLIT-TUNNEL.md, migration)
    MigrateSplitTunnelRulesLocked();
    // the device keeps the rules in memory from here: the stored rules'
    // controllers go, and the device's open with its presentation
    if (splitSource_ == SplitTunnelSource::Stored) CloseSplitTunnelLocked();
    // and so does the Advanced panel's
    if (advancedPanelStored_) CloseAdvancedPanelLocked();
    device_ = urnet::newDeviceRemoteWithDefaults(*networkSpace_, clientJwt,
                                                 session.instance_id);
    deviceBound_.store(true);
    // setRpcServer BEFORE any listener registration or getter (windows
    // SdkHost.cpp:2027-2029), and exactly once per DeviceRemote instance — the
    // binding gives no re-entrancy contract for a second call and no way to
    // clear a listener short of destroying the object. A throw here lands in
    // the catch below, which tears down and stops the daemon-side tunnel.
    const uint64_t rpcGeneration = ++rpcSessionGeneration_;
    device_->setRpcServer(session.client_pem, session.server_cert_pem, session.host_port);
    rpcHostPort_ = session.host_port;
    // it forwards for the sidecar
    if (desktop_) desktop_->setDevice(*device_);
    // WHICH daemon connection this device belongs to. The daemon's DeviceLocal
    // — the only thing on the other end of the rpc we just pinned — dies with
    // the daemon process, so a control session that has been rebuilt since
    // this moment means the handle below is a handle to nothing. Recorded
    // here, checked by hasDevice() and by the revalidation at the top of this
    // function, so nobody has to take a device handle on faith.
    deviceControlGeneration_ = control_.SessionGeneration();

    // The watchdog's cancel edge. Preferred over polling: the first
    // remote_connected=true is proof the pinned pair agreed, and it usually
    // lands well inside the deadline. Marshalled rather than taken inline —
    // this callback can fire on an SDK thread while StartTunnel still holds
    // mutex_, and re-entering a non-recursive lock is a deadlock.
    //
    // IT IS ALSO WHERE THE SESSION IS REMEMBERED. remote_connected turning true
    // is the ONLY proof the pinned pair actually agreed, so nothing is written
    // to disk or to the keyring before it: a record on disk therefore always
    // describes a pairing that really worked, and a session that never synced
    // is never offered to a later launch as something to attach to. The
    // `rpcBindWatchId_ == 0` guard below makes this the FIRST connected edge
    // only, so a session is stored exactly once however often the remote
    // reconnects.
    subs_.push_back(device_->addRemoteChangeListener([this, rpcGeneration](bool connected) {
      if (!connected) return;
      // On the command queue, behind the connect that follows a start: it
      // takes mutex_, which that connect holds through its rpc, and the save
      // talks to the Secret Service (the main loop waits on neither).
      PostToMain([this, rpcGeneration] {
        RunCommand(ConnectCommandQueue::Kind::Device, [this, rpcGeneration] {
          std::scoped_lock lock(mutex_);
          if (rpcGeneration != rpcSessionGeneration_.load()) return;  // a newer session owns it
          if (rpcBindWatchId_ == 0) return;
          RemoveRpcBindWatchLocked();
          // the link agreed: a later loss gets its re-establish tries again
          rpcRebinds_.store(0);
          RememberSyncedSessionLocked();
        });
      });
    }));

    // A jwt refresh hands the stored jwt to the balance store's Pro decision
    // (urnet::SubscriptionProTracker) — mac's JwtRefreshListener parity. The
    // refresh renews the client token, so the stored jwt is usually the same:
    // its claim only counts before the first balance read, and it never moves
    // Pro back once the server answered. Same marshaling rule as the logout
    // listener. The refresh wrote the stored sign-in, which is read again
    // first, off the main loop, so the handler's reads answer it (StoredSignIn).
    subs_.push_back(device_->addJwtRefreshListener([this](std::string) {
      ReadStoredSignInOffMain([this] {
        if (onJwtRefreshed_) onJwtRefreshed_();
      });
    }));

    // Restore the persisted performance profile (connection mode / fixed IP /
    // strong anonymization / post quantum encryption). Unlike the blocker,
    // dns settings, and overrides, the device does not restore the profile
    // from local state itself (the macOS DeviceManager does exactly this at
    // device creation). Applies over the device rpc.
    if (auto profile = localState_->getPerformanceProfile(); profile) {
      device_->setPerformanceProfile(profile);
    }

    // Restore the persisted provide control mode the same way: the device does
    // not restore it from local state itself, and starts at its default (the
    // macOS DeviceManager seeds exactly this at device creation). LocalState
    // defaults to "never" when nothing is stored — providing is opt-in.
    device_->setProvideControlMode(localState_->getProvideControlMode());

    // Restore the persisted routeLocal (the kill switch, inverted) the same
    // way: DeviceLocal starts at its default (true) and does not read local
    // state (the macOS DeviceManager applies exactly this at device
    // creation). LocalState defaults to true — kill switch off.
    device_->setRouteLocal(localState_->getRouteLocal());

    // Restore the persisted transport policies (client + provider) the same
    // way. The daemon's DeviceLocal persists and restores its own copy, but
    // the GUI and the daemon do not share local state, so an edit made while
    // the tunnel was down lives only in the GUI mirror until it is applied
    // here (apple DeviceManager.initDevice parity). nullopt = never edited:
    // the daemon's persisted or default policy stands.
    if (auto settings = localState_->getTransportSettings(); settings) {
      device_->setTransportSettings(settings);
    }
    if (auto settings = localState_->getProviderTransportSettings(); settings) {
      device_->setProviderTransportSettings(settings);
    }

    // The traffic dns settings are mirrored the same way (connect ADBLOCK3RD.md
    // F2, DnsMirror.hpp). A fresh start's device is new, and its sync runs
    // ahead of the start's connect, so a marked mirror goes to it here, with
    // the transport policies: a family filter picked with the tunnel down is in
    // force from the first lookup.
    if (rememberOnSync && DnsMirrorMarkedLocked()) {
      if (auto mirror = localState_->getDnsResolverSettings(); mirror) {
        device_->setDnsResolverSettings(mirror);
      }
    }
    // Beyond that the mirror meets the daemon's settings at each sync of the
    // pinned pair (ReconcileDnsMirrorLocked): an unmarked one adopts them, and
    // an attach's running device takes a marked one only when the two differ,
    // since a settings swap restarts its dns resolvers mid-session. On the
    // command queue, as the session's remember above: it takes mutex_ and
    // reads the device.
    const auto queueDnsReconcile = [this, rpcGeneration] {
      PostToMain([this, rpcGeneration] {
        RunCommand(ConnectCommandQueue::Kind::Device, [this, rpcGeneration] {
          std::scoped_lock lock(mutex_);
          if (rpcGeneration != rpcSessionGeneration_.load()) return;  // a newer session owns it
          ReconcileDnsMirrorLocked();
        });
      });
    };
    subs_.push_back(device_->addRemoteChangeListener([queueDnsReconcile](bool connected) {
      if (connected) queueDnsReconcile();
    }));
    // The sharing limits are read from here on (GetProvideShareLimits). The
    // status the sync told came before it, so the page is told again.
    const auto noteSynced = [this, rpcGeneration] {
      if (rpcGeneration != rpcSessionGeneration_.load()) return;  // a newer session owns it
      if (deviceSynced_.exchange(true)) return;
      EmitDrawerEvent(DrawerEvent::ProvideShareStatus);
    };
    subs_.push_back(device_->addRemoteChangeListener([noteSynced](bool connected) {
      if (connected) noteSynced();
    }));
    // A new listener hears nothing from before it, and setRpcServer dials at
    // once: a pair that synced already is reconciled now. A second run keeps.
    if (ReadGuarded<bool>("getRemoteConnected", [&] { return device_->getRemoteConnected(); },
                          false)) {
      noteSynced();
      queueDnsReconcile();
    }

    // Connection choice is data-plane state, so keep this lightweight listener
    // alive for the tray even when every presentation controller is closed.
    //
    // IT PUBLISHES THE WHOLE READING, not the one bit it carries. The old
    // handler pushed "DESTINATION_SET"/"DISCONNECTED" — a two-word vocabulary
    // that the page then had to read as "in flight", which is why a carrying
    // tunnel rendered "Connecting to providers" for the whole session: the
    // destination stays selected while the tunnel carries, and no later push
    // ever contradicted it. Re-reading everything means the page can never
    // hold one field from this instant beside another from a previous one.
    subs_.push_back(device_->addConnectLocationChangeListener(
        [this](std::optional<urnet::ConnectLocation>) { PublishConnectReading(); }));
    // The slow-internet feed, kept alive for the tray and the desktop
    // notification the same way: they follow it while the window is hidden.
    BindTransportDelayLocked();
    // The client limit hold, for the same reason: the Connect page's notice
    // and the desktop notification while the window sits in the tray.
    BindClientLimitLocked();
    // The no-post-quantum-exits notice, for the tray while the window sits in
    // the tray, where there is no connect controller to say it.
    BindPostQuantumNoticeLocked();
    // The hotspot proxy's joins, for the desktop notification the same way:
    // it follows them while the window sits in the tray.
    BindHotspotProxyDeviceEventsLocked();
    // The device clock, for the Connect page while connected and for the tray
    // while the window sits in the tray (DeviceClock.hpp).
    BindDeviceClockLocked();
    // The Top 200 claim, for this device's own place in the spot.
    if (const auto claim = FleetClaim()) claim->setDevice(*device_);
    if (presentationActive_) {
      SubscribeStats();
      SubscribeDrawer();
    }
    PublishConnectReading();
    // ARMED, NOT WRITTEN. The record is handed to the remote-change listener
    // above and committed only when the pairing demonstrably syncs — see the
    // comment there. A locked or absent keyring at that moment costs the
    // ability to reattach next launch and nothing else; it can never fail this
    // start, which is already up by then.
    unsavedSession_.reset();
    if (rememberOnSync) unsavedSession_ = session;
    // The mismatched-but-well-formed case (§5 case D) throws on neither side:
    // both ends bind and dial, the handshake fails at connect time, and the
    // only evidence is getRemoteConnected() never turning true. Bound it.
    ArmRpcBindWatchdogLocked();
    EmitDrawerEvent(DrawerEvent::DeviceLifecycle);
    // The daemon has just decided what floor this session carries (Connected
    // with the block-all, or Connected without it). Read it back rather than
    // assume the request took — this is the same honesty rule the toggles now
    // follow, applied to the start path.
    EnqueueKillSwitch(KillSwitchRequest{});
    return TunnelStartResult::Started;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] start tunnel failed: %s\n", e.what());
    lastTunnelError_ = e.what();
    // The material is bound to nothing now; a reattach with it could only
    // mismatch, so forget it rather than remember a pairing that never was.
    // ForgetRpcSession covers BOTH doors: on the fresh door it drops material
    // that was never stored anyway plus any older record, and on the attach
    // door it drops the record we just proved we cannot drive.
    unsavedSession_.reset();
    ForgetRpcSession();
    rpcHostPort_.clear();
    // StartTunnel is retryable. Tear down every partially-created resource and
    // listener so a failed attempt cannot leave a subscription or
    // manager-owned controller behind for the next attempt.
    //
    // THE DAEMON'S SESSION IS NOT STOPPED (owner rule 2026-12-16;
    // connect/CODESTYLE.md "Restarts the app starts on its own keep traffic
    // held"). This is the app losing its link to the service, not the user's
    // stop: the session goes on carrying (the daemon set its destination before
    // its first packet, so it needs no rpc from here), its listener is pinned
    // to material this app chose, and the floor stays as it is. Stopping it
    // used to send the user's traffic back to the ordinary route with the kill
    // switch off. The next start re-establishes the link (the daemon holds the
    // traffic through that restart), and the tray's force-off is the way out.
    TeardownDeviceLocked();
    RestoreApiAuthorizationLocked();
    return TunnelStartResult::Failed;
  }
}

// Commit the session that has just proved itself. Called from the FIRST
// remote_connected edge of a freshly started session and from nowhere else:
// the attach door does not arm it (its record is already stored), and a session
// that never syncs never reaches here, so the store can only ever hold a
// pairing that demonstrably worked.
//
// Everything about it is best-effort. This runs after the tunnel is up and
// carrying, so a locked keyring, a cancelled unlock prompt or no Secret Service
// at all costs exactly one thing — the next launch rebuilds the tunnel instead
// of attaching to it — and can never fail the session the user is already
// using. Requires mutex_.
void SdkHost::RememberSyncedSessionLocked() {
  if (!unsavedSession_) return;
  const RpcSessionRecord record = *unsavedSession_;
  // Consumed either way: a save that failed must not be retried on the next
  // reconnect edge, where it would re-raise the same keyring prompt against a
  // user who has already declined it once.
  unsavedSession_.reset();
  SaveRpcSession(record);
}

std::string SdkHost::LastTunnelError() {
  return ReadOnMain<std::string>("LastTunnelError", [&]() -> std::string {
    return lastTunnelError_;
  });
}

std::string SdkHost::RpcHostPort() {
  return ReadOnMain<std::string>("RpcHostPort", [&]() -> std::string {
    return rpcHostPort_;
  });
}

// ---- the slow-internet feed (SlowInternet.hpp) ------------------------------
// The device's transport delay (connect/DELAY.md §10), gated on its remote:
// while the remote is disconnected the last level is stale, and the sync that
// reconnects it replays the current one (DeviceLocalRpc SyncReverse). The
// listeners run on SDK threads and take only delayMutex_, never mutex_.
namespace {

// The SDK's TransportDelay, out of the SDK's type; none reads as zero.
slow_internet::Delay ToSlowInternetDelay(const std::optional<urnet::TransportDelay>& delay) {
  slow_internet::Delay out;
  if (!delay) return out;
  out.upQuality = delay->UpQuality;
  out.downQuality = delay->DownQuality;
  out.upBitsPerSecond = delay->UpBitsPerSecond;
  out.downBitsPerSecond = delay->DownBitsPerSecond;
  out.upQueueDelayMillis = delay->UpQueueDelayMillis;
  out.downQueueDelayMillis = delay->DownQueueDelayMillis;
  out.fallback = delay->Fallback;
  out.noNetwork = delay->NoNetwork;
  return out;
}

}  // namespace

void SdkHost::BindTransportDelayLocked() {
  uint64_t generation = 0;
  uint64_t delayRevision = 0;
  uint64_t remoteRevision = 0;
  {
    std::scoped_lock lock(delayMutex_);
    generation = delayFeed_.Bind();
    delayRevision = delayFeed_.DelayRevision();
    remoteRevision = delayFeed_.RemoteRevision();
    PublishTransportDelayLocked();
  }
  // Both stamped with this device's generation: a late call from a device
  // torn down since changes nothing (slow_internet::Feed). The indicator is
  // never a reason to fail the start it rides on: a throw leaves it
  // unavailable, which is what it shows without a feed anyway.
  try {
    subs_.push_back(device_->addRemoteChangeListener([this, generation](bool connected) {
      std::scoped_lock lock(delayMutex_);
      if (delayFeed_.NoteRemote(generation, connected)) PublishTransportDelayLocked();
    }));
    subs_.push_back(device_->addTransportDelayChangeListener(
        [this, generation](std::optional<urnet::TransportDelay> delay) {
          std::scoped_lock lock(delayMutex_);
          if (delayFeed_.NoteDelay(generation, ToSlowInternetDelay(delay))) {
            PublishTransportDelayLocked();
          }
        }));
  } catch (const std::exception& e) {
    g_warning("sdkhost: the transport delay listeners could not be added: %s", e.what());
    return;
  }
  // Registration replays nothing, so both are read once, AFTER registering: a
  // change between the read and the registration cannot be lost, and a push
  // that lands meanwhile is newer than the read and wins (Feed::Seed*).
  const bool connected = ReadGuarded<bool>(
      "getRemoteConnected", [&] { return device_->getRemoteConnected(); }, false);
  const slow_internet::Delay delay =
      ToSlowInternetDelay(ReadGuarded<std::optional<urnet::TransportDelay>>(
          "getTransportDelay", [&] { return device_->getTransportDelay(); }, std::nullopt));
  std::scoped_lock lock(delayMutex_);
  bool changed = delayFeed_.SeedRemote(generation, remoteRevision, connected);
  changed = delayFeed_.SeedDelay(generation, delayRevision, delay) || changed;
  if (changed) PublishTransportDelayLocked();
}

void SdkHost::RefreshTransportDelay() {
  // The feed's revision is taken under mutex_ with the read, so an answer the
  // main loop kept from an earlier refresh (ReadOnMain) carries its own
  // revision, and any push since makes it lose.
  struct Refresh {
    bool read = false;
    uint64_t generation = 0;
    uint64_t revision = 0;
    std::optional<urnet::TransportDelay> delay;
  };
  const Refresh refresh = ReadOnMain<Refresh>("RefreshTransportDelay", [&]() -> Refresh {
    Refresh out;
    if (!device_) return out;
    {
      std::scoped_lock lock(delayMutex_);
      out.generation = delayFeed_.Generation();
      out.revision = delayFeed_.DelayRevision();
    }
    try {
      out.delay = device_->getTransportDelay();
      out.read = true;
    } catch (const std::exception& e) {
      g_warning("sdkhost: getTransportDelay: %s", e.what());
    }
    return out;
  });
  if (!refresh.read) return;
  std::scoped_lock lock(delayMutex_);
  if (delayFeed_.SeedDelay(refresh.generation, refresh.revision, ToSlowInternetDelay(refresh.delay))) {
    PublishTransportDelayLocked();
  }
}

void SdkHost::ClearTransportDelay() {
  std::scoped_lock lock(delayMutex_);
  delayFeed_.Clear();
  PublishTransportDelayLocked();
}

void SdkHost::PublishTransportDelayLocked() {
  const slow_internet::Reading reading = delayFeed_.Current();
  if (delaySerial_ != 0 && reading.SameAs(delayPublished_)) return;
  delayPublished_ = reading;
  delayPublished_.serial = ++delaySerial_;
  if (onTransportDelay_) onTransportDelay_(delayPublished_);
}

// ---- the client limit feed (ClientLimitNotice.hpp) ---------------------------
// The platform closed the device for its network's concurrent client limit and
// the sdk holds it off (Device.GetClientLimitStatus). Before this, nothing in the
// GUI read the hold: a held Connect sat on "Connecting" with no word of why. The
// feed follows the slow-internet feed's rules: stamped with the device's
// generation, shown only over a connected remote, and read once after the
// listeners register. The listeners take only clientLimitMutex_, never mutex_.

void SdkHost::BindClientLimitLocked() {
  uint64_t generation = 0;
  uint64_t statusRevision = 0;
  uint64_t remoteRevision = 0;
  {
    std::scoped_lock lock(clientLimitMutex_);
    generation = clientLimitFeed_.Bind();
    statusRevision = clientLimitFeed_.StatusRevision();
    remoteRevision = clientLimitFeed_.RemoteRevision();
    PublishClientLimitLocked();
  }
  // The notice is never a reason to fail the start it rides on: a throw leaves
  // the feed unavailable, which is what it shows without one anyway.
  try {
    subs_.push_back(device_->addRemoteChangeListener([this, generation](bool connected) {
      std::scoped_lock lock(clientLimitMutex_);
      if (clientLimitFeed_.NoteRemote(generation, connected)) PublishClientLimitLocked();
    }));
    subs_.push_back(device_->addClientLimitStatusChangeListener(
        [this, generation](std::optional<urnet::ClientLimitStatus> status) {
          std::scoped_lock lock(clientLimitMutex_);
          if (clientLimitFeed_.NoteStatus(generation, ToClientLimitStatus(status))) {
            PublishClientLimitLocked();
          }
        }));
  } catch (const std::exception& e) {
    g_warning("sdkhost: the client limit listeners could not be added: %s", e.what());
    return;
  }
  // Registration replays nothing, so both are read once, AFTER registering, on
  // this worker (a bind never runs on the main loop): a push that lands
  // meanwhile is newer than the read and wins (Feed::Seed*).
  const bool connected = ReadGuarded<bool>(
      "getRemoteConnected", [&] { return device_->getRemoteConnected(); }, false);
  const client_limit::Status status =
      ToClientLimitStatus(ReadGuarded<std::optional<urnet::ClientLimitStatus>>(
          "getClientLimitStatus", [&] { return device_->getClientLimitStatus(); }, std::nullopt));
  std::scoped_lock lock(clientLimitMutex_);
  bool changed = clientLimitFeed_.SeedRemote(generation, remoteRevision, connected);
  changed = clientLimitFeed_.SeedStatus(generation, statusRevision, status) || changed;
  if (changed) PublishClientLimitLocked();
}

void SdkHost::ClearClientLimit() {
  std::scoped_lock lock(clientLimitMutex_);
  clientLimitFeed_.Clear();
  PublishClientLimitLocked();
}

void SdkHost::PublishClientLimitLocked() {
  const client_limit::Reading reading = clientLimitFeed_.Current();
  if (clientLimitSerial_ != 0 && reading.SameAs(clientLimitPublished_)) return;
  clientLimitPublished_ = reading;
  clientLimitPublished_.serial = ++clientLimitSerial_;
  if (onClientLimit_) onClientLimit_(clientLimitPublished_);
}

void SdkHost::RetryClientLimit(const char* reason) {
  RunCommand(ConnectCommandQueue::Kind::Device, [this, reason] {
    std::scoped_lock lock(mutex_);
    if (!device_) {
      g_message("client limit: retry (%s): no device is bound", reason);
      return;
    }
    const bool ended = ReadGuarded<bool>(
        "retryClientLimit", [&] { return device_->retryClientLimit(); }, false);
    g_message("client limit: retry (%s): %s", reason,
              ended ? "the hold ended; the device dials the platform again"
                    : "no hold ended (none in force, or one ended in the last 30 s)");
  });
}

void SdkHost::RetryClientLimitAfterChange(const char* reason) {
  RunCommand(ConnectCommandQueue::Kind::Device, [this, reason] {
    std::scoped_lock lock(mutex_);
    if (!device_) {
      g_message("client limit: retry after a change (%s): no device is bound", reason);
      return;
    }
    // a daemon on an older sdk gets RetryClientLimit: the sdk's remote device
    // falls back when the daemon doesn't know the call
    const bool ended = ReadGuarded<bool>(
        "retryClientLimitAfterChange", [&] { return device_->retryClientLimitAfterChange(); }, false);
    g_message("client limit: retry after a change (%s): %s", reason,
              ended ? "the hold ended; the device dials the platform again"
                    : "no hold ended (none in force, or a change retry ended one in the last 30 s)");
  });
}

// ---- the device's no-post-quantum-exits notice -------------------------------
// The device decides the notice as the connect controller does (owner,
// 2026-11-24: "Tell them, let them choose"; Device.GetPostQuantumUnavailable),
// so the tray says it with the window hidden, where there is no controller. A
// DeviceRemote's getter reads through over its rpc, so a reading takes the
// listener's value and the one read is the bind's, on the worker. Stamped with
// the device's generation like the feeds above; the listener takes only
// postQuantumNoticeMutex_, never mutex_, and publishes the reading outside it.

void SdkHost::BindPostQuantumNoticeLocked() {
  // by the location's name, as the location list shows it ("" when it names
  // none); nullopt with no notice
  const auto locationOf = [](const std::optional<urnet::PostQuantumUnavailable>& notice)
      -> std::optional<std::string> {
    if (!notice) return std::nullopt;
    if (notice->location && notice->location->name) return *notice->location->name;
    return std::string();
  };
  uint64_t generation = 0;
  uint64_t revision = 0;
  {
    std::scoped_lock lock(postQuantumNoticeMutex_);
    generation = ++postQuantumNoticeGeneration_;
    revision = postQuantumNoticeRevision_;
    devicePostQuantumNotice_.reset();
  }
  // The notice is never a reason to fail the start it rides on: a throw leaves
  // the tray without it, which is what it shows without one anyway.
  try {
    subs_.push_back(device_->addPostQuantumUnavailableChangeListener(
        [this, generation, locationOf](std::optional<urnet::PostQuantumUnavailable> notice) {
          const std::optional<std::string> location = locationOf(notice);
          {
            std::scoped_lock lock(postQuantumNoticeMutex_);
            if (generation != postQuantumNoticeGeneration_) return;
            ++postQuantumNoticeRevision_;
            if (location == devicePostQuantumNotice_) return;
            devicePostQuantumNotice_ = location;
          }
          PublishConnectReading();
        }));
  } catch (const std::exception& e) {
    g_warning("sdkhost: the post-quantum notice listener could not be added: %s", e.what());
    return;
  }
  // A remote's listener hears the notice at its next sync, and a pair that
  // synced already has had it: read once, after registering, on this worker.
  // A push that lands meanwhile is newer than the read and wins. The bind's
  // caller publishes the reading.
  const std::optional<std::string> location =
      locationOf(ReadGuarded<std::optional<urnet::PostQuantumUnavailable>>(
          "getPostQuantumUnavailable", [&] { return device_->getPostQuantumUnavailable(); },
          std::nullopt));
  std::scoped_lock lock(postQuantumNoticeMutex_);
  if (generation == postQuantumNoticeGeneration_ && revision == postQuantumNoticeRevision_) {
    devicePostQuantumNotice_ = location;
  }
}

// ---- the device clock (DeviceClock.hpp) -----------------------------------------
// The window status listener says when to read again: a change of the device
// clock fields, which nothing else announces while connected, or of the stall
// reason, whose turn to device-clock-wrong raises the message. The reading
// itself reads them (ReadConnectFacts), as it reads everything.
void SdkHost::BindDeviceClockLocked() {
  uint64_t generation = 0;
  uint64_t revision = 0;
  {
    std::scoped_lock lock(deviceClockMutex_);
    generation = ++deviceClockGeneration_;
    revision = deviceClockRevision_;
    deviceClockWrongSeen_ = false;
    deviceClockSkewSeen_ = 0;
    stallReasonSeen_.clear();
  }
  // The message is never a reason to fail the start it rides on: a throw
  // leaves the clock as not wrong, which is what it shows without one anyway.
  try {
    subs_.push_back(device_->addWindowStatusChangeListener(
        [this, generation](std::optional<urnet::WindowStatus> status) {
          const bool wrong = status && status->DeviceClockWrong;
          const int64_t skew = wrong ? status->DeviceClockSkewMillis : 0;
          const std::string stallReason = status ? status->StallReason : std::string();
          {
            std::scoped_lock lock(deviceClockMutex_);
            if (generation != deviceClockGeneration_) return;
            ++deviceClockRevision_;
            if (wrong == deviceClockWrongSeen_ && skew == deviceClockSkewSeen_ &&
                stallReason == stallReasonSeen_) {
              return;
            }
            deviceClockWrongSeen_ = wrong;
            deviceClockSkewSeen_ = skew;
            stallReasonSeen_ = stallReason;
          }
          PublishConnectReading();
        }));
  } catch (const std::exception& e) {
    g_warning("sdkhost: the window status listener could not be added: %s", e.what());
    return;
  }
  // A device measured wrong before this remote listened has told it already:
  // read once, after registering, on this worker. A push that lands meanwhile
  // is newer than the read and wins. The bind's caller publishes the reading.
  const std::optional<urnet::WindowStatus> status =
      ReadGuarded<std::optional<urnet::WindowStatus>>(
          "getWindowStatus", [&] { return device_->getWindowStatus(); }, std::nullopt);
  std::scoped_lock lock(deviceClockMutex_);
  if (generation == deviceClockGeneration_ && revision == deviceClockRevision_ && status) {
    deviceClockWrongSeen_ = status->DeviceClockWrong;
    deviceClockSkewSeen_ = status->DeviceClockWrong ? status->DeviceClockSkewMillis : 0;
    stallReasonSeen_ = status->StallReason;
  }
}

// ---- the device list (ManageDevicesSheet) -------------------------------------
//
// See OpenManageDevices in the header. The decisions are the sdk's
// (ManageDevicesViewController): what is listed and in what order, what can be
// removed, and the retry that adds this device again after a removal. This only
// opens it on the right thing, hands its snapshots to the sheet, and closes it.

void SdkHost::OpenManageDevices(bool forSignIn, ManageDevicesHandler handler) {
  const uint64_t generation = manageDevicesGeneration_.fetch_add(1) + 1;
  {
    std::scoped_lock lock(manageDevicesMutex_);
    manageDevicesHandler_ = std::make_shared<ManageDevicesHandler>(std::move(handler));
    manageDevicesForSignIn_ = forSignIn;
    manageDevicesQuery_.clear();
    manageDevicesFilterId_.clear();
  }
  RunCommand(ConnectCommandQueue::Kind::Device, [this, generation] {
    std::scoped_lock lock(mutex_);
    OpenManageDevicesLocked(generation);
  });
}

void SdkHost::OpenManageDevicesLocked(uint64_t generation) {
  std::scoped_lock lock(manageDevicesMutex_);
  // closed, or opened again, since this open was asked for
  if (generation != manageDevicesGeneration_.load()) return;
  CloseManageDevicesVcLocked();
  bool opened = false;
  try {
    if (!manageDevicesForSignIn_ && device_) {
      // on the bound device: a removal ends its client limit hold
      manageDevicesVc_ = device_->openManageDevicesViewController();
      manageDevicesOwner_ = ManageDevicesOwner::Device;
      opened = static_cast<bool>(manageDevicesVc_);
    } else {
      opened = OpenManageDevicesOnApiLocked(manageDevicesForSignIn_);
    }
  } catch (const std::exception& e) {
    g_warning("sdkhost: opening the device list failed: %s", e.what());
  }
  if (!opened) {
    // signed out, or the refused sign-in is gone: the sheet says to sign in
    g_message("sdkhost: the device list has no sign-in to open with");
    manageDevicesOwner_ = ManageDevicesOwner::None;
    if (manageDevicesHandler_ && *manageDevicesHandler_) {
      (*manageDevicesHandler_)(ManageDevicesUpdate{urnet::ManageDevicesSnapshot{}, false});
    }
    return;
  }
  g_message("sdkhost: the device list is open (on %s)",
            manageDevicesOwner_ == ManageDevicesOwner::Device   ? "the bound device"
            : manageDevicesOwner_ == ManageDevicesOwner::SignIn ? "the refused sign-in"
                                                                : "the api");
  StartManageDevicesLocked(generation);
}

bool SdkHost::OpenManageDevicesOnApiLocked(bool forSignIn) {
  if (!api_) return false;
  if (!forSignIn) {
    // no device to add again: the account's sign-in that the Api holds, and no
    // retry. The window asks for one before it opens the list (AccountSignIn.hpp)
    if (signedOut_.load() || !api_->hasNetworkCredential()) return false;
    manageDevicesVc_ = api_->openManageDevicesViewController();
    manageDevicesOwner_ = ManageDevicesOwner::Api;
    return static_cast<bool>(manageDevicesVc_);
  }
  std::string byJwt;
  {
    std::scoped_lock lock(refusedSignInMutex_);
    if (!refusedSignIn_) return false;
    byJwt = refusedSignIn_->byJwt;
  }
  if (byJwt.empty()) return false;
  // a removal freed a slot: the refused sign-in registers again
  manageDevicesVc_ = urnet::newSignInManageDevicesViewController(
      *api_, byJwt, [this] { RetryRefusedSignIn(); });
  manageDevicesOwner_ = ManageDevicesOwner::SignIn;
  return static_cast<bool>(manageDevicesVc_);
}

void SdkHost::StartManageDevicesLocked(uint64_t generation) {
  const bool canManage = ReadGuarded<bool>(
      "getCanManage", [&] { return manageDevicesVc_.getCanManage(); }, false);
  // Copies the handler and takes no lock of this host's: the list calls it on
  // its goroutines, and from inside start, refresh and removeDevice too, while
  // manageDevicesMutex_ is held. A snapshot of an older open is dropped.
  const auto handler = manageDevicesHandler_;
  manageDevicesSub_ = manageDevicesVc_.addManageDevicesListener(
      [this, generation, handler, canManage](std::optional<urnet::ManageDevicesSnapshot> snapshot) {
        if (!snapshot || !handler || !*handler) return;
        if (generation != manageDevicesGeneration_.load()) return;
        (*handler)(ManageDevicesUpdate{std::move(*snapshot), canManage});
      });
  if (!manageDevicesQuery_.empty()) manageDevicesVc_.setSearch(manageDevicesQuery_);
  if (!manageDevicesFilterId_.empty()) manageDevicesVc_.setFilter(manageDevicesFilterId_);
  // loads the list; its first snapshot (loading) reaches the sheet from here
  manageDevicesVc_.start();
}

void SdkHost::CloseManageDevicesVcLocked() {
  manageDevicesSub_ = urnet::Sub{};
  if (manageDevicesVc_) {
    try {
      if (manageDevicesOwner_ == ManageDevicesOwner::Device && device_) {
        device_->closeManageDevicesViewController(manageDevicesVc_);
      } else {
        manageDevicesVc_.close();
      }
    } catch (const std::exception& e) {
      g_warning("sdkhost: closing the device list failed: %s", e.what());
    }
  }
  manageDevicesVc_ = urnet::ManageDevicesViewController{};
  manageDevicesOwner_ = ManageDevicesOwner::None;
}

void SdkHost::ReopenManageDevicesOffDeviceLocked() {
  std::scoped_lock lock(manageDevicesMutex_);
  if (manageDevicesOwner_ != ManageDevicesOwner::Device) return;
  CloseManageDevicesVcLocked();
  const uint64_t generation = manageDevicesGeneration_.load();
  if (OpenManageDevicesOnApiLocked(/*forSignIn=*/false)) {
    g_message("sdkhost: the device went under the device list: it is open on the api now");
    StartManageDevicesLocked(generation);
  }
}

void SdkHost::RefreshManageDevices() {
  std::scoped_lock lock(manageDevicesMutex_);
  if (manageDevicesVc_) manageDevicesVc_.refresh();
}

void SdkHost::RemoveManagedDevice(const std::string& clientId) {
  std::scoped_lock lock(manageDevicesMutex_);
  if (!manageDevicesVc_) return;
  g_message("sdkhost: the device list removes a device");
  manageDevicesVc_.removeDevice(clientId);
}

void SdkHost::SearchManagedDevices(const std::string& query) {
  std::scoped_lock lock(manageDevicesMutex_);
  manageDevicesQuery_ = query;
  if (manageDevicesVc_) manageDevicesVc_.setSearch(query);
}

void SdkHost::FilterManagedDevices(const std::string& filterId) {
  std::scoped_lock lock(manageDevicesMutex_);
  manageDevicesFilterId_ = filterId;
  if (manageDevicesVc_) manageDevicesVc_.setFilter(filterId);
}

void SdkHost::LoadMoreManagedDevices() {
  std::scoped_lock lock(manageDevicesMutex_);
  if (manageDevicesVc_) manageDevicesVc_.loadMore();
}

void SdkHost::LoadEarlierManagedDevices() {
  std::scoped_lock lock(manageDevicesMutex_);
  if (manageDevicesVc_) manageDevicesVc_.loadBefore();
}

void SdkHost::CloseManageDevices() {
  manageDevicesGeneration_.fetch_add(1);
  {
    std::scoped_lock lock(manageDevicesMutex_);
    manageDevicesHandler_.reset();
  }
  RunCommand(ConnectCommandQueue::Kind::Device, [this] {
    std::scoped_lock lock(mutex_);
    std::scoped_lock vcLock(manageDevicesMutex_);
    CloseManageDevicesVcLocked();
  });
}

bool SdkHost::HasRefusedSignIn() const {
  std::scoped_lock lock(refusedSignInMutex_);
  return refusedSignIn_.has_value();
}

bool SdkHost::HasPendingClientStep() const {
  std::scoped_lock lock(refusedSignInMutex_);
  return pendingClientStep_.has_value();
}

void SdkHost::RetryClientStep(std::function<void(AuthResult)> done) {
  std::optional<RefusedSignIn> pending;
  {
    std::scoped_lock lock(refusedSignInMutex_);
    pending = pendingClientStep_;
  }
  if (!pending) {
    done(SignInCallFailed("no client step pending"));
    return;
  }
  g_message("sdkhost: the client step registers this device again");
  // the same token, the same epoch: only this device's client is made
  RegisterNetworkClient(pending->byJwt, std::move(done), pending->epoch);
}

void SdkHost::SignInWith(const std::string& byJwt, std::function<void(AuthResult)> done) {
  RegisterNetworkClient(byJwt, std::move(done), CaptureAuthEpoch());
}

void SdkHost::SaveSignIn(const std::string& byJwt, uint64_t authEpoch) {
  // a new account's, whose own phrase shows before it registers this device
  if (AuthEpochCurrent(authEpoch)) NoteSignIn(byJwt);
  // as RegisterNetworkClient writes it: on the command worker, after any
  // logout already admitted, and only for the sign-in still current
  PostToMain([this, byJwt, authEpoch] {
    if (!AuthEpochCurrent(authEpoch)) return;
    RunCommand(ConnectCommandQueue::Kind::Device, [this, byJwt, authEpoch] {
      std::scoped_lock lock(mutex_);
      // a device bound to a sign-in that went through is not this account's
      if (!AuthEpochCurrent(authEpoch) || device_) return;
      std::string networkId;
      try {
        api_->setByJwt(byJwt);
        localState_->setByJwt(byJwt);
        const StoredSignIn saved = ReadStoredSignInNow();
        if (saved.claims) networkId = saved.claims->NetworkId.value_or(std::string());
      } catch (const std::exception& e) {
        g_warning("sdkhost: the new account's sign-in was not saved: %s", e.what());
        return;
      }
      // the window marks the account's phrase unconfirmed until its sheet is
      // confirmed (RecoveryPhraseNotice.hpp)
      const auto handler = onSignInSaved_;
      if (handler && !networkId.empty()) PostToMain([handler, networkId] { handler(networkId); });
    });
  });
}

bool SdkHost::CanFinishSigningIn() {
  if (HasPendingClientStep()) return true;
  // a stored sign-in without this device's client: a client step that
  // failed, or a new account whose phrase sheet the app quit on
  return !IsLoggedIn() && !StoredByJwt().empty();
}

void SdkHost::FinishSigningIn(std::function<void(AuthResult)> done) {
  if (HasPendingClientStep()) {
    RetryClientStep(std::move(done));
    return;
  }
  const std::string byJwt = IsLoggedIn() ? std::string() : StoredByJwt();
  if (byJwt.empty()) {
    done(SignInCallFailed("no sign-in to finish"));
    return;
  }
  g_message("sdkhost: the stored sign-in registers this device");
  RegisterNetworkClient(byJwt, std::move(done), CaptureAuthEpoch());
}

bool SdkHost::HasPendingSignUp() const {
  std::scoped_lock lock(pendingSignUpMutex_);
  return pendingSignUp_.has_value();
}

void SdkHost::RetryPendingSignUp(std::function<void(AuthResult)> done) {
  std::optional<WaitingSignUp> waiting;
  {
    std::scoped_lock lock(pendingSignUpMutex_);
    waiting = pendingSignUp_;
  }
  if (!waiting || !AuthEpochCurrent(waiting->epoch)) {
    done(SignInCallFailed("no sign-up pending"));
    return;
  }
  g_message("sdkhost: the waiting sign-up is sent again, unchanged");
  // the same request, byte for byte: the sdk resends its first key, and the
  // server answers with what the first copy did
  urnet::NetworkCreateArgs args = waiting->args;
  SendSignUp(std::move(args), std::move(*waiting), std::move(done));
}

signup::Settings SdkHost::SignUpSettings() {
  signup::Settings settings = signup::DefaultSettings();
  // the sdk's window, which its api keeps the key for
  const auto resume = urnet::defaultSignUpResumeSettings();
  settings.resumeWindowMs = resume ? resume->resume_timeout_millis : 0;
  return settings;
}

signup::Decision SdkHost::PendingSignUpDecision() const {
  std::optional<WaitingSignUp> waiting;
  {
    std::scoped_lock lock(pendingSignUpMutex_);
    waiting = pendingSignUp_;
  }
  if (!waiting) return signup::Decision{};
  return signup::Decide(waiting->apiErrorKind, waiting->startedAtMs, waiting->failedAtMs,
                        g_get_monotonic_time() / 1000, waiting->retryAfterMillis,
                        SignUpSettings());
}

std::optional<SdkHost::SignUpKind> SdkHost::PendingSignUpKind() const {
  std::scoped_lock lock(pendingSignUpMutex_);
  if (!pendingSignUp_) return std::nullopt;
  return pendingSignUp_->kind;
}

void SdkHost::DropPendingSignUp() {
  std::scoped_lock lock(pendingSignUpMutex_);
  pendingSignUp_.reset();
}

void SdkHost::DiscoverPendingSignUp(std::function<void(SignUpDiscovery)> done) {
  std::optional<WaitingSignUp> waiting;
  {
    std::scoped_lock lock(pendingSignUpMutex_);
    waiting = pendingSignUp_;
  }
  SignUpDiscovery out;
  if (!waiting || !AuthEpochCurrent(waiting->epoch)) {
    done(out);
    return;
  }
  // past the window nothing resumes it: whatever discovery finds, it is over
  const auto settle = [this] {
    std::scoped_lock lock(pendingSignUpMutex_);
    pendingSignUp_.reset();
  };
  if (waiting->kind == SignUpKind::Wallet) {
    // a wallet's sign-in finds its network, with a new signature
    settle();
    out.found = SignUpDiscovery::Found::WalletSignIn;
    done(out);
    return;
  }
  urnet::AuthLoginArgs args;
  if (waiting->kind == SignUpKind::Sso) {
    args.auth_jwt_type = waiting->ssoType;
    args.auth_jwt = waiting->ssoJwt;
  } else {
    args.user_auth = waiting->userAuth;
  }
  const uint64_t authEpoch = waiting->epoch;
  const std::string userAuth = waiting->userAuth;
  api_->authLogin(args, [this, done, settle, authEpoch, userAuth](
                            std::optional<urnet::AuthLoginResult> result,
                            std::optional<std::string> err) {
    SignUpDiscovery out;
    if (!AuthEpochCurrent(authEpoch)) {
      done(out);
      return;
    }
    NoteApiError(err);
    if (err || !result || result->error) {
      // the account may exist: the page says so, and asks again
      out.found = SignUpDiscovery::Found::Unknown;
      done(out);
      return;
    }
    settle();
    if (result->network && !result->network->by_jwt.empty()) {
      // the provider's token found the network the first copy made
      RegisterOwnSignIn(
          result->network->by_jwt,
          [done](AuthResult r) {
            SignUpDiscovery signedIn;
            signedIn.found = SignUpDiscovery::Found::SignedIn;
            signedIn.result = std::move(r);
            done(signedIn);
          },
          authEpoch);
      return;
    }
    if (result->auth_allowed && !result->auth_allowed->empty()) {
      // the email or phone has an account: sign in to it
      out.found = SignUpDiscovery::Found::Password;
      out.userAuth = result->user_auth && !result->user_auth->empty() ? *result->user_auth : userAuth;
      done(out);
      return;
    }
    done(out);
  });
}

std::optional<SdkHost::PendingInstantSignUp> SdkHost::WaitingInstantSignUp() {
  try {
    const std::optional<urnet::PendingSignUp> pending = api_->pendingSignUp(true);
    if (!pending) return std::nullopt;
    PendingInstantSignUp out;
    out.productUpdatesOptOut = pending->product_updates_opt_out;
    out.referralCode = pending->referral_code.value_or(std::string());
    out.remainingMillis = pending->remaining_millis;
    return out;
  } catch (const std::exception& e) {
    g_warning("sdkhost: the waiting sign-up could not be read: %s", e.what());
    return std::nullopt;
  }
}

void SdkHost::RetryRefusedSignIn() {
  std::optional<RefusedSignIn> refused;
  {
    std::scoped_lock lock(refusedSignInMutex_);
    refused = refusedSignIn_;
  }
  if (!refused) return;
  g_message("sdkhost: the device list freed a slot: the refused sign-in registers again");
  // The first attempt's own callback has had its answer and is not called
  // twice: this one's outcome reaches the window through the auth handler
  // (signed in), the refusal handler (refused again) and onRefusedSignInRetry_.
  // RegisterNetworkClient posts to the main loop first, so this sdk goroutine
  // may call it.
  RegisterNetworkClient(
      refused->byJwt,
      [this](AuthResult r) {
        g_message("sdkhost: the refused sign-in's retry %s", r.ok ? "signed in" : "did not sign in");
        if (onRefusedSignInRetry_) onRefusedSignInRetry_(r);
      },
      refused->epoch);
}

// ---- live stats (macOS parity: listener-push, not polling) ----------------
// SubscribeStats runs under StartTunnel's lock; the callbacks (like the existing
// connection-status listener) read the SDK getters without taking the lock — the
// getters are thread-safe and Logout clears subs_ before resetting the objects.
// They run on SDK threads, or inline on the GTK thread inside Connect,
// ConnectBestAvailable and Disconnect, which hold the lock: the connect view
// controller tells its status from the call, and a DeviceRemote tells a connect
// write's listeners from the write (sdk device_remote_connect_state.go). Such a
// publish runs its device rpcs on the GTK thread, as the page's own poll of
// CurrentConnectReading already does.

void SdkHost::SubscribeStats() {
  if (!device_ || connectVc_) return;
  connectVc_ = device_->openConnectViewController();
  connectVc_->start();
  contractVc_ = device_->openContractViewController();  // live throughput feed
  // BOTH FEEDS, FROM ONE EVENT. The connect controller's status listener is
  // the only place CONNECTING -> CONNECTED is ever announced, and it used to
  // reach the stats feed alone — which the window drops while it is hidden,
  // and which the status row never read for its verdict. It now also
  // republishes the connect reading, ungated, so "the SDK has provider
  // sessions" reaches the status row the moment it becomes true.
  auto pub = [this] {
    PublishStats();
    PublishConnectReading();
  };
  presentationSubs_.push_back(connectVc_->addConnectionStatusListener(pub));
  presentationSubs_.push_back(connectVc_->addGridListener(pub));  // provider window size
  // The controller's snapshot: its display state can change with no status
  // or grid event, when its degrade hold runs out, and the reading has to
  // follow it then
  presentationSubs_.push_back(connectVc_->addSnapshotListener(
      [this](std::optional<urnet::ConnectSnapshot>) { PublishConnectReading(); }));
  // the notice that the selected location has no post-quantum exits, which
  // the status row reads off the connect reading
  presentationSubs_.push_back(connectVc_->addPostQuantumUnavailableListener(pub));
  presentationSubs_.push_back(connectVc_->addSelectedLocationListener(
      [this](std::optional<urnet::ConnectLocation>) { PublishStats(); }));
  presentationSubs_.push_back(contractVc_->addThroughputListener(pub));
  presentationSubs_.push_back(device_->addContractStatusChangeListener(
      [this](std::optional<urnet::ContractStatus>) { PublishStats(); }));
  presentationSubs_.push_back(device_->addProvideChangeListener([this](bool) { PublishStats(); }));
  presentationSubs_.push_back(
      device_->addProvidePausedChangeListener([this](bool) { PublishStats(); }));
  // The network-visible bit: DeviceRemote exposes the provide secret keys only
  // as a listener (the getter is DeviceLocal-only), so cache the derived flag
  // — the Windows GUI does exactly this.
  presentationSubs_.push_back(device_->addProvideSecretKeysListener(
      [this](std::optional<urnet::ProvideSecretKeyList> keys) {
        bool hasNetworkKey = false;
        if (keys) {
          for (const auto& key : *keys) {
            if (key.provide_mode == 1 /* network — bit set, per-case */) {
              hasNetworkKey = true;
              break;
            }
          }
        }
        provideHasNetworkKey_.store(hasNetworkKey);
        PublishStats();
      }));
  presentationSubs_.push_back(device_->addTunnelChangeListener([this](bool) {
    PublishStats();
    PublishConnectReading();
  }));
  PublishStats();           // initial snapshot
  PublishConnectReading();  // ... and the reading it must never disagree with
}

LiveStats SdkHost::ReadStats() {
  LiveStats s;
  if (connectVc_) {
    s.connectionStatus = connectVc_->getConnectionStatus();
    s.connected = connectVc_->getConnected();
    // handle 0 = no grid: make NO getter calls on it (each was a recovered
    // Go nil-receiver panic on Windows — ~570 log lines per idle session)
    if (auto grid = connectVc_->getGrid()) {
      s.providerCount = grid.getWindowCurrentSize();
      s.gridWidth = grid.getWidth();
      s.gridHeight = grid.getHeight();
      if (auto pts = grid.getProviderGridPointList()) s.gridPoints = *pts;
    }
  } else if (device_) {
    s.connected = device_->getConnectLocation().has_value();
    s.connectionStatus = s.connected ? "DESTINATION_SET" : "DISCONNECTED";
  }
  if (contractVc_) {
    if (auto pts = contractVc_->getThroughputPoints(); pts && !pts->empty()) {
      for (auto it = pts->rbegin(); it != pts->rend(); ++it) {
        if (it->Remote) {
          s.downBitsPerSecond = it->Remote->IngressBitRate;
          s.upBitsPerSecond = it->Remote->EgressBitRate;
          break;
        }
      }
    }
  }
  if (device_) {
    if (auto cs = device_->getContractStatus(); cs) s.insufficientBalance = cs->InsufficientBalance;
    s.provideEnabled = device_->getProvideEnabled();
    s.providePaused = device_->getProvidePaused();
    s.provideMode = static_cast<int64_t>(device_->getProvideMode());
    // cached off addProvideSecretKeysListener (no remote getter; see
    // SubscribeStats)
    s.provideHasNetworkKey = provideHasNetworkKey_.load();
    if (auto np = device_->getNetworkPeers(); np && np->Connected) {
      s.provideClients = static_cast<int64_t>(np->Connected->size());
    }
  } else {
    // No DeviceRemote, so no tunnel session: what provides now, if anything,
    // is the daemon's provider-only device, as its status last said
    // (ReconcileProvider). The provide dot and the discoverable line read
    // these; without them they said "not providing" over a device that is.
    s.provideMode = daemonProviderMode_.load();
    s.provideEnabled = daemonProviderRunning_.load() && s.provideMode != 0;
    s.provideHasNetworkKey = daemonProviderNetworkKey_.load();
    // The provide line's count, from the same status: a count it did not
    // give is unknown, never 0.
    const int64_t clientCount = daemonProviderClientCount_.load();
    s.provideClients = clientCount < 0 ? 0 : clientCount;
    s.provideClientsUnknown = s.provideEnabled && clientCount < 0;
  }
  return s;
}

void SdkHost::PublishStats() {
  if (onStats_) onStats_(ReadStats());
}

// ---- the one connect reading -------------------------------------------------
// EVERY field, every time, from the live getters. The defect this replaces was
// three copies of "are we connected" with three writers and three freshnesses:
// SdkHost::Connected() (destination selected AND the tunnel still ours),
// LiveStats::connected (destination selected, and only applied while the window
// was visible), and a pushed status string whose entire vocabulary was
// {DESTINATION_SET, DISCONNECTED}. See Health.hpp.
void SdkHost::NoteDaemonTunnelGone() {
  daemonTunnelGone_.store(true);
  // the delay the gone tunnel measured is no one's any more
  ClearTransportDelay();
  // nor is a hold of the device it ran: the DeviceRemote would keep its last
  // readout
  ClearClientLimit();
  PublishConnectReading();
}

ConnectReading SdkHost::ReadConnectReading() {
  // the degrade hold is the controller's (its snapshot's display state), so a
  // reading is its facts and nothing folded over them
  return ReadConnectFacts();
}

ConnectReading SdkHost::ReadConnectFacts() {
  ConnectReading r;
  // Taken before any read below: readings are drawn in the order they began,
  // not the order they finished (ReadingOrder.hpp).
  r.readSequence = readNumbers_.Next();
  const bool haveDevice = device_.has_value();
  r.tunnelBound = haveDevice && deviceControlGeneration_ == control_.SessionGeneration();
  // THE DAEMON'S VERDICT IS STICKY, AND IT HAS TO BE. When the daemon tears a
  // session down protectively (proven-unprotected egress, an amplification
  // storm, a DNS override it could not restore) the GUI learns it only from
  // PollDaemonHealth. Nothing in the three getters above can see it: device_
  // is still held and the control generation still matches, so tunnelBound
  // reads TRUE and the very next SDK push — which arrives ~10/s during a ramp —
  // would overwrite the verdict and put the hero back to green over a tunnel
  // that is gone. Patching tunnelBound onto a COPY of the reading, as the
  // caller used to, is self-reverting by construction.
  //
  // Cleared only by a NEW start_tunnel (StartTunnelLocked), because that is the
  // one event that makes the old verdict obsolete.
  if (daemonTunnelGone_.load()) r.tunnelBound = false;
  // the controller's display state, the sdk's verdict on the connection
  health::Display display = health::Display::Unknown;
  if (connectVc_) {
    r.rawStatus = connectVc_->getConnectionStatus();
    r.destinationSelected = connectVc_->getConnected();
    if (auto snapshot = connectVc_->getSnapshot()) display = health::ParseDisplay(snapshot->DisplayState);
    // The SDK decides the no-post-quantum-exits notice; this only carries it
    // to the status row. A controller read like the two above, no rpc.
    if (auto notice = connectVc_->getPostQuantumUnavailable()) {
      r.postQuantumUnavailable = true;
      if (notice->location && notice->location->name) {
        r.postQuantumUnavailableLocation = *notice->location->name;
      }
    }
  } else if (haveDevice) {
    // No presentation controller (the window is hidden): the destination is
    // still the honest half, and there is simply no status to report. Left
    // Unknown rather than fabricated — Unknown is not Disconnected.
    r.destinationSelected = device_->getConnectLocation().has_value();
    // The no-post-quantum-exits notice is the device's own then, the
    // controller's decision made without one, as its listener last said it
    // (BindPostQuantumNoticeLocked). No rpc.
    std::scoped_lock lock(postQuantumNoticeMutex_);
    if (devicePostQuantumNotice_) {
      r.postQuantumUnavailable = true;
      r.postQuantumUnavailableLocation = *devicePostQuantumNotice_;
    }
  }
  if (haveDevice) {
    if (auto cs = device_->getContractStatus(); cs) r.insufficientBalance = cs->InsufficientBalance;
  }

  // The status latch, scoped to the session and to nothing else.
  const bool sessionUp = r.destinationSelected && r.tunnelBound;
  if (!sessionUp) {
    // THE LATCH DIES WITH THE SESSION IT DESCRIBES. Nothing here can outlive
    // its producer: the next reading over a new session starts from Unknown.
    lastKnownSdk_.Keep(r.readSequence, health::SdkStatus::Unknown);
    r.sdk = health::SdkStatus::Unknown;
    lastKnownDisplay_.Keep(r.readSequence, health::Display::Unknown);
    r.display = health::Display::Unknown;
    // ... and so does the token the Advanced strip shows. Reporting the
    // controller's last word ("CONNECTING") beside a torn-down session is the
    // same lie in miniature.
    r.rawStatus = "DISCONNECTED";
    r.statusObserved = connectVc_.has_value();
    // nor can a location want post-quantum exits for a session that is gone
    r.postQuantumUnavailable = false;
    r.postQuantumUnavailableLocation.clear();
    return r;
  }
  const health::SdkStatus parsed = health::ParseSdkStatus(r.rawStatus);
  if (parsed != health::SdkStatus::Unknown && parsed != health::SdkStatus::Disconnected) {
    lastKnownSdk_.Keep(r.readSequence, parsed);
    r.sdk = parsed;
  } else {
    // Nothing usable came back this time (a controller that has just been
    // reopened, or none at all): keep the last thing this session actually
    // said.
    r.sdk = lastKnownSdk_.Get();
  }
  // the display state the same way: a reopened controller says Disconnected
  // until it has heard its window, and with none open the session's last word
  // stands
  if (display != health::Display::Unknown && display != health::Display::Disconnected) {
    lastKnownDisplay_.Keep(r.readSequence, display);
    r.display = display;
  } else {
    r.display = lastKnownDisplay_.Get();
  }
  // With the presentation closed since before the session's first status
  // there is no evidence at all, and the tray keeps the session's claim. The
  // device's no-post-quantum-exits notice is evidence: the SDK says it only
  // while the connection is not CONNECTED, so the tray says it in place of
  // connecting rather than claim a connection.
  r.statusObserved = connectVc_.has_value() || r.sdk != health::SdkStatus::Unknown ||
                     r.display != health::Display::Unknown || r.postQuantumUnavailable;
  // The device clock, whenever a session is up (DeviceClock.hpp): the message
  // shows while connected, and the tray says it with the window hidden. As the
  // device's window status listener last said it (BindDeviceClockLocked), so
  // a reading costs no device rpc for it.
  {
    std::scoped_lock lock(deviceClockMutex_);
    r.deviceClockWrong = deviceClockWrongSeen_;
    r.deviceClockSkewMillis = deviceClockSkewSeen_;
  }
  // Why the window is not there yet, for the line under the status. A device
  // rpc, so only while the attempt is still building or has failed, and with
  // the presentation open, as the grid's size is. The clock from the same
  // window status, then: the stall and its skew are one answer's.
  if (connectVc_ && r.sdk != health::SdkStatus::Connected) {
    if (auto windowStatus = device_->getWindowStatus()) {
      r.stallReason = windowStatus->StallReason;
      r.deviceClockWrong = windowStatus->DeviceClockWrong;
      r.deviceClockSkewMillis =
          windowStatus->DeviceClockWrong ? windowStatus->DeviceClockSkewMillis : 0;
    }
  }
  return r;
}

void SdkHost::PublishConnectReading() {
  if (onReading_) onReading_(ReadConnectReading());
}

// THE ONLY DEFINITION OF "ARE WE CONNECTED" LEFT IN THIS PROCESS.
//
// SdkHost::Connected() used to live here and answer a DIFFERENT question from
// LiveStats::connected, which answered a different question again from the
// status string pushed beside them — three predicates over one underlying bit,
// and the status row had to guess which pair of them to trust. There is one
// reading now and one decision table over it (health::Render); this is simply
// how a caller gets a fresh copy.
ConnectReading SdkHost::CurrentConnectReading() {
  return ReadOnMain<ConnectReading>("CurrentConnectReading", [&]() -> ConnectReading {
    return ReadConnectReading();
  });
}

LiveStats SdkHost::CurrentStats() { return ReadStats(); }

// ---- connect drawer feed ---------------------------------------------------
// Same threading contract as the stats feed: SubscribeDrawer runs under
// StartTunnel's lock, and the listener callbacks only emit an event tag — the UI
// marshals onto the GTK loop and re-reads through the locked accessors below.
// They fire on SDK threads, or inline on the GTK thread while it holds mutex_:
// a DeviceRemote tells a write's listeners from the setter (sdk
// device_remote_setting_state.go, device_remote_connect_state.go), so
// SetBlockerEnabled, the kill switch's ApplyRouteLocalLocked and a Connect's
// location write emit their tags from inside the lock. A callback here must
// never take mutex_.

void SdkHost::EmitDrawerEvent(DrawerEvent event) {
  if (onDrawerEvent_) onDrawerEvent_(event);
}

void SdkHost::SubscribeDrawer() {
  if (!device_ || !contractVc_) return;
  blockActionVc_ = device_->openBlockActionViewController();  // block actions/stats feed
  presentationSubs_.push_back(contractVc_->addThroughputListener(
      [this] { EmitDrawerEvent(DrawerEvent::Throughput); }));
  presentationSubs_.push_back(blockActionVc_->addBlockActionsListener(
      [this] { EmitDrawerEvent(DrawerEvent::BlockActions); }));
  presentationSubs_.push_back(blockActionVc_->addBlockActionStatsListener(
      [this] { EmitDrawerEvent(DrawerEvent::BlockStats); }));
  // the DNS sheet's recent lookups, in the same window, while the sheet shows
  OpenDnsLookupsLocked();
  // the Advanced panel's controller: the connect options' row and its editor
  OpenAdvancedPanelLocked();
  // the connect page's Optimize row
  OpenOptimizeLocked();
  // the split tunnel's two screens and the launcher adapter
  OpenSplitTunnelLocked();
  presentationSubs_.push_back(device_->addBlockActionOverridesChangeListener(
      [this](std::optional<urnet::BlockActionOverrideList>) {
        EmitDrawerEvent(DrawerEvent::Overrides);
      }));
  presentationSubs_.push_back(device_->addDnsResolverSettingsChangeListener(
      [this](std::optional<urnet::DnsResolverSettings>) {
        EmitDrawerEvent(DrawerEvent::DnsSettings);
      }));
  // the dns resolver's status: its state, the selected preset's verification,
  // the selection it describes (not the blocked count, which the DNS sheet
  // reads while it shows)
  const uint64_t dnsStatusBind = toldDnsStatus_.Bind();
  presentationSubs_.push_back(device_->addDnsResolverStatusChangeListener(
      [this, dnsStatusBind](std::optional<urnet::DnsResolverStatus> status) {
        toldDnsStatus_.Tell(dnsStatusBind, std::move(status));
        EmitDrawerEvent(DrawerEvent::DnsStatus);
      }));
  // transport policies (dns-settings pattern): fired by the daemon's device on
  // change, forwarded over the rpc, re-fired with the daemon's truth on every
  // sync, and locally by the device remote for an edit queued while offline
  presentationSubs_.push_back(device_->addTransportSettingsChangeListener(
      [this](std::optional<urnet::TransportSettings>) {
        EmitDrawerEvent(DrawerEvent::TransportSettings);
      }));
  presentationSubs_.push_back(device_->addProviderTransportSettingsChangeListener(
      [this](std::optional<urnet::TransportSettings>) {
        EmitDrawerEvent(DrawerEvent::ProviderTransportSettings);
      }));
  presentationSubs_.push_back(device_->addBlockerEnabledChangeListener(
      [this](bool) { EmitDrawerEvent(DrawerEvent::Blocker); }));
  presentationSubs_.push_back(device_->addRouteLocalChangeListener(
      [this](bool) { EmitDrawerEvent(DrawerEvent::RouteLocal); }));
  // contract details: a single-feed ContractDetailsViewController for this device's
  // own (client) traffic. The VC groups the egress + ingress contracts per peer
  // (direction-resolved), keeps each direction's contracts un-aggregated and
  // newest-first, runs the closing/eject lifecycle, owns the display ordering (the
  // at-top activity sort + the scrolled-away freeze + the "N new" pending count),
  // and rate-limits recomputes (RowsUpdateThrottle, ~1/s). It fires
  // ContractRowsChanged once per settled change; the sheet re-reads ContractRows()
  // + ContractsPendingCount() and animates the per-contract stacks itself. (A
  // provider sheet would open its own VC via openProviderContractDetailsViewController.)
  clientContractDetailsVc_ = device_->openClientContractDetailsViewController();
  presentationSubs_.push_back(clientContractDetailsVc_->addContractRowsListener(
      [this] { EmitDrawerEvent(DrawerEvent::Contracts); }));
  clientContractDetailsVc_->start();
  presentationSubs_.push_back(device_->addConnectLocationChangeListener(
      [this](std::optional<urnet::ConnectLocation>) { EmitDrawerEvent(DrawerEvent::Location); }));
  presentationSubs_.push_back(device_->addPerformanceProfileChangeListener(
      [this](std::optional<urnet::PerformanceProfile>) {
        EmitDrawerEvent(DrawerEvent::Profile);
      }));

  // provider chooser: the bucketed location feed + the connected, provide-enabled
  // peers pinned at its top. start() kicks the initial load (FilterLocations("")).
  locationsVc_ = device_->openLocationsViewController();
  presentationSubs_.push_back(locationsVc_->addFilteredLocationsListener(
      [this](std::optional<urnet::FilteredLocations>, std::string) {
        EmitDrawerEvent(DrawerEvent::Locations);
      }));
  // The query outlives a controller: a box that already holds a search (the
  // chooser's, the Network page's) is what this one asks for, at once.
  {
    std::string wanted;
    {
      std::scoped_lock queryLock(locationsQueryMutex_);
      wanted = wantedLocationQuery_;
    }
    locationsVc_->setQuery(wanted);
  }
  peerVc_ = device_->openPeerViewController();
  // The stats carry the peers' count too (the provide line's clients), and no
  // stats event says it moved: with no traffic the line kept the count from
  // before the peers were read.
  presentationSubs_.push_back(
      peerVc_->addPeersListener([this](std::optional<urnet::NetworkPeerList>) {
        PublishStats();
        EmitDrawerEvent(DrawerEvent::Peers);
      }));
  peerVc_->start();
  // this device's provider status (P008): the earnings page's reason line,
  // demand histogram and ranking numbers. Opened with the peers, but only
  // while providing is not never, and polling only while the Earnings
  // destination is on screen (SetProviderStatusPolling).
  OpenProviderStatusLocked(device_->getProvideControlMode());

  // post quantum identity: the device's own identity key (hash) + the
  // providers with an identity-verified e2e session, via the SDK's shared
  // view controller (the apple PostQuantumIdentityStore binds the same one —
  // it re-emits the device's urnet_device_add_provider_identity_change_listener
  // feed). start() seeds the listener with the current state.
  pqiVc_ = device_->openPostQuantumIdentityViewController();
  presentationSubs_.push_back(pqiVc_->addPostQuantumIdentityListener(
      [this] { EmitDrawerEvent(DrawerEvent::ProviderIdentities); }));
  pqiVc_->start();

  // The provider-locations view controller: the SDK's, so the display order
  // (west to east about the providers' centroid), the selection and the wheel's
  // clamped ends are identical in every app.
  //
  // OPENED BEFORE the connected-provider listener below, and that order is
  // load-bearing: the controller subscribes to the same device listener when it
  // is opened, callbacks fire in subscription order, and ConnectedProviderLocations()
  // reads the controller's ordered window. Registering first would read a window
  // one notify behind.
  //
  // Published under providerLocationsMutex_ (ProviderLocationsController)
  // before its selection listener is added, so a selection the listener tells
  // is read back from this controller. The listener fires on the thread that
  // moved the selection: the main loop's tap or wheel step, the command
  // worker's removal, the sdk's own as the window drops the selected provider.
  {
    auto providerLocations = std::make_shared<urnet::ProviderLocationsViewController>(
        device_->openProviderLocationsViewController());
    std::scoped_lock providerLocationsLock(providerLocationsMutex_);
    providerLocationsVc_ = std::move(providerLocations);
  }
  presentationSubs_.push_back(providerLocationsVc_->addSelectedProviderLocationChangeListener(
      [this] { EmitDrawerEvent(DrawerEvent::ProviderSelection); }));
  providerLocationsVc_->start();

  // connected provider locations: the change listener is signal-only and
  // carries no payload by design; every consumer re-reads
  // ConnectedProviderLocations(). It fires on window turnover, which is frequent,
  // so the sheet dedupes by value before touching widgets.
  presentationSubs_.push_back(device_->addConnectedProviderLocationChangeListener(
      [this] { EmitDrawerEvent(DrawerEvent::ProviderLocations); }));

  // extenders (EXTENDER.md K4/K5): the directory + gossip status, read off the
  // DEVICE so the connect page's panel shows the DAEMON's directory -- the one
  // whose dials the rings describe -- rather than this process's. The SDK
  // coalesces to one callback per second, so no throttle is needed here; the
  // panel dedupes by value anyway.
  const uint64_t extenderStatusBind = toldExtenderStatus_.Bind();
  presentationSubs_.push_back(device_->addExtenderStatusChangeListener(
      [this, extenderStatusBind](std::optional<urnet::ExtenderStatus> status) {
        toldExtenderStatus_.Tell(extenderStatusBind, std::move(status));
        EmitDrawerEvent(DrawerEvent::ExtenderStatus);
      }));
  // ...and this device's OWN extender role (N2, N7): the connect page's
  // extender row, and the earnings page's read-only row and the running state
  // behind its extender statistics (O4). The SDK coalesces it to one callback
  // per epoch (a second) after any change of the setting, the provide state or
  // the role, and fires none on registration, so the pages re-read the status
  // on DeviceLifecycle.
  const uint64_t extenderProvideBind = toldExtenderProvideStatus_.Bind();
  presentationSubs_.push_back(device_->addExtenderProvideStatusChangeListener(
      [this, extenderProvideBind](std::optional<urnet::ExtenderProvideStatus> status) {
        toldExtenderProvideStatus_.Tell(extenderProvideBind, std::move(status));
        EmitDrawerEvent(DrawerEvent::ExtenderProvideStatus);
      }));
  // ...and its sharing against the owner's sharing limits (feature 10): the
  // connect page's Sharing limits line. The SDK tells the month's data growing
  // at most once a second, and a change of the limits, the month or the budget
  // at once, and fires none on registration, so the page re-reads the status
  // on DeviceLifecycle.
  const uint64_t shareStatusBind = toldProvideShareStatus_.Bind();
  presentationSubs_.push_back(device_->addProvideShareStatusChangeListener(
      [this, shareStatusBind](std::optional<urnet::ProvideShareStatus> status) {
        toldProvideShareStatus_.Tell(shareStatusBind, std::move(status));
        EmitDrawerEvent(DrawerEvent::ProvideShareStatus);
      }));
  // ...and its hotspot proxy, which the daemon runs next to the device: the
  // Hotspot proxy sheet's switch, line, addresses and credentials. The SDK
  // tells each change of the status and the daemon's device coming or going,
  // and fires none on registration, so the sheet re-reads the status on
  // DeviceLifecycle.
  presentationSubs_.push_back(device_->addHotspotProxyStatusChangeListener(
      [this] { EmitDrawerEvent(DrawerEvent::HotspotProxyStatus); }));
  // ...and the sheet's devices, while it shows
  OpenHotspotProxyDevicesLocked();
  // ...and the shared view controller behind the account section's settings,
  // share and import. It is opened with the rest of the presentation and
  // closed with it, so every accessor is nullopt with the window hidden or the
  // tunnel down and the section renders its no-device state.
  auto extender = std::make_shared<urnet::ExtenderViewController>(
      device_->openExtenderViewController());
  extender->start();
  // published under its leaf lock too: the share's build and decode reach it
  // on the main loop without mutex_ (ExtenderController)
  std::scoped_lock extenderLock(extenderMutex_);
  extenderVc_ = std::move(extender);
}

void SdkHost::ClosePresentationLocked() {
  presentationSubs_.clear();
  // what their listeners told goes with them
  toldDnsStatus_.Drop();
  toldExtenderStatus_.Drop();
  toldExtenderProvideStatus_.Drop();
  toldProvideShareStatus_.Drop();
  // the DNS sheet's lookups go with the presentation; a sheet still showing
  // opens them again with the next one
  CloseDnsLookupsLocked();
  // and so does the Advanced panel's controller, the device's (the saved
  // settings' stays with no device)
  if (!advancedPanelStored_) CloseAdvancedPanelLocked();
  // and the Optimize row's
  CloseOptimizeLocked();
  // and the split tunnel's, the device's (the stored rules' stay with no device)
  if (splitSource_ == SplitTunnelSource::Device) CloseSplitTunnelLocked();
  // and so do the Hotspot proxy sheet's devices
  CloseHotspotProxyDevicesLocked();
  if (!device_) {
    connectVc_.reset();
    contractVc_.reset();
    clientContractDetailsVc_.reset();
    blockActionVc_.reset();
    locationsVc_.reset();
    peerVc_.reset();
    providerStatusSub_.reset();
    providerStatusVc_.reset();
    pqiVc_.reset();
    {
      std::scoped_lock providerLocationsLock(providerLocationsMutex_);
      providerLocationsVc_.reset();
    }
    {
      std::scoped_lock extenderLock(extenderMutex_);
      extenderVc_.reset();
    }
    return;
  }
  // The extender controller closes ITSELF (the SDK exposes no
  // device.closeExtenderViewController, unlike the older controllers), so stop
  // it first and then hand the handle back. A main-loop build or decode still
  // holding a reference finishes on the closed controller.
  std::shared_ptr<urnet::ExtenderViewController> extender;
  {
    std::scoped_lock extenderLock(extenderMutex_);
    extender = std::move(extenderVc_);
  }
  if (extender) {
    extender->stop();
    extender->close();
  }
  if (providerLocationsVc_) {
    device_->closeProviderLocationsViewController(*providerLocationsVc_);
  }
  {
    // a main-loop call or the command worker's removal that still holds a
    // reference keeps its handle until it returns (ProviderLocationsController)
    std::scoped_lock providerLocationsLock(providerLocationsMutex_);
    providerLocationsVc_.reset();
  }
  if (pqiVc_) device_->closePostQuantumIdentityViewController(*pqiVc_);
  pqiVc_.reset();
  CloseProviderStatusLocked();
  if (peerVc_) device_->closePeerViewController(*peerVc_);
  peerVc_.reset();
  if (locationsVc_) device_->closeLocationsViewController(*locationsVc_);
  locationsVc_.reset();
  if (clientContractDetailsVc_) {
    device_->closeContractDetailsViewController(*clientContractDetailsVc_);
  }
  clientContractDetailsVc_.reset();
  if (blockActionVc_) device_->closeBlockActionViewController(*blockActionVc_);
  blockActionVc_.reset();
  if (contractVc_) device_->closeContractViewController(*contractVc_);
  contractVc_.reset();
  if (connectVc_) device_->closeConnectViewController(*connectVc_);
  connectVc_.reset();
}

void SdkHost::SetPresentationActive(bool active) {
  // Behind the commands, on the worker (apple 852baf62): closing the
  // controllers and their subs, and opening them with their listeners, take
  // the device's state lock, which a command keeps through its rpc. A show
  // then hands on the reading its own controller gives (re-read, never
  // replayed: the window's last reading is from before the controller opened).
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, active] {
        std::scoped_lock lock(mutex_);
        if (presentationActive_ == active) return;
        presentationActive_ = active;
        if (!active) {
          ClosePresentationLocked();
          return;
        }
        if (!device_) return;
        SubscribeStats();
        SubscribeDrawer();
        EmitDrawerEvent(DrawerEvent::DeviceLifecycle);
      },
      [this, active] {
        // a show from before a sign-out reads the account that left
        if (active && onReading_ && lastCommandReadingEpoch_ == signInEpoch_.load()) {
          onReading_(lastCommandReading_);
        }
      });
}

// ---- the DNS sheet's recent lookups -------------------------------------------
// The daemon's device keeps its dns lookups and their results in its block
// action window's two bounds (sdk dns_lookup.go) and sends them over the
// device rpc only while a controller listens, so the controller is open only
// while the sheet shows: beside the block action controller, with the
// presentation, and through SetDnsLookupsShown as the sheet comes and goes.
// Its listener only emits an event tag, like the block actions': the page
// marshals onto the GTK loop and re-reads DnsLookups.

void SdkHost::SetDnsLookupsShown(bool shown) {
  // the main loop's copy of the last reads goes with the sheet
  if (!shown) {
    KeepOnMain<std::optional<urnet::DnsLookupList>>("DnsLookups", std::nullopt);
    KeepOnMain<int64_t>("DnsLookupsPendingCount", 0);
  }
  // each show starts at the top, as the controller it opens does
  dnsLookupsAtTop_.store(true);
  // The open's first read and the close's sub take the device's state lock,
  // which a command keeps through its rpc: behind the commands, as the
  // presentation's controllers.
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, shown] {
        std::scoped_lock lock(mutex_);
        dnsLookupsShown_ = shown;
        if (shown) {
          OpenDnsLookupsLocked();
        } else {
          CloseDnsLookupsLocked();
        }
      },
      [this, shown] {
        // The controller's seed fired before its listener was added, so the
        // sheet reads it, or no controller with no device. Told from here, the
        // event lands once this command has settled and the read is fresh.
        if (shown) EmitDrawerEvent(DrawerEvent::DnsLookups);
      });
}

void SdkHost::OpenDnsLookupsLocked() {
  if (!dnsLookupsShown_ || !device_ || !blockActionVc_ || dnsLookupVc_) return;
  dnsLookupVc_ = device_->openDnsLookupViewController();
  // it starts at the top, and the sheet may already be scrolled away
  ReportDnsLookupsAtTopLocked();
  dnsLookupsSub_.emplace(dnsLookupVc_->addDnsLookupsListener(
      [this] { EmitDrawerEvent(DrawerEvent::DnsLookups); }));
}

void SdkHost::CloseDnsLookupsLocked() {
  // the listener goes first, so nothing fires for a controller being closed
  dnsLookupsSub_.reset();
  if (dnsLookupVc_ && device_) device_->closeDnsLookupViewController(*dnsLookupVc_);
  dnsLookupVc_.reset();
}

void SdkHost::SetDnsLookupsAtTop(bool atTop) {
  dnsLookupsAtTop_.store(atTop);
  // the count starts again at 0, also for a read before the report applies
  KeepOnMain<int64_t>("DnsLookupsPendingCount", 0);
  // Called as the sheet scrolls, and a device command holds mutex_ through
  // its whole rpc: the report is queued behind the commands, and one queued
  // already, not reported yet, tells the controller where the list is now
  // (ReportDnsLookupsAtTopLocked reads it as it runs).
  if (dnsLookupsAtTopOwed_.exchange(true)) return;
  RunCommand(ConnectCommandQueue::Kind::Device, [this] {
    std::scoped_lock lock(mutex_);
    ReportDnsLookupsAtTopLocked();
  });
}

void SdkHost::ReportDnsLookupsAtTopLocked() {
  dnsLookupsAtTopOwed_.store(false);
  // with no controller, the next one takes it as it opens
  if (dnsLookupVc_) dnsLookupVc_->setAtTop(dnsLookupsAtTop_.load());
}

// ---- this device's provider status (support part P008) ----------------------
// The controller polls the API through the GUI's own space (DeviceRemote's
// GetApi) and finds this device by the remote's client id, the daemon's
// provider client. Its listener only emits an event tag, like the peers': the
// earnings page marshals onto the GTK loop and re-reads ProviderStatusNow.
// While disconnected there is no DeviceRemote, and the daemon runs the same
// controller on its provider-only device (provider_stats, below).

void SdkHost::OpenProviderStatusLocked(const std::string& provideControlMode) {
  if (!device_ || providerStatusVc_ || provideControlMode == "never") return;
  try {
    providerStatusVc_ = device_->openProviderStatusViewController();
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] open provider status view controller failed: %s\n", e.what());
    providerStatusVc_.reset();
    return;
  }
  providerStatusSub_.emplace(providerStatusVc_->addProviderStatusListener(
      [this] { EmitDrawerEvent(DrawerEvent::ProviderStatus); }));
  if (providerStatusPolling_) providerStatusVc_->start();
}

void SdkHost::CloseProviderStatusLocked() {
  // the listener goes first, so nothing fires for a controller being closed;
  // the typed close is the only one that releases the controller (the
  // generic close cannot take a C++ handle)
  providerStatusSub_.reset();
  if (providerStatusVc_ && device_) {
    device_->closeProviderStatusViewController(*providerStatusVc_);
  }
  providerStatusVc_.reset();
}

SdkHost::ProviderStatusSnapshot SdkHost::ProviderStatusNow() {
  return ReadOnMain<SdkHost::ProviderStatusSnapshot>("ProviderStatusNow", [&]() -> SdkHost::ProviderStatusSnapshot {
    ProviderStatusSnapshot snapshot;
    if (!providerStatusVc_) {
      // No session: the controller the daemon runs on its provider-only device.
      if (!device_ && daemonProviderStats_) return daemonProviderStats_->status;
      return snapshot;
    }
    snapshot.open = true;
    try {
      snapshot.loaded = providerStatusVc_->getIsLoaded();
      snapshot.lastFetchError = providerStatusVc_->getLastFetchError();
      snapshot.status = providerStatusVc_->getProviderStatus();
      // the network's unpaid data provided in the newest settled SN25 epoch
      // (feature 14), read with the status it came with
      snapshot.providedEpoch = providerStatusVc_->getProvidedEpoch();
      snapshot.unpaidByteCount = providerStatusVc_->getUnpaidByteCount();
    } catch (const std::exception& e) {
      // a malformed document must never take the page down: it reads as a
      // failed poll
      std::fprintf(stderr, "[sdk] read provider status failed: %s\n", e.what());
      snapshot.loaded = false;
      snapshot.lastFetchError = e.what();
      snapshot.status.reset();
      snapshot.providedEpoch = 0;
      snapshot.unpaidByteCount = 0;
    }
    return snapshot;
  });
}

// ---- the provider-only device's statistics (provider_stats) -----------------
// While no DeviceRemote is bound the provider is the daemon's provider-only
// device, and its view controllers run in the daemon. This reads them about
// once a second while the Earnings destination is on screen, so the page's
// plots, its "no traffic yet" line and the provider status describe the device
// that is providing rather than saying nothing (support inbox 1521, P008).

namespace {

constexpr guint kProviderStatsPollMillis = 1000;

// One SDK payload of a provider_stats reply, in the SDK's own JSON. A part
// that does not parse is left empty: it costs its own chart, never the page.
// Logged at debug level only, because the poll would repeat it every second.
template <typename T>
std::optional<T> ProviderStatsPart(const std::string& json, const char* what) {
  if (json.empty()) return std::nullopt;
  try {
    return nlohmann::json::parse(json).get<T>();
  } catch (const std::exception& e) {
    g_debug("provide: the daemon's provider %s does not read: %s", what, e.what());
    return std::nullopt;
  }
}

}  // namespace

void SdkHost::PollDaemonProviderStatsLocked() {
  const bool unsupported = providerStatsUnsupportedGeneration_ != 0 &&
                           providerStatsUnsupportedGeneration_ == control_.SessionGeneration();
  if (provide::DaemonProviderStatsStep(device_.has_value(), daemonProviderRunning_.load(),
                                       unsupported) == provide::ProviderStatsStep::Drop) {
    DropDaemonProviderStatsLocked();
    return;
  }
  ctl::ProviderStatsRequest request;
  // asked only while the Earnings destination shows the provider status, never
  // for the connect page's switch alone
  request.poll_status = providerStatusPolling_;
  std::string error;
  std::optional<ctl::ProviderStatsReply> reply;
  try {
    reply = control_.ProviderStats(request, &error);
  } catch (const std::exception& e) {
    error = e.what();
  }
  if (!reply) {
    if (error == ctl::kErrorUnknownVerb) {
      // A daemon from before the verb: the page shows what it showed then, no
      // provider statistics while disconnected.
      g_message("provide: the system service predates provider_stats; no provider statistics "
                "while disconnected");
      providerStatsUnsupportedGeneration_ = control_.SessionGeneration();
      DropDaemonProviderStatsLocked();
    }
    // Unreachable or refused: the last snapshot stands until the status says
    // the device is gone.
    return;
  }
  if (!reply->running) {
    DropDaemonProviderStatsLocked();
    return;
  }
  DaemonProviderStats stats;
  stats.hasProviderStats = reply->has_provider_stats;
  stats.providerPoints = ProviderStatsPart<urnet::ThroughputPointList>(
      reply->provider_throughput_points_json, "series");
  stats.providerDistribution = ProviderStatsPart<urnet::TransportDistribution>(
      reply->provider_transport_distribution_json, "transport distribution");
  stats.status.open = reply->status_open;
  stats.status.loaded = reply->status_loaded;
  stats.status.lastFetchError = reply->status_last_fetch_error;
  stats.status.status =
      ProviderStatsPart<urnet::ProviderStatus>(reply->provider_status_json, "status");
  stats.statusJson = reply->provider_status_json;
  // the network's unpaid data provided and its epoch beside it; a daemon that
  // predates them sends neither, which reads as no settled epoch
  stats.status.providedEpoch = reply->status_provided_epoch;
  stats.status.unpaidByteCount = reply->status_unpaid_byte_count;
  // the extender role and its series; a daemon that predates them sends
  // neither, and the extender row and plot stay hidden
  stats.extenderProvideStatus = ProviderStatsPart<urnet::ExtenderProvideStatus>(
      reply->extender_provide_status_json, "extender status");
  stats.extenderPoints = ProviderStatsPart<urnet::ThroughputPointList>(
      reply->extender_throughput_points_json, "extender series");
  stats.extenderProvideStatusJson = reply->extender_provide_status_json;
  // the setting beside the role and the daemon's word that it takes the
  // switch's write; a daemon that predates them sends neither
  stats.provideExtender = reply->provide_extender;
  stats.provideExtenderWritable = reply->provide_extender_writable;
  // and the lag.dev measurements setting beside them, with the daemon's word
  // that it takes the speed tests switch's write
  stats.measurementsEnabled = reply->measurements_enabled;
  stats.measurementsEnabledWritable = reply->measurements_enabled_writable;
  // and the router port mapping setting, with the daemon's word that it takes
  // that switch's write; a daemon that predates them sends neither, which
  // reads as off and no writer
  stats.provideExtenderPortMapping = reply->provide_extender_port_mapping;
  stats.provideExtenderPortMappingWritable = reply->provide_extender_port_mapping_writable;
  const bool statusChanged = !daemonProviderStats_ ||
                             daemonProviderStats_->status.open != stats.status.open ||
                             daemonProviderStats_->status.loaded != stats.status.loaded ||
                             daemonProviderStats_->status.lastFetchError !=
                                 stats.status.lastFetchError ||
                             daemonProviderStats_->statusJson != stats.statusJson ||
                             daemonProviderStats_->status.providedEpoch !=
                                 stats.status.providedEpoch ||
                             daemonProviderStats_->status.unpaidByteCount !=
                                 stats.status.unpaidByteCount;
  const bool extenderChanged =
      !daemonProviderStats_ ||
      daemonProviderStats_->extenderProvideStatusJson != stats.extenderProvideStatusJson ||
      daemonProviderStats_->provideExtender != stats.provideExtender ||
      daemonProviderStats_->provideExtenderWritable != stats.provideExtenderWritable ||
      daemonProviderStats_->measurementsEnabled != stats.measurementsEnabled ||
      daemonProviderStats_->measurementsEnabledWritable != stats.measurementsEnabledWritable ||
      daemonProviderStats_->provideExtenderPortMapping != stats.provideExtenderPortMapping ||
      daemonProviderStats_->provideExtenderPortMappingWritable !=
          stats.provideExtenderPortMappingWritable;
  daemonProviderStats_ = std::move(stats);
  // the events the DeviceRemote and its controllers raise for the same facts
  EmitDrawerEvent(DrawerEvent::Throughput);
  if (statusChanged) EmitDrawerEvent(DrawerEvent::ProviderStatus);
  if (extenderChanged) EmitDrawerEvent(DrawerEvent::ExtenderProvideStatus);
}

void SdkHost::DropDaemonProviderStatsLocked() {
  if (!daemonProviderStats_) return;
  daemonProviderStats_.reset();
  EmitDrawerEvent(DrawerEvent::Throughput);
  EmitDrawerEvent(DrawerEvent::ProviderStatus);
  EmitDrawerEvent(DrawerEvent::ExtenderProvideStatus);
}

void SdkHost::ScheduleProviderStatsPollLocked(bool readNow) {
  // The provider-only device's statistics: read at once, then about once a
  // second, while a destination wants them. Stopping keeps the last snapshot,
  // as the provider status controller keeps its own.
  if (providerStatusPolling_ || providerExtenderPolling_) {
    if (providerStatsPollId_ == 0) {
      providerStatsPollId_ = g_timeout_add(
          kProviderStatsPollMillis,
          [](gpointer data) -> gboolean {
            auto* self = static_cast<SdkHost*>(data);
            // The tick runs on the main loop, and the poll takes mutex_, which
            // a command holds through its rpc, and asks the daemon: it runs on
            // the poller, one at a time; a tick while one runs skips.
            if (self->providerStatsPollBusy_.exchange(true)) return G_SOURCE_CONTINUE;
            const bool posted = self->providerStatsPoller_.Post([self] {
              {
                std::scoped_lock pollLock(self->mutex_);
                self->PollDaemonProviderStatsLocked();
              }
              self->providerStatsPollBusy_.store(false);
            });
            if (!posted) self->providerStatsPollBusy_.store(false);
            return G_SOURCE_CONTINUE;
          },
          this);
    }
    if (readNow) PollDaemonProviderStatsLocked();
  } else if (providerStatsPollId_ != 0) {
    g_source_remove(providerStatsPollId_);
    providerStatsPollId_ = 0;
  }
}

void SdkHost::SetProviderExtenderPolling(bool polling) {
  // the flags and the controller are mutex_'s, and a start reads the daemon:
  // on the command queue, never on the main loop
  RunCommand(ConnectCommandQueue::Kind::Device, [this, polling] {
    std::scoped_lock lock(mutex_);
    if (providerExtenderPolling_ == polling) return;
    providerExtenderPolling_ = polling;
    ScheduleProviderStatsPollLocked(/*readNow=*/polling);
  });
}

void SdkHost::SetProviderStatusPolling(bool polling) {
  RunCommand(ConnectCommandQueue::Kind::Device, [this, polling] {
    std::scoped_lock lock(mutex_);
    if (providerStatusPolling_ == polling) return;
    providerStatusPolling_ = polling;
    ScheduleProviderStatsPollLocked(/*readNow=*/polling);
    if (!providerStatusVc_) return;
    if (polling) {
      providerStatusVc_->start();
    } else {
      providerStatusVc_->stop();
    }
  });
}

// ---- connect drawer accessors ----------------------------------------------

std::optional<urnet::ConnectLocation> SdkHost::SelectedLocation() {
  return ReadOnMain<std::optional<urnet::ConnectLocation>>("SelectedLocation", [&]() -> std::optional<urnet::ConnectLocation> {
    // the controller keeps its selection when the connect location goes nil
    if (connectVc_) return connectVc_->getSelectedLocation();
    if (device_) {
      if (auto location = device_->getConnectLocation()) return location;
    }
    if (localState_) {
      if (auto location = localState_->getConnectLocation()) return location;
      return localState_->getDefaultLocation();
    }
    return std::nullopt;
  });
}

std::optional<urnet::ConnectLocation> SdkHost::ConnectedLocation() {
  return ReadOnMain<std::optional<urnet::ConnectLocation>>("ConnectedLocation", [&]() -> std::optional<urnet::ConnectLocation> {
    if (device_) return device_->getConnectLocation();
    if (localState_) return localState_->getConnectLocation();
    return std::nullopt;
  });
}

std::optional<urnet::PerformanceProfile> SdkHost::GetPerformanceProfile() {
  return ReadOnMain<std::optional<urnet::PerformanceProfile>>("GetPerformanceProfile", [&]() -> std::optional<urnet::PerformanceProfile> {
    if (device_) return device_->getPerformanceProfile();
    if (localState_) return localState_->getPerformanceProfile();
    return std::nullopt;
  });
}

void SdkHost::SetPerformanceProfile(const std::optional<urnet::PerformanceProfile>& profile) {
  // An edit: on the command queue, after the commands made before it, and
  // what it writes answers the main loop's reads until it applies (the
  // setters' rule, "the editors' writes" in SdkHost.hpp).
  KeepOnMain<std::optional<urnet::PerformanceProfile>>("GetPerformanceProfile", profile);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, profile] {
    std::scoped_lock lock(mutex_);
    // persist to local state (DeviceLocal does not persist the profile
    // itself), then apply live
    if (localState_) localState_->setPerformanceProfile(profile);
    if (device_) device_->setPerformanceProfile(profile);
  });
}

bool SdkHost::PerformanceProfileRead() {
  return mainReads_.Has("GetPerformanceProfile", signInEpoch_.load());
}

bool SdkHost::GetBlockerEnabled() {
  return ReadOnMain<bool>("GetBlockerEnabled", [&]() -> bool {
    if (device_) return device_->getBlockerEnabled();
    return localState_ && localState_->getBlockerEnabled();
  });
}

void SdkHost::SetBlockerEnabled(bool enabled) {
  KeepOnMain<bool>("GetBlockerEnabled", enabled);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, enabled] {
    std::scoped_lock lock(mutex_);
    if (device_) {
      device_->setBlockerEnabled(enabled);  // the device persists to local state
      return;
    }
    // no device (tunnel down): persist the preference; restored at the next
    // device creation by the SDK
    if (localState_) localState_->setBlockerEnabled(enabled);
  });
}

bool SdkHost::GetAlwaysUseExtenders() {
  return ReadOnMain<bool>("GetAlwaysUseExtenders", [&]() -> bool {
    try {
      if (device_) return device_->getAlwaysUseExtenders();
      // no device: the account's saved setting, which the next device starts with
      return localState_ && localState_->getAlwaysUseExtenders();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] getAlwaysUseExtenders failed: %s\n", e.what());
      return false;
    }
  });
}

void SdkHost::SetAlwaysUseExtenders(bool on) {
  KeepOnMain<bool>("GetAlwaysUseExtenders", on);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, on] {
    // under mutex_, which binding a device holds: the write lands before the
    // next DeviceRemote reads the saved setting, or after, on its device
    std::scoped_lock lock(mutex_);
    try {
      if (device_) {
        // the device applies it; the DeviceRemote keeps it in this app's
        // local state and replays it to the next session's device
        device_->setAlwaysUseExtenders(on);
        return;
      }
      // no device: saved with the account, and the next session's
      // DeviceRemote queues it for its device
      if (localState_) localState_->setAlwaysUseExtenders(on);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] setAlwaysUseExtenders failed: %s\n", e.what());
    }
  });
}

bool SdkHost::GetRouteLocal() {
  return ReadOnMain<bool>("GetRouteLocal", [&]() -> bool {
    if (device_) return device_->getRouteLocal();
    return !localState_ || localState_->getRouteLocal();  // default true (kill switch off)
  });
}

// ---- kill switch -----------------------------------------------------------
// Three legs (see KillSwitchStatus in the header). Legs 1 and 2 are the SOFT
// ones the toggles used to drive alone; leg 3 is the nftables ruleset in
// urnetworkd, which is what actually blocks anything.

void SdkHost::ApplyRouteLocalLocked(bool routeLocal) {
  // LocalState FIRST — it is the persistent truth (unlike the blocker, the
  // daemon's DeviceLocal neither persists nor restores routeLocal), it is what
  // StartTunnel replays at the next device creation, and it is what survives a
  // crash between the two writes. macOS DeviceManager.setRouteLocalInternal
  // orders it the same way.
  if (localState_) localState_->setRouteLocal(routeLocal);
  if (device_) {
    // A throwing device rpc must not cost the persisted preference, which is
    // already written, nor the enforcement leg, which has not run yet.
    ReadGuarded<bool>(
        "device setRouteLocal",
        [&] {
          device_->setRouteLocal(routeLocal);
          return true;
        },
        false);
  }
}

bool SdkHost::KillSwitchRequestedLocked() {
  // Parity rule (docs/parity/settings.md §113): prefer the device, then
  // LocalState, and with neither claim the PERMISSIVE default — never the
  // strict one. A host that cannot read its own preference must not tell the
  // user their traffic is being blocked.
  if (device_) {
    return !ReadGuarded<bool>(
        "device getRouteLocal", [&] { return device_->getRouteLocal(); },
        localState_ ? localState_->getRouteLocal() : true);
  }
  if (localState_) return !localState_->getRouteLocal();
  return false;
}

bool SdkHost::CurrentKillSwitch() {
  return ReadOnMain<bool>("CurrentKillSwitch", [&]() -> bool {
    return KillSwitchRequestedLocked();
  });
}

KillSwitchStatus SdkHost::CurrentKillSwitchStatus() {
  return ReadOnMain<KillSwitchStatus>("CurrentKillSwitchStatus", [&]() -> KillSwitchStatus {
    // The preference is always live; the installed half is whatever the last
    // round trip reported (installed_known=false until one has happened, which
    // is UNKNOWN and deliberately not "off").
    killSwitchStatus_.requested = KillSwitchRequestedLocked();
    return killSwitchStatus_;
  });
}

void SdkHost::SetKillSwitch(bool on, KillSwitchDone done) {
  // Pending from here, so a read-back already in flight never says otherwise.
  killSwitchWritesPending_.fetch_add(1);
  // Legs 1 and 2 write the local state (under the sdk's auth lock) and the
  // device over its rpc, under mutex_, which a command holds through its rpc:
  // on the command queue, never on the main loop. Until they apply, the main
  // loop's reads say what was asked, so an immediate read-back reflects them.
  // The previous reading described the previous request. Do NOT carry it
  // forward: "the switch is on and the floor from the last answer was armed"
  // is a claim about a state that no longer exists.
  const auto resetFor = [on](KillSwitchStatus& status) {
    status.requested = on;
    status.pending = true;
    status.installed_known = false;
    status.in_force = false;
    status.connecting = false;
    status.installed = ctl::KillSwitchState::Off;
    status.detail.clear();
  };
  KillSwitchStatus asked =
      mainReads_.Get<KillSwitchStatus>("CurrentKillSwitchStatus", signInEpoch_.load());
  resetFor(asked);
  KeepOnMain<KillSwitchStatus>("CurrentKillSwitchStatus", asked);
  KeepOnMain<bool>("CurrentKillSwitch", on);
  KeepOnMain<bool>("GetRouteLocal", !on);
  // The two other surfaces echo through the feed they already ride; the
  // caller's own `done` carries the authoritative read-back.
  EmitDrawerEvent(DrawerEvent::RouteLocal);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, on, resetFor, done] {
    {
      std::scoped_lock lock(mutex_);
      ApplyRouteLocalLocked(!on);  // legs 1 + 2
      resetFor(killSwitchStatus_);
    }
    EmitDrawerEvent(DrawerEvent::RouteLocal);
    // Leg 3 once legs 1 and 2 applied, in the order the presses were made:
    // the daemon's floor never runs ahead of the soft legs it reads back.
    KillSwitchRequest request;
    request.apply = true;
    request.wanted = on;
    request.done = done;
    EnqueueKillSwitch(std::move(request));
  });
}

void SdkHost::RefreshKillSwitchStatus(KillSwitchDone done) {
  KillSwitchRequest request;  // apply=false: read-back only
  request.done = std::move(done);
  EnqueueKillSwitch(std::move(request));
}

void SdkHost::EnqueueKillSwitch(KillSwitchRequest request) {
  std::unique_lock<std::mutex> lock(killSwitchMutex_);
  if (killSwitchQuit_) return;  // shutting down: nothing may block quit
  if (!killSwitchWorker_.joinable()) {
    killSwitchWorker_ = std::thread([this] { KillSwitchWorkerMain(); });
  }
  killSwitchQueue_.push_back(std::move(request));
  lock.unlock();
  killSwitchCv_.notify_one();
}

void SdkHost::KillSwitchWorkerMain() {
  for (;;) {
    KillSwitchRequest request;
    {
      std::unique_lock<std::mutex> lock(killSwitchMutex_);
      killSwitchCv_.wait(lock, [this] { return killSwitchQuit_ || !killSwitchQueue_.empty(); });
      // Quit wins even with work outstanding: the process is going away, and a
      // completion that lands after the main loop is gone helps nobody.
      if (killSwitchQuit_) return;
      request = std::move(killSwitchQueue_.front());
      killSwitchQueue_.pop_front();
    }
    // An escaping exception on a worker thread is std::terminate.
    try {
      RunKillSwitchRequest(std::move(request));
    } catch (const std::exception& e) {
      g_warning("sdkhost: kill switch request threw: %s", e.what());
    } catch (...) {
      g_warning("sdkhost: kill switch request threw");
    }
  }
}

void SdkHost::StopKillSwitchWorker() {
  {
    std::scoped_lock lock(killSwitchMutex_);
    killSwitchQuit_ = true;
    killSwitchQueue_.clear();
  }
  killSwitchCv_.notify_all();
  if (killSwitchWorker_.joinable()) killSwitchWorker_.join();
}

// THE ENFORCEMENT LEG, on the worker. Two round trips on purpose: the write,
// then an INDEPENDENT status read. The write's own reply carries a status too,
// but re-reading is what makes "what is really in force" a fact about the
// daemon rather than an echo of what we just asked for — and it is the only
// way to catch a write that succeeded and was then undone (the reaper lifting
// the floor, or a `nft flush ruleset` from elsewhere on the machine).
void SdkHost::RunKillSwitchRequest(KillSwitchRequest request) {
  std::string writeError;
  bool wrote = true;
  if (request.apply) {
    ctl::StatusReply echoed;
    wrote = control_.SetKillSwitch(request.wanted, &echoed, &writeError);
  }
  std::string readError;
  const std::optional<ctl::StatusReply> fresh = control_.Status(&readError);
  const DaemonSessionState session = control_.LastSessionState();

  KillSwitchStatus out;
  out.session = session;
  // WHY the channel is down, not just that it is. Without this the copy for
  // every Unreachable state collapses into "the service is not running", which
  // on a fresh install (empty `urnetwork` group -> connect(2) EACCES) is both
  // false and unactionable.
  out.unreachable_reason = control_.LastUnreachableReason();
  // Still pending while ANY write is outstanding — including one issued after
  // this read-back was queued, whose answer has not landed yet.
  if (request.apply) killSwitchWritesPending_.fetch_sub(1);
  out.pending = killSwitchWritesPending_.load() > 0;
  if (fresh) {
    out.installed_known = true;
    out.installed = fresh->kill_switch;
    out.tunnel_state = fresh->tunnel_state;
    out.detail = fresh->kill_switch_detail;
    out.in_force = out.installed == ctl::KillSwitchState::Armed ||
                   out.installed == ctl::KillSwitchState::Connected;
    out.connecting = fresh->connecting;
  } else {
    // UNKNOWN, not off. The switch may well be armed from a previous session —
    // the nftables table is not process-bound and survives a dead daemon — so
    // reporting "off" here would be a fabrication in the dangerous direction.
    out.installed_known = false;
    out.detail = readError;
  }
  if (!wrote && !writeError.empty()) {
    // The write's own error wins the explanation: it is why the state is what
    // it is, and the status read may have succeeded and say nothing at all.
    out.detail = writeError;
  }
  {
    std::scoped_lock lock(mutex_);
    out.requested = KillSwitchRequestedLocked();
    killSwitchStatus_ = out;
  }
  if (request.apply && !wrote) {
    g_warning("sdkhost: the kill switch enforcement leg failed: %s",
              writeError.empty() ? "(no detail)" : writeError.c_str());
  }
  // Same contract as every other SDK listener: emit the tag on this thread and
  // let the window marshal. The two surfaces that ride the drawer feed re-read
  // CurrentKillSwitchStatus() from it.
  EmitDrawerEvent(DrawerEvent::RouteLocal);
  if (request.done) {
    PostToMain([done = std::move(request.done), out]() mutable { done(out); });
  }
}

std::optional<urnet::DnsResolverSettings> SdkHost::GetDnsResolverSettings() {
  return ReadOnMain<std::optional<urnet::DnsResolverSettings>>("GetDnsResolverSettings", [&]() -> std::optional<urnet::DnsResolverSettings> {
    return GetDnsResolverSettingsLocked();
  });
}

std::optional<urnet::DnsResolverSettings> SdkHost::GetDnsResolverSettingsLocked() {
  if (device_) return device_->getDnsResolverSettings();
  if (localState_) return localState_->getDnsResolverSettings();
  return std::nullopt;
}

void SdkHost::SetDnsResolverSettings(const urnet::DnsResolverSettings& settings) {
  KeepOnMain<std::optional<urnet::DnsResolverSettings>>("GetDnsResolverSettings", settings);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, settings] {
    std::scoped_lock lock(mutex_);
    SetDnsResolverSettingsLocked(settings);
  });
}

std::optional<urnet::DnsResolverStatus> SdkHost::GetDnsResolverStatus() {
  return ReadOnMain<std::optional<urnet::DnsResolverStatus>>("GetDnsResolverStatus", [&]() -> std::optional<urnet::DnsResolverStatus> {
    return device_ ? device_->getDnsResolverStatus() : std::nullopt;
  });
}

int64_t SdkHost::GetDnsBlockedCount() {
  return ReadOnMain<int64_t>("GetDnsBlockedCount", [&]() -> int64_t {
    return device_ ? device_->getDnsBlockedCount() : 0;
  });
}

std::optional<urnet::DnsResolverSettings> SdkHost::SetDnsResolverSettingsLocked(
    const urnet::DnsResolverSettings& settings) {
  // The device takes the write over the rpc (the daemon's DeviceLocal persists
  // it in its own local state), and the GUI's LocalState mirrors what it took:
  // with the tunnel down the mirror is the only copy, and a bound device's
  // sync takes it (ReconcileDnsMirrorLocked). The mark is cleared while the
  // two are written and set again after (DnsMirror.hpp), so a crash or a
  // failed write between them leaves the mirror unmarked.
  const bool wasMarked = DnsMirrorMarkedLocked();
  SetDnsMirrorMarkedLocked(false);
  std::optional<urnet::DnsResolverSettings> taken = settings;
  if (device_) {
    device_->setDnsResolverSettings(settings);  // applies to the live mux + persists
    // the device refuses a selection it cannot apply without a word: what it
    // reads now is what it took
    if (auto read = device_->getDnsResolverSettings(); read) taken = std::move(read);
  }
  if (!localState_) return taken;
  try {
    localState_->setDnsResolverSettings(taken);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] persist dns resolver settings failed: %s\n", e.what());
    // A home that refused this write (full, read-only) may have refused the
    // mark's clear as well, leaving it over a stale mirror the next sync would
    // apply: no mirror at all adopts the daemon's settings instead
    // (DnsMirror.hpp), and a delete works on a full disk.
    try {
      localState_->setDnsResolverSettings(std::nullopt);
    } catch (const std::exception& removeError) {
      std::fprintf(stderr, "[sdk] remove dns resolver settings failed: %s\n", removeError.what());
    }
    return taken;
  }
  if (dns_mirror::MarkedAfterWrite(device_.has_value(), wasMarked)) {
    SetDnsMirrorMarkedLocked(true);
  }
  return taken;
}

void SdkHost::SetDnsResolverSettingsIf(
    std::function<bool(const std::optional<urnet::DnsResolverSettings>&)> stillShown,
    const urnet::DnsResolverSettings& settings, DnsSettingsWriteDone done) {
  // Decided where it is written, on the command queue: until then the editor
  // shows its own draft, and the other surfaces what they read before.
  auto written = std::make_shared<bool>(false);
  auto current = std::make_shared<std::optional<urnet::DnsResolverSettings>>();
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, stillShown, settings, written, current] {
        std::scoped_lock lock(mutex_);
        std::optional<urnet::DnsResolverSettings> now = GetDnsResolverSettingsLocked();
        if (!stillShown(now)) {
          *current = std::move(now);
          return;
        }
        // what the device took, read back under the same hold, which may not
        // be what was asked for
        *current = SetDnsResolverSettingsLocked(settings);
        *written = true;
      },
      [this, written, current, done] {
        // the settings as they read now, written or not, until the queue settles
        KeepOnMain<std::optional<urnet::DnsResolverSettings>>("GetDnsResolverSettings", *current);
        if (done) done(*written, *current);
      });
}

// The mirror meets the daemon's settings at a sync of the pinned pair
// (DnsMirror.hpp): an unmarked mirror, which may be a copy from before the
// daemon split, takes the daemon's settings and is marked; a marked one holds
// every write this app made, the last perhaps with the tunnel down, and the
// device takes it when the two differ. Requires mutex_.
void SdkHost::ReconcileDnsMirrorLocked() {
  if (!device_ || !localState_) return;
  const std::optional<urnet::DnsResolverSettings> daemon = device_->getDnsResolverSettings();
  if (!daemon) return;
  const bool marked = DnsMirrorMarkedLocked();
  const std::optional<urnet::DnsResolverSettings> mirror =
      marked ? localState_->getDnsResolverSettings() : std::nullopt;
  const bool same = mirror && DnsSettingsEqual(*mirror, *daemon);
  switch (dns_mirror::SyncAction(marked, mirror.has_value(), same)) {
    case dns_mirror::Sync::Adopt:
      try {
        localState_->setDnsResolverSettings(daemon);
      } catch (const std::exception& e) {
        std::fprintf(stderr, "[sdk] mirror dns resolver settings failed: %s\n", e.what());
        return;
      }
      SetDnsMirrorMarkedLocked(true);
      return;
    case dns_mirror::Sync::Apply:
      SetDnsResolverSettingsLocked(*mirror);
      return;
    case dns_mirror::Sync::Keep:
      return;
  }
}

// The mark of this network space's mirror: each space has its own LocalState.
// "" when the space has no key, which no mark covers. Requires mutex_.
std::string SdkHost::DnsMirrorMarkKeyLocked() {
  if (!networkSpace_) return std::string();
  try {
    const std::optional<urnet::NetworkSpaceKey> key = networkSpace_->getKey();
    if (!key || !key->host_name || !key->env_name) return std::string();
    return prefs::DnsSettingsMirroredKey(*key->host_name, *key->env_name);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] the network space did not read: %s\n", e.what());
    return std::string();
  }
}

bool SdkHost::DnsMirrorMarkedLocked() {
  const std::string key = DnsMirrorMarkKeyLocked();
  return !key.empty() && prefs::Get<bool>(key.c_str(), false);
}

void SdkHost::SetDnsMirrorMarkedLocked(bool marked) {
  const std::string key = DnsMirrorMarkKeyLocked();
  if (key.empty()) return;
  prefs::SetAll(nlohmann::json::object({{key, marked}}));
}

void SdkHost::SetTransportSettingsIf(
    bool provider,
    std::function<bool(const std::optional<urnet::TransportSettings>&)> stillShown,
    const urnet::TransportSettings& settings, TransportSettingsWriteDone done) {
  const char* key = provider ? "GetProviderTransportSettings" : "GetTransportSettings";
  // decided where it is written, as the dns editor's (SetDnsResolverSettingsIf)
  auto written = std::make_shared<bool>(false);
  auto current = std::make_shared<std::optional<urnet::TransportSettings>>();
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, provider, stillShown, settings, written, current] {
        std::scoped_lock lock(mutex_);
        std::optional<urnet::TransportSettings> now =
            provider ? GetProviderTransportSettingsLocked() : GetTransportSettingsLocked();
        if (!stillShown(now)) {
          *current = std::move(now);
          return;
        }
        if (provider) {
          SetProviderTransportSettingsLocked(settings);
        } else {
          SetTransportSettingsLocked(settings);
        }
        *current = settings;
        *written = true;
      },
      [this, key, written, current, done] {
        KeepOnMain<std::optional<urnet::TransportSettings>>(key, *current);
        if (done) done(*written, *current);
      });
}

std::optional<urnet::ThroughputPointList> SdkHost::ThroughputPoints() {
  return ReadOnMain<std::optional<urnet::ThroughputPointList>>("ThroughputPoints", [&]() -> std::optional<urnet::ThroughputPointList> {
    if (!contractVc_) return std::nullopt;
    return contractVc_->getThroughputPoints();
  });
}

int64_t SdkHost::ThroughputWindowSeconds() {
  return ReadOnMain<int64_t>("ThroughputWindowSeconds", [&]() -> int64_t {
    return contractVc_ ? contractVc_->getWindowDurationSeconds() : 60;
  });
}

std::optional<urnet::TransportDistribution> SdkHost::ClientTransportDistribution() {
  return ReadOnMain<std::optional<urnet::TransportDistribution>>("ClientTransportDistribution", [&]() -> std::optional<urnet::TransportDistribution> {
    if (!contractVc_) return std::nullopt;
    return contractVc_->getTransportDistribution();
  });
}

std::optional<urnet::TransportDistribution> SdkHost::ProviderTransportDistribution() {
  return ReadOnMain<std::optional<urnet::TransportDistribution>>("ProviderTransportDistribution", [&]() -> std::optional<urnet::TransportDistribution> {
    if (contractVc_) return contractVc_->getProviderTransportDistribution();
    // no session: the provider-only device's, as the daemon last read it
    if (!device_ && daemonProviderStats_) return daemonProviderStats_->providerDistribution;
    return std::nullopt;
  });
}

std::optional<urnet::ThroughputPointList> SdkHost::ProviderThroughputPoints() {
  return ReadOnMain<std::optional<urnet::ThroughputPointList>>("ProviderThroughputPoints", [&]() -> std::optional<urnet::ThroughputPointList> {
    if (contractVc_) return contractVc_->getProviderThroughputPoints();
    if (!device_ && daemonProviderStats_) return daemonProviderStats_->providerPoints;
    return std::nullopt;
  });
}

std::optional<urnet::ThroughputPointList> SdkHost::ExtenderThroughputPoints() {
  return ReadOnMain<std::optional<urnet::ThroughputPointList>>("ExtenderThroughputPoints", [&]() -> std::optional<urnet::ThroughputPointList> {
    if (contractVc_) return contractVc_->getExtenderThroughputPoints();
    // no session: what the provider-only device's extender role relayed
    if (!device_ && daemonProviderStats_) return daemonProviderStats_->extenderPoints;
    return std::nullopt;
  });
}

bool SdkHost::HasProviderStats() {
  return ReadOnMain<bool>("HasProviderStats", [&]() -> bool {
    if (contractVc_) return contractVc_->getProviderPacketStats().has_value();
    return !device_ && daemonProviderStats_ && daemonProviderStats_->hasProviderStats;
  });
}

bool SdkHost::DeviceHasProviderStats() {
  return ReadOnMain<bool>("DeviceHasProviderStats", [&]() -> bool {
    if (!device_) return daemonProviderStats_ && daemonProviderStats_->hasProviderStats;
    try {
      return device_->getProviderPacketStats().has_value();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] getProviderPacketStats failed: %s\n", e.what());
      return false;
    }
  });
}

std::optional<urnet::TransportSettings> SdkHost::GetTransportSettings() {
  return ReadOnMain<std::optional<urnet::TransportSettings>>("GetTransportSettings", [&]() -> std::optional<urnet::TransportSettings> {
    return GetTransportSettingsLocked();
  });
}

std::optional<urnet::TransportSettings> SdkHost::GetTransportSettingsLocked() {
  if (device_) {
    if (auto settings = device_->getTransportSettings(); settings) return settings;
  }
  if (localState_) return localState_->getTransportSettings();
  return std::nullopt;
}

void SdkHost::SetTransportSettings(const urnet::TransportSettings& settings) {
  KeepOnMain<std::optional<urnet::TransportSettings>>("GetTransportSettings", settings);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, settings] {
    std::scoped_lock lock(mutex_);
    SetTransportSettingsLocked(settings);
  });
}

void SdkHost::SetTransportSettingsLocked(const urnet::TransportSettings& settings) {
  // apply live over the device rpc (the daemon persists it in its own local
  // state) AND mirror into the GUI local state: with the tunnel down the
  // mirror is the only copy, and StartTunnel seeds the device from it
  if (device_) device_->setTransportSettings(settings);
  if (localState_) {
    try {
      localState_->setTransportSettings(settings);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] persist transport settings failed: %s\n", e.what());
    }
  }
}

std::optional<urnet::TransportSettings> SdkHost::GetProviderTransportSettings() {
  return ReadOnMain<std::optional<urnet::TransportSettings>>("GetProviderTransportSettings", [&]() -> std::optional<urnet::TransportSettings> {
    return GetProviderTransportSettingsLocked();
  });
}

std::optional<urnet::TransportSettings> SdkHost::GetProviderTransportSettingsLocked() {
  if (device_) {
    if (auto settings = device_->getProviderTransportSettings(); settings) return settings;
  }
  if (localState_) return localState_->getProviderTransportSettings();
  return std::nullopt;
}

void SdkHost::SetProviderTransportSettings(const urnet::TransportSettings& settings) {
  KeepOnMain<std::optional<urnet::TransportSettings>>("GetProviderTransportSettings", settings);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, settings] {
    std::scoped_lock lock(mutex_);
    SetProviderTransportSettingsLocked(settings);
  });
}

void SdkHost::SetProviderTransportSettingsLocked(const urnet::TransportSettings& settings) {
  if (device_) device_->setProviderTransportSettings(settings);
  if (localState_) {
    try {
      localState_->setProviderTransportSettings(settings);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] persist provider transport settings failed: %s\n", e.what());
    }
  }
  // A provider-only device runs on the policy it was built with; a new one
  // (the daemon rebuilds for a changed request) picks the edit up.
  ReconcileProviderLocked("provider transport policy changed", /*userInitiated=*/true,
                          /*settingsChanged=*/true);
}

std::optional<urnet::TransportStatus> SdkHost::GetTransportStatus() {
  return ReadOnMain<std::optional<urnet::TransportStatus>>("GetTransportStatus", [&]() -> std::optional<urnet::TransportStatus> {
    return device_ ? device_->getTransportStatus() : std::nullopt;
  });
}

std::optional<urnet::TransportStatus> SdkHost::GetProviderTransportStatus() {
  return ReadOnMain<std::optional<urnet::TransportStatus>>("GetProviderTransportStatus", [&]() -> std::optional<urnet::TransportStatus> {
    return device_ ? device_->getProviderTransportStatus() : std::nullopt;
  });
}

std::optional<urnet::BlockActionList> SdkHost::BlockActions() {
  return ReadOnMain<std::optional<urnet::BlockActionList>>("BlockActions", [&]() -> std::optional<urnet::BlockActionList> {
    if (!blockActionVc_) return std::nullopt;
    return blockActionVc_->getBlockActions();
  });
}

std::optional<urnet::BlockStats> SdkHost::BlockStatsSnapshot() {
  return ReadOnMain<std::optional<urnet::BlockStats>>("BlockStatsSnapshot", [&]() -> std::optional<urnet::BlockStats> {
    if (!blockActionVc_) return std::nullopt;
    return blockActionVc_->getBlockStats();
  });
}

std::optional<urnet::DnsLookupList> SdkHost::DnsLookups() {
  return ReadOnMain<std::optional<urnet::DnsLookupList>>("DnsLookups", [&]() -> std::optional<urnet::DnsLookupList> {
    if (!dnsLookupVc_) return std::nullopt;
    return dnsLookupVc_->getDnsLookups();
  });
}

int64_t SdkHost::DnsLookupsPendingCount() {
  return ReadOnMain<int64_t>("DnsLookupsPendingCount", [&]() -> int64_t {
    return dnsLookupVc_ ? dnsLookupVc_->pendingCount() : 0;
  });
}

std::optional<urnet::BlockActionOverrideList> SdkHost::BlockActionOverrides() {
  return ReadOnMain<std::optional<urnet::BlockActionOverrideList>>("BlockActionOverrides", [&]() -> std::optional<urnet::BlockActionOverrideList> {
    if (device_) return device_->getBlockActionOverrides();
    if (localState_) return localState_->getBlockActionOverrides();
    return std::nullopt;
  });
}

void SdkHost::AddBlockActionOverride(const urnet::BlockActionOverride& override_) {
  // An edit of the list: on the command queue, and the list as it will read
  // answers the main loop until it applied (EditBlockActionOverrides).
  EditBlockActionOverrides([override_](urnet::BlockActionOverrideList& overrides) {
    overrides.push_back(override_);
  });
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, override_] {
        std::scoped_lock lock(mutex_);
        AddBlockActionOverrideLocked(override_);
      },
      [this] { EmitDrawerEvent(DrawerEvent::Overrides); });
}

bool SdkHost::AddBlockActionOverrideLocked(const urnet::BlockActionOverride& override_) {
  if (device_) {
    device_->addBlockActionOverride(override_);  // the device persists
    return true;
  }
  if (localState_) {
    urnet::BlockActionOverrideList overrides;
    if (auto current = localState_->getBlockActionOverrides()) overrides = std::move(*current);
    overrides.push_back(override_);
    localState_->setBlockActionOverrides(overrides);
    return true;
  }
  return false;
}

void SdkHost::RemoveBlockActionOverride(const std::string& overrideId) {
  const auto removeId = [overrideId](urnet::BlockActionOverrideList& overrides) {
    overrides.erase(std::remove_if(overrides.begin(), overrides.end(),
                                   [&](const urnet::BlockActionOverride& o) {
                                     return o.OverrideId && *o.OverrideId == overrideId;
                                   }),
                    overrides.end());
  };
  EditBlockActionOverrides(removeId);
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, overrideId, removeId] {
        std::scoped_lock lock(mutex_);
        if (device_) {
          device_->removeBlockActionOverride(overrideId);
          return;
        }
        if (localState_) {
          auto overrides = localState_->getBlockActionOverrides();
          if (!overrides) return;
          removeId(*overrides);
          localState_->setBlockActionOverrides(overrides);
        }
      },
      [this] { EmitDrawerEvent(DrawerEvent::Overrides); });
}

void SdkHost::EditBlockActionOverrides(
    const std::function<void(urnet::BlockActionOverrideList&)>& edit) {
  // the list the main loop answers now, with the edit made to it
  std::optional<urnet::BlockActionOverrideList> overrides = BlockActionOverrides();
  if (!overrides) overrides = urnet::BlockActionOverrideList{};
  edit(*overrides);
  KeepOnMain<std::optional<urnet::BlockActionOverrideList>>("BlockActionOverrides", overrides);
}

std::string SdkHost::ClientId() {
  return ReadOnMain<std::string>("ClientId", [&]() -> std::string {
    return device_ ? device_->getClientId() : std::string();
  });
}

std::optional<urnet::ContractPeerRowList> SdkHost::ContractRows() {
  return ReadOnMain<std::optional<urnet::ContractPeerRowList>>("ContractRows", [&]() -> std::optional<urnet::ContractPeerRowList> {
    if (!clientContractDetailsVc_) return std::nullopt;
    return clientContractDetailsVc_->getContractRows();
  });
}

void SdkHost::SetContractsAtTop(bool atTop) {
  // the controller is mutex_'s: on the command queue, never on the main loop
  RunCommand(ConnectCommandQueue::Kind::Device, [this, atTop] {
    std::scoped_lock lock(mutex_);
    // reports scroll to the VC, which owns the ordering: at the top it
    // re-sorts active rows above idle ones; scrolled away it freezes
    // membership + order and collects new rows into pendingCount()
    if (clientContractDetailsVc_) clientContractDetailsVc_->setAtTop(atTop);
  });
}

int64_t SdkHost::ContractsPendingCount() {
  return ReadOnMain<int64_t>("ContractsPendingCount", [&]() -> int64_t {
    return clientContractDetailsVc_ ? clientContractDetailsVc_->pendingCount() : 0;
  });
}

std::optional<urnet::LocationsSnapshot> SdkHost::GetLocationsSnapshot() {
  return ReadOnMain<std::optional<urnet::LocationsSnapshot>>("GetLocationsSnapshot", [&]() -> std::optional<urnet::LocationsSnapshot> {
    if (locationsVc_) return locationsVc_->getSnapshot();
    return std::nullopt;
  });
}

std::vector<urnet::ConnectLocation> SdkHost::FavoriteLocations() {
  using Locations = std::vector<urnet::ConnectLocation>;
  return ReadOnMain<Locations>("FavoriteLocations", [&]() -> Locations {
    if (!localState_) return {};
    try {
      if (auto favorites = localState_->getFavoriteLocations()) return *favorites;
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] read favorites failed: %s\n", e.what());
    }
    return {};
  });
}

void SdkHost::SetFavoriteLocation(const urnet::ConnectLocation& location, bool favorite) {
  // An edit of the list (SetPerformanceProfile): the sdk writes it under its
  // auth lock. Until it applied the main loop answers the list as the sdk
  // will write it, and after, as it read once written.
  KeepOnMain<std::vector<urnet::ConnectLocation>>(
      "FavoriteLocations",
      exit_location_edit::Edited(FavoriteLocations(), location, favorite,
                                 urnet::canFavoriteLocation(location),
                                 exit_location_edit::kFavoriteMaxCount));
  auto written = std::make_shared<std::optional<std::vector<urnet::ConnectLocation>>>();
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, location, favorite, written] {
        std::scoped_lock lock(mutex_);
        if (!localState_) return;
        try {
          if (favorite) {
            localState_->addFavoriteLocation(location);
          } else {
            localState_->removeFavoriteLocation(location);
          }
        } catch (const std::exception& e) {
          // refused (best available, or past its bound): the list read below
          std::fprintf(stderr, "[sdk] favorite failed: %s\n", e.what());
        }
        *written = localState_->getFavoriteLocations().value_or(urnet::ConnectLocationList{});
      },
      [this, written] {
        if (*written) {
          KeepOnMain<std::vector<urnet::ConnectLocation>>("FavoriteLocations", **written);
        }
      });
}

std::vector<urnet::ConnectLocation> SdkHost::ExcludedExitLocations() {
  using Locations = std::vector<urnet::ConnectLocation>;
  return ReadOnMain<Locations>("ExcludedExitLocations", [&]() -> Locations {
    if (!localState_) return {};
    try {
      if (auto excluded = localState_->getExcludedExitLocations()) return *excluded;
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] read excluded exit locations failed: %s\n", e.what());
    }
    return {};
  });
}

void SdkHost::SetExcludedExitLocation(const urnet::ConnectLocation& location, bool excluded) {
  // An edit of the list, as a favorite's (SetFavoriteLocation).
  KeepOnMain<std::vector<urnet::ConnectLocation>>(
      "ExcludedExitLocations",
      exit_location_edit::Edited(ExcludedExitLocations(), location, excluded,
                                 urnet::canExcludeExitLocation(location),
                                 exit_location_edit::kExcludedMaxCount));
  auto written = std::make_shared<std::optional<std::vector<urnet::ConnectLocation>>>();
  auto changed = std::make_shared<bool>(false);
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, location, excluded, written, changed] {
        std::scoped_lock lock(mutex_);
        if (!localState_) return;
        try {
          if (excluded) {
            localState_->addExcludedExitLocation(location);
          } else {
            localState_->removeExcludedExitLocation(location);
          }
          *changed = true;
        } catch (const std::exception& e) {
          std::fprintf(stderr, "[sdk] exclude failed: %s\n", e.what());
        }
        *written = localState_->getExcludedExitLocations().value_or(urnet::ConnectLocationList{});
      },
      [this, written, changed] {
        if (*written) {
          KeepOnMain<std::vector<urnet::ConnectLocation>>("ExcludedExitLocations", **written);
        }
        if (!*changed) return;
        // a connection the change affects reconnects with the new list; the
        // controller's device calls wait behind the queued commands, off this
        // loop
        RunCommand(ConnectCommandQueue::Kind::Connect, [this] {
          std::scoped_lock lock(mutex_);
          if (connectVc_) connectVc_->excludedExitLocationsChanged();
        });
      });
}

void SdkHost::FilterLocations(const std::string& query) {
  // The filter is one, shared by the chooser and the Network page, and it
  // outlives either: each says what its own box holds when it shows, and the
  // controller asks only when it moved or its last answer failed (setQuery).
  {
    std::scoped_lock queryLock(locationsQueryMutex_);
    wantedLocationQuery_ = query;
  }
  // Called per keystroke on the main loop, and a device command holds mutex_
  // through its whole rpc (a connect): the run is queued behind the commands
  // instead of freezing the window, and one queued already, not run yet, runs
  // the query wanted as it runs (RunWantedLocationFilterLocked).
  if (locationsFilterOwed_.exchange(true)) return;
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this] {
        std::scoped_lock lock(mutex_);
        RunWantedLocationFilterLocked();
      },
      // What the caller read since it asked is the main loop's last reading,
      // this command being outstanding, and the controller says nothing for a
      // query it already holds: the surface that asked reads again.
      [this] {
        EmitDrawerEvent(DrawerEvent::Locations);
        EmitDrawerEvent(DrawerEvent::Peers);
      });
}

void SdkHost::RunWantedLocationFilterLocked() {
  locationsFilterOwed_.store(false);
  if (!locationsVc_) return;  // the next controller runs it (SubscribeDrawer)
  std::string query;
  {
    std::scoped_lock queryLock(locationsQueryMutex_);
    query = wantedLocationQuery_;
  }
  // The SDK schedules no retry after a failed load, so every arming is one:
  // setQuery asks when the query moved or the last answer failed.
  locationsVc_->setQuery(query);
}

std::optional<urnet::NetworkPeerList> SdkHost::ConnectedProvidePeers() {
  return ReadOnMain<std::optional<urnet::NetworkPeerList>>("ConnectedProvidePeers", [&]() -> std::optional<urnet::NetworkPeerList> {
    if (peerVc_) return peerVc_->getPeers();
    // No session: the provider-only device's, as the daemon's status last
    // said (NoteDaemonProviderLocked), already filtered as getPeers filters.
    if (!device_ && daemonProviderPeers_) return daemonProviderPeers_;
    return std::nullopt;
  });
}

int64_t SdkHost::ConnectedPeerCount() {
  return ReadOnMain<int64_t>("ConnectedPeerCount", [&]() -> int64_t {
    // ALL connected peers, whether or not they provide — the "You have {n}
    // other devices online" count (connecting still requires provide, which is
    // what ConnectedProvidePeers captures)
    if (peerVc_) return static_cast<int64_t>(peerVc_->getConnectedCount());
    // No session: every device the provider-only device is connected to, from
    // the same status reading as its peers.
    if (!device_ && daemonProviderPeers_) {
      const int64_t count = daemonProviderClientCount_.load();
      return count < 0 ? 0 : count;
    }
    return 0;
  });
}

bool SdkHost::PeersListOff() {
  return ReadOnMain<bool>("PeersListOff", [&] { return peerVc_ && peerVc_->getListOff(); });
}

// ---- post quantum identity (PQI) --------------------------------------------

std::optional<urnet::PostQuantumIdentityRowList> SdkHost::ProviderIdentityRows() {
  return ReadOnMain<std::optional<urnet::PostQuantumIdentityRowList>>("ProviderIdentityRows", [&]() -> std::optional<urnet::PostQuantumIdentityRowList> {
    if (!pqiVc_) return std::nullopt;
    return pqiVc_->getProviderIdentityRows();
  });
}

std::vector<uint8_t> SdkHost::IdenticonPng(const std::vector<uint8_t>& key,
                                           const std::string& hash, int size) {
  // one main-loop value per raster
  const std::string readKey = "IdenticonPng:" + hash + ":" + std::to_string(size);
  return ReadOnMain<std::vector<uint8_t>>(readKey.c_str(), [&]() -> std::vector<uint8_t> {
    if (!pqiVc_) return {};
    return pqiVc_->getIdenticonPng(key, static_cast<int32_t>(size));
  });
}

// ---- connected provider locations --------------------------------------------

std::optional<urnet::ConnectedProviderLocationList> SdkHost::ConnectedProviderLocations() {
  return ReadOnMain<std::optional<urnet::ConnectedProviderLocationList>>("ConnectedProviderLocations", [&]() -> std::optional<urnet::ConnectedProviderLocationList> {
    if (!device_ || !providerLocationsVc_) {
      return std::nullopt;  // tunnel down: the sheet shows the unavailable state
    }
    // The view controller's window, not the device's: same providers, in the
    // shared display order, and read from the controller so the rows and the
    // selection always come from one snapshot.
    return providerLocationsVc_->getProviderLocations();
  });
}

std::shared_ptr<urnet::ProviderLocationsViewController> SdkHost::ProviderLocationsController() {
  std::scoped_lock lock(providerLocationsMutex_);
  return providerLocationsVc_;
}

void SdkHost::RemoveConnectedProvider(const std::string& clientId) {
  if (clientId.empty()) return;
  // The removal is an rpc to the daemon (DeviceRemote.RemoveConnectedProvider
  // answers once the daemon does) and its fallback takes mutex_, which a
  // command holds across its own rpc: device work on the command queue, after
  // the commands made before it, never on the main loop.
  RunCommand(ConnectCommandQueue::Kind::Device, [this, clientId] {
    if (const auto providerLocations = ProviderLocationsController()) {
      // through the view controller: it hands the selection to the nearest
      // remaining provider when the removed one is selected, as every other
      // app does, and tells it as DrawerEvent::ProviderSelection
      providerLocations->removeProvider(clientId);
      return;
    }
    std::scoped_lock lock(mutex_);
    if (!device_) return;
    device_->removeConnectedProvider(clientId);
  });
}

// The selection calls below are the provider-locations sheet's, on the main
// loop: through ProviderLocationsController, never under mutex_, which a
// command holds across its rpc. The selection is the view controller's own
// state, so they make no rpc, and a read answers what a tap or a step just set.
std::string SdkHost::SelectedProviderClientId() {
  const auto providerLocations = ProviderLocationsController();
  if (!providerLocations) return std::string();
  return providerLocations->getSelectedClientId();
}

void SdkHost::SetSelectedProviderClientId(const std::string& clientId) {
  const auto providerLocations = ProviderLocationsController();
  if (!providerLocations) return;
  providerLocations->setSelectedClientId(clientId);
}

void SdkHost::StepProviderSelection(int steps) {
  if (steps == 0) return;
  const auto providerLocations = ProviderLocationsController();
  if (!providerLocations) return;
  providerLocations->stepSelection(steps);
}

std::optional<urnet::StayOnExit> SdkHost::StayOnExitOf(const std::string& clientId) {
  const auto providerLocations = ProviderLocationsController();
  if (!providerLocations) return std::nullopt;
  return providerLocations->getStayOnExit(clientId);
}

std::optional<urnet::ConnectLocation> SdkHost::StayOnExitLocation(const std::string& clientId) {
  const auto providerLocations = ProviderLocationsController();
  if (!providerLocations) return std::nullopt;
  return providerLocations->getStayOnExitLocation(clientId);
}

std::string SdkHost::StayingExtenderIp() {
  const auto providerLocations = ProviderLocationsController();
  if (!providerLocations) return {};
  return providerLocations->getStayingExtenderIp();
}

// ---- extenders (EXTENDER.md K4 to K8, N2 to N8) -----------------------------

std::optional<urnet::ExtenderStatus> SdkHost::GetExtenderStatus() {
  return ReadOnMain<std::optional<urnet::ExtenderStatus>>("GetExtenderStatus", [&]() -> std::optional<urnet::ExtenderStatus> {
    if (!device_) return std::nullopt;  // no session: the panel reads disconnected
    try {
      return device_->getExtenderStatus();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] getExtenderStatus failed: %s\n", e.what());
      return std::nullopt;
    }
  });
}

// The statuses as their listeners told them, for the handlers of the events the
// listeners raise (ToldValue.hpp).
std::optional<urnet::DnsResolverStatus> SdkHost::ToldDnsResolverStatus() {
  return toldDnsStatus_.LastOr([this] { return GetDnsResolverStatus(); });
}

std::optional<urnet::ExtenderStatus> SdkHost::ToldExtenderStatus() {
  return toldExtenderStatus_.LastOr([this] { return GetExtenderStatus(); });
}

std::optional<urnet::ExtenderProvideStatus> SdkHost::ToldExtenderProvideStatus() {
  return toldExtenderProvideStatus_.LastOr([this] { return GetExtenderProvideStatus(); });
}

std::optional<urnet::ExtenderProvideStatus> SdkHost::ToldProviderExtenderProvideStatus() {
  return toldExtenderProvideStatus_.LastOr([this] { return ProviderExtenderProvideStatus(); });
}

std::optional<urnet::ProvideShareStatus> SdkHost::ToldProvideShareStatus() {
  return toldProvideShareStatus_.LastOr([this] { return GetProvideShareStatus(); });
}

std::optional<urnet::ExtenderProvideStatus> SdkHost::DeviceExtenderProvideStatusLocked() {
  try {
    return device_->getExtenderProvideStatus();
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] getExtenderProvideStatus failed: %s\n", e.what());
    return std::nullopt;
  }
}

provide::ExtenderSwitchSource SdkHost::ExtenderSwitchSourceLocked() const {
  return provide::ExtenderSwitchSourceFor(
      device_.has_value(), daemonProviderStats_.has_value(),
      daemonProviderStats_ && daemonProviderStats_->provideExtenderWritable);
}

provide::ExtenderSwitchSource SdkHost::MeasurementsSwitchSourceLocked() const {
  return provide::MeasurementsSwitchSourceFor(
      device_.has_value(), daemonProviderStats_.has_value(),
      daemonProviderStats_ && daemonProviderStats_->provideExtenderWritable,
      daemonProviderStats_ && daemonProviderStats_->measurementsEnabledWritable);
}

provide::ExtenderSwitchSource SdkHost::PortMappingSwitchSourceLocked() const {
  return provide::PortMappingSwitchSourceFor(
      device_.has_value(), daemonProviderStats_.has_value(),
      daemonProviderStats_ && daemonProviderStats_->provideExtenderWritable,
      daemonProviderStats_ && daemonProviderStats_->provideExtenderPortMappingWritable);
}

std::optional<urnet::ExtenderProvideStatus> SdkHost::GetExtenderProvideStatus() {
  return ReadOnMain<std::optional<urnet::ExtenderProvideStatus>>("GetExtenderProvideStatus", [&]() -> std::optional<urnet::ExtenderProvideStatus> {
    switch (ExtenderSwitchSourceLocked()) {
      case provide::ExtenderSwitchSource::Device:
        return DeviceExtenderProvideStatusLocked();
      case provide::ExtenderSwitchSource::Daemon:
        // no session: the provider-only device's role, whose switch the daemon
        // writes
        return daemonProviderStats_->extenderProvideStatus;
      case provide::ExtenderSwitchSource::None:
        break;
    }
    return std::nullopt;  // nothing takes the switch's write: the row hides
  });
}

std::optional<urnet::ExtenderProvideStatus> SdkHost::ProviderExtenderProvideStatus() {
  return ReadOnMain<std::optional<urnet::ExtenderProvideStatus>>("ProviderExtenderProvideStatus", [&]() -> std::optional<urnet::ExtenderProvideStatus> {
    if (device_) return DeviceExtenderProvideStatusLocked();
    // no session: the provider-only device's role, as the daemon last read it
    if (daemonProviderStats_) return daemonProviderStats_->extenderProvideStatus;
    return std::nullopt;
  });
}

bool SdkHost::GetProvideExtender() {
  return ReadOnMain<bool>("GetProvideExtender", [&]() -> bool {
    switch (ExtenderSwitchSourceLocked()) {
      case provide::ExtenderSwitchSource::Device:
        return device_->getProvideExtender();
      case provide::ExtenderSwitchSource::Daemon:
        return daemonProviderStats_->provideExtender;
      case provide::ExtenderSwitchSource::None:
        break;
    }
    // the setting's default (N4); the row is hidden then
    return true;
  });
}

void SdkHost::SetProvideExtender(bool on) {
  // An edit (SetPerformanceProfile), written through the device or the daemon.
  KeepOnMain<bool>("GetProvideExtender", on);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, on] {
    std::scoped_lock lock(mutex_);
    SetProvideExtenderLocked(on);
  });
}

void SdkHost::SetProvideExtenderLocked(bool on) {
  switch (ExtenderSwitchSourceLocked()) {
    case provide::ExtenderSwitchSource::Device:
      device_->setProvideExtender(on);
      return;
    case provide::ExtenderSwitchSource::Daemon: {
      std::string error;
      if (!control_.SetProvideExtender(on, &error)) {
        g_warning("extender: the system service did not write the provide extender setting: %s",
                  error.empty() ? "no detail" : error.c_str());
      }
      // Read back at once, written or refused, and redrawn after the switch's
      // guess: the row shows the setting as it stands.
      PollDaemonProviderStatsLocked();
      EmitDrawerEvent(DrawerEvent::ExtenderProvideStatus);
      return;
    }
    case provide::ExtenderSwitchSource::None:
      break;
  }
  g_warning("extender: dropping a provide extender write with no device");
}

bool SdkHost::MeasurementsSwitchWritable() {
  return ReadOnMain<bool>("MeasurementsSwitchWritable", [&]() -> bool {
    return MeasurementsSwitchSourceLocked() != provide::ExtenderSwitchSource::None;
  });
}

bool SdkHost::GetMeasurementsEnabled() {
  return ReadOnMain<bool>("GetMeasurementsEnabled", [&]() -> bool {
    switch (MeasurementsSwitchSourceLocked()) {
      case provide::ExtenderSwitchSource::Device:
        return device_->getMeasurementsEnabled();
      case provide::ExtenderSwitchSource::Daemon:
        return daemonProviderStats_->measurementsEnabled;
      case provide::ExtenderSwitchSource::None:
        break;
    }
    // the setting's default (lag.dev/PLAN.md decision 18); the switch is hidden then
    return true;
  });
}

void SdkHost::SetMeasurementsEnabled(bool on) {
  // An edit (SetPerformanceProfile), written through the device or the daemon.
  KeepOnMain<bool>("GetMeasurementsEnabled", on);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, on] {
    std::scoped_lock lock(mutex_);
    SetMeasurementsEnabledLocked(on);
  });
}

void SdkHost::SetMeasurementsEnabledLocked(bool on) {
  switch (MeasurementsSwitchSourceLocked()) {
    case provide::ExtenderSwitchSource::Device:
      device_->setMeasurementsEnabled(on);
      return;
    case provide::ExtenderSwitchSource::Daemon: {
      std::string error;
      if (!control_.SetMeasurementsEnabled(on, &error)) {
        g_warning("extender: the system service did not write the measurements setting: %s",
                  error.empty() ? "no detail" : error.c_str());
      }
      // Read back at once, written or refused: the switch shows the setting as
      // it stands.
      PollDaemonProviderStatsLocked();
      EmitDrawerEvent(DrawerEvent::ExtenderProvideStatus);
      return;
    }
    case provide::ExtenderSwitchSource::None:
      break;
  }
  g_warning("extender: dropping a measurements write with no device");
}

bool SdkHost::PortMappingSwitchWritable() {
  return ReadOnMain<bool>("PortMappingSwitchWritable", [&]() -> bool {
    return PortMappingSwitchSourceLocked() != provide::ExtenderSwitchSource::None;
  });
}

bool SdkHost::GetProvideExtenderPortMapping() {
  return ReadOnMain<bool>("GetProvideExtenderPortMapping", [&]() -> bool {
    switch (PortMappingSwitchSourceLocked()) {
      case provide::ExtenderSwitchSource::Device:
        return device_->getProvideExtenderPortMapping();
      case provide::ExtenderSwitchSource::Daemon:
        return daemonProviderStats_->provideExtenderPortMapping;
      case provide::ExtenderSwitchSource::None:
        break;
    }
    // the setting's default on every app, off (owner, 2026-11-11); the switch
    // is hidden then
    return false;
  });
}

void SdkHost::SetProvideExtenderPortMapping(bool on) {
  // An edit (SetPerformanceProfile), written through the device or the daemon.
  KeepOnMain<bool>("GetProvideExtenderPortMapping", on);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, on] {
    std::scoped_lock lock(mutex_);
    SetProvideExtenderPortMappingLocked(on);
  });
}

void SdkHost::SetProvideExtenderPortMappingLocked(bool on) {
  switch (PortMappingSwitchSourceLocked()) {
    case provide::ExtenderSwitchSource::Device:
      device_->setProvideExtenderPortMapping(on);
      return;
    case provide::ExtenderSwitchSource::Daemon: {
      std::string error;
      if (!control_.SetProvideExtenderPortMapping(on, &error)) {
        g_warning("extender: the system service did not write the router port mapping "
                  "setting: %s",
                  error.empty() ? "no detail" : error.c_str());
      }
      // Read back at once, written or refused: the switch shows the setting as
      // it stands.
      PollDaemonProviderStatsLocked();
      EmitDrawerEvent(DrawerEvent::ExtenderProvideStatus);
      return;
    }
    case provide::ExtenderSwitchSource::None:
      break;
  }
  g_warning("extender: dropping a router port mapping write with no device");
}

std::optional<urnet::ExtenderSettings> SdkHost::GetExtenderSettings() {
  return ReadOnMain<std::optional<urnet::ExtenderSettings>>("GetExtenderSettings", [&]() -> std::optional<urnet::ExtenderSettings> {
    if (!extenderVc_) return std::nullopt;
    try {
      return extenderVc_->getSettings();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] extender getSettings failed: %s\n", e.what());
      return std::nullopt;
    }
  });
}

void SdkHost::SetExtenderSettings(const std::string& dnsName, const std::string& gossipUrl,
                                  const std::vector<std::string>& hosts,
                                  ExtenderSettingsSaveDone done) {
  // An edit (the editors' writes): the save writes the space and restarts its
  // extender client in place, under mutex_, on the command queue; what the
  // sdk took reaches `done` on the main loop.
  auto applied = std::make_shared<std::optional<urnet::ExtenderSettings>>();
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, dnsName, gossipUrl, hosts, applied] {
        std::scoped_lock lock(mutex_);
        if (!extenderVc_) return;
        try {
          // An EMPTY host list is a real edit (the user cleared every manual
          // bootstrap address), so it is sent as an empty list rather than as
          // "no opinion" -- passing nullopt would leave the previous list in
          // place and the form would silently refuse to clear.
          *applied = extenderVc_->setSettings(dnsName, gossipUrl, urnet::StringList(hosts));
        } catch (const std::exception& e) {
          std::fprintf(stderr, "[sdk] extender setSettings failed: %s\n", e.what());
        }
      },
      [this, applied, done] {
        // the main loop's reads until the queue settles say what was saved
        if (*applied) {
          KeepOnMain<std::optional<urnet::ExtenderSettings>>("GetExtenderSettings", *applied);
        }
        if (done) done(*applied);
      });
}

std::shared_ptr<urnet::ExtenderViewController> SdkHost::ExtenderController() {
  std::scoped_lock lock(extenderMutex_);
  return extenderVc_;
}

std::optional<urnet::ExtenderShareResult> SdkHost::BuildExtenderShare(bool includeSettings) {
  // the controller's own reading of the space, in memory: never mutex_
  const std::shared_ptr<urnet::ExtenderViewController> extender = ExtenderController();
  if (!extender) return std::nullopt;
  try {
    return extender->buildShare(includeSettings);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] extender buildShare failed: %s\n", e.what());
    return std::nullopt;
  }
}

std::optional<urnet::ExtenderShareDecodeResult> SdkHost::DecodeExtenderShare(
    const std::string& text) {
  // a pure decode against the space's network host: never mutex_
  const std::shared_ptr<urnet::ExtenderViewController> extender = ExtenderController();
  if (!extender) return std::nullopt;
  try {
    return extender->decodeShare(text);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] extender decodeShare failed: %s\n", e.what());
    return std::nullopt;
  }
}

void SdkHost::ImportExtenderShare(const std::string& text, bool useSettings,
                                  ExtenderImportDone done) {
  // An edit (the editors' writes): the import writes the directory and, with
  // the settings, the space, under mutex_, on the command queue; the result
  // reaches `done` on the main loop.
  auto result = std::make_shared<std::optional<urnet::ExtenderImportResult>>();
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, text, useSettings, result] {
        std::scoped_lock lock(mutex_);
        if (!extenderVc_) return;
        try {
          *result = extenderVc_->importShare(text, useSettings);
        } catch (const std::exception& e) {
          std::fprintf(stderr, "[sdk] extender importShare failed: %s\n", e.what());
        }
      },
      [result, done] {
        if (done) done(*result);
      });
}

std::optional<urnet::NetExtender> SdkHost::GetPrivateExtender() {
  return ReadOnMain<std::optional<urnet::NetExtender>>("GetPrivateExtender", [&]() -> std::optional<urnet::NetExtender> {
    if (!networkSpace_) return std::nullopt;
    try {
      return networkSpace_->getPrivateExtender();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] getPrivateExtender failed: %s\n", e.what());
      return std::nullopt;
    }
  });
}

void SdkHost::SetPrivateExtender(const std::string& ip, const std::string& secret,
                                 std::function<void(bool saved)> done) {
  // An edit (the editors' writes): the space saves it in place under mutex_,
  // on the command queue; what was saved answers the main loop's reads once it
  // applied, and `done` there.
  auto saved = std::make_shared<bool>(false);
  auto stored = std::make_shared<std::optional<urnet::NetExtender>>();
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, ip, secret, saved, stored] {
        std::scoped_lock lock(mutex_);
        *saved = SetPrivateExtenderLocked(ip, secret);
        if (!*saved || !networkSpace_) return;
        try {
          *stored = networkSpace_->getPrivateExtender();
        } catch (const std::exception& e) {
          std::fprintf(stderr, "[sdk] getPrivateExtender failed: %s\n", e.what());
        }
      },
      [this, saved, stored, done] {
        if (*saved) KeepOnMain<std::optional<urnet::NetExtender>>("GetPrivateExtender", *stored);
        if (done) done(*saved);
      });
}

bool SdkHost::SetPrivateExtenderLocked(const std::string& ip, const std::string& secret) {
  if (!networkSpace_) return false;
  try {
    // The sdk's one save of the private extender, every app's: both fields
    // trimmed, a blank address clears the whole value with its secret, and it
    // applies in place, writing nothing when nothing changed. It answers
    // whether the value changed; the space handle and everything derived
    // from it stay as they are.
    const bool changed = networkSpace_->setPrivateExtender(ip, secret);
    // a running provider-only device takes the new value now (start_provider
    // again); an unchanged save reconciles nothing
    if (changed) ReconcileProviderAfterSpaceChange("private extender saved");
    return true;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] set private extender failed: %s\n", e.what());
    return false;
  }
}

bool SdkHost::ResetExtenders(std::function<void(ExtenderResetOutcome)> done) {
  if (!done) return false;
  bool expected = false;
  if (!extenderResetBusy_.compare_exchange_strong(expected, true)) return false;

  std::scoped_lock lock(extenderResetWorkerMutex_);
  // The previous worker cleared extenderResetBusy_ before its marshal, so its
  // thread object can still be joinable, and assigning over a joinable
  // std::thread is std::terminate. That join waits for no more than the
  // marshal's enqueue.
  if (extenderResetWorker_.joinable()) extenderResetWorker_.join();
  extenderResetWorker_ = std::thread([this, done = std::move(done)]() mutable {
    ExtenderResetOutcome outcome;
    // The daemon's answer, which decides whether the reset is owed to it.
    bool sent = false;
    bool taken = false;
    std::string code;
    ctl::ResetExtendersRequest request;
    // An escaping exception on a worker thread is std::terminate.
    try {
      // The space by a handle of its own, the manager's object for the key
      // that networkSpace_ holds, read here under mutex_ (never on the main
      // loop), so neither the sdk's reset nor the daemon's answer runs under
      // it. No space to reset answers no reset.
      std::optional<urnet::NetworkSpace> space;
      {
        std::scoped_lock lock(mutex_);
        if (spaceManager_ && networkSpace_) {
          const std::optional<urnet::NetworkSpaceKey> key = networkSpace_->getKey();
          if (key && key->host_name && key->env_name) {
            urnet::NetworkSpace held = spaceManager_->getNetworkSpace(*key);
            if (held) {
              request.host_name = *key->host_name;
              request.env_name = *key->env_name;
              space = std::move(held);
            }
          }
        }
      }
      if (!space) throw std::runtime_error("the network space did not read");
      request.extender_reset_id = space->resetExtenders();
      outcome.reset = !request.extender_reset_id.empty();
      if (outcome.reset) {
        bool daemonReset = false;
        std::string error;
        sent = true;
        taken = control_.ResetExtenders(request, &daemonReset, &error, &code);
        if (taken) {
          outcome.daemonReset = daemonReset;
          g_message("extender: reset %s; urnetworkd %s", request.extender_reset_id.c_str(),
                    daemonReset ? "reset the space it holds"
                                : "holds no space to reset, or reset it already");
        } else if (code == ctl::kCodeStartInProgress) {
          g_message("extender: reset %s; urnetworkd is bringing a tunnel up, so it gets the "
                    "reset again once that settles",
                    request.extender_reset_id.c_str());
        } else if (error == ctl::kErrorUnknownVerb) {
          g_message("extender: reset %s; the system service predates reset_extenders",
                    request.extender_reset_id.c_str());
        } else {
          // unreachable or a refused authorization: the daemon's next import of
          // this space carries the reset
          g_message("extender: reset %s; urnetworkd did not take it now (code=%s): %s; its "
                    "next tunnel or provider start carries it",
                    request.extender_reset_id.c_str(), code.empty() ? "none" : code.c_str(),
                    error.empty() ? "no detail" : error.c_str());
        }
      } else {
        g_warning("extender: the network space did not reset");
      }
    } catch (const std::exception& e) {
      g_warning("extender: the reset threw: %s", e.what());
    } catch (...) {
      g_warning("extender: the reset threw");
    }
    // Cleared here, before the marshal, so a main loop that never runs the
    // completion cannot wedge the next reset.
    extenderResetBusy_.store(false);
    PostToMain([this, sent, taken, code, request, done = std::move(done), outcome]() mutable {
      // on the main loop, where the health poll takes what is owed
      if (sent) owedExtenderReset_.NoteAnswer(request, taken, code);
      done(outcome);
    });
  });
  return true;
}

// ---- reliability / exits ---------------------------------------------------
// Everything here reads the DeviceRemote's smart-routing getters, which are
// forwarded over the loopback mTLS device rpc to the DeviceLocal in
// urnetworkd. They are SYNCHRONOUS and they are several, which is the whole
// reason this pair exists rather than a handful of one-line accessors: the
// batch must be one lock hold (so the tables agree about which session they
// describe) and it must not be on the GTK loop (so a slow daemon is a stale
// pane, not a frozen app).

ReliabilitySnapshot SdkHost::ReadReliability(ReliabilityRead scope) {
  // ONE hold for the whole batch, deliberately. Separate holds would let the
  // exit table and the destination table come from either side of a teardown,
  // and the inspector's join (destination ip -> client id -> exit) would then
  // produce a PLAUSIBLE WRONG answer — worse than "I don't know".
  //
  // The cost is that a slow daemon holds mutex_ for the batch, and mutex_ is
  // what the UI-thread accessors take. That cost is why ExitsOnly exists and
  // why neither caller may run this on the main loop.
  std::scoped_lock lock(mutex_);
  ReliabilitySnapshot snap;
  if (!device_) return snap;  // no session: haveDevice false, everything UNKNOWN
  snap.haveDevice = true;
  snap.remoteConnected = ReadGuarded<bool>(
      "getRemoteConnected", [&] { return device_->getRemoteConnected(); }, false);
  snap.exits = ReadGuarded<std::optional<urnet::ExitList>>(
      "getExits", [&] { return device_->getExits(); }, std::nullopt);
  snap.destinationExits = ReadGuarded<std::optional<urnet::DestinationExitList>>(
      "getDestinationExits", [&] { return device_->getDestinationExits(); }, std::nullopt);
  if (scope == ReliabilityRead::ExitsOnly) return snap;
  snap.settings = ReadGuarded<std::optional<urnet::ReliabilitySettings>>(
      "getReliabilitySettings", [&] { return device_->getReliabilitySettings(); },
      std::nullopt);
  snap.metrics = ReadGuarded<std::optional<urnet::ReliabilityMetrics>>(
      "getReliabilityMetrics", [&] { return device_->getReliabilityMetrics(); }, std::nullopt);
  return snap;
}

bool SdkHost::RequestDaemonStatus(std::function<void(std::optional<ctl::StatusReply>)> done) {
  if (!done) return false;
  bool expected = false;
  if (!daemonStatusBusy_.compare_exchange_strong(expected, true)) return false;
  std::scoped_lock lock(daemonStatusWorkerMutex_);
  // the previous worker cleared the gate before its marshal, so it may still
  // be joinable; its join returns as soon as that enqueue is done
  if (daemonStatusWorker_.joinable()) daemonStatusWorker_.join();
  daemonStatusWorker_ = std::thread([this, done = std::move(done)]() mutable {
    std::optional<ctl::StatusReply> status;
    ServiceSession session;
    try {
      status = control_.Status();
      // here, since each of these waits for a request that is out
      session = {control_.LastSessionState(), control_.LastUnreachableReason(),
                 control_.DaemonVersion()};
    } catch (const std::exception& e) {
      g_warning("sdkhost: daemon status read threw: %s", e.what());
    } catch (...) {
      g_warning("sdkhost: daemon status read threw");
    }
    // cleared here, before the marshal, so a main loop that never runs the
    // completion cannot wedge the next read
    daemonStatusBusy_.store(false);
    PostToMain([this, done = std::move(done), status = std::move(status),
                session = std::move(session)]() mutable {
      if (onServiceSession_) onServiceSession_(session);
      done(std::move(status));
    });
  });
  return true;
}

bool SdkHost::ObserveDaemonRun(bool answered) {
  const int64_t nowMillis = g_get_real_time() / 1000;
  try {
    if (!daemonRunBackoff_) daemonRunBackoff_ = urnet::newTunnelStartBackoffWithDefaults();
    // a change of the wanted state starts the backoff over, and the next read
    // that reaches the daemon opens a run of its own
    const bool wanted = IsLoggedIn();
    if (wanted != daemonRunWanted_) {
      daemonRunWanted_ = wanted;
      daemonRunBackoff_->setWanted(wanted);
      daemonRuns_.Forget();
    }
    const daemon_runs::Step step =
        daemonRuns_.Observe(daemon_runs::Reading{answered, control_.SessionGeneration()});
    if (step.stop) {
      g_message("daemon: urnetworkd went away");
      daemonRunBackoff_->stopped(nowMillis);
    }
    if (step.start) {
      daemonRunBackoff_->started(nowMillis);
      daemonRunBackoff_->connected(nowMillis);
    }
    return daemonRunBackoff_->failing(nowMillis);
  } catch (const std::exception& e) {
    g_warning("daemon: the sdk's tunnel start backoff failed: %s", e.what());
    return false;
  }
}

bool SdkHost::RequestReliability(ReliabilityRead scope,
                                 std::function<void(ReliabilitySnapshot)> done) {
  if (!done) return false;
  bool expected = false;
  // Single-flight. A refresh that is slower than its own tick must SKIP, never
  // queue: queued reads stack behind mutex_ and the pane then lags by however
  // many ticks the daemon was slow for.
  if (!reliabilityBusy_.compare_exchange_strong(expected, true)) return false;

  std::scoped_lock lock(reliabilityWorkerMutex_);
  // The previous worker cleared reliabilityBusy_ before its final marshal, so
  // its thread object can still be joinable here — and assigning over a
  // joinable std::thread is std::terminate. The join returns as soon as that
  // worker's PostToMain enqueue is done (g_idle_add, not a wait), so this does
  // not put a daemon round trip on the main loop.
  if (reliabilityWorker_.joinable()) reliabilityWorker_.join();
  reliabilityWorker_ = std::thread([this, scope, done = std::move(done)]() mutable {
    // ReadReliability guards every rpc, so nothing should escape — but an
    // escaping exception on a worker thread is std::terminate, and a snapshot
    // that says UNKNOWN everywhere is the honest fallback.
    ReliabilitySnapshot snap;
    try {
      snap = ReadReliability(scope);
    } catch (const std::exception& e) {
      g_warning("sdkhost: reliability read threw: %s", e.what());
    } catch (...) {
      g_warning("sdkhost: reliability read threw");
    }
    // Cleared HERE, on the worker, BEFORE the marshal: the gate must not
    // depend on the main loop ever running the completion. A main loop that is
    // blocked, or gone at quit, would otherwise wedge every later read for the
    // process lifetime and the pane would look merely stale rather than broken.
    reliabilityBusy_.store(false);
    PostToMain([done = std::move(done), snap = std::move(snap)]() mutable {
      done(std::move(snap));
    });
  });
  return true;
}

// ---- Top 200 fleet binding ---------------------------------------------------
// The DeviceRemote's getSnClientKey / signSnFleetBinding are synchronous rpcs
// to the daemon's DeviceLocal, so they run on a worker under mutex_ (the
// device may be torn down meanwhile), never on the GTK loop.

bool SdkHost::StartSnFleetWorker(std::function<std::function<void()>()> work) {
  bool expected = false;
  if (!snFleetBusy_.compare_exchange_strong(expected, true)) return false;
  std::scoped_lock lock(snFleetWorkerMutex_);
  // the previous worker cleared the gate before its marshal, so it may still
  // be joinable; its join returns as soon as that enqueue is done
  if (snFleetWorker_.joinable()) snFleetWorker_.join();
  snFleetWorker_ = std::thread([this, work = std::move(work)] {
    std::function<void()> completion = work();
    // cleared before the marshal, so a main loop that never runs the
    // completion cannot wedge the next request
    snFleetBusy_.store(false);
    if (completion) PostToMain(std::move(completion));
  });
  return true;
}

bool SdkHost::RequestSnFleetIdentity(
    std::function<void(std::string clientId, std::string clientKey)> done) {
  if (!done) return false;
  return StartSnFleetWorker([this, done = std::move(done)]() -> std::function<void()> {
    std::string clientId;
    std::string clientKey;
    {
      std::scoped_lock lock(mutex_);
      if (device_ && deviceControlGeneration_ == control_.SessionGeneration()) {
        try {
          clientId = device_->getClientId();
          clientKey = device_->getSnClientKey();
        } catch (const std::exception& e) {
          g_warning("sdkhost: fleet identity read threw: %s", e.what());
          clientKey.clear();
        } catch (...) {
          g_warning("sdkhost: fleet identity read threw");
          clientKey.clear();
        }
      }
    }
    return [done, clientId, clientKey] { done(clientId, clientKey); };
  });
}

bool SdkHost::RequestSignSnFleetBinding(
    std::string bindingJson, std::function<void(std::string signature, std::string error)> done) {
  if (!done) return false;
  return StartSnFleetWorker(
      [this, bindingJson = std::move(bindingJson), done = std::move(done)]()
          -> std::function<void()> {
        std::string signature;
        std::string error;
        {
          std::scoped_lock lock(mutex_);
          if (!device_ || deviceControlGeneration_ != control_.SessionGeneration()) {
            error = "device service not connected";
          } else {
            // never log the binding or the signature: the operator's data
            try {
              signature = device_->signSnFleetBinding(bindingJson);
            } catch (const std::exception& e) {
              error = e.what();
            } catch (...) {
              error = "unknown error";
            }
          }
        }
        if (!error.empty()) g_warning("sdkhost: fleet binding sign failed");
        return [done, signature, error] { done(signature, error); };
      });
}

// ---- the connect commands ----------------------------------------------------
// Each runs on the command queue's worker (ConnectCommandQueue.hpp), in the
// order it was made. The work takes mutex_ itself, and the listeners a write
// tells inline (the connect view controller's status, a DeviceRemote's
// location) run there too, so their publishes make their device reads on the
// worker. Once the work returns the worker reads the connection once more:
// the reading the window gets when the queue settles.
bool SdkHost::RunCommand(ConnectCommandQueue::Kind kind, std::function<void()> work,
                         std::function<void()> apply) {
  const uint64_t epoch = signInEpoch_.load();
  return commands_.Enqueue(kind, [this, epoch, work = std::move(work),
                                  apply = std::move(apply)]() -> ConnectCommandQueue::Apply {
    if (work) work();
    ConnectReading reading;
    {
      std::scoped_lock lock(mutex_);
      reading = ReadConnectReading();
    }
    return [this, epoch, reading, apply] {
      lastCommandReading_ = reading;
      lastCommandReadingEpoch_ = epoch;
      if (apply) apply();
    };
  });
}

bool SdkHost::StartAndConnect(const char* reason, const ConnectTarget& target,
                              std::function<void(StartOutcome)> done) {
  auto outcome = std::make_shared<StartOutcome>();
  return RunCommand(
      ConnectCommandQueue::Kind::Connect,
      [this, reason, target, outcome] {
        // the selection is read before the start, which may build a new device
        const std::optional<urnet::ConnectLocation> location =
            target.selection ? SelectedLocation() : target.location;
        // only a verdict this start's own replies produced counts
        const uint64_t replySerialBefore = control_.ReplySerial();
        outcome->result = StartTunnel(reason, location, target.prompt);
        outcome->authOutcome = control_.ReplySerial() != replySerialBefore
                                   ? control_.LastAuthOutcome()
                                   : DaemonAuthOutcome::None;
        outcome->unreachableReason = control_.LastUnreachableReason();
        outcome->lastError = LastTunnelError();
        {
          std::scoped_lock lock(mutex_);
          if (outcome->result == TunnelStartResult::Started) {
            // the service's start took the gate's hold over (TunnelHost::RunStart)
            startGateHeld_ = false;
          } else {
            // A start that never reached the service (no sign-in, a service
            // out of date, an owed sign-out) leaves the gate's hold behind:
            // lift it, so the machine is back as before the press. One the
            // service started and failed has landed already (by the kill
            // switch, LandingForFailedStart), and the release finds nothing.
            // After the reads above: the release's round trip resets the
            // client's authorization verdict.
            ReleaseStartGateHoldLocked("the start did not come up");
          }
        }
        if (outcome->result != TunnelStartResult::Started) return;
        if (IsBestAvailableSelected(location)) {
          g_message("connect: no destination selected, choosing the best available");
          ConnectBestAvailableNow();
        } else {
          g_message("connect: routing to the selected provider");
          ConnectNow(location);
        }
      },
      [outcome, done] {
        if (done) done(*outcome);
      });
}

void SdkHost::HoldForStartGate() {
  RunCommand(ConnectCommandQueue::Kind::Connect, [this] {
    std::scoped_lock lock(mutex_);
    // the switch the start will carry (StartTunnelLocked sends the same)
    const bool killSwitch = KillSwitchRequestedLocked();
    ctl::HoldConnectReply answer;
    std::string error;
    if (!control_.HoldConnect(/*hold=*/true, killSwitch, &answer, &error)) {
      // An older service (unknown verb), a refusal or no service: nothing is
      // held, and the connect goes on as it did before the verb.
      g_message("connect: the service did not hold the traffic while the balance is read (%s)",
                error.empty() ? "no detail" : error.c_str());
      return;
    }
    // Sticky across a second press that waited too: the service keeps one hold.
    if (answer.held) startGateHeld_ = true;
    g_message("connect: %s while the balance is read (%s)",
              answer.held ? "the service holds this machine's traffic"
                          : "the service holds nothing new",
              answer.detail.c_str());
  });
}

void SdkHost::ReleaseStartGateHold() {
  RunCommand(ConnectCommandQueue::Kind::Device, [this] {
    std::scoped_lock lock(mutex_);
    ReleaseStartGateHoldLocked("no connection starts");
  });
}

void SdkHost::ReleaseStartGateHoldLocked(const char* why) {
  if (!startGateHeld_) return;
  startGateHeld_ = false;
  ctl::HoldConnectReply answer;
  std::string error;
  if (!control_.HoldConnect(/*hold=*/false, KillSwitchRequestedLocked(), &answer, &error)) {
    // The service bounds a hold nobody follows up (the Connecting window), so
    // one that could not be told is lifted, or kept by the kill switch, there.
    g_warning("connect: the service could not be told to lift the hold (%s): %s", why,
              error.empty() ? "no detail" : error.c_str());
    return;
  }
  g_message("connect: the service lifts the hold (%s)", why);
}

void SdkHost::ConnectBestAvailable() {
  // a location pick or a press while out of balance starts nothing
  if (connectGate_ && connectGate_([this] { ConnectBestAvailable(); })) return;
  RunCommand(ConnectCommandQueue::Kind::Connect, [this] { ConnectBestAvailableNow(); });
}

void SdkHost::ConnectBestAvailableNow() {
  std::scoped_lock lock(mutex_);
  // THE CALLER GOT HERE BELIEVING THERE IS A SESSION. Verify that with the
  // daemon before driving anything: if the service restarted (or another
  // client stopped the tunnel), the DeviceLocal on the other end of our pinned
  // rpc is gone, and both branches below would write into an address with
  // nothing behind it — no traffic, no error, no journal entry, which is
  // precisely the "I press Connect and nothing happens" this path caused.
  //
  // A `status` round trip, not just the cached session generation: nothing has
  // necessarily touched the control socket since the daemon died, so the
  // generation can still look current. The verb answers off a published
  // snapshot, and the read is what discovers the closed socket.
  if (device_) {
    std::string statusError;
    const std::optional<ctl::StatusReply> status = control_.Status(&statusError);
    const bool live = status && status->tunnel_state == ctl::TunnelState::Up &&
                      status->rpc_pinned &&
                      deviceControlGeneration_ == control_.SessionGeneration();
    if (!live) {
      g_warning("connect: the bound device is stale "
                "(tunnel_state=%s, rpc_pinned=%s, same control session=%s%s%s); dropping it "
                "and starting a new session for this press",
                status ? ctl::ToString(status->tunnel_state) : "unknown",
                status && status->rpc_pinned ? "yes" : "no",
                deviceControlGeneration_ == control_.SessionGeneration() ? "yes" : "no",
                statusError.empty() ? "" : "; ", statusError.c_str());
      TeardownDeviceLocked();
      RestoreApiAuthorizationLocked();
      EmitDrawerEvent(DrawerEvent::DeviceLifecycle);
      PublishConnectReading();
      // AND THEN DO WHAT THE PRESS ASKED FOR. The caller skipped the start
      // path because hasDevice() was still true when it looked (nothing had
      // touched the control socket since the daemon died, so the cached
      // session generation still looked current) — we are the first code to
      // learn otherwise, and returning here would spend the user's press on
      // discovering it. One press, one connection attempt.
      const TunnelStartResult restarted =
          StartTunnelLocked("connect after a stale device", std::nullopt);
      if (restarted != TunnelStartResult::Started) {
        // StartTunnelLocked has already named the reason in lastTunnelError_
        // and in the journal; only fill in when it somehow did not.
        if (lastTunnelError_.empty()) {
          lastTunnelError_ =
              "The URnetwork system service is no longer running the tunnel this app was "
              "attached to, and a new session could not be started.";
        }
        g_warning("connect: could not rebuild the session after dropping the stale device: "
                  "%s", lastTunnelError_.c_str());
        return;
      }
      g_message("connect: rebuilt the session after a stale device; continuing");
    }
  }
  if (connectVc_) {
    g_message("connect: connectBestAvailable via the view controller");
    connectVc_->connectBestAvailable();
  } else if (device_) {
    g_message("connect: connectBestAvailable via the device");
    auto controller = device_->openConnectViewController();
    controller.connectBestAvailable();
    device_->closeConnectViewController(controller);
  } else {
    // THE SILENT NO-OP. With no view controller and no device there is nothing
    // to ask, and this returned without a trace — the caller had already
    // decided the tunnel was up, so the UI showed no error either.
    if (lastTunnelError_.empty()) {
      lastTunnelError_ =
          "There is no connection to work with yet. Press Connect to start one.";
    }
    g_warning("connect: nothing to connect with (no view controller, no device) "
              "— the tunnel is not up");
  }
}

void SdkHost::Connect(const std::optional<urnet::ConnectLocation>& location) {
  if (connectGate_ && connectGate_([this, location] { Connect(location); })) return;
  RunCommand(ConnectCommandQueue::Kind::Connect, [this, location] { ConnectNow(location); });
}

void SdkHost::ConnectNow(const std::optional<urnet::ConnectLocation>& location) {
  std::scoped_lock lock(mutex_);
  if (connectVc_) {
    connectVc_->connect(location);
  } else if (device_) {
    auto controller = device_->openConnectViewController();
    controller.connect(location);
    device_->closeConnectViewController(controller);
  }
}

void SdkHost::ConnectFromRow(const std::optional<urnet::ConnectLocation>& location) {
  // Driving: a session is up, its window has not settled on failure, and the
  // SDK's selection is this row. A selection left over from before a
  // Disconnect is no session, and a failed one is driven nowhere, so either
  // row connects.
  // Not read while connect commands are outstanding: both reads take the
  // locks a queued command holds through its rpc. The click is then no
  // repeat of a session still coming up, and settles like any other.
  const bool driving = !CommandsBusy() &&
                       health::DrivesSelection(CurrentConnectReading().ToSignals(false)) &&
                       IsTargetSelected(SelectedLocation(), location);
  if (rowConnectTimerId_ != 0) {
    g_source_remove(rowConnectTimerId_);
    rowConnectTimerId_ = 0;
  }
  if (!rowConnects_.Offer(location, driving, g_get_monotonic_time() / 1000)) {
    g_message("connect: row click on the location already connected; nothing to do");
    return;
  }
  ArmRowConnectTimer(rowConnects_.kSettleMillis);
}

void SdkHost::CancelRowConnect(const char* why) {
  if (rowConnects_.Cancel()) g_message("connect: a row click still settling is dropped (%s)", why);
  if (rowConnectTimerId_ != 0) {
    g_source_remove(rowConnectTimerId_);
    rowConnectTimerId_ = 0;
  }
}

void SdkHost::ArmRowConnectTimer(int64_t delayMillis) {
  rowConnectTimerId_ = g_timeout_add(
      static_cast<guint>(std::max<int64_t>(1, delayMillis)),
      [](gpointer data) -> gboolean {
        auto* self = static_cast<SdkHost*>(data);
        self->rowConnectTimerId_ = 0;
        self->OnRowConnectDue();
        return G_SOURCE_REMOVE;
      },
      this);
}

void SdkHost::OnRowConnectDue() {
  const int64_t nowMillis = g_get_monotonic_time() / 1000;
  std::optional<std::optional<urnet::ConnectLocation>> due = rowConnects_.TakeDue(nowMillis);
  if (!due) {
    // a timer that fires a little early waits out the rest
    if (rowConnects_.Pending()) ArmRowConnectTimer(rowConnects_.DueAtMillis() - nowMillis);
    return;
  }
  g_message("connect: a row click settled; connecting");
  RunRowConnect(*due);
}

void SdkHost::RunRowConnect(const std::optional<urnet::ConnectLocation>& location) {
  if (rowConnect_) {
    rowConnect_(location);
  } else if (IsBestAvailableSelected(location)) {
    ConnectBestAvailable();
  } else {
    Connect(location);
  }
}

void SdkHost::Disconnect() {
  CancelRowConnect("disconnect");
  // The provider reconcile is device work of its own, queued once the
  // disconnect has applied: the tap's "Disconnecting…" ends with the
  // disconnect, not with the provider-only device the daemon builds after it.
  RunCommand(ConnectCommandQueue::Kind::Disconnect, [this] { DisconnectNow(); }, [this] {
    RunCommand(ConnectCommandQueue::Kind::Device,
               [this] { ReconcileProvider("disconnect", /*userInitiated=*/true); });
  });
}

void SdkHost::RestartHeld() {
  CancelRowConnect("retry");
  RunCommand(ConnectCommandQueue::Kind::Disconnect, [this] {
    std::scoped_lock lock(mutex_);
    // The service first, as DisconnectNow does, but as the app's own restart:
    // the session ends with the user's traffic held (TunnelHost::Hold), never
    // on the ordinary route, and the start queued after this brings it back.
    control_.StopTunnel(nullptr, /*disconnect=*/false, /*hold=*/true);
    TeardownDeviceLocked();
    RestoreApiAuthorizationLocked();
    EmitDrawerEvent(DrawerEvent::DeviceLifecycle);
    PublishConnectReading();
  });
}

void SdkHost::DisconnectNow() {
  [this] {
    std::scoped_lock lock(mutex_);
    // Bring the daemon's tunnel down. Ending the provider session does not
    // touch the tun device or the capture routes — those are the daemon's,
    // and they are removed only by an explicit stop_tunnel. Without this the
    // user presses Disconnect and every packet keeps being routed into a tunnel
    // with nothing on the other end: the machine loses its internet and the UI
    // says "Disconnected". Best effort, exactly as Logout/Shutdown do it.
    //
    // First, as Windows does it: the routes, DNS and the filter come back
    // before the SDK is asked anything, so a slow device rpc cannot hold the
    // machine's network. The disconnect below then finds the daemon's device
    // gone, and the DeviceRemote applies it locally (selection and connect
    // state).
    //
    // The user's Disconnect, and only it, says so: the daemon may keep its
    // DeviceLocal providing as the provider-only device (one device across
    // connect and disconnect, ProvideLifecycle.hpp), so its transports, peers
    // and contracts carry over. The provider reconcile after it adopts that
    // device (ctl::SameProviderDevice).
    control_.StopTunnel(nullptr, /*disconnect=*/true);
    // The stop ends a start gate hold as well (TunnelHost::StopInternalLocked):
    // the user's Disconnect, landing by the kill switch.
    startGateHeld_ = false;
    if (connectVc_) {
      connectVc_->disconnect();
    } else if (device_) {
      auto controller = device_->openConnectViewController();
      controller.disconnect();
      device_->closeConnectViewController(controller);
    }
    // Say so NOW rather than waiting for the connect-location listener: on a
    // teardown the SDK can simply stop publishing, and a reading nobody
    // refreshes is exactly how the row used to latch on its last word.
    PublishConnectReading();
  }();
  // And keep providing. stop_tunnel ended the daemon's DeviceLocal along with
  // the tunnel, which is how a Linux "Always" provider used to stop earning
  // the moment it disconnected. When the provide mode still provides while
  // disconnected, the provider-only device takes over — no tun, no routes, no
  // DNS (ProvideLifecycle.hpp). That reconcile is queued by Disconnect once
  // this has applied, so the window settles on Disconnected before the daemon
  // builds it, and it runs on the worker, so the main loop never waits on the
  // daemon for it.
}

void SdkHost::SetProvideControlMode(const std::string& mode) {
  // An edit (SetPerformanceProfile), whose reconcile asks the daemon too.
  KeepOnMain<std::string>("GetProvideControlMode", mode);
  RunCommand(ConnectCommandQueue::Kind::Device, [this, mode] {
    std::scoped_lock lock(mutex_);
    if (device_) device_->setProvideControlMode(mode);
    // Persist alongside the device write (mac handleProvideControlModeUpdate
    // does both) — DeviceLocal.SetProvideControlMode alone does not persist,
    // and StartTunnel restores the persisted mode.
    if (localState_) localState_->setProvideControlMode(mode);
    // The provider status controller lives only while providing is not never
    // (P008): never closes it, and a mode turned on while the presentation is
    // open (its peers controller is) opens it.
    if (mode == "never") {
      if (providerStatusVc_) {
        CloseProviderStatusLocked();
        EmitDrawerEvent(DrawerEvent::ProviderStatus);
      }
    } else if (peerVc_ && !providerStatusVc_) {
      OpenProviderStatusLocked(mode);
      EmitDrawerEvent(DrawerEvent::ProviderStatus);
    }
    // Disconnected, the provider-only device follows the new mode: started for
    // a mode that provides while disconnected, stopped for one that does not.
    ReconcileProviderLocked("provide mode changed", /*userInitiated=*/true,
                            /*settingsChanged=*/false);
  });
}

std::string SdkHost::GetProvideControlMode() {
  return ReadOnMain<std::string>("GetProvideControlMode", [&]() -> std::string {
    if (device_) return device_->getProvideControlMode();
    if (localState_) return localState_->getProvideControlMode();
    return "never";
  });
}

bool SdkHost::ProvideEnabled() {
  return ReadOnMain<bool>("ProvideEnabled", [&]() -> bool {
    return device_ && device_->getProvideEnabled();
  });
}

// ---- the owner's sharing limits (feature 10) ---------------------------------
// Through the device only: its DeviceLocal in the daemon keeps them and applies
// them at once, and the remote queues a write while the daemon is out of
// contact. Both getters are rpcs that read through, with the last value cached
// by the remote.

std::optional<urnet::ProvideShareLimits> SdkHost::GetProvideShareLimits() {
  return ReadOnMain<std::optional<urnet::ProvideShareLimits>>("GetProvideShareLimits", [&]() -> std::optional<urnet::ProvideShareLimits> {
    // no device: nothing takes the limits, and the section hides
    if (!device_) return std::nullopt;
    // nor are they known before its first sync
    if (!deviceSynced_.load()) return std::nullopt;
    try {
      return device_->getProvideShareLimits();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] getProvideShareLimits failed: %s\n", e.what());
      return std::nullopt;
    }
  });
}

void SdkHost::SetProvideShareLimits(std::optional<int64_t> maxBytesPerSecond,
                                    std::optional<int64_t> monthlyByteCount) {
  // An edit (SetPerformanceProfile): a main-loop read before it applies says
  // what it writes.
  if (std::optional<urnet::ProvideShareLimits> limits = GetProvideShareLimits()) {
    if (maxBytesPerSecond) limits->max_bytes_per_second = *maxBytesPerSecond;
    if (monthlyByteCount) limits->monthly_byte_count = *monthlyByteCount;
    KeepOnMain<std::optional<urnet::ProvideShareLimits>>("GetProvideShareLimits", limits);
  }
  RunCommand(ConnectCommandQueue::Kind::Device, [this, maxBytesPerSecond, monthlyByteCount] {
    std::scoped_lock lock(mutex_);
    if (!device_) {
      g_warning("provide: dropping a sharing limits write with no device");
      return;
    }
    try {
      if (maxBytesPerSecond) device_->setProvideShareMaxBytesPerSecond(*maxBytesPerSecond);
      if (monthlyByteCount) device_->setProvideShareMonthlyByteCount(*monthlyByteCount);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] setProvideShareLimits failed: %s\n", e.what());
    }
  });
}

std::optional<urnet::ProvideShareStatus> SdkHost::GetProvideShareStatus() {
  return ReadOnMain<std::optional<urnet::ProvideShareStatus>>("GetProvideShareStatus", [&]() -> std::optional<urnet::ProvideShareStatus> {
    if (!device_) return std::nullopt;
    try {
      return device_->getProvideShareStatus();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] getProvideShareStatus failed: %s\n", e.what());
      return std::nullopt;
    }
  });
}

// ---- the hotspot proxy (Settings > Hotspot proxy) ----------------------------
// The daemon runs the proxy next to the session's DeviceLocal. While the sheet
// shows, its controller (sdk ProxyViewController, PROXY-DEVICES.md) answers
// the status from its own copy, with the devices, and takes every write: the
// switch, New password, a device's actions and the notify setting, which the
// remote queues or drops while the daemon is out of contact as its own
// setters do. Before the controller opens the status reads through the
// device, an rpc that answers the last status it read while the daemon cannot
// be reached. The device's join and leave events reach the window for the
// join notification for the session's whole life.

namespace {

// The ids and the event type HotspotProxyPresentation.hpp reads are the sdk's.
static_assert(std::string_view(hotspot_proxy::kErrorNoHotspot) ==
                  std::string_view(urnet::HotspotProxyErrorNoHotspot),
              "no hotspot to listen on is the sdk's error id");
static_assert(std::string_view(hotspot_proxy::kErrorListenFailed) ==
                  std::string_view(urnet::HotspotProxyErrorListenFailed),
              "a failed listen is the sdk's error id");
static_assert(std::string_view(hotspot_proxy::kErrorClosed) ==
                  std::string_view(urnet::HotspotProxyErrorClosed),
              "a proxy closed with its device is the sdk's error id");
static_assert(std::string_view(hotspot_proxy::kErrorNotRunning) ==
                  std::string_view(urnet::HotspotProxyErrorNotRunning),
              "a daemon out of reach is the sdk's error id");
static_assert(std::string_view(hotspot_proxy::kDeviceEventJoined) ==
                  std::string_view(urnet::HotspotProxyDeviceEventJoined),
              "a join is the sdk's event type");

hotspot_proxy::Status ToHotspotProxyStatus(const urnet::HotspotProxyStatus& sdkStatus) {
  hotspot_proxy::Status status;
  status.available = sdkStatus.available;
  status.enabled = sdkStatus.enabled;
  status.listening = sdkStatus.listening;
  status.errorId = sdkStatus.error_id;
  status.username = sdkStatus.username;
  status.password = sdkStatus.password;
  if (sdkStatus.endpoints) {
    for (const urnet::HotspotProxyEndpoint& sdkEndpoint : *sdkStatus.endpoints) {
      hotspot_proxy::Endpoint endpoint;
      endpoint.host = sdkEndpoint.host;
      endpoint.httpPort = sdkEndpoint.http_port;
      endpoint.socksPort = sdkEndpoint.socks_port;
      endpoint.httpProxyUrl = sdkEndpoint.http_proxy_url;
      endpoint.socksProxyUrl = sdkEndpoint.socks_proxy_url;
      status.endpoints.push_back(std::move(endpoint));
    }
  }
  return status;
}

hotspot_proxy::Device ToHotspotProxyDevice(const urnet::HotspotProxyDevice& sdkDevice) {
  hotspot_proxy::Device device;
  device.deviceId = sdkDevice.device_id;
  device.displayName = sdkDevice.display_name;
  device.label = sdkDevice.label;
  device.hostName = sdkDevice.host_name;
  device.address = sdkDevice.address;
  device.firstSeenTime = sdkDevice.first_seen_time;
  device.bytesUp = sdkDevice.bytes_up;
  device.bytesDown = sdkDevice.bytes_down;
  device.rateUp = sdkDevice.rate_up;
  device.rateDown = sdkDevice.rate_down;
  return device;
}

// Everything the controller's getters answer, from its own copy.
hotspot_proxy::Devices ToHotspotProxyDevices(const urnet::ProxyViewController& controller) {
  hotspot_proxy::Devices devices;
  if (const std::optional<urnet::HotspotProxyDeviceList> connected = controller.getDevices()) {
    for (const urnet::HotspotProxyDevice& sdkDevice : *connected) {
      devices.connected.push_back(ToHotspotProxyDevice(sdkDevice));
    }
  }
  if (const std::optional<urnet::HotspotProxyBlockedDeviceList> blocked =
          controller.getBlockedDevices()) {
    for (const urnet::HotspotProxyBlockedDevice& sdkDevice : *blocked) {
      hotspot_proxy::BlockedDevice device;
      device.deviceId = sdkDevice.device_id;
      device.displayName = sdkDevice.display_name;
      device.address = sdkDevice.address;
      devices.blocked.push_back(std::move(device));
    }
  }
  devices.maxDeviceCount = controller.getMaxDeviceCount();
  devices.totalBytesUp = controller.getTotalBytesUp();
  devices.totalBytesDown = controller.getTotalBytesDown();
  devices.notifyOnJoin = controller.getNotifyOnJoin();
  devices.focusDeviceId = controller.getFocusDeviceId();
  devices.notificationsBlocked = controller.getNotificationsBlocked();
  return devices;
}

hotspot_proxy::DeviceEvent ToHotspotProxyDeviceEvent(const urnet::HotspotProxyDeviceEvent& sdkEvent) {
  hotspot_proxy::DeviceEvent event;
  event.eventType = sdkEvent.event_type;
  event.notify = sdkEvent.notify;
  event.time = sdkEvent.time;
  if (sdkEvent.device) {
    event.deviceId = sdkEvent.device->device_id;
    event.displayName = sdkEvent.device->display_name;
    event.address = sdkEvent.device->address;
    event.firstSeenTime = sdkEvent.device->first_seen_time;
  }
  // the sdk's link and tag, which it names for the device when it gives none
  event.link = sdkEvent.link;
  event.notificationTag = sdkEvent.notification_tag;
  if (!event.deviceId.empty()) {
    if (event.link.empty()) event.link = urnet::hotspotProxyDeviceLink(event.deviceId);
    if (event.notificationTag.empty()) {
      event.notificationTag = urnet::hotspotProxyDeviceNotificationTag(event.deviceId);
    }
  }
  return event;
}

}  // namespace

SdkHost::HotspotProxyReading SdkHost::ReadHotspotProxy() {
  return ReadOnMain<HotspotProxyReading>("ReadHotspotProxy", [&]() -> HotspotProxyReading {
    HotspotProxyReading reading;
    // no device: nothing reaches the proxy, and the sheet says to connect
    if (!device_) return reading;
    try {
      std::optional<urnet::HotspotProxyStatus> status;
      if (proxyVc_) {
        // the controller's copy: no rpc, and the moment its devices are from
        status = proxyVc_->getStatus();
        reading.devices = ToHotspotProxyDevices(*proxyVc_);
      }
      if (!status) status = device_->getHotspotProxyStatus();
      if (status) reading.status = ToHotspotProxyStatus(*status);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] reading the hotspot proxy failed: %s\n", e.what());
      return HotspotProxyReading{};
    }
    return reading;
  });
}

void SdkHost::SetHotspotProxyEnabled(bool enabled) {
  RunHotspotProxyDevicesAction(enabled ? "turned on" : "turned off",
                               [enabled](const urnet::ProxyViewController& vc) {
                                 vc.setEnabled(enabled);
                               });
}

void SdkHost::RegenerateHotspotProxyCredentials() {
  RunHotspotProxyDevicesAction("new credentials", [](const urnet::ProxyViewController& vc) {
    vc.regenerateCredentials();
  });
}

void SdkHost::SetHotspotProxyDevicesShown(bool shown) {
  // the devices in the main loop's copy of the last read go with the sheet;
  // the status stays, for a read the next show answers from it
  if (!shown) {
    auto kept = mainReads_.Get<HotspotProxyReading>("ReadHotspotProxy", signInEpoch_.load());
    kept.devices.reset();
    KeepOnMain<HotspotProxyReading>("ReadHotspotProxy", kept);
  }
  // The open's listener and the close take the device's state lock, which a
  // command keeps through its rpc: behind the commands, as the presentation's
  // controllers.
  RunCommand(
      ConnectCommandQueue::Kind::Device,
      [this, shown] {
        std::scoped_lock lock(mutex_);
        proxyDevicesShown_ = shown;
        if (shown) {
          OpenHotspotProxyDevicesLocked();
        } else {
          CloseHotspotProxyDevicesLocked();
        }
      },
      [this, shown] {
        // The controller's seed came before its listener was added, so the
        // sheet reads it, or no controller with no device. Told from here, the
        // event lands once this command has settled and the read is fresh.
        if (shown) EmitDrawerEvent(DrawerEvent::HotspotProxyDevices);
      });
}

void SdkHost::OpenHotspotProxyDevicesLocked() {
  if (!proxyDevicesShown_ || !presentationActive_ || !device_ || proxyVc_) return;
  proxyVc_ = device_->openProxyViewController();
  proxyDevicesSub_.emplace(proxyVc_->addProxyDevicesListener(
      [this] { EmitDrawerEvent(DrawerEvent::HotspotProxyDevices); }));
  // the usage too, about once a second while a device moves data
  proxyVc_->start();
}

void SdkHost::CloseHotspotProxyDevicesLocked() {
  // the listener goes first, so nothing fires for a controller being closed
  proxyDevicesSub_.reset();
  if (proxyVc_ && device_) device_->closeProxyViewController(*proxyVc_);
  proxyVc_.reset();
}

void SdkHost::RunHotspotProxyDevicesAction(
    const char* what, std::function<void(const urnet::ProxyViewController&)> action) {
  // The controller's actions return at once, but mutex_ waits for a command's
  // rpc: on the command queue, after the commands made before it, never on the
  // main loop.
  RunCommand(ConnectCommandQueue::Kind::Device, [this, what, action = std::move(action)] {
    std::scoped_lock lock(mutex_);
    if (!proxyVc_) {
      g_warning("hotspot proxy: dropping %s with no controller", what);
      return;
    }
    try {
      action(*proxyVc_);
      // never the device: an address on the hotspot is not logged
      g_message("hotspot proxy: %s", what);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] hotspot proxy %s failed: %s\n", what, e.what());
    }
  });
}

void SdkHost::DisconnectHotspotProxyDevice(const std::string& deviceId) {
  RunHotspotProxyDevicesAction("a disconnect", [deviceId](const urnet::ProxyViewController& vc) {
    vc.disconnectDevice(deviceId);
  });
}

void SdkHost::AllowHotspotProxyDevice(const std::string& deviceId) {
  RunHotspotProxyDevicesAction("an allow", [deviceId](const urnet::ProxyViewController& vc) {
    vc.allowDevice(deviceId);
  });
}

void SdkHost::SetHotspotProxyDeviceLabel(const std::string& deviceId, const std::string& label) {
  RunHotspotProxyDevicesAction("a device name", [deviceId, label](const urnet::ProxyViewController& vc) {
    vc.setDeviceLabel(deviceId, label);
  });
}

bool SdkHost::IsHotspotProxyDevicesLink(const std::string& link) {
  try {
    return urnet::parseHotspotProxyDevicesLink(link).has_value();
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[sdk] parseHotspotProxyDevicesLink failed: %s\n", e.what());
    return false;
  }
}

void SdkHost::OpenHotspotProxyLink(const std::string& link) {
  RunHotspotProxyDevicesAction("a link opened", [link](const urnet::ProxyViewController& vc) {
    vc.openLink(link);
  });
}

void SdkHost::SetHotspotProxySystemNotificationsAllowed(bool allowed) {
  RunHotspotProxyDevicesAction(
      allowed ? "notifications allowed" : "notifications blocked",
      [allowed](const urnet::ProxyViewController& vc) { vc.setSystemNotificationsAllowed(allowed); });
}

void SdkHost::SetHotspotProxyNotifyOnJoin(bool notifyOnJoin) {
  RunHotspotProxyDevicesAction(notifyOnJoin ? "join notifications on" : "join notifications off",
                               [notifyOnJoin](const urnet::ProxyViewController& vc) {
                                 vc.setNotifyOnJoin(notifyOnJoin);
                               });
}

void SdkHost::BindHotspotProxyDeviceEventsLocked() {
  // Never a reason to fail the start it rides on: a throw leaves the joins
  // unnotified. One listener per device, dropped with subs_ at its teardown,
  // so a join is told once.
  try {
    subs_.push_back(device_->addHotspotProxyDeviceEventListener(
        [this](std::optional<urnet::HotspotProxyDeviceEvent> event) {
          if (event && onHotspotProxyDeviceEvent_) {
            onHotspotProxyDeviceEvent_(ToHotspotProxyDeviceEvent(*event));
          }
        }));
  } catch (const std::exception& e) {
    g_warning("sdkhost: the hotspot proxy device listener could not be added: %s", e.what());
  }
}

void SdkHost::ReconcileProvider(const char* reason, bool userInitiated, bool settingsChanged) {
  std::scoped_lock lock(mutex_);
  ReconcileProviderLocked(reason, userInitiated, settingsChanged);
}

void SdkHost::ReconcileProvider(const char* reason, const ctl::StatusReply& polled) {
  std::scoped_lock lock(mutex_);
  ReconcileProviderLocked(reason, /*userInitiated=*/false, /*settingsChanged=*/false, &polled);
}

// A provider-only device runs on the network space it was built from. Once a
// saved value changes that space, start_provider goes out again and the daemon
// replaces the device (ctl::SameProviderDevice): otherwise a user in China who
// saves DoH servers that work there keeps a provider on the old ones, which may
// never reach the API, until it happens to restart. Posted, so the save's own
// outcome renders first and the daemon's device build never runs inside the
// caller's save.
void SdkHost::ReconcileProviderAfterSpaceChange(const char* reason) {
  // posted, then queued behind the commands: the reconcile takes mutex_ and
  // asks the daemon, never on the main loop
  PostToMain([this, reason] {
    RunCommand(ConnectCommandQueue::Kind::Device, [this, reason] {
      ReconcileProvider(reason, /*userInitiated=*/true, /*settingsChanged=*/true);
    });
  });
}

bool SdkHost::ProviderRuns() { return hasDevice() || daemonProviderRunning_.load(); }

void SdkHost::ReconcileProviderLocked(const char* reason, bool userInitiated,
                                      bool settingsChanged, const ctl::StatusReply* polled) {
  if (!localState_ || providerReconcileClosed_) return;
  // An owed sign-out first (SignOut.hpp): nothing below starts while it is owed.
  SettleSignOutLocked(reason, userInitiated);
  // The health poll runs this on the main loop, which answers the published
  // stored sign-in and never reads it (StoredSignIn). With none published for
  // this sign-in nothing is decided: the next call asks again.
  const StoredSignIn stored = StoredSignInLocked();
  if (!stored.known) return;
  const std::string& clientJwt = stored.byClientJwt;
  const std::string& instanceId = stored.instanceId;
  // Signed out, nothing provides: a provider the daemon still runs for this
  // user (a sign-out it missed) is stopped like any mode that does not
  // provide. signedOut_ first: the stored jwt outlives a sign-out until its
  // queued logout tail clears the local state.
  const bool signedIn = !signedOut_.load() && !clientJwt.empty() && !instanceId.empty();
  const std::string mode = signedIn ? localState_->getProvideControlMode() : std::string("never");
  const provide::ControlMode controlMode = provide::ControlModeFrom(mode);
  // A mode that does not provide asks the daemon nothing once nothing is known
  // to run. The first call after launch still asks once: a provider an earlier
  // run left behind under another mode must be stopped.
  if (!provide::ProviderRuns(controlMode, /*connected=*/false) && providerStateKnown_ &&
      !daemonProviderRunning_.load()) {
    return;
  }
  if (userInitiated) providerBackoff_.NoteSuccess();

  // The caller's reply stands in for a read only with no device bound: one
  // read before a start that bound a device would drop that device below.
  std::string statusError;
  const std::optional<ctl::StatusReply> status =
      polled && !device_ ? std::optional<ctl::StatusReply>(*polled) : control_.Status(&statusError);
  if (!status) return;  // unreachable: Connect reports that, and the next poll asks again
  providerStateKnown_ = true;

  if (device_) {
    // A live tunnel session's device is the provider. One in flux is decided
    // on the next call.
    const bool live = status->tunnel_state == ctl::TunnelState::Up && status->rpc_pinned &&
                      deviceControlGeneration_ == control_.SessionGeneration();
    if (live || status->tunnel_state == ctl::TunnelState::Starting ||
        status->tunnel_state == ctl::TunnelState::Stopping) {
      return;
    }
    // Bound to a session the daemon no longer runs (a Disconnect's stop_tunnel,
    // a protective teardown, a service restart): the same staleness rule
    // StartTunnelLocked applies at 2a, so the pages stop folding on it.
    g_message("provide: the bound device is stale (daemon tunnel_state=%s); dropping it",
              ctl::ToString(status->tunnel_state));
    TeardownDeviceLocked();
    RestoreApiAuthorizationLocked();
    EmitDrawerEvent(DrawerEvent::DeviceLifecycle);
    PublishConnectReading();
  }
  NoteDaemonProviderLocked(*status);

  const provide::DisconnectedStep step =
      provide::DisconnectedProviderStep(mode, ctl::ProviderFactsFrom(*status), settingsChanged);
  if (step == provide::DisconnectedStep::None) return;
  const int64_t nowMillis = g_get_monotonic_time() / 1000;
  if (!providerBackoff_.Allows(nowMillis)) return;

  if (step == provide::DisconnectedStep::Start) {
    // A sign-out the daemon has not done yet holds every start: the device
    // would run beside, or after, what the account that left still runs.
    if (signOut_.Owed()) {
      g_warning("provide: not starting the provider (%s): a sign-out is still owed to the "
                "daemon",
                reason);
      return;
    }
    ctl::StartProviderRequest request;
    request.by_jwt = clientJwt;
    request.instance_id = instanceId;
    request.app_version = kAppVersion;
    try {
      if (networkSpace_) request.network_space_json = networkSpace_->toJson();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "[sdk] network space toJson failed: %s\n", e.what());
    }
    request.provide_mode = mode;
    // The mirror BindRemoteDeviceLocked seeds a tunnel session's device from.
    if (auto settings = localState_->getProviderTransportSettings(); settings) {
      request.provider_transport_settings_json = nlohmann::json(*settings).dump();
    }
    ctl::StatusReply after;
    std::string error;
    std::string code;
    if (control_.StartProvider(request, &after, &error, &code)) {
      providerBackoff_.NoteSuccess();
      NoteDaemonProviderLocked(after);
      g_message("provide: providing without a tunnel (%s, mode %s)", reason,
                provide::ToString(controlMode));
      return;
    }
    providerBackoff_.NoteFailure(nowMillis);
    g_warning("provide: the provider could not run without a tunnel (%s, code=%s): %s; "
              "trying again in %llds",
              reason, code.empty() ? "none" : code.c_str(),
              error.empty() ? "no detail" : error.c_str(),
              static_cast<long long>(providerBackoff_.DelayMillis() / 1000));
    return;
  }

  // Apply and Stop are both set_provide: the daemon applies a mode that
  // provides while disconnected to the running device and retires it for one
  // that does not.
  std::string error;
  if (control_.SetProvide(mode, &error)) {
    providerBackoff_.NoteSuccess();
    if (const auto after = control_.Status()) NoteDaemonProviderLocked(*after);
    g_message("provide: %s the provider without a tunnel (%s, mode %s)",
              step == provide::DisconnectedStep::Stop ? "stopped" : "re-moded", reason,
              provide::ToString(controlMode));
    return;
  }
  providerBackoff_.NoteFailure(nowMillis);
  g_warning("provide: set_provide failed (%s): %s; trying again in %llds", reason,
            error.empty() ? "no detail" : error.c_str(),
            static_cast<long long>(providerBackoff_.DelayMillis() / 1000));
}

void SdkHost::FollowDaemonNetworkCountry(const ctl::StatusReply& status) {
  // Another user's session: the daemon names nothing of it, this included.
  const std::string countryCode = status.redacted ? std::string() : status.network_country_code;
  if (countryCode == followedNetworkCountry_) return;
  followedNetworkCountry_ = countryCode;
  urnet::setNetworkCountryCode(countryCode);
  g_message("sdkhost: network country = \"%s\" (urnetworkd)", countryCode.c_str());
}

bool SdkHost::RequestLogUpload(const std::string& feedbackId) {
  // Everything from here runs on logUploadAsk_, never on the main loop: the
  // session read under mutex_ (a connect command holds it across its rpc), the
  // round trip to urnetworkd, this app's files, and the old path's device rpc.
  // It all ran in the send's completion on the main loop and froze the window
  // while urnetworkd did not answer (monitor alert 220).
  return logUploadAsk_.Start([this, feedbackId] {
    logupload::DaemonAnswer answer = logupload::DaemonAnswer::NotTaken;
    logupload::GuiStep step = logupload::GuiStep::Skip;
    std::string carrier;
    std::string error;
    std::string code;
    int64_t uploadId = 0;
    size_t guiLogFileCount = 0;
    std::string threw;
    // An escaping exception on a worker thread is std::terminate.
    try {
      // The request start_provider sends, so a daemon with no device builds
      // the same one (client jwt, instance id, app version, the active network
      // space).
      ctl::UploadLogsRequest request;
      request.feedback_id = feedbackId;
      bool haveSession = false;
      {
        std::scoped_lock lock(mutex_);
        if (localState_) {
          haveSession = true;
          // off the main loop a read now (StoredSignIn)
          const StoredSignIn stored = StoredSignInLocked();
          request.by_jwt = stored.byClientJwt;
          request.instance_id = stored.instanceId;
          request.app_version = kAppVersion;
          try {
            if (networkSpace_) request.network_space_json = networkSpace_->toJson();
          } catch (const std::exception& e) {
            std::fprintf(stderr, "[sdk] network space toJson failed: %s\n", e.what());
          }
        }
      }
      if (haveSession) {
        // This process's own log files ride with the request, by descriptor:
        // the daemon may not read this user's home, and opens no path a client
        // names. Closed when this scope ends; the daemon holds its own once the
        // frame is sent.
        const logupload::PassedLogFiles guiLogFiles = OpenGuiLogFiles();
        guiLogFileCount = guiLogFiles.Size();
        if (control_.UploadLogs(request, guiLogFiles, &carrier, &error, &code, &uploadId)) {
          answer = logupload::DaemonAnswer::Accepted;
        } else if (code == ctl::kCodeLogUploadBusy) {
          answer = logupload::DaemonAnswer::Busy;
        }
      }
      if (answer == logupload::DaemonAnswer::NotTaken) {
        // The old path for a daemon that did not take it: the DeviceRemote's
        // UploadLogs while one is bound. A synchronous device rpc, so under
        // the host's lock (LockedDevice), as the Developer page's reads are:
        // no teardown releases the device meanwhile.
        std::unique_lock<std::mutex> deviceLock;
        urnet::DeviceRemote* const device = LockedDevice(deviceLock);
        step = logupload::GuiStepAfterDaemon(answer, device != nullptr && deviceBound_.load());
        if (step == logupload::GuiStep::DeviceRemote) {
          device->uploadLogs(feedbackId, [](std::optional<urnet::UploadLogsResult> result,
                                            std::optional<std::string> err) {
            // Failure is silent BY DESIGN here and only here: the feedback
            // itself WAS accepted, so telling the user their report failed
            // would be false. Log-only; no widget touch, so no marshal.
            if (err.has_value()) {
              g_warning("support: uploadLogs transport failure: %s", err->c_str());
            } else if (result && result->error) {
              g_warning("support: uploadLogs failed: %s", result->error->message.c_str());
            }
          });
        }
      } else {
        step = logupload::GuiStepAfterDaemon(answer, false);
      }
    } catch (const std::exception& e) {
      // the device rpc can throw synchronously (C-call failure), as can the
      // ask before it
      threw = e.what();
    } catch (...) {
      threw = "unknown exception";
    }
    PostToMain([this, answer, step, carrier, error, code, uploadId, guiLogFileCount, threw] {
      if (answer == logupload::DaemonAnswer::Accepted) {
        // its outcome comes through status (FollowDaemonLogUpload)
        pendingLogUploadId_ = uploadId;
        g_message("support: urnetworkd took the log upload (%s device), with %zu of this app's "
                  "log files",
                  carrier.c_str(), guiLogFileCount);
        return;
      }
      if (answer == logupload::DaemonAnswer::Busy) {
        g_message("support: urnetworkd is uploading its logs for an earlier feedback already");
        return;
      }
      if (error == ctl::kErrorUnknownVerb) {
        g_message("support: the system service predates upload_logs; the logs go up only "
                  "through a connected tunnel");
      } else {
        g_warning("support: urnetworkd did not upload its logs (code=%s): %s",
                  code.empty() ? "none" : code.c_str(),
                  error.empty() ? "no detail" : error.c_str());
      }
      if (!threw.empty()) {
        g_warning("support: the log upload threw: %s", threw.c_str());
      } else if (step == logupload::GuiStep::Skip) {
        g_message("support: skipping log upload (the system service did not take it and no "
                  "device is bound)");
      }
    });
  });
}

void SdkHost::FollowDaemonLogUpload(const ctl::StatusReply& status) {
  // Another user's session: the daemon names nothing of it, this included.
  if (status.redacted) return;
  const std::optional<logupload::FlightState> outcome = logupload::CompletionFor(
      pendingLogUploadId_, status.log_upload_id,
      logupload::FlightStateFromString(status.log_upload_state));
  if (!outcome) return;
  pendingLogUploadId_ = 0;
  // Logged, never shown: the feedback itself was accepted.
  if (*outcome == logupload::FlightState::Uploaded) {
    g_message("support: urnetworkd uploaded its logs (%s device)",
              status.log_upload_carrier.c_str());
  } else {
    g_warning("support: urnetworkd's log upload ended %s (%s device)",
              status.log_upload_state.c_str(), status.log_upload_carrier.c_str());
  }
}

void SdkHost::FollowDaemonExtenderReset(const ctl::StatusReply& status) {
  if (!owedExtenderReset_.Owed()) return;
  // A reset in flight answers for itself, and its answer replaces what is owed;
  // until it is done this waits for the next poll.
  bool expected = false;
  if (!extenderResetBusy_.compare_exchange_strong(expected, true)) return;
  std::optional<ctl::ResetExtendersRequest> request = owedExtenderReset_.TakeIfSettled(status);
  if (!request) {
    extenderResetBusy_.store(false);
    return;
  }
  std::scoped_lock lock(extenderResetWorkerMutex_);
  // As in ResetExtenders: the previous worker may still be joinable.
  if (extenderResetWorker_.joinable()) extenderResetWorker_.join();
  extenderResetWorker_ = std::thread([this, request = std::move(*request)] {
    // Sent once and as taken, which asks for no dialog: a refusal (another
    // user's live session, or a check that would need a dialog) drops it, the
    // answer never makes it owed again, and the daemon's next import applies
    // the reset.
    try {
      bool daemonReset = false;
      std::string error;
      std::string code;
      if (control_.ResetExtenders(request, &daemonReset, &error, &code)) {
        g_message("extender: reset %s sent again after the bring-up; urnetworkd %s",
                  request.extender_reset_id.c_str(),
                  daemonReset ? "reset the space it holds"
                              : "holds no space to reset, or reset it already");
      } else {
        g_message("extender: reset %s sent again after the bring-up was refused without a "
                  "dialog (code=%s): %s; dropped, and the next tunnel or provider start "
                  "applies it",
                  request.extender_reset_id.c_str(), code.empty() ? "none" : code.c_str(),
                  error.empty() ? "no detail" : error.c_str());
      }
    } catch (const std::exception& e) {
      g_warning("extender: sending the reset again threw: %s", e.what());
    } catch (...) {
      g_warning("extender: sending the reset again threw");
    }
    extenderResetBusy_.store(false);
  });
}

void SdkHost::NoteDaemonProviderLocked(const ctl::StatusReply& status) {
  // A redacted status names nothing of ours.
  const bool running = status.provider_running && !status.redacted;
  const int64_t tier = running ? status.provider_mode : 0;
  const bool networkKey = running && status.provider_network_key;
  const int64_t clientCount = running ? status.provider_client_count : -1;
  // The peers it discovers with no session, which a session's
  // PeerViewController would list: filtered as that controller filters them
  // (connected and providing). A daemon from before the field sends none, and
  // an unreadable list reads as none: the peer lists then stay unavailable, as
  // they were, and the count stands alone.
  std::optional<urnet::NetworkPeerList> peers;
  if (running && !status.provider_network_peers_json.empty()) {
    try {
      peers = ConnectablePeers(nlohmann::json::parse(status.provider_network_peers_json)
                                   .get<urnet::NetworkPeerList>());
    } catch (const std::exception& e) {
      static std::atomic<bool> logged{false};
      if (!logged.exchange(true)) {
        g_warning("provide: the daemon's provider network peers could not be read: %s",
                  e.what());
      }
    }
  }
  const bool peersChanged =
      peers.has_value() != daemonProviderPeers_.has_value() ||
      (peers && !SamePeerRows(*peers, *daemonProviderPeers_));
  // the same peers stay in the order they are shown in
  if (peersChanged) daemonProviderPeers_ = std::move(peers);
  bool changed = daemonProviderRunning_.exchange(running) != running;
  changed = daemonProviderMode_.exchange(tier) != tier || changed;
  changed = daemonProviderNetworkKey_.exchange(networkKey) != networkKey || changed;
  const bool countChanged = daemonProviderClientCount_.exchange(clientCount) != clientCount;
  changed = countChanged || changed;
  if (changed) PublishStats();
  // the peers line and lists read both (ConnectedProvidePeers, ConnectedPeerCount)
  if (peersChanged || countChanged) EmitDrawerEvent(DrawerEvent::Peers);
}

// DeviceRemote teardown without touching the stored auth or the daemon:
// Logout adds the auth clear + stop_tunnel; the guest upgrade only swaps the
// device. Caller holds mutex_.
// ---- the device-rpc bind watchdog ------------------------------------------
// Everything else about the mTLS pairing fails LOUDLY: a malformed PEM throws
// out of setRpcServer on whichever side sees it, a missing pin is refused by
// ControlClient before a DeviceRemote is built, and a hostport the daemon did
// not honour shows up as a mismatched echoed port. The one case with no
// synchronous signal at all is a well-formed but MISMATCHED pair — two
// different generate calls. Both ends bind, both dial, the handshake fails at
// connect time, nothing throws, and every screen simply stays empty forever.
// This is the detector for that, and only that.

// The watchdog's source, removed unless it has fired already: a fired one
// removed itself, and its id may name another source by now.
void SdkHost::RemoveRpcBindWatchLocked() {
  if (rpcBindWatchId_ != 0 && rpcBindWatchId_ != rpcBindFiredId_.load()) {
    g_source_remove(rpcBindWatchId_);
  }
  rpcBindWatchId_ = 0;
}

void SdkHost::ArmRpcBindWatchdogLocked() {
  RemoveRpcBindWatchLocked();
  rpcBindWatchGeneration_ = rpcSessionGeneration_.load();
  rpcBindWatchId_ = g_timeout_add_seconds(
      kRpcBindDeadlineSeconds,
      [](gpointer data) -> gboolean {
        auto* self = static_cast<SdkHost*>(data);
        // The deadline's reads, teardown, stop_tunnel and keyring forget run on
        // the command queue, behind the commands: on the main loop they waited
        // on mutex_ and the device's lock that a queued connect holds.
        self->rpcBindFiredId_.store(g_source_get_id(g_main_current_source()));
        self->RunCommand(ConnectCommandQueue::Kind::Device, [self] { self->OnRpcBindDeadline(); });
        return G_SOURCE_REMOVE;
      },
      this);
}

void SdkHost::CancelRpcBindWatchdogLocked() {
  RemoveRpcBindWatchLocked();
  // Anything already queued against this session — the timeout that has
  // already fired and is waiting on mutex_, the remote-change marshal — is
  // stale from here on and must not act on the NEXT session.
  ++rpcSessionGeneration_;
}

void SdkHost::OnRpcBindDeadline() {
  std::string syncError;
  {
    std::scoped_lock lock(mutex_);
    // A newer session owns rpcBindWatchId_ now; leave its watchdog alone.
    if (rpcBindWatchGeneration_ != rpcSessionGeneration_.load()) return;
    rpcBindWatchId_ = 0;  // this source removed itself when it fired
    if (!device_) return;
    if (ReadGuarded<bool>(
            "device getRemoteConnected", [&] { return device_->getRemoteConnected(); },
            false)) {
      return;  // it came up; nothing to do
    }
    syncError = ReadGuarded<std::string>(
        "device getSyncError", [&] { return device_->getSyncError(); }, std::string());
  }

  // Never render as "empty": name the failure and tear the half-session down.
  //
  // THE LINK IS RE-ESTABLISHED, THE TUNNEL NEVER STOPPED (owner rule
  // 2026-12-16; connect/CODESTYLE.md "Restarts the app starts on its own keep
  // traffic held"). Losing the link between this app and its service is not the
  // user's stop. The daemon's session goes on carrying (its destination was set
  // before its first packet), so the app drops its half and starts again: a
  // fresh start over the live session, which the daemon holds through
  // (TunnelHost::RunStart). This used to stop the daemon's tunnel, which lifted
  // the floor and, with the kill switch off, sent the user's traffic back to the
  // ordinary route.
  std::string message =
      "the local connection to the URnetwork system service never came up; reconnecting it";
  if (!syncError.empty()) message += ": " + syncError;
  g_warning("sdkhost: %s", message.c_str());
  {
    std::scoped_lock lock(mutex_);
    lastTunnelError_ = message;
    TeardownDeviceLocked();
    RestoreApiAuthorizationLocked();
  }
  // The material is bound to nothing now; remembering it could only produce a
  // reattach that mismatches again. TeardownDeviceLocked above has already
  // dropped the unwritten record, so this is only about a record from an
  // EARLIER session that is equally not what is running.
  ForgetRpcSession();
  PublishConnectReading();
  EmitDrawerEvent(DrawerEvent::DeviceLifecycle);
  // Bounded: a pair that never agrees is a build mismatch, which another start
  // will not fix. Past the bound the daemon's session keeps carrying without
  // this app, the window says why, and the user's Connect tries again (or the
  // tray's force-off ends it).
  if (rpcRebinds_.load() >= kMaxRpcRebinds) {
    g_warning("sdkhost: the service link did not come up after %d tries; the service keeps "
              "the connection running without this app",
              kMaxRpcRebinds);
    return;
  }
  ++rpcRebinds_;
  const std::optional<urnet::ConnectLocation> location = SelectedLocation();
  if (StartTunnel("re-establish the service link", location, ctl::Prompt::Never) !=
      TunnelStartResult::Started) {
    return;
  }
  if (IsBestAvailableSelected(location)) {
    ConnectBestAvailableNow();
  } else {
    ConnectNow(location);
  }
}

void SdkHost::TeardownDeviceLocked() {
  CancelRpcBindWatchdogLocked();
  rpcHostPort_.clear();
  // The session this armed record describes is over before it was ever
  // committed. Dropping it here is what stops a torn-down pairing from being
  // written by a late remote_connected edge — CancelRpcBindWatchdogLocked bumps
  // the generation, so such an edge returns early, but the record must not
  // outlive the device either way.
  unsavedSession_.reset();
  ClosePresentationLocked();
  subs_.clear();
  // the slow-internet feed goes with its device: nothing shows until another binds
  ClearTransportDelay();
  // and so does the client limit hold, with its notice
  ClearClientLimit();
  // a device list opened on this device moves to the Api while the device is
  // still the one it was opened on, so the sheet keeps a list
  ReopenManageDevicesOffDeviceLocked();
  // close() actually stops the remote's rpc connection, sync loop and view
  // controllers; reset() alone only releases the handle (urnet_release),
  // leaking them on every logout. The daemon's DeviceLocal, tun and IoLoop
  // are NOT touched here — stopping the tunnel is an explicit stop_tunnel on
  // the control channel, decided by the caller.
  deviceBound_.store(false);
  // the Top 200 claim lets go of the device first; a claim step on its way goes on
  if (device_) {
    if (const auto claim = FleetClaim()) claim->clearDevice();
  }
  if (device_ && desktop_) desktop_->setDevice(urnet::Device());
  if (device_) { device_->close(); device_.reset(); }
  provideHasNetworkKey_.store(false);
  // with no device the split screens are the stored rules' again, read anew
  // (a sign-out wiped them first)
  ReopenStoredSplitTunnelLocked();
  // and the Advanced panel is the saved settings'
  OpenAdvancedPanelLocked();
}

void SdkHost::RestoreApiAuthorizationLocked() {
  if (!networkSpace_ || !api_ || !localState_) return;
  // installing a stored sign-in drops the store its token is renewed in; there is
  // no device to name it again
  const bool stored = !StoredSignInLocked().byJwt.empty();
  if (!OnMainLoop()) {
    networkSpace_->restoreApiAuthorization();
    if (stored) api_->setNetworkCredentialStore(*localState_);
    return;
  }
  // a stale device the health poll drops on the main loop: the sdk reads the
  // stored sign-in, which the main loop never waits for (StoredSignIn). A
  // sign-out, or a device that started meanwhile, has its own credential.
  storedSignInReader_.Post([this, stored, epoch = signInEpoch_.load()] {
    std::scoped_lock lock(mutex_);
    if (epoch != signInEpoch_.load() || signedOut_.load() || device_ || !networkSpace_) return;
    networkSpace_->restoreApiAuthorization();
    if (stored) api_->setNetworkCredentialStore(*localState_);
  });
}

void SdkHost::Shutdown() {
  std::scoped_lock lock(mutex_);
  // quit brings the daemon's tunnel down like Logout does, but leaves the
  // stored auth untouched: next launch signs straight back in. see the
  // header comment — quit-as-logout destroyed guest accounts. Before the
  // device's teardown, as Disconnect does: its view controller closes are rpcs
  // to the daemon's device, and the machine's network does not wait on them.
  control_.StopTunnel();
  TeardownDeviceLocked();
  // nothing draws the split screens or the Advanced panel after a quit
  CloseSplitTunnelLocked();
  CloseAdvancedPanelLocked();
  // a report not sent yet is sent after the next start
  CloseCrashReportVc();
  // The daemon's DeviceLocal (and its pinned listener with it) is gone, so the
  // remembered session can no longer be attached to by anything.
  ForgetRpcSession();
  // stop_tunnel retires the provider-only device as well: quitting stops
  // providing, exactly as it stops the tunnel, and nothing restarts it.
  providerReconcileClosed_ = true;
  daemonProviderRunning_.store(false);
  daemonProviderMode_.store(0);
  daemonProviderNetworkKey_.store(false);
  daemonProviderClientCount_.store(-1);
  daemonProviderPeers_.reset();
  DropDaemonProviderStatsLocked();
}

void SdkHost::ShutdownOffMainLoop(std::function<void()> done) {
  if (shutdownWorker_.joinable()) return;
  shutdownWorker_ = std::thread([this, done = std::move(done)] {
    // an escaping exception on a worker thread is std::terminate
    try {
      Shutdown();
    } catch (const std::exception& e) {
      g_warning("sdkhost: the quit's teardown threw: %s", e.what());
    } catch (...) {
      g_warning("sdkhost: the quit's teardown threw");
    }
    if (done) PostToMain(done);
  });
}

void SdkHost::EndSidecar(std::function<void()> done) {
  if (sidecarEnder_.joinable()) return;
  sidecarEnder_ = std::thread([desktop = desktop_, done = std::move(done)] {
    try {
      // the host first, which lets go of what runs here
      if (desktop) {
        const auto told = std::make_shared<std::promise<void>>();
        desktop->close([told](std::optional<urnet::SidecarResult>, std::optional<std::string>) {
          told->set_value();
        });
        told->get_future().wait_for(std::chrono::seconds(2));
      }
      if (!urnet::closeSidecarInApp(urnet::SidecarInAppCloseMillis)) {
        g_warning("sdkhost: the sidecar did not end in time; the end of the process ends it");
      }
    } catch (const std::exception& e) {
      g_warning("sdkhost: ending the sidecar threw: %s", e.what());
    } catch (...) {
      g_warning("sdkhost: ending the sidecar threw");
    }
    if (done) PostToMain(done);
  });
}

bool SdkHost::QuitLosesEnclave() {
  try {
    return urnet::quitLosesEnclave();
  } catch (const std::exception& e) {
    g_warning("sdkhost: whether quitting loses an enclave threw: %s", e.what());
  }
  return false;
}

bool SdkHost::QuitStopsMail() {
  try {
    return urnet::quitStopsMail();
  } catch (const std::exception& e) {
    g_warning("sdkhost: whether quitting stops a mail threw: %s", e.what());
  }
  return false;
}

urnet::DeviceRemote* SdkHost::LockedDevice(std::unique_lock<std::mutex>& lock) {
  lock = std::unique_lock<std::mutex>(mutex_);
  if (!device_ || deviceControlGeneration_ != control_.SessionGeneration()) {
    lock.unlock();
    return nullptr;
  }
  return &*device_;
}

// See the contract in the header. On the main loop it ends the session for
// the app at once: a second sign-out is refused, the row click still settling
// is dropped, no connect is admitted (apple 5c174fda), and the app reads
// signed out. The rest closes the device, asks the daemon and logs the local
// credentials out (LogoutNow), so it runs on the command queue behind the
// commands already queued: the leaving account's disconnects reach the daemon
// first, and the main loop never waits on the device's lock or the daemon
// (apple 9e5468cb; APPLE_FIXES.md, the device close at sign-out).
void SdkHost::Logout() {
  // A sign-in the client limit refused, or whose client step failed, belongs
  // to whoever is leaving: nothing is left to register again.
  {
    std::scoped_lock refusedLock(refusedSignInMutex_);
    refusedSignIn_.reset();
    pendingClientStep_.reset();
  }
  // ...and so does a sign-up waiting to resume
  {
    std::scoped_lock signUpLock(pendingSignUpMutex_);
    pendingSignUp_.reset();
  }
  // A sign-out already under way, or done, is this one: nothing is torn down
  // twice, and a second one never reaches the account signed in next.
  uint64_t authEpoch = 0;
  {
    std::scoped_lock authLock(authStateMutex_);
    if (signedOut_.load() && !authAttemptSinceLogout_) {
      // what asked for it has its answer, at once or as the one under way ends
      if (desktop_ && !commands_.SigningOut()) desktop_->signedOut();
      return;
    }
    signedOut_.store(true);
    authAttemptSinceLogout_ = false;
    authEpoch = signInEpoch_.fetch_add(1) + 1;
    // the main loop's reads of the stored sign-in answer none from here, and
    // no read made before the wipe shows (StoredSignIn)
    HoldStoredSignIn();
  }
  // the sidecar closes at once, and stays closed until somebody signs in
  if (desktop_) desktop_->beginSignOut();
  // The tray menu's network rows go with the account. Their own lock, never
  // mutex_, so this does not wait on a command.
  CloseNetworkMenu();
  // ...and so does Settings' earnings email controller, on its own leaf lock
  CloseAccountPreferences();
  // A second logout can retire an attempt started while this tail runs,
  // without scheduling another tail that could reach a later account.
  if (commands_.SigningOut()) {
    if (onAuth_) onAuth_(false, authEpoch);
    return;
  }
  // a row click still settling belongs to the leaving account (main loop)
  CancelRowConnect("sign-out");
  // so does a crypto payment saved on this device: its controller ends, and
  // the saved invoice and the remembered method are cleared (main loop)
  cryptoInvoice_->SignOut();
  // From here no connect is admitted, and the leaving account's queued
  // connects are skipped while its disconnects still run; a reading taken
  // before this is never handed on as the next account's. The fence ends
  // with the device, when LogoutNow has run: the next sign-in's commands
  // carry the new generation and are never blocked by it.
  commands_.BeginSignOut();
  RunCommand(
      ConnectCommandQueue::Kind::Disconnect, [this] { LogoutNow(); },
      [this] {
        commands_.EndSignOut();
        EndStoredSignInHold();
      });
  if (onAuth_) onAuth_(false, authEpoch);
}

namespace {
// Past the sdk's own 2 s bound for its sign-out: LogoutNow's local half runs at
// the latest this long after it starts the server half.
constexpr auto kServerSignOutWait = std::chrono::milliseconds(2500);
// NoteAbandonedClient keeps this many, the newest.
constexpr size_t kMaxAbandonedClientIds = 16;
}  // namespace

void SdkHost::NoteAbandonedClient(const std::optional<std::string>& clientId) {
  if (!clientId || clientId->empty()) return;
  std::scoped_lock authLock(authStateMutex_);
  if (abandonedClientIds_.size() >= kMaxAbandonedClientIds) {
    abandonedClientIds_.erase(abandonedClientIds_.begin());
  }
  abandonedClientIds_.push_back(*clientId);
}

void SdkHost::RemoveAbandonedClientLocked(const std::optional<std::string>& clientId) {
  // requires mutex_. Best effort: the answer is only logged.
  if (!api_ || !clientId || clientId->empty()) return;
  try {
    urnet::RemoveNetworkClientArgs args;
    args.client_id = *clientId;
    api_->removeNetworkClient(args, [id = *clientId](std::optional<urnet::RemoveNetworkClientResult> result,
                                                     std::optional<std::string> err) {
      if (err) {
        g_message("sdkhost: sign-in: the abandoned client %s was not removed: %s", id.c_str(),
                  err->c_str());
      } else if (result && result->error) {
        g_message("sdkhost: sign-in: the abandoned client %s was not removed: %s", id.c_str(),
                  result->error->message.c_str());
      }
    });
  } catch (const std::exception& e) {
    g_warning("sdkhost: sign-in: removing the abandoned client failed: %s", e.what());
  }
}

void SdkHost::ServerSignOutLocked() {
  // requires mutex_, on the worker; the sdk answers on its own thread, which
  // takes no lock of ours
  if (!api_) return;
  std::vector<std::string> abandoned;
  {
    std::scoped_lock authLock(authStateMutex_);
    abandoned.swap(abandonedClientIds_);
  }
  for (const auto& clientId : abandoned) RemoveAbandonedClientLocked(clientId);
  auto answered = std::make_shared<std::promise<void>>();
  std::future<void> answer = answered->get_future();
  auto once = std::make_shared<std::once_flag>();
  try {
    api_->signOut([answered, once](urnet::SessionSignOutResult, std::optional<std::string> err) {
      if (err) g_message("sdkhost: sign-out: the server sign-out answered: %s", err->c_str());
      std::call_once(*once, [&answered] { answered->set_value(); });
    });
  } catch (const std::exception& e) {
    g_warning("sdkhost: sign-out: the server sign-out did not start: %s", e.what());
    return;
  }
  if (answer.wait_for(kServerSignOutWait) != std::future_status::ready) {
    g_warning("sdkhost: sign-out: the server sign-out did not answer within %lld ms; the local "
              "sign-out goes on",
              static_cast<long long>(kServerSignOutWait.count()));
  }
}

void SdkHost::LogoutNow() {
  // A sign-in method being added belongs to the account that is leaving: its
  // return, if it still comes, must not add it to the next account signed in.
  // Answered "superseded by ..." (bridge::IsSuperseded), so its sheet settles
  // quietly, and outside mutex_, which it takes.
  CancelPendingAddSignIn("superseded by signing out");
  // So is a wallet's signature still asked for (a coldkey connect, a payout
  // consent): its slot would otherwise take the next sign-in's proof first
  // (bridge::RouteSignature), and its session a late return. Answered the same
  // way, outside mutex_; a challenge still being fetched for it opens no tab.
  std::function<void(WalletSignature)> signDone;
  std::function<void(AuthResult)> authDone;
  std::function<void(AuthResult)> createDone;
  {
    std::scoped_lock lock(mutex_);
    const uint64_t authEpoch = signInEpoch_.load();
    if (account_sign_in::EpochOf(walletAuthEpoch_) < authEpoch) {
      authDone = std::move(walletAuthDone_);
      walletAuthDone_ = nullptr;
    }
    if (account_sign_in::EpochOf(pendingWalletAuthEpoch_) < authEpoch) {
      createDone = std::move(walletCreateDone_);
      walletCreateDone_ = nullptr;
    }
    signDone = std::move(walletSignDone_);
    walletSignDone_ = nullptr;
    if (signDone) walletFlows_.Begin();
  }
  if (authDone) authDone({false, false, "superseded by signing out"});
  if (createDone) createDone({false, false, "superseded by signing out"});
  if (signDone) {
    if (auto session = wallet_.bittensorSession()) {
      // a proof already accepted stays accepted; anything later is refused
      if (session->state() != urnet::BittensorWalletStateSigned) session->cancel();
    }
    WalletSignature out;
    out.error = "superseded by signing out";
    signDone(std::move(out));
  }
  // (the row click, the fence and signedOut_, which keeps a posted
  // reconcile, the health poll or a Connect from starting anything for the
  // account that is leaving, were done on the main loop, in Logout)
  std::scoped_lock lock(mutex_);
  const uint64_t authEpoch = signInEpoch_.load();
  if (account_sign_in::EpochOf(pendingWalletAuthEpoch_) < authEpoch) pendingWalletAuth_.reset();
  // so are sign-in flows left unfinished before this session (an sso identity
  // with no network, an instant account never confirmed): they belong to no
  // account, and the next sign-in starts clean (Windows' Logout drops them too)
  if (account_sign_in::EpochOf(pendingSsoAuthEpoch_) < authEpoch) {
    pendingSsoAuth_ = false;
    pendingSsoType_.clear();
    pendingSsoJwt_.clear();
  }
  if (pendingInstantAuthEpoch_ < authEpoch) pendingInstantJwt_.reset();
  // The server half before the local credentials, which clear the network
  // credential it needs: the sdk removes this device's client and revokes the
  // session, within its own 2 s bound, and the wait ends at kServerSignOutWait,
  // so an offline sign-out still ends.
  ServerSignOutLocked();
  // The local credentials next, because nothing can hold them up: the app is
  // signed out on disk even if it is ended while the daemon is asked below.
  try {
    if (localState_) localState_->logout();
  } catch (const std::exception&) {
    g_warning("sdkhost: local logout could not persist");
  }
  hasClientJwt_.store(false);
  // the wipe, read here for the main loop's reads, ends the sign-out's hold
  // on them (StoredSignIn)
  ReadStoredSignInNow(/*wipe=*/true);
  // and the credential the api attaches to its calls, which the next sign-in's
  // own calls would otherwise carry until it installs its own
  if (api_) api_->setByJwt("");
  if (desktop_) desktop_->signedOut();
  if (events_) events_->NewSession();  // the next sign-in is a new session
  TeardownDeviceLocked();
  // The daemon as Quit stops it (Shutdown), owed until it has (SignOut.hpp). A
  // person asked, so at once rather than at the backoff's pace. It used to be a
  // best-effort stop_tunnel: "an unreachable daemon has nothing running for
  // us" holds when the daemon is not running, not when its socket, its hello
  // or polkit fails while it still runs the account's tunnel or provider.
  signOutBackoff_.NoteSuccess();
  const signout::Delivery delivery = signOut_.Begin(SignOutDaemonLocked());
  if (delivery == signout::Delivery::Delivered) {
    g_message("sdkhost: sign-out: the daemon runs nothing of the account that signed out");
  } else {
    signOutBackoff_.NoteFailure(g_get_monotonic_time() / 1000);
    g_warning("sdkhost: sign-out: %s; the sign-out stays owed to the daemon, which is told "
              "as soon as it can be, and nothing starts until it has been",
              signout::ToString(delivery));
  }
  ForgetRpcSession();
  // stop_tunnel retired the provider-only device too; nothing provides for a
  // signed-out app.
  daemonProviderRunning_.store(false);
  daemonProviderMode_.store(0);
  daemonProviderNetworkKey_.store(false);
  daemonProviderClientCount_.store(-1);
  daemonProviderPeers_.reset();
  DropDaemonProviderStatsLocked();
  providerStateKnown_ = false;
  providerBackoff_.NoteSuccess();
  EmitDrawerEvent(DrawerEvent::DeviceLifecycle);  // drawer falls back to empty states
}

signout::Daemon SdkHost::SignOutDaemonLocked() {
  // requires mutex_, across the calls the delivery makes
  signout::Daemon daemon;
  daemon.reach = [this] {
    std::string error;
    const bool reached = control_.EnsureSession(&error) == DaemonSessionState::Ok;
    if (!reached) {
      g_warning("sdkhost: sign-out: the daemon session is not usable: %s",
                error.empty() ? "no detail" : error.c_str());
    }
    return reached;
  };
  daemon.otherUsersSession = [this]() -> std::optional<bool> {
    std::string error;
    const std::optional<ctl::StatusReply> status = control_.Status(&error);
    if (!status) {
      g_warning("sdkhost: sign-out: the daemon did not answer `status`: %s",
                error.empty() ? "no detail" : error.c_str());
      return std::nullopt;
    }
    return status->redacted;
  };
  daemon.send = [this](signout::Request request) {
    switch (request) {
      case signout::Request::StopTunnel: {
        std::string error;
        if (control_.StopTunnel(&error)) return true;
        g_warning("sdkhost: sign-out: stop_tunnel failed: %s",
                  error.empty() ? "no detail" : error.c_str());
        return false;
      }
      case signout::Request::Logout: {
        // The account's space, which the daemon's devices ran in. The space
        // outlives the sign-out, so a delivery after a relaunch names it too.
        std::string spaceJson;
        try {
          if (networkSpace_) spaceJson = networkSpace_->toJson();
        } catch (const std::exception& e) {
          g_warning("sdkhost: sign-out: the network space could not be read: %s", e.what());
          return false;
        }
        std::string error;
        std::string code;
        switch (control_.Logout(spaceJson, &error, &code)) {
          case ControlClient::LogoutOutcome::Done:
            return true;
          case ControlClient::LogoutOutcome::Unsupported:
            g_warning("sdkhost: sign-out: urnetworkd predates logout, so it keeps the device "
                      "identity it made; update it to clear it");
            return true;
          case ControlClient::LogoutOutcome::Failed:
            // Another user's session is live (a daemon in group mode does not
            // redact the status): what the daemon keeps is theirs now, and
            // there is nothing of this user's to clear, as when the status
            // says so first.
            if (code == ctl::kCodeAuthNotTunnelOwner) {
              g_message("sdkhost: sign-out: another user's session is live; the daemon cleared "
                        "nothing of it");
              return true;
            }
            break;
        }
        g_warning("sdkhost: sign-out: logout failed: %s%s%s",
                  error.empty() ? "no detail" : error.c_str(), code.empty() ? "" : " ",
                  code.c_str());
        return false;
      }
    }
    return false;
  };
  return daemon;
}

void SdkHost::SettleSignOutLocked(const char* reason, bool userInitiated) {
  if (!signOut_.Owed()) return;
  const int64_t nowMillis = g_get_monotonic_time() / 1000;
  if (userInitiated) signOutBackoff_.NoteSuccess();
  if (!signOutBackoff_.Allows(nowMillis)) return;
  const signout::Delivery delivery = signOut_.Settle(SignOutDaemonLocked());
  if (delivery == signout::Delivery::Delivered) {
    signOutBackoff_.NoteSuccess();
    g_message("sdkhost: the owed sign-out is delivered (%s)", reason);
    return;
  }
  signOutBackoff_.NoteFailure(nowMillis);
  g_warning("sdkhost: the sign-out is still owed (%s): %s; nothing starts until it is "
            "delivered, next try in %llds",
            reason, signout::ToString(delivery),
            static_cast<long long>(signOutBackoff_.DelayMillis() / 1000));
}

signout::Marker SdkHost::SignOutMarker() {
  signout::Marker marker;
  marker.read = [] { return g_file_test(SignOutOwedPath().c_str(), G_FILE_TEST_EXISTS) != 0; };
  marker.write = [](bool owed) {
    const std::string path = SignOutOwedPath();
    if (!owed) {
      // One left behind is delivered again at the next launch, which stops
      // what this user runs then; said, as that is the one way it can surprise.
      if (g_remove(path.c_str()) != 0 && errno != ENOENT) {
        g_warning("sdkhost: sign-out: the owed marker could not be removed: %s",
                  g_strerror(errno));
      }
      return;
    }
    std::ofstream file(path, std::ios::trunc);
    file << "a sign-out the URnetwork system service has not done yet\n";
    if (!file) g_warning("sdkhost: sign-out: the owed marker could not be written");
  };
  return marker;
}

}  // namespace urnw
