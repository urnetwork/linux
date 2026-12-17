// Compiled with the actual SdkHost methods ProviderSheetRegression.py extracts:
// the provider-locations sheet's calls, which it makes on the main loop (the
// selection read back, a row tap, the globe's wheel, a row's remove, and the
// sdk's stay on a row, its location and the current location's pin, connect
// EXTENDER.md K10), and the command queue's RunCommand, over the real
// ConnectCommandQueue and a fake sdk.
// A view controller over three providers west to east hands the selection of a
// removed provider to the nearest one west of it (else east); the device's
// removal is an rpc that waits while the daemon holds its answer. mutex_ and
// the daemon tell when the main loop waits on them, and nothing else's waits.
//
// Each call is made on the main loop once while a command holds mutex_ (a
// barrier, not a sleep), and the remove once more while the daemon holds the
// removal's answer: it must answer, and the reads must answer the controller's
// selection and stay. Then the effects: the controller took the calls in
// the order made, the daemon took the removals in that order, and the removed
// selection was handed on. The 30 s bounds only end a run that does neither.
// SPDX-License-Identifier: MPL-2.0
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "ConnectCommandQueue.hpp"
#include "MainRead.hpp"

// What the main loop waits on, told to the test's main thread. Only the main
// loop's waits count, never the command worker's.
struct Watch {
  std::mutex lock;
  std::condition_variable changed;
  std::thread::id mainLoop;
  int mutexWaiting = 0;
  int rpcWaiting = 0;
  bool done = false;
  bool answered = false;

  void Reset(std::thread::id thread) {
    std::lock_guard<std::mutex> guard(lock);
    mainLoop = thread;
    mutexWaiting = 0;
    rpcWaiting = 0;
    done = false;
    answered = false;
  }
  bool OnMainLoop() {
    std::lock_guard<std::mutex> guard(lock);
    return mainLoop == std::this_thread::get_id();
  }
  void Count(int& counter, int delta) {
    {
      std::lock_guard<std::mutex> guard(lock);
      if (mainLoop != std::this_thread::get_id()) return;
      counter += delta;
    }
    changed.notify_all();
  }
};
Watch watch;

// The command worker's results, run on the test's main thread at the end.
std::mutex postedLock;
std::deque<std::function<void()>> posted;
void PostToMain(std::function<void()> apply) {
  std::lock_guard<std::mutex> guard(postedLock);
  posted.push_back(std::move(apply));
}

namespace urnet {
// The daemon's side of a removal: it takes them in order, and holds its
// answer while held.
struct Daemon {
  std::mutex lock;
  std::condition_variable changed;
  bool held = false;
  std::vector<std::string> removed;

  void Hold() {
    std::lock_guard<std::mutex> guard(lock);
    held = true;
  }
  void Release() {
    {
      std::lock_guard<std::mutex> guard(lock);
      held = false;
    }
    changed.notify_all();
  }
  void Remove(const std::string& clientId) {
    std::unique_lock<std::mutex> guard(lock);
    removed.push_back(clientId);
    if (held) {
      guard.unlock();
      watch.Count(watch.rpcWaiting, 1);
      guard.lock();
      changed.wait(guard, [&] { return !held; });
      guard.unlock();
      watch.Count(watch.rpcWaiting, -1);
      guard.lock();
    }
    changed.notify_all();
  }
  bool WaitRemoved(size_t count) {
    std::unique_lock<std::mutex> guard(lock);
    return changed.wait_for(guard, std::chrono::seconds(30),
                            [&] { return count <= removed.size(); });
  }
};

// DeviceRemote.RemoveConnectedProvider: an rpc to the daemon.
class DeviceRemote {
 public:
  explicit DeviceRemote(std::shared_ptr<Daemon> daemon) : daemon_(std::move(daemon)) {}
  void removeConnectedProvider(const std::string& clientId) const { daemon_->Remove(clientId); }

