// SPDX-License-Identifier: MPL-2.0
#include "ControlClient.hpp"

#include "FdPassing.hpp"

#include <fstream>
#include <sstream>

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace urnw {

namespace {

// True when THIS process's mount of the control socket's directory refers to a
// deleted inode. Flatpak binds /run/urnetwork into the sandbox at startup; when
// systemd recreates the directory the mount is left dangling and every access
// under it returns EACCES. The kernel marks such a mount with a "//deleted"
// root in /proc/self/mountinfo, which is a fact we can read rather than infer.
bool SocketMountIsStale() {
  std::ifstream mounts("/proc/self/mountinfo");
  if (!mounts) return false;
  std::string line;
  while (std::getline(mounts, line)) {
    // field 4 is the root within the filesystem, field 5 the mount point
    std::istringstream fields(line);
    std::string ignore, root, mountPoint;
    fields >> ignore >> ignore >> ignore >> root >> mountPoint;
    if (mountPoint.rfind("/run/urnetwork", 0) != 0) continue;
    if (root.find("//deleted") != std::string::npos) return true;
  }
  return false;
}

}  // namespace
namespace {

// Every verb except start_tunnel answers off a published snapshot and returns
// in microseconds, so a short bound is right for them and a long one only
// hides a wedged daemon.
constexpr time_t kReceiveTimeoutSeconds = 30;
// A SYNCHRONOUS start_tunnel covers device creation (a network round trip),
// the tun, ~35 subprocesses for routes/rules/DNS and the nftables swap. 30 s
// was not a generous bound for that, it was a restart-loop trigger. Clients
// that ask for async never wait this long — they get `starting` and poll.
constexpr time_t kStartTunnelReceiveTimeoutSeconds = 180;
// MUST EXCEED THE DAEMON'S INTERACTIVE POLKIT GUARD (kPolkitInteractiveGuardMillis
// = 120s in daemon/ControlServer.cpp). A polkit check that puts a dialog on the
// screen is answered at human speed, and the daemon deliberately waits. With the
// 30s default the client gave up first, closed the socket and re-sent -- so the
// user watched the password dialog vanish and reappear, and no interactive verb
// except start_tunnel (which already had 180s) could ever be answered. The two
// numbers are a pair: raise the daemon guard and this has to follow.
constexpr time_t kPolkitInteractiveReceiveTimeoutSeconds = 150;
constexpr time_t kSendTimeoutSeconds = 10;
constexpr size_t kMaxFrameBytes = 1 << 20;  // a reply line beyond 1 MiB is a protocol error

void SetTimeout(int fd, int kind, time_t seconds) {
  timeval tv{};
  tv.tv_sec = seconds;
  ::setsockopt(fd, SOL_SOCKET, kind, &tv, sizeof(tv));
}

// Tolerant reads off a raw reply frame, for the additive fields this half of
// the change cannot add to ControlProtocol.hpp (see the TODO on authz::). An
// absent or wrongly-typed field leaves the default, exactly like
// ctl::detail::Get — a daemon that never learned to send them must parse as
// "said nothing", never as a false verdict.
std::string FrameString(const nlohmann::json& j, const char* key) {
  if (auto it = j.find(key); it != j.end() && it->is_string()) return it->get<std::string>();
  return {};
}

bool FrameBool(const nlohmann::json& j, const char* key) {
  if (auto it = j.find(key); it != j.end() && it->is_boolean()) return it->get<bool>();
  return false;
}

}  // namespace

DaemonAuthOutcome AuthOutcomeFromCode(const std::string& code) {
  if (code.empty()) return DaemonAuthOutcome::None;
  if (code == authz::kCodeAuthDenied) return DaemonAuthOutcome::Denied;
  if (code == authz::kCodeAuthRequired || code == authz::kCodeAuthChallengeRequired) {
    return DaemonAuthOutcome::ChallengeRequired;
  }
  if (code == authz::kCodeAuthDismissed) return DaemonAuthOutcome::Dismissed;
  if (code == authz::kCodeAuthUnavailable) return DaemonAuthOutcome::Unavailable;
  if (code == authz::kCodeAuthCheckFailed) return DaemonAuthOutcome::CheckFailed;
  if (code == authz::kCodeAuthTimeout) return DaemonAuthOutcome::TimedOut;
  if (code == authz::kCodeAuthNotTunnelOwner) return DaemonAuthOutcome::NotTunnelOwner;
  // Every pre-existing kCode* lands here: not an authorization verdict, so the
  // tun/route/dns/pinning failures keep rendering their own copy.
  return DaemonAuthOutcome::None;
}

ControlClient::~ControlClient() { Close(); }

std::string ControlClient::SocketPath() {
  if (const char* env = std::getenv("URNETWORK_CONTROL_SOCKET"); env && *env) return env;
  return ctl::kControlSocketPath;
}

void ControlClient::Close() {
  std::scoped_lock lock(mutex_);
  CloseLocked();
}

void ControlClient::CloseLocked() {
  if (fd_ >= 0) {
    ::close(fd_);
    fd_ = -1;
  }
  helloOk_ = false;
  recvBuffer_.clear();
  receiveTimeoutSeconds_ = 0;
}

bool ControlClient::ConnectLocked(std::string* error) {
  CloseLocked();
  const std::string path = SocketPath();
  lastSocketPath_ = path;
  lastUnreachable_ = DaemonUnreachableReason::Other;
  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  if (path.size() >= sizeof(addr.sun_path)) {
    if (error) *error = "control socket path too long: " + path;
    return false;
  }
  std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);

  const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) {
    if (error) *error = std::string("socket: ") + std::strerror(errno);
    return false;
  }
  ::fcntl(fd, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE  // macOS: no MSG_NOSIGNAL, suppress SIGPIPE per socket
  {
    const int one = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
  }
#endif
  SetTimeout(fd, SO_RCVTIMEO, kReceiveTimeoutSeconds);
  SetTimeout(fd, SO_SNDTIMEO, kSendTimeoutSeconds);
  receiveTimeoutSeconds_ = kReceiveTimeoutSeconds;

  if (::connect(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
    const int e = errno;
    // The Unreachable causes are different problems with different fixes, and
    // EACCES is ambiguous between two of them, so it is DISAMBIGUATED by
    // measurement rather than assumed:
    //
    //   * a stale sandbox mount — inside a Flatpak, /run/urnetwork is a bind
    //     mount taken when the sandbox started. A daemon restart makes systemd
    //     recreate that directory, and this process is left holding the DELETED
    //     inode, which the kernel reports as EACCES. mountinfo says so in as
    //     many words ("/urnetwork//deleted"), so we read it instead of guessing.
    //     Measured: a perfectly healthy daemon, correct group membership, and
    //     the app still could not connect until it was relaunched — and it told
    //     the user to fix their groups, which was simply false.
    //
    //   * genuinely not permitted — the group case a fresh install lands in.
    switch (e) {
      case EACCES:
      case EPERM:
        lastUnreachable_ = SocketMountIsStale() ? DaemonUnreachableReason::StaleSandboxMount
                                                : DaemonUnreachableReason::PermissionDenied;
        break;
      case ENOENT:
      case ECONNREFUSED:
        lastUnreachable_ = DaemonUnreachableReason::SocketMissing;
        break;
      default:
        lastUnreachable_ = DaemonUnreachableReason::Other;
        break;
    }
    if (error) *error = path + ": " + std::strerror(e);
    ::close(fd);
    return false;
  }
  lastUnreachable_ = DaemonUnreachableReason::None;
  fd_ = fd;
  return true;
}

void ControlClient::SetReceiveTimeoutLocked(long seconds) {
  if (fd_ < 0 || seconds <= 0 || seconds == receiveTimeoutSeconds_) return;
  SetTimeout(fd_, SO_RCVTIMEO, static_cast<time_t>(seconds));
  receiveTimeoutSeconds_ = seconds;
}

bool ControlClient::SendAllLocked(const std::string& data, size_t* sentOut,
                                  const std::vector<int>* passFds) {
  size_t sent = 0;
  if (sentOut) *sentOut = 0;
  // The descriptors go with the first bytes that leave, and only with those.
  const std::vector<int> noFds;
  const std::vector<int>* fds = passFds != nullptr ? passFds : &noFds;
  while (sent < data.size()) {
#ifdef MSG_NOSIGNAL
    const ssize_t n = fdpass::SendWithFds(fd_, data.data() + sent, data.size() - sent,
                                          sent == 0 ? *fds : noFds, MSG_NOSIGNAL);
#else
    const ssize_t n = fdpass::SendWithFds(fd_, data.data() + sent, data.size() - sent,
                                          sent == 0 ? *fds : noFds, 0);
#endif
    if (n <= 0) {
      if (n < 0 && errno == EINTR) continue;
      return false;
    }
    sent += static_cast<size_t>(n);
    // Reported as we go, not at the end, so the count is meaningful on the
    // failure path too — "0 of 2875 bytes" and "2100 of 2875" are different
    // diagnoses of a dead socket.
    if (sentOut) *sentOut = sent;
  }
  return true;
}

// A cached fd is a memory of a connection, not a connection. urnetworkd
// restarting (a `systemctl restart`, or the installer's reinstall) closes
// every control connection, and a client that only notices at write time
// spends its one non-idempotent attempt on a socket with nothing behind it.
// That is exactly how a Connect after a daemon restart reached the daemon
// zero times and still reported "the service is not running".
bool ControlClient::SessionAliveLocked() {
  if (fd_ < 0) return false;
  pollfd pfd{};
  pfd.fd = fd_;
  pfd.events = POLLIN;
  const int n = ::poll(&pfd, 1, 0);
  if (n < 0) return errno == EINTR;  // could not tell: assume alive, the write decides
  if (n == 0) return true;           // nothing pending: alive
  if (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) return false;
  if (pfd.revents & POLLIN) {
    // Readable is ambiguous: an orderly close reads as EOF, while a future
    // daemon pushing an unsolicited event reads as data. PEEK so a real frame
    // stays queued for RoundTripLocked.
    char probe = 0;
    const ssize_t r = ::recv(fd_, &probe, 1, MSG_PEEK | MSG_DONTWAIT);
    if (r == 0) return false;  // EOF: the daemon closed on us
    if (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return false;
  }
  return true;
}

bool ControlClient::ReadLineLocked(std::string& line) {
  for (;;) {
    if (const size_t pos = recvBuffer_.find('\n'); pos != std::string::npos) {
      line = recvBuffer_.substr(0, pos);
      recvBuffer_.erase(0, pos + 1);
      return true;
    }
    if (recvBuffer_.size() > kMaxFrameBytes) return false;
    char buf[4096];
    const ssize_t n = ::recv(fd_, buf, sizeof(buf), 0);
    if (n <= 0) {
      if (n < 0 && errno == EINTR) continue;
      return false;  // EOF, timeout, or error: the caller closes + may retry
    }
    recvBuffer_.append(buf, static_cast<size_t>(n));
  }
}

std::optional<nlohmann::json> ControlClient::RoundTripLocked(const nlohmann::json& request,
                                                             int64_t id, bool* frameDelivered,
                                                             const std::vector<int>* passFds) {
  if (frameDelivered) *frameDelivered = false;
  if (fd_ < 0) return std::nullopt;
  size_t sent = 0;
  const std::string frame = ctl::EncodeFrame(request);
  const bool ok = SendAllLocked(frame, &sent, passFds);
  // A frame is one LINE (EncodeFrame ends in '\n'), so a short write cannot
  // have produced anything the daemon will decode, let alone act on. Only a
  // complete write puts the request in the daemon's hands.
  if (frameDelivered) *frameDelivered = ok;
  if (!ok) {
    std::fprintf(stderr, "[control] send failed after %zu of %zu bytes: %s\n", sent,
                 frame.size(), std::strerror(errno));
    return std::nullopt;
  }
  // Read until the reply matching our id; skip anything else (a future daemon
  // may push unsolicited events — additive, so ignore them here).
  for (;;) {
    std::string line;
    if (!ReadLineLocked(line)) return std::nullopt;
    auto frame = ctl::DecodeFrame(line);
    if (!frame) return std::nullopt;  // garbage on a trusted socket: bail out
    if (ctl::FrameId(*frame) == id) return frame;
  }
}

void ControlClient::SetLocalSdkVersion(std::string sdkVersion) {
  std::scoped_lock lock(mutex_);
  localSdkVersion_ = std::move(sdkVersion);
}

DaemonSessionState ControlClient::HelloLocked(std::string* error) {
  const int64_t id = nextId_++;
  ctl::HelloRequest hello;  // carries kControlProtocolVersion
  hello.sdk_version = localSdkVersion_;
  const auto reply =
      RoundTripLocked(ctl::MakeRequest(ctl::Verb::Hello, id, nlohmann::json(hello)), id);
  if (!reply) {
    if (error) *error = "daemon closed the connection during hello";
    CloseLocked();
    return DaemonSessionState::Unreachable;
  }
  // WHICH authority this daemon gates with, read off the raw frame because the
  // field is additive within protocol v1 and ControlProtocol.hpp is not this
  // change's to edit (see the TODO on authz::). Read on BOTH the accepting and
  // the rejecting path: a daemon that refuses our protocol has still told us
  // what it would have gated with, and the remediation copy differs.
  //
  // Absent => Group. That is not a guess, it is what a daemon predating polkit
  // gating IS, and it is the only mode whose remediation may mention groups and
  // signing out.
  {
    const std::string mode = FrameString(*reply, "auth_mode");
    lastAuthMode_ = mode == "polkit" ? DaemonAuthMode::Polkit : DaemonAuthMode::Group;
  }
  if (!ctl::ReplyOk(*reply)) {
    // Rejection direction 1: the daemon dropped support for our protocol, or
    // its SDK build differs from ours (the device RPC has no version field of
    // its own, so this is where the mismatch gets caught).
    const std::string message = ctl::ReplyError(*reply);
    if (error) *error = message.empty() ? "hello rejected" : message;
    const std::string code = ctl::ReplyCode(*reply);
    // keep the daemon's identity for the mismatch UI even on rejection
    daemonVersion_ = reply->get<ctl::HelloReply>().daemon_version;
    CloseLocked();
    if (code == ctl::kCodeClientProtocolTooOld) return DaemonSessionState::ClientTooOld;
    if (code == ctl::kCodeSdkVersionMismatch) return DaemonSessionState::SdkMismatch;
    return DaemonSessionState::Error;
  }
  const auto helloReply = reply->get<ctl::HelloReply>();
  daemonVersion_ = helloReply.daemon_version;
  // Rejection direction 2: the daemon is older than we support.
  if (!ctl::ClientAcceptsDaemonProtocol(helloReply.protocol_version)) {
    if (error) {
      *error = "daemon protocol " + std::to_string(helloReply.protocol_version) +
               " below supported minimum " + std::to_string(ctl::kMinSupportedDaemonProtocol);
    }
    CloseLocked();
    return DaemonSessionState::DaemonTooOld;
  }
  // Exact SDK build agreement, enforced from THIS side too (a daemon
  // predating the check would have accepted us above).
  if (!ctl::SdkVersionsAgree(localSdkVersion_, helloReply.sdk_version)) {
    if (error) {
      *error = "sdk build mismatch: app " +
               (localSdkVersion_.empty() ? std::string("(unset)") : localSdkVersion_) +
               " vs daemon " +
               (helloReply.sdk_version.empty() ? std::string("(unreported)")
                                               : helloReply.sdk_version);
    }
    CloseLocked();
    return DaemonSessionState::SdkMismatch;
  }
  helloOk_ = true;
  // A NEW connection is now live. Everything a caller cached against the
  // previous one — most importantly a DeviceRemote bound to a DeviceLocal
  // that died with the old daemon process — is stale from here.
  ++sessionGeneration_;
  // The GUI's exemption lives as long as the control session that asked for
  // it (the daemon detaches it when the session closes), so every new session
  // asks again: a daemon restart or a reconnect re-attaches it here.
  if (requestGuiExemption_) ExemptGuiLocked();
  return DaemonSessionState::Ok;
}

void ControlClient::ExemptGuiLocked() {
  const int64_t id = nextId_++;
  const auto reply = RoundTripLocked(
      ctl::MakeRequest(ctl::Verb::ExemptGui, id, nlohmann::json::object()), id);
  ctl::ExemptGuiReply answer;
  if (!reply) {
    answer.verdict = "no reply";
  } else if (!ctl::ReplyOk(*reply)) {
    // an older daemon: "unknown verb"; a refusal: its reason
    answer.verdict = ctl::ReplyError(*reply);
  } else {
    try {
      answer = reply->get<ctl::ExemptGuiReply>();
    } catch (const std::exception& e) {
      answer.verdict = std::string("malformed reply: ") + e.what();
    }
  }
  if (answer.exempt) {
    std::fprintf(stderr, "[control] this app's own traffic leaves outside the tunnel (%s)\n",
                 answer.cgroup.c_str());
  } else {
    std::fprintf(stderr, "[control] this app's own traffic is not exempt from the tunnel: %s\n",
                 answer.verdict.c_str());
  }
  lastGuiExemption_ = std::move(answer);
}

void ControlClient::SetRequestGuiExemption(bool request) {
  std::scoped_lock lock(mutex_);
  requestGuiExemption_ = request;
}

ctl::ExemptGuiReply ControlClient::LastGuiExemption() {
  std::scoped_lock lock(mutex_);
  return lastGuiExemption_;
}

ctl::ExemptGuiReply ControlClient::AskGuiExemption() {
  std::scoped_lock lock(mutex_);
  const uint64_t before = sessionGeneration_.load();
  if (EnsureSessionLocked(nullptr) != DaemonSessionState::Ok) {
    ctl::ExemptGuiReply none;
    none.verdict = "daemon unreachable";
    return none;
  }
  if (sessionGeneration_.load() == before || !requestGuiExemption_) ExemptGuiLocked();
  return lastGuiExemption_;
}

DaemonSessionState ControlClient::EnsureSessionLocked(std::string* error) {
  if (fd_ >= 0 && helloOk_) {
    // NOT just `fd_ >= 0 && helloOk_`. That short-circuit believed a dead
    // socket forever: after urnetworkd restarted, the next verb was written
    // into a closed connection, and for the one verb that is not re-sent
    // (start_tunnel) the Connect was lost outright — the daemon received
    // nothing at all and the UI blamed a service that was running fine.
    if (SessionAliveLocked()) {
      lastState_ = DaemonSessionState::Ok;
      return lastState_;
    }
    std::fprintf(stderr,
                 "[control] the daemon closed our control session (service restarted?); "
                 "reconnecting before the next request\n");
    CloseLocked();
  }
  if (!ConnectLocked(error)) {
    lastState_ = DaemonSessionState::Unreachable;
    return lastState_;
  }
  lastState_ = HelloLocked(error);
  return lastState_;
}

DaemonSessionState ControlClient::EnsureSession(std::string* error) {
  std::scoped_lock lock(mutex_);
  return EnsureSessionLocked(error);
}

DaemonSessionState ControlClient::LastSessionState() {
  std::scoped_lock lock(mutex_);
  return lastState_;
}

std::string ControlClient::DaemonVersion() {
  std::scoped_lock lock(mutex_);
  return daemonVersion_;
}

DaemonUnreachableReason ControlClient::LastUnreachableReason() {
  std::scoped_lock lock(mutex_);
  return lastUnreachable_;
}

std::string ControlClient::LastSocketPath() {
  std::scoped_lock lock(mutex_);
  return lastSocketPath_.empty() ? SocketPath() : lastSocketPath_;
}

DaemonAuthOutcome ControlClient::LastAuthOutcome() {
  std::scoped_lock lock(mutex_);
  return lastAuth_;
}

std::string ControlClient::LastPolkitResult() {
  std::scoped_lock lock(mutex_);
  return lastPolkitResult_;
}

DaemonAuthMode ControlClient::LastAuthMode() {
  std::scoped_lock lock(mutex_);
  return lastAuthMode_;
}

void ControlClient::ResetAuthLocked() {
  lastAuth_ = DaemonAuthOutcome::None;
  lastPolkitResult_.clear();
}

void ControlClient::NoteReplyLocked(ctl::Verb verb, const nlohmann::json& reply) {
  // The serial moves for EVERY reply, refusal or not. That is what lets a
  // caller tell "this attempt produced a verdict" from "this attempt never
  // reached the daemon and you are looking at the last one's".
  ++replySerial_;
  lastPolkitResult_ = FrameString(reply, "polkit_result");
  if (ctl::ReplyOk(reply)) {
    // A gated verb that succeeded IS an authorization: polkit said yes, or the
    // caller is uid 0, or the daemon is on the group fallback and we are a
    // member. An ungated verb (status/hello) says nothing either way.
    lastAuth_ = VerbNeedsAuthorization(verb) ? DaemonAuthOutcome::Authorized
                                             : DaemonAuthOutcome::None;
    return;
  }
  lastAuth_ = AuthOutcomeFromCode(ctl::ReplyCode(reply));
  // A dismissal is a refusal the user MADE, and it must stay silent even if the
  // daemon spells it as a plain challenge/denial with a flag rather than as its
  // own code. Only honoured on a reply that is already an authorization
  // verdict, so an unrelated failure cannot mute itself.
  if (lastAuth_ != DaemonAuthOutcome::None && FrameBool(reply, "dismissed")) {
    lastAuth_ = DaemonAuthOutcome::Dismissed;
  }
  if (lastAuth_ != DaemonAuthOutcome::None) {
    std::fprintf(stderr, "[control] %s refused on authorization (code=%s%s%s)\n",
                 ctl::ToString(verb), ctl::ReplyCode(reply).c_str(),
                 lastPolkitResult_.empty() ? "" : ", polkit_result=",
                 lastPolkitResult_.c_str());
  }
}

// The receive timeout for a verb that polkit may put a DIALOG behind. Only the
// mutating verbs use it: Status is polled at ~4 Hz and is answered without
// interaction, so giving it a 150s window would make a wedged daemon freeze the
// GUI for two and a half minutes instead of failing in thirty.
//
// In group mode nothing can prompt, so nothing changes there — this returns 0
// and CallLocked keeps the 30s default.
long ControlClient::PolkitAwareTimeoutLocked() const {
  return lastAuthMode_ == DaemonAuthMode::Polkit ? kPolkitInteractiveReceiveTimeoutSeconds : 0;
}

std::optional<nlohmann::json> ControlClient::CallLocked(ctl::Verb verb, nlohmann::json payload,
                                                        std::string* error, bool allowRetry,
                                                        long receiveTimeoutSeconds,
                                                        const std::vector<int>* passFds) {
  constexpr int kMaxAttempts = 2;
  // The previous request's verdict describes the previous request. Clearing it
  // here — before EnsureSession, so it is gone even when we never get a socket —
  // is what stops a polkit denial from one Connect being rendered under an
  // unrelated failure of the next.
  ResetAuthLocked();
  for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
    if (EnsureSessionLocked(error) != DaemonSessionState::Ok) return std::nullopt;
    SetReceiveTimeoutLocked(receiveTimeoutSeconds);
    const int64_t id = nextId_++;
    bool frameDelivered = false;
    if (auto reply = RoundTripLocked(ctl::MakeRequest(verb, id, payload), id, &frameDelivered,
                                     passFds)) {
      NoteReplyLocked(verb, *reply);
      return reply;
    }
    // Dead socket. Whether we may send it again turns on ONE question: did any
    // byte of this request reach the daemon?
    CloseLocked();
    lastState_ = DaemonSessionState::Unreachable;
    if (error) *error = "lost connection to the daemon";
    if (attempt + 1 >= kMaxAttempts) {
      std::fprintf(stderr, "[control] %s failed twice; giving up\n", ctl::ToString(verb));
      break;
    }
    if (!allowRetry && frameDelivered) {
      // It reached the daemon and went unanswered: the daemon may be acting on
      // it right now, and a duplicate start_tunnel is what used to tear a
      // half-built tunnel down and restart it. Abandon it, loudly.
      std::fprintf(stderr,
                   "[control] %s reached the daemon but it did not answer; NOT re-sending "
                   "(a duplicate would restart the bring-up)\n",
                   ctl::ToString(verb));
      break;
    }
    // The frame never landed whole, so the daemon cannot have decoded it, let
    // alone acted on it — this is not "a request that may be running", it is a
    // request that never happened. Reconnecting and sending it once is safe
    // even for start_tunnel, and NOT doing so is what turned the first Connect
    // after a daemon restart into a silent no-op with an empty daemon journal.
    std::fprintf(stderr, "[control] %s never reached the daemon; reconnecting and sending "
                         "it once\n",
                 ctl::ToString(verb));
  }
  return std::nullopt;
}

ControlClient::StartTunnelOutcome ControlClient::StartTunnelEx(
    const StartTunnelOptions& options) {
  std::scoped_lock lock(mutex_);
  // The local fail-closed validator below can refuse before a byte is sent, and
  // that path never reaches CallLocked's own reset. Without this, a refusal
  // that has nothing to do with authorization would inherit the last one's
  // verdict. The SERIAL is deliberately not bumped: no reply happened, so a
  // caller comparing it correctly concludes "no verdict from this attempt".
  ResetAuthLocked();
  StartTunnelOutcome outcome;
  ctl::StartTunnelRequest req;
  req.by_jwt = options.by_jwt;
  req.instance_id = options.instance_id;
  req.app_version = options.app_version;
  req.network_space_json = options.network_space_json;
  req.async = options.async;
  req.kill_switch = options.kill_switch;
  req.rpc_server_pem = options.rpc_server_pem;
  req.rpc_client_cert_pem = options.rpc_client_cert_pem;
  req.rpc_listen_hostport = options.rpc_listen_hostport;
  req.rpc_session_id = options.rpc_session_id;
  req.connect_location_json = options.connect_location_json;

  // ---- gate 1: refuse before the frame is built -----------------------------
  // The SAME pure validator the daemon runs, so the two halves can never
  // disagree about what a valid request is, and so a caller that forgot to
  // generate key material (or generated a handle-0 one, whose four PEM getters
  // return empty strings with NO exception) finds out here instead of getting
  // a root device RPC with no client pinning on it.
  if (const auto invalid = ctl::ValidateStartTunnelRequest(req)) {
    outcome.error = invalid->message;
    outcome.code = invalid->code == nullptr ? std::string() : std::string(invalid->code);
    // Not a transport problem, but the caller branches on LastSessionState()
    // as well as on the outcome, and leaving it at Unreachable would make the
    // UI offer "install or start the service" for what is a local refusal.
    lastState_ = DaemonSessionState::Error;
    outcome.session = lastState_;
    return outcome;
  }
  const int expectedRpcPort = ctl::RpcPortFromHostPort(options.rpc_listen_hostport);

  // NO retry (a re-sent start_tunnel used to restart the bring-up), and an
  // async request needs only the ordinary bound because the daemon answers as
  // soon as it has accepted the request.
  const auto reply = CallLocked(
      ctl::Verb::StartTunnel, ctl::WithPrompt(req, options.prompt), &outcome.error,
      /*allowRetry=*/false,
      options.async ? kReceiveTimeoutSeconds : kStartTunnelReceiveTimeoutSeconds);
  outcome.session = lastState_;
  if (!reply) return outcome;
  if (!ctl::ReplyOk(*reply)) {
    outcome.error = ctl::ReplyError(*reply);
    outcome.code = ctl::ReplyCode(*reply);
    // A start already in progress is not a session error — the daemon is
    // healthy and busy. Collapsing it into Error would make the UI offer
    // "install or start the service".
    if (outcome.code != ctl::kCodeStartInProgress) lastState_ = DaemonSessionState::Error;
    outcome.session = lastState_;
    return outcome;
  }
  // This uid now owns the tunnel: an exemption the daemon refused because
  // another uid owned it (gui_exempt::Decide) is asked for again.
  if (requestGuiExemption_ && !lastGuiExemption_.exempt) ExemptGuiLocked();
  const auto payload = reply->get<ctl::StartTunnelReply>();
  outcome.rpc_port = payload.rpc_port;
  outcome.tunnel_state = payload.tunnel_state;
  outcome.rpc_pinned = payload.rpc_pinned;
  // What the daemon says the live session IS, which on its adoption path is not
  // what we sent. See the field contract in ControlClient.hpp.
  outcome.instance_id = payload.instance_id;
  outcome.rpc_session_id = payload.rpc_session_id;

  // ---- gate 2: a synchronous start must come back PINNED --------------------
  // A daemon that predates this contract drops the three fields on parse,
  // never calls setRpcServer, and answers rpc_port=12025 with rpc_pinned
  // absent — which parses false. Refuse: do not hand the caller an outcome it
  // could build a plaintext DeviceRemote from. The port cross-check catches
  // the same peer a second way, because the GUI's draw range deliberately
  // excludes 12025.
  //
  // Only the synchronous path can be decided here. On async the reply is
  // `starting` with rpc_port=0 and pinning has not happened yet, so the caller
  // MUST make the identical check against StatusReply::rpc_pinned when the
  // tunnel reaches Up, before it constructs a DeviceRemote.
  if (payload.tunnel_state == ctl::TunnelState::Up &&
      (!payload.rpc_pinned || payload.rpc_port != expectedRpcPort)) {
    // Rendered VERBATIM by the UI (MainWindow shows LastTunnelError() when it
    // is non-empty), so these are complete sentences with a next step, not
    // codes — and never a blank.
    outcome.error =
        payload.rpc_pinned
            ? "The URnetwork system service secured the local control connection on an "
              "unexpected port. Update the service, then try again."
            : "The URnetwork system service did not secure the local control connection. "
              "Update the service, then try again.";
    outcome.code = ctl::kCodeRpcPinRequired;
    outcome.ok = false;
    // Leaving a running tunnel whose ROOT rpc listener is unauthenticated is
    // worse than no tunnel: any local process that can open a TCP socket to it
    // could drive the daemon's DeviceLocal. Tear it down on the way out, as the
    // app's own restart: the user is still connected, so their traffic stays
    // held behind the floor until a start comes up (owner rule 2026-12-16;
    // StopTunnelRequest::hold).
    //
    // That teardown is a SECOND round trip, and NoteReplyLocked would leave the
    // authorization verdict describing the stop rather than the start — which
    // is how a refused stop_tunnel could displace this security refusal with an
    // authorization sentence and hide the reason the tunnel was torn down.
    // The start's verdict (Authorized: the daemon accepted it) is what the UI
    // must keep seeing, so it is restored afterwards.
    const DaemonAuthOutcome startAuth = lastAuth_;
    std::string stopError;
    if (!StopTunnelLocked(&stopError, /*disconnect=*/false, /*hold=*/true)) {
      std::fprintf(stderr,
                   "[control] could not stop the unpinned tunnel after refusing it: %s\n",
                   stopError.c_str());
    }
    lastAuth_ = startAuth;
    lastState_ = DaemonSessionState::Error;
    outcome.session = lastState_;
    return outcome;
  }
  outcome.ok = true;
  return outcome;
}

// See the contract on the declaration (ControlClient.hpp) for the three
// deliberate divergences from StartTunnelEx. This is the client half of the
// EXPLICIT reattach door: it names a live session and re-presents nothing.
ControlClient::StartTunnelOutcome ControlClient::AttachTunnel(
    const std::string& instanceId, const std::string& rpcSessionId,
    int expectedRpcPort, ctl::Prompt prompt) {
  std::scoped_lock lock(mutex_);
  // Same reasoning as StartTunnelEx: the local validator below can refuse
  // before a byte is sent, and that path never reaches CallLocked's own reset.
  // The SERIAL is deliberately not bumped — no reply happened, so a caller
  // comparing it correctly concludes "no verdict from this attempt".
  ResetAuthLocked();
  StartTunnelOutcome outcome;
  ctl::AttachTunnelRequest req;
  req.instance_id = instanceId;
  req.rpc_session_id = rpcSessionId;

  // The SAME pure validator the daemon runs, so the two halves can never
  // disagree about what a valid attach is.
  if (const auto invalid = ctl::ValidateAttachTunnelRequest(req)) {
    outcome.error = *invalid;
    // Not a transport problem, but the caller branches on LastSessionState()
    // as well as on the outcome, and leaving it at Unreachable would make the
    // UI offer "install or start the service" for what is a local refusal.
    lastState_ = DaemonSessionState::Error;
    outcome.session = lastState_;
    return outcome;
  }

  // NO retry. An attach is idempotent in its EFFECT — it either matches the
  // live session or refuses — but re-sending one is not free: it can re-raise a
  // polkit dialog the user has already answered, which is the exact "the
  // password prompt vanished and came back" defect the interactive timeout
  // below exists to prevent. And the caller's fallback (a fresh start_tunnel)
  // is correct and cheap, so a single unanswered attempt costs a tunnel
  // rebuild, never a wedge.
  const auto reply = CallLocked(ctl::Verb::AttachTunnel, ctl::WithPrompt(req, prompt), &outcome.error,
                                /*allowRetry=*/false, PolkitAwareTimeoutLocked());
  outcome.session = lastState_;
  if (!reply) return outcome;
  if (!ctl::ReplyOk(*reply)) {
    outcome.error = ctl::ReplyError(*reply);
    outcome.code = ctl::ReplyCode(*reply);
    // DIVERGENCE 1. These two are a healthy daemon declining THIS attach, not a
    // broken session: the stored record names a session that is not the one
    // running, or the tunnel belongs to a client that still holds it. Both are
    // answered by falling back to start_tunnel, and neither may reach the UI as
    // "the service is not running".
    //
    // A third code used to be listed here, rpc_session_not_persisted, for a
    // daemon that published no session generation and so could never match an
    // attach. It is gone from the protocol, not merely unused: the daemon now
    // latches the live (instance_id, rpc_session_id) at the up edge, so the
    // state that code named cannot occur and a client branching on it would be
    // branching on nothing.
    if (outcome.code != ctl::kCodeRpcSessionMismatch &&
        outcome.code != ctl::kCodeTunnelOwnedByOtherClient) {
      lastState_ = DaemonSessionState::Error;
    }
    outcome.session = lastState_;
    return outcome;
  }
  // This uid now owns the tunnel: an exemption the daemon refused because
  // another uid owned it (gui_exempt::Decide) is asked for again.
  if (requestGuiExemption_ && !lastGuiExemption_.exempt) ExemptGuiLocked();
  const auto payload = reply->get<ctl::StartTunnelReply>();
  outcome.rpc_port = payload.rpc_port;
  outcome.tunnel_state = payload.tunnel_state;
  outcome.rpc_pinned = payload.rpc_pinned;
  outcome.instance_id = payload.instance_id;
  outcome.rpc_session_id = payload.rpc_session_id;

  // DIVERGENCE 3. The daemon must hand back the identity we named. A reply that
  // agrees to attach and then describes a DIFFERENT session is the one outcome
  // this verb must never let through: the caller would dial a listener it has
  // no way to prove is the one its stored key pins.
  if (payload.instance_id != instanceId || payload.rpc_session_id != rpcSessionId) {
    outcome.error =
        "The URnetwork system service attached a different session than the one this app "
        "asked for. Reconnect to build a new one.";
    outcome.code = ctl::kCodeRpcSessionMismatch;
    outcome.ok = false;
    // A healthy daemon that answered — see divergence 1. Do not turn this into
    // a transport state; the caller falls back to start_tunnel.
    outcome.session = lastState_;
    return outcome;
  }

  // The pinning gate, identical to the synchronous start's and for the identical
  // reason: rpc_port is an ECHO, not a discovery, so agreeing on it plus
  // rpc_pinned is the only evidence both halves mean ONE authenticated listener.
  // An attach is never async — there is nothing to bring up — so unlike
  // StartTunnelEx there is no case this cannot decide here.
  if (payload.tunnel_state != ctl::TunnelState::Up || !payload.rpc_pinned ||
      (expectedRpcPort != 0 && payload.rpc_port != expectedRpcPort)) {
    outcome.error =
        "The URnetwork system service could not hand this app back the local control "
        "connection it had. Reconnect to build a new one.";
    outcome.code = ctl::kCodeRpcPinRequired;
    outcome.ok = false;
    // DIVERGENCE 2. StartTunnelEx stops the tunnel here. This must NOT: the
    // tunnel predates this call, may be carrying traffic, and may belong to a
    // session that is working — tearing it down on the strength of a stale
    // client's failed attach would be a denial of service against its owner.
    outcome.session = lastState_;
    return outcome;
  }
  outcome.ok = true;
  return outcome;
}

bool ControlClient::SetKillSwitch(bool enabled, ctl::StatusReply* out, std::string* error) {
  std::scoped_lock lock(mutex_);
  ctl::SetKillSwitchRequest req;
  req.enabled = enabled;
  const auto reply = CallLocked(ctl::Verb::SetKillSwitch, nlohmann::json(req), error,
                                /*allowRetry=*/true, PolkitAwareTimeoutLocked());
  if (!reply) return false;
  // The status rides on BOTH the success and the failure reply: a kill switch
  // that could not be installed reports kill_switch=failed, which the UI must
  // render as its own state and never as "off".
  if (out) *out = reply->get<ctl::StatusReply>();
  if (!ctl::ReplyOk(*reply)) {
    if (error) *error = ctl::ReplyError(*reply);
    return false;
  }
  return true;
}

bool ControlClient::HoldConnect(bool hold, bool killSwitch, ctl::HoldConnectReply* out,
                                std::string* error) {
  std::scoped_lock lock(mutex_);
  ctl::HoldConnectRequest req;
  req.hold = hold;
  req.kill_switch = killSwitch;
  // Re-sent once on a dead socket: a second hold keeps the first, and a second
  // release finds nothing to release. Never interactive (VerbWantsInteraction),
  // so the ordinary receive timeout.
  const auto reply = CallLocked(ctl::Verb::HoldConnect, nlohmann::json(req), error,
                                /*allowRetry=*/true);
  if (!reply) return false;
  if (!ctl::ReplyOk(*reply)) {
    if (error) *error = ctl::ReplyError(*reply);
    return false;
  }
  if (out) {
    *out = reply->is_object() ? reply->get<ctl::HoldConnectReply>() : ctl::HoldConnectReply{};
  }
  return true;
}

bool ControlClient::StopTunnelLocked(std::string* error, bool disconnect, bool hold,
                                     ctl::Prompt prompt) {
  ctl::StopTunnelRequest request;
  request.disconnect = disconnect;
  request.hold = hold;
  if (disconnect) prompt = ctl::Prompt::Press;
  const auto reply = CallLocked(ctl::Verb::StopTunnel, ctl::WithPrompt(request, prompt), error,
                                /*allowRetry=*/true, PolkitAwareTimeoutLocked());
  if (!reply) return false;
  if (!ctl::ReplyOk(*reply)) {
    if (error) *error = ctl::ReplyError(*reply);
    return false;
  }
  return true;
}

bool ControlClient::StopTunnel(std::string* error, bool disconnect, bool hold,
                               ctl::Prompt prompt) {
  std::scoped_lock lock(mutex_);
  return StopTunnelLocked(error, disconnect, hold, prompt);
}

bool ControlClient::SetProvide(const std::string& mode, std::string* error) {
  std::scoped_lock lock(mutex_);
  ctl::SetProvideRequest req;
  req.mode = mode;
  const auto reply = CallLocked(ctl::Verb::SetProvide, ctl::WithPrompt(req, ctl::Prompt::Never), error,
                                /*allowRetry=*/true, PolkitAwareTimeoutLocked());
  if (!reply) return false;
  if (!ctl::ReplyOk(*reply)) {
    if (error) *error = ctl::ReplyError(*reply);
    return false;
  }
  return true;
}

bool ControlClient::StartProvider(const ctl::StartProviderRequest& request,
                                  ctl::StatusReply* out, std::string* error, std::string* code) {
  std::scoped_lock lock(mutex_);
  if (const auto invalid = ctl::ValidateStartProviderRequest(request)) {
    ResetAuthLocked();
    if (error) *error = invalid->message;
    if (code) *code = invalid->code == nullptr ? std::string() : std::string(invalid->code);
    return false;
  }
  // Re-sent once on a dead socket like set_provide: the daemon keeps a device
  // built from an identical request, so a duplicate only re-applies the mode.
  const auto reply = CallLocked(ctl::Verb::StartProvider, nlohmann::json(request), error,
                                /*allowRetry=*/true);
  if (!reply) return false;
  if (out && reply->is_object()) *out = reply->get<ctl::StatusReply>();
  if (!ctl::ReplyOk(*reply)) {
    if (error) *error = ctl::ReplyError(*reply);
    if (code) *code = ctl::ReplyCode(*reply);
    return false;
  }
  return true;
}

std::optional<ctl::StatusReply> ControlClient::Status(std::string* error) {
  std::scoped_lock lock(mutex_);
  const auto reply = CallLocked(ctl::Verb::Status, nlohmann::json::object(), error);
  if (!reply || !ctl::ReplyOk(*reply)) {
    if (reply && error) *error = ctl::ReplyError(*reply);
    return std::nullopt;
  }
  return reply->get<ctl::StatusReply>();
}

std::optional<ctl::ProviderStatsReply> ControlClient::ProviderStats(
    const ctl::ProviderStatsRequest& request, std::string* error) {
  std::scoped_lock lock(mutex_);
  // A read, so re-sent once on a dead socket like status.
  const auto reply = CallLocked(ctl::Verb::ProviderStats, nlohmann::json(request), error);
  if (!reply || !ctl::ReplyOk(*reply)) {
    if (reply && error) *error = ctl::ReplyError(*reply);
    return std::nullopt;
  }
  return reply->get<ctl::ProviderStatsReply>();
}

bool ControlClient::UploadLogs(const ctl::UploadLogsRequest& request,
                               const logupload::PassedLogFiles& guiLogFiles, std::string* carrier,
                               std::string* error, std::string* code, int64_t* uploadId) {
  std::scoped_lock lock(mutex_);
  if (const auto invalid = ctl::ValidateUploadLogsRequest(request)) {
    ResetAuthLocked();
    if (error) *error = invalid->message;
    if (code) *code = invalid->code == nullptr ? std::string() : std::string(invalid->code);
    return false;
  }
  // This process's own log files ride with the frame: their names in the
  // request, their descriptors attached to its bytes, in the same order.
  ctl::UploadLogsRequest withGuiLogFiles = request;
  withGuiLogFiles.gui_log_files = guiLogFiles.Names();
  const std::vector<int> guiLogFds = guiLogFiles.Fds();
  // Not re-sent once delivered: a second frame would start a second upload,
  // which the server refuses (one per network per 5 minutes). The caller falls
  // back to its own path instead. The daemon answers once it admitted the
  // upload and never raises a dialog for it, so the ordinary bound is the
  // verb's own: 0 kept whatever the last call set, up to 180 s after a
  // synchronous start_tunnel (monitor alert 220).
  const auto reply = CallLocked(ctl::Verb::UploadLogs, nlohmann::json(withGuiLogFiles), error,
                                /*allowRetry=*/false, kReceiveTimeoutSeconds, &guiLogFds);
  if (!reply) return false;
  if (!ctl::ReplyOk(*reply)) {
    if (error) *error = ctl::ReplyError(*reply);
    if (code) *code = ctl::ReplyCode(*reply);
    return false;
  }
  if (reply->is_object()) {
    const auto payload = reply->get<ctl::UploadLogsReply>();
    if (carrier) *carrier = payload.carrier;
    if (uploadId) *uploadId = payload.upload_id;
  }
  return true;
}

bool ControlClient::ResetExtenders(const ctl::ResetExtendersRequest& request, bool* reset,
                                   std::string* error, std::string* code) {
  std::scoped_lock lock(mutex_);
  if (const auto invalid = ctl::ValidateResetExtendersRequest(request)) {
    ResetAuthLocked();
    if (error) *error = *invalid;
    return false;
  }
  // Re-sent once on a dead socket: a reset the space applied already changes
  // nothing. A press, so polkit may put a dialog in front of it.
  const auto reply = CallLocked(ctl::Verb::ResetExtenders, nlohmann::json(request), error,
                                /*allowRetry=*/true, PolkitAwareTimeoutLocked());
  if (!reply) return false;
  if (!ctl::ReplyOk(*reply)) {
    if (error) *error = ctl::ReplyError(*reply);
    if (code) *code = ctl::ReplyCode(*reply);
    return false;
  }
  if (reset) *reset = reply->is_object() && reply->get<ctl::ResetExtendersReply>().reset;
  return true;
}

bool ControlClient::SetProvideExtender(bool on, std::string* error) {
  std::scoped_lock lock(mutex_);
  ctl::SetProvideExtenderRequest req;
  req.provide_extender = on;
  // Re-sent once on a dead socket like set_provide: the same value written
  // twice changes nothing.
  const auto reply = CallLocked(ctl::Verb::SetProvideExtender, nlohmann::json(req), error,
                                /*allowRetry=*/true, PolkitAwareTimeoutLocked());
  if (!reply) return false;
  if (!ctl::ReplyOk(*reply)) {
    if (error) *error = ctl::ReplyError(*reply);
    return false;
  }
  return true;
}

bool ControlClient::SetMeasurementsEnabled(bool on, std::string* error) {
  std::scoped_lock lock(mutex_);
  ctl::SetMeasurementsEnabledRequest req;
  req.measurements_enabled = on;
  // Re-sent once on a dead socket, as set_provide_extender: the same value
  // written twice changes nothing.
  const auto reply = CallLocked(ctl::Verb::SetMeasurementsEnabled, nlohmann::json(req), error,
                                /*allowRetry=*/true, PolkitAwareTimeoutLocked());
  if (!reply) return false;
  if (!ctl::ReplyOk(*reply)) {
    if (error) *error = ctl::ReplyError(*reply);
    return false;
  }
  return true;
}

bool ControlClient::SetProvideExtenderPortMapping(bool on, std::string* error) {
  std::scoped_lock lock(mutex_);
  ctl::SetProvideExtenderPortMappingRequest req;
  req.provide_extender_port_mapping = on;
  // Re-sent once on a dead socket, as set_provide_extender: the same value
  // written twice changes nothing.
  const auto reply =
      CallLocked(ctl::Verb::SetProvideExtenderPortMapping, nlohmann::json(req), error,
                 /*allowRetry=*/true, PolkitAwareTimeoutLocked());
  if (!reply) return false;
  if (!ctl::ReplyOk(*reply)) {
    if (error) *error = ctl::ReplyError(*reply);
    return false;
  }
  return true;
}

ControlClient::LogoutOutcome ControlClient::Logout(const std::string& networkSpaceJson,
                                                  std::string* error, std::string* code) {
  std::scoped_lock lock(mutex_);
  ctl::LogoutRequest req;
  req.network_space_json = networkSpaceJson;
  // Re-sent once on a dead socket like stop_tunnel: a second logout finds
  // nothing left to clear.
  const auto reply = CallLocked(ctl::Verb::Logout, nlohmann::json(req), error,
                                /*allowRetry=*/true, PolkitAwareTimeoutLocked());
  if (!reply) return LogoutOutcome::Failed;
  if (!ctl::ReplyOk(*reply)) {
    const std::string replyError = ctl::ReplyError(*reply);
    if (error) *error = replyError;
    if (code) *code = ctl::ReplyCode(*reply);
    return replyError == ctl::kErrorUnknownVerb ? LogoutOutcome::Unsupported
                                                : LogoutOutcome::Failed;
  }
  return LogoutOutcome::Done;
}

bool ControlClient::LocationOverrideAvailable(bool* available, std::string* reason) {
  std::scoped_lock lock(mutex_);
  std::string error;
  const auto reply =
      CallLocked(ctl::Verb::LocationOverrideAvailable, nlohmann::json::object(), &error);
  if (!reply || !ctl::ReplyOk(*reply)) {
    if (available) *available = false;
    if (reason) *reason = reply ? ctl::ReplyError(*reply) : error;
    return false;
  }
  const auto parsed = reply->get<ctl::LocationOverrideAvailableReply>();
  if (available) *available = parsed.available;
  if (reason) *reason = parsed.reason;
  return true;
}

bool ControlClient::LocationOverrideWrite(double lat, double lon, double accuracyM) {
  std::scoped_lock lock(mutex_);
  ctl::LocationOverrideWriteRequest req;
  req.lat = lat;
  req.lon = lon;
  req.accuracy_m = accuracyM;
  std::string error;
  const auto reply = CallLocked(ctl::Verb::LocationOverrideWrite,
                                ctl::WithPrompt(req, ctl::Prompt::Never), &error,
                                /*allowRetry=*/true, PolkitAwareTimeoutLocked());
  return reply && ctl::ReplyOk(*reply);
}

bool ControlClient::LocationOverrideClear() {
  std::scoped_lock lock(mutex_);
  std::string error;
  const auto reply =
      CallLocked(ctl::Verb::LocationOverrideClear,
                 ctl::WithPrompt(nlohmann::json::object(), ctl::Prompt::Never), &error,
                 /*allowRetry=*/true, PolkitAwareTimeoutLocked());
  return reply && ctl::ReplyOk(*reply);
}

}  // namespace urnw
