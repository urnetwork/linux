// The GUI's half of its exemption from the tunnel (GuiScope.hpp).
// SPDX-License-Identifier: MPL-2.0
#include "GuiScope.hpp"

#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>

#include <gio/gio.h>
#include <glib.h>

#include "ControlClient.hpp"
#include "GuiExemption.hpp"

namespace urnw::gui_scope {
namespace {

std::string SelfUnifiedCgroup() {
  std::ifstream f("/proc/self/cgroup");
  if (!f) return std::string();
  std::stringstream text;
  text << f.rdbuf();
  return gui_exempt::UnifiedCgroupPath(text.str());
}

bool InFlatpak() { return g_file_test("/.flatpak-info", G_FILE_TEST_EXISTS); }

// The proof from inside, the check connect's resolver makes for itself
// (egress_resolver_linux.go egressSelfMarked): a socket born now reads back
// the daemon's egress mark ("URNW", Tunnel.hpp kEgressMark).
bool FreshSocketMarked() {
#if defined(__linux__)
  constexpr int kEgressMark = 0x55524e57;
  const int fd = ::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
  if (fd < 0) return false;
  int mark = 0;
  socklen_t len = sizeof(mark);
  const bool ok = ::getsockopt(fd, SOL_SOCKET, SO_MARK, &mark, &len) == 0;
  ::close(fd);
  return ok && mark == kEgressMark;
#else
  return false;
#endif
}

}  // namespace

const char* ToString(ScopeResult r) {
  switch (r) {
    case ScopeResult::Entered: return "entered";
    case ScopeResult::AlreadyThere: return "already there";
    case ScopeResult::Flatpak: return "flatpak's app scope";
    case ScopeResult::NoCgroupV2: return "no cgroup v2";
    case ScopeResult::NoManager: return "no systemd user manager";
    case ScopeResult::Timeout: return "timed out";
  }
  return "unknown";
}

ScopeResult EnterOwnScope() {
  const int64_t uid = static_cast<int64_t>(::getuid());
  const int64_t pid = static_cast<int64_t>(::getpid());
  const auto done = [](ScopeResult r, const std::string& detail) {
    std::fprintf(stderr, "[scope] %s%s%s\n", ToString(r), detail.empty() ? "" : ": ",
                 detail.c_str());
    return r;
  };
  if (InFlatpak()) return done(ScopeResult::Flatpak, SelfUnifiedCgroup());
  const std::string here = SelfUnifiedCgroup();
  if (here.empty()) return done(ScopeResult::NoCgroupV2, std::string());
  const std::string target = gui_exempt::GuiScopeCgroupPath(uid, pid);
  if (here == target) return done(ScopeResult::AlreadyThere, here);

  GError* error = nullptr;
  GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &error);
  if (bus == nullptr) {
    const std::string why = error ? error->message : "no session bus";
    if (error) g_error_free(error);
    return done(ScopeResult::NoManager, why);
  }
  // StartTransientUnit(name, mode, properties a(sv), aux a(sa(sv)))
  GVariantBuilder pids;
  g_variant_builder_init(&pids, G_VARIANT_TYPE("au"));
  g_variant_builder_add(&pids, "u", static_cast<guint32>(pid));
  GVariantBuilder properties;
  g_variant_builder_init(&properties, G_VARIANT_TYPE("a(sv)"));
  g_variant_builder_add(&properties, "(sv)", "PIDs", g_variant_builder_end(&pids));
  g_variant_builder_add(&properties, "(sv)", "Slice", g_variant_new_string(gui_exempt::kGuiSlice));
  g_variant_builder_add(&properties, "(sv)", "Description",
                        g_variant_new_string("URnetwork (the app's own traffic)"));
  GVariantBuilder aux;
  g_variant_builder_init(&aux, G_VARIANT_TYPE("a(sa(sv))"));
  const std::string unit = gui_exempt::GuiScopeUnitName(pid);
  GVariant* reply = g_dbus_connection_call_sync(
      bus, "org.freedesktop.systemd1", "/org/freedesktop/systemd1",
      "org.freedesktop.systemd1.Manager", "StartTransientUnit",
      g_variant_new("(ssa(sv)a(sa(sv)))", unit.c_str(), "fail", &properties, &aux),
      G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, kScopeWaitMillis, nullptr, &error);
  g_object_unref(bus);
  if (reply == nullptr) {
    const std::string why = error ? error->message : "StartTransientUnit failed";
    if (error) g_error_free(error);
    return done(ScopeResult::NoManager, why);
  }
  g_variant_unref(reply);
  // The job moves us; wait until the kernel says so.
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(kScopeWaitMillis);
  while (std::chrono::steady_clock::now() < deadline) {
    if (SelfUnifiedCgroup() == target) return done(ScopeResult::Entered, target);
    g_usleep(20 * 1000);
  }
  return done(ScopeResult::Timeout, SelfUnifiedCgroup());
}

struct ExemptionHolder::State {
  ControlClient client;
  std::mutex mutex;
  std::condition_variable changed;
  bool stop = false;
  bool answered = false;
  std::atomic<bool> exempt{false};
};

ExemptionHolder::ExemptionHolder() : state_(std::make_shared<State>()) {}

ExemptionHolder::~ExemptionHolder() {
  {
    std::scoped_lock lock(state_->mutex);
    state_->stop = true;
  }
  state_->changed.notify_all();
}

void ExemptionHolder::Start(const std::string& sdkVersion) {
  state_->client.SetLocalSdkVersion(sdkVersion);
  state_->client.SetRequestGuiExemption(true);
  // Detached and holding the state: a round trip in flight at exit cannot
  // hold the app open, and the process's end closes the session.
  std::thread([state = state_] {
    using Clock = std::chrono::steady_clock;
    uint64_t generation = 0;
    Clock::time_point askedAt{};
    for (;;) {
      ctl::ExemptGuiReply answer;
      const DaemonSessionState session = state->client.EnsureSession(nullptr);
      if (session == DaemonSessionState::Ok) {
        const uint64_t now = state->client.SessionGeneration();
        if (now != generation) {
          // a new session asked from its hello
          generation = now;
          askedAt = Clock::now();
          answer = state->client.LastGuiExemption();
        } else {
          answer = state->client.LastGuiExemption();
          if (!answer.exempt &&
              std::chrono::seconds(kRefusedRetrySeconds) <= Clock::now() - askedAt) {
            askedAt = Clock::now();
            answer = state->client.AskGuiExemption();
          }
        }
      }
      const bool exempt = answer.exempt && FreshSocketMarked();
      if (answer.exempt && !exempt) {
        std::fprintf(stderr, "[scope] the daemon marked %s but a fresh socket here is not "
                             "marked\n",
                     answer.cgroup.c_str());
      }
      state->exempt.store(exempt);
      std::unique_lock lock(state->mutex);
      state->answered = true;
      state->changed.notify_all();
      if (state->changed.wait_for(lock, std::chrono::seconds(kCheckSeconds),
                                  [&state] { return state->stop; })) {
        return;
      }
    }
  }).detach();
}

void ExemptionHolder::WaitForFirstAnswer(int millis) {
  std::unique_lock lock(state_->mutex);
  state_->changed.wait_for(lock, std::chrono::milliseconds(millis),
                           [this] { return state_->answered || state_->stop; });
}

bool ExemptionHolder::Exempt() const { return state_->exempt.load(); }

}  // namespace urnw::gui_scope