 private:
  std::shared_ptr<Daemon> daemon_;
};

// What a provider row shows for "Stay on this exit", and the location a stay
// connects to, as the generated urnetwork_sdk.hpp names them.
struct StayOnExit {
  std::string State;
  std::string ExtenderIp;
};
struct ConnectLocation {
  std::string name;
  std::string extender_ip;
};

// The view controller's window and selection, the extender a stay on the
// selected row pins, and the one the current location's stay pins.
struct ProviderWindow {
  std::mutex lock;
  std::vector<std::string> wheel;
  std::string selected;
  std::string extenderIp;
  std::string pinnedExtenderIp;
  std::vector<std::string> calls;
};

class ProviderLocationsViewController {
 public:
  ProviderLocationsViewController(std::shared_ptr<ProviderWindow> window,
                                  std::shared_ptr<Daemon> daemon)
      : window_(std::move(window)), daemon_(std::move(daemon)) {}
  ProviderLocationsViewController(const ProviderLocationsViewController&) = delete;
  ProviderLocationsViewController& operator=(const ProviderLocationsViewController&) = delete;

  std::string getSelectedClientId() const {
    std::lock_guard<std::mutex> guard(window_->lock);
    return window_->selected;
  }
  // the stay, decided from the window and the device's getters, which answer
  // at once: the selected row offers it through its extender, any provider of
  // the window has a location to stay on, and the current location's pin
  std::optional<StayOnExit> getStayOnExit(const std::string& clientId) const {
    std::lock_guard<std::mutex> guard(window_->lock);
    if (clientId != window_->selected) return StayOnExit{"none", ""};
    return StayOnExit{"offer", window_->extenderIp};
  }
  std::optional<ConnectLocation> getStayOnExitLocation(const std::string& clientId) const {
    std::lock_guard<std::mutex> guard(window_->lock);
    for (const std::string& provider : window_->wheel) {
      if (provider == clientId) return ConnectLocation{"stay " + clientId, window_->extenderIp};
    }
    return std::nullopt;
  }
  std::string getStayingExtenderIp() const {
    std::lock_guard<std::mutex> guard(window_->lock);
    return window_->pinnedExtenderIp;
  }
  void setSelectedClientId(const std::string& clientId) const {
    std::lock_guard<std::mutex> guard(window_->lock);
    window_->calls.push_back("select " + clientId);
    window_->selected = clientId;
  }
  void stepSelection(int64_t steps) const {
    std::lock_guard<std::mutex> guard(window_->lock);
    window_->calls.push_back("step " + std::to_string(steps));
    const int64_t count = static_cast<int64_t>(window_->wheel.size());
    for (int64_t index = 0; index < count; ++index) {
      if (window_->wheel[index] != window_->selected) continue;
      int64_t next = index + steps;
      if (next < 0) next = 0;
      if (count <= next) next = count - 1;
      window_->selected = window_->wheel[next];
      return;
    }
  }
  // the selection moves up front, then the device's rpc, then the window
  // drops the provider
  void removeProvider(const std::string& clientId) const {
    {
      std::lock_guard<std::mutex> guard(window_->lock);
      window_->calls.push_back("remove " + clientId);
      if (window_->selected == clientId) {
        std::string next;
        for (size_t index = 0; index < window_->wheel.size(); ++index) {
          if (window_->wheel[index] != clientId) continue;
          if (0 < index) {
            next = window_->wheel[index - 1];
          } else if (index + 1 < window_->wheel.size()) {
            next = window_->wheel[index + 1];
          }
        }
        window_->selected = next;
      }
    }
    daemon_->Remove(clientId);
    std::lock_guard<std::mutex> guard(window_->lock);
    for (auto it = window_->wheel.begin(); it != window_->wheel.end(); ++it) {
      if (*it == clientId) {
        window_->wheel.erase(it);
        break;
      }
    }
  }

 private:
  std::shared_ptr<ProviderWindow> window_;
  std::shared_ptr<Daemon> daemon_;
};
}  // namespace urnet

namespace urnw {

// mutex_ as a command holds it: a std::mutex, as ReadOnMain's try_lock needs,
// that tells when the main loop waits to take it.
struct SessionMutex : std::mutex {
  void lock() {
    if (try_lock()) return;
    watch.Count(watch.mutexWaiting, 1);
    std::mutex::lock();
    watch.Count(watch.mutexWaiting, -1);
  }
};

struct ConnectReading {};

class SdkHost {
 public:
  void RemoveConnectedProvider(const std::string& clientId);
  std::string SelectedProviderClientId();
  void SetSelectedProviderClientId(const std::string& clientId);
  void StepProviderSelection(int steps);
  std::optional<urnet::StayOnExit> StayOnExitOf(const std::string& clientId);
  std::optional<urnet::ConnectLocation> StayOnExitLocation(const std::string& clientId);
  std::string StayingExtenderIp();
  bool CommandsBusy() const { return commands_.Busy(); }

  std::shared_ptr<urnet::ProviderLocationsViewController> ProviderLocationsController();
  bool RunCommand(ConnectCommandQueue::Kind kind, std::function<void()> work,
                  std::function<void()> apply = nullptr);
  template <typename T>
  T ReadOnMain(const char* key, const std::function<T()>& readLocked);
  static bool OnMainLoop() { return watch.OnMainLoop(); }
  ConnectReading ReadConnectReading() { return ConnectReading{}; }

  SessionMutex mutex_;
  std::optional<urnet::DeviceRemote> device_;
  // @ACTUAL_MEMBERS@
  std::mutex providerLocationsMutex_;
  main_read::Snapshots mainReads_;
  std::atomic<uint64_t> signInEpoch_{0};
  ConnectReading lastCommandReading_;
  uint64_t lastCommandReadingEpoch_ = 0;
  ConnectCommandQueue commands_{[](ConnectCommandQueue::Apply apply) { PostToMain(std::move(apply)); }};
};

// @ACTUAL_METHODS@

}  // namespace urnw

using urnw::SdkHost;

template <typename T>
struct IsSharedPtr : std::false_type {};
template <typename T>
struct IsSharedPtr<std::shared_ptr<T>> : std::true_type {};

// the controller as the presentation opens it, into whatever holds it
template <typename Member, typename... Args>
void OpenController(Member& member, Args&&... args) {
  if constexpr (IsSharedPtr<Member>::value) {
    member = std::make_shared<typename Member::element_type>(std::forward<Args>(args)...);
  } else {
    member.emplace(std::forward<Args>(args)...);
  }
}

namespace {
struct Call {
  const char* name;
  std::function<bool(SdkHost&)> answers;
};

// makes the call on a new main loop and reports whether it answered, or what
// it waits on, whileHeld saying what is held meanwhile; release ends that hold
// once the call settled
bool Answers(SdkHost& host, const Call& call, const char* whileHeld,
             const std::function<void()>& release) {
  std::promise<std::thread::id> started;
  std::promise<void> go;
  std::thread mainLoop([&] {
    started.set_value(std::this_thread::get_id());
    go.get_future().wait();
    const bool ok = call.answers(host);
    {
      std::lock_guard<std::mutex> guard(watch.lock);
      watch.answered = ok;
      watch.done = true;
    }
    watch.changed.notify_all();
  });
  watch.Reset(started.get_future().get());
  go.set_value();
  bool passed = false;
  {
    std::unique_lock<std::mutex> guard(watch.lock);
    const bool settled = watch.changed.wait_for(guard, std::chrono::seconds(30), [&] {
      return watch.done || 0 < watch.mutexWaiting || 0 < watch.rpcWaiting;
    });
    if (!settled) {
      std::printf("%s: neither answered nor waited %s in 30 s\n", call.name, whileHeld);
    } else if (!watch.done && 0 < watch.mutexWaiting) {
      std::printf("%s: waits on mutex_ %s\n", call.name, whileHeld);
    } else if (!watch.done) {
      std::printf("%s: waits on the daemon's answer to its removal %s\n", call.name, whileHeld);
    } else if (!watch.answered) {
      std::printf("%s: wrong answer %s\n", call.name, whileHeld);
    } else {
      std::printf("%s: answered %s\n", call.name, whileHeld);
      passed = true;
    }
  }
  // what held it ends; a call that waited goes on and ends too
  release();
  mainLoop.join();
  return passed;
}
}  // namespace

int main() {
  auto daemon = std::make_shared<urnet::Daemon>();
  auto window = std::make_shared<urnet::ProviderWindow>();
  window->wheel = {"provider-west", "provider-middle", "provider-east"};
  window->selected = "provider-middle";
  window->extenderIp = "192.0.2.10";
  window->pinnedExtenderIp = "198.51.100.20";
  int failures = 0;
  {
    SdkHost host;
    host.device_.emplace(daemon);
    OpenController(host.providerLocationsVc_, window, daemon);

    // the sheet's calls in the order a user makes them: the selection read
    // back, a row tap, a wheel step west, the selected row's stay, its
    // location and the current location's pin, and the selected row's remove
    const std::vector<Call> commandCalls = {
        {"SelectedProviderClientId",
         [](SdkHost& h) {
           const std::string selected = h.SelectedProviderClientId();
           if (selected != "provider-middle") {
             std::printf("SelectedProviderClientId: read '%s', not the controller's 'provider-middle'\n",
                         selected.c_str());
           }
           return selected == "provider-middle";
         }},
        {"SetSelectedProviderClientId",
         [](SdkHost& h) {
           h.SetSelectedProviderClientId("provider-east");
           return true;
         }},
        {"StepProviderSelection",
         [](SdkHost& h) {
           h.StepProviderSelection(-1);
           return true;
         }},
        {"StayOnExitOf",
         [](SdkHost& h) {
           const std::optional<urnet::StayOnExit> stay = h.StayOnExitOf("provider-middle");
           return stay && stay->State == "offer" && stay->ExtenderIp == "192.0.2.10";
         }},
        {"StayOnExitLocation",
         [](SdkHost& h) {
           const std::optional<urnet::ConnectLocation> location =
               h.StayOnExitLocation("provider-middle");
           return location && location->name == "stay provider-middle" &&
                  location->extender_ip == "192.0.2.10";
         }},
        {"StayingExtenderIp", [](SdkHost& h) { return h.StayingExtenderIp() == "198.51.100.20"; }},
        {"RemoveConnectedProvider",
         [](SdkHost& h) {
           h.RemoveConnectedProvider("provider-middle");
           return true;
         }},
    };
    for (const Call& call : commandCalls) {
      std::promise<void> held;
      std::promise<void> release;
      std::thread command([&] {
        host.mutex_.std::mutex::lock();
        held.set_value();
        release.get_future().wait();
        host.mutex_.std::mutex::unlock();
      });
      held.get_future().wait();
      if (!Answers(host, call, "while a command holds mutex_", [&] { release.set_value(); })) {
        ++failures;
      }
      command.join();
    }

    // a remove while the daemon holds the answer to the removal
    daemon->Hold();
    const Call remove = {"RemoveConnectedProvider", [](SdkHost& h) {
                           h.RemoveConnectedProvider("provider-east");
                           return true;
                         }};
    if (!Answers(host, remove, "while the daemon holds the removal's answer",
                 [&] { daemon->Release(); })) {
      ++failures;
    }

    if (!daemon->WaitRemoved(2)) {
      std::printf("the removals never reached the daemon\n");
      ++failures;
    }
    // the worker's results, on this thread as the main loop; the queue is
    // joined with the host
    for (;;) {
      std::function<void()> apply;
      {
        std::lock_guard<std::mutex> guard(postedLock);
        if (posted.empty()) break;
        apply = std::move(posted.front());
        posted.pop_front();
      }
      if (apply) apply();
    }
  }

  const std::vector<std::string> wantCalls = {"select provider-east", "step -1",
                                              "remove provider-middle", "remove provider-east"};
  const std::vector<std::string> wantRemoved = {"provider-middle", "provider-east"};
  std::lock_guard<std::mutex> windowGuard(window->lock);
  if (window->calls != wantCalls) {
    std::printf("the view controller took the calls out of the order made:");
    for (const std::string& call : window->calls) std::printf(" [%s]", call.c_str());
    std::printf("\n");
    ++failures;
  }
  std::lock_guard<std::mutex> daemonGuard(daemon->lock);
  if (daemon->removed != wantRemoved) {
    std::printf("the daemon took the removals out of the order made:");
    for (const std::string& clientId : daemon->removed) std::printf(" [%s]", clientId.c_str());
    std::printf("\n");
    ++failures;
  }
  // the selected provider's remove handed the selection to the one west of it
  if (window->selected != "provider-west") {
    std::printf("the remove of the selected provider left the selection on '%s'\n",
                window->selected.c_str());
    ++failures;
  }
  return failures == 0 ? 0 : 1;
}
