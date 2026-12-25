// Compiled with the actual SdkHost methods StoredSignInRegression.py extracts:
// ParseByJwt and StoredByJwt, which the window calls on the main loop, and,
// where the code has them, the stored sign-in's reads and publication
// (StoredSignIn in SdkHost.hpp), with ReadOnMain and the real OrderedWorker
// and ConnectCommandQueue, over a fake sdk. Its LocalState reads the stored
// sign-in under an auth lock, as the sdk's does, which a write holds through
// its sync to disk; the auth lock and mutex_ tell when the main loop waits on
// them, and a read's answer can be held after it read (a barrier).
//
// Each main-loop read is made once while a write holds the auth lock: it must
// answer, with the stored sign-in. Then the publication: a renewal shows at
// the next call; a listener is told after its read; a read that is not the
// newest never shows over a newer one, nor one of a replaced LocalState; a
// sign-in shows before anything is told; and from a sign-out, a read asked
// before it or before its wipe never shows. Barriers, not sleeps: the 30 s
// bounds only end a run that does neither.
// SPDX-License-Identifier: MPL-2.0
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

#include "ConnectCommandQueue.hpp"
#include "MainRead.hpp"
#include "OrderedWorker.hpp"

// What the main loop waits on, told to the test's thread. Only the main
// loop's waits count, never a worker's or the reader's.
struct Watch {
  std::mutex lock;
  std::condition_variable changed;
  std::thread::id mainLoop;
  int authWaiting = 0;
  int mutexWaiting = 0;
  bool done = false;
  bool answered = false;

  void Reset(std::thread::id thread) {
    std::lock_guard<std::mutex> guard(lock);
    mainLoop = thread;
    authWaiting = 0;
    mutexWaiting = 0;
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

namespace urnet {
// The claims a stored jwt carries, as the sdk parses them.
struct ByJwt {
  std::optional<std::string> NetworkId;
  std::string NetworkName;
  bool GuestMode = false;
};

// The stored sign-in on disk, and the sdk's auth lock over it: a write holds
// the lock through its sync, a read takes it. A read can hold its answer
// once it read, outside the lock, until released.
struct AuthStore {
  std::mutex lock;
  std::string byJwt;        // guarded by lock
  std::string byClientJwt;  // guarded by lock
  std::string instanceId;   // guarded by lock

  std::mutex barrierLock;
  std::condition_variable barrierChanged;
  bool holdNextAnswer = false;  // guarded by barrierLock
  bool answerHeld = false;      // guarded by barrierLock

  // a write, through its sync
  void Set(const std::string& jwt, const std::string& client, const std::string& instance) {
    std::lock_guard<std::mutex> guard(lock);
    byJwt = jwt;
    byClientJwt = client;
    instanceId = instance;
  }
  void HoldNextAnswer() {
    std::lock_guard<std::mutex> guard(barrierLock);
    holdNextAnswer = true;
  }
  bool WaitAnswerHeld() {
    std::unique_lock<std::mutex> guard(barrierLock);
    return barrierChanged.wait_for(guard, std::chrono::seconds(30), [&] { return answerHeld; });
  }
  void ReleaseAnswer() {
    {
      std::lock_guard<std::mutex> guard(barrierLock);
      answerHeld = false;
    }
    barrierChanged.notify_all();
  }
  // after a read, outside the auth lock
  void AfterRead() {
    std::unique_lock<std::mutex> guard(barrierLock);
    if (!holdNextAnswer) return;
    holdNextAnswer = false;
    answerHeld = true;
    barrierChanged.notify_all();
    barrierChanged.wait(guard, [&] { return !answerHeld; });
  }
};

// "jwt:<network id>:<network name>", visibly synthetic
inline std::optional<ByJwt> ParseFakeJwt(const std::string& jwt) {
  if (jwt.empty()) throw std::runtime_error("Not found.");
  const size_t first = jwt.find(':');
  const size_t second = jwt.find(':', first + 1);
  if (first == std::string::npos || second == std::string::npos) {
    throw std::runtime_error("decode admin JWT");
  }
  ByJwt claims;
  claims.NetworkId = jwt.substr(first + 1, second - first - 1);
  claims.NetworkName = jwt.substr(second + 1);
  return claims;
}

class LocalAuthStateSnapshot {
 public:
  LocalAuthStateSnapshot() = default;
  LocalAuthStateSnapshot(std::string jwt, std::string client, std::string instance)
      : byJwt_(std::move(jwt)), byClientJwt_(std::move(client)), instanceId_(std::move(instance)) {}
  std::string getByJwt() const { return byJwt_; }
  std::string getByClientJwt() const { return byClientJwt_; }
  std::string getInstanceId() const { return instanceId_; }
  std::optional<ByJwt> parseByJwt() const { return ParseFakeJwt(byJwt_); }
  std::optional<ByJwt> parseByClientJwt() const { return ParseFakeJwt(byClientJwt_); }

 private:
  std::string byJwt_;
  std::string byClientJwt_;
  std::string instanceId_;
};

class LocalState {
 public:
  explicit LocalState(std::shared_ptr<AuthStore> store) : store_(std::move(store)) {}
  LocalAuthStateSnapshot getAuthStateSnapshot() const {
    LocalAuthStateSnapshot snapshot;
    {
      std::unique_lock<std::mutex> guard = TakeAuthLock();
      snapshot = LocalAuthStateSnapshot(store_->byJwt, store_->byClientJwt, store_->instanceId);
    }
    store_->AfterRead();
    return snapshot;
  }
  // the reads ParseByJwt and StoredByJwt made before (the inline-read control)
  std::string getByJwt() const {
    std::unique_lock<std::mutex> guard = TakeAuthLock();
    return store_->byJwt;
  }
  std::optional<ByJwt> parseByJwt() const { return ParseFakeJwt(getByJwt()); }

 private:
  std::unique_lock<std::mutex> TakeAuthLock() const {
    std::unique_lock<std::mutex> guard(store_->lock, std::try_to_lock);
    if (!guard.owns_lock()) {
      watch.Count(watch.authWaiting, 1);
      guard.lock();
      watch.Count(watch.authWaiting, -1);
    }
    return guard;
  }
  std::shared_ptr<AuthStore> store_;
};

class AsyncLocalState {
 public:
  explicit AsyncLocalState(std::shared_ptr<AuthStore> store) : store_(std::move(store)) {}
  LocalState getLocalState() const { return LocalState(store_); }

 private:
  std::shared_ptr<AuthStore> store_;
};
}  // namespace urnet

namespace urnw {

// mutex_ as SdkHost's: a std::mutex, as ReadOnMain's try_lock needs, that
// tells when the main loop waits to take it.
struct SessionMutex : std::mutex {
  void lock() {
    if (try_lock()) return;
    watch.Count(watch.mutexWaiting, 1);
    std::mutex::lock();
    watch.Count(watch.mutexWaiting, -1);
  }
};

class SdkHost {
 public:
  std::optional<urnet::ByJwt> ParseByJwt();
  std::string StoredByJwt();
  bool CommandsBusy() const { return commands_.Busy(); }
  template <typename T>
  T ReadOnMain(const char* key, const std::function<T()>& readLocked);
  static bool OnMainLoop() { return watch.OnMainLoop(); }

  SessionMutex mutex_;
  std::optional<urnet::AsyncLocalState> asyncLocalState_;
  std::optional<urnet::LocalState> localState_;
  main_read::Snapshots mainReads_;
  std::atomic<uint64_t> signInEpoch_{0};
  ConnectCommandQueue commands_{[](ConnectCommandQueue::Apply) {}};
  // after the members its jobs never read, so the reader stops first
  // @ACTUAL_MEMBERS@
};

// @ACTUAL_METHODS@

}  // namespace urnw

using urnw::SdkHost;

namespace {

int failures = 0;

struct Call {
  const char* name;
  std::function<bool(SdkHost&)> answers;
};

// Makes the call on a new main loop and reports whether it answered, or what
// it waits on, with whileHeld saying what is held meanwhile; release ends that
// hold once the call settled.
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
      return watch.done || 0 < watch.authWaiting || 0 < watch.mutexWaiting;
    });
    if (!settled) {
      std::printf("%s: neither answered nor waited %s in 30 s\n", call.name, whileHeld);
    } else if (!watch.done && 0 < watch.authWaiting) {
      std::printf("%s: waits on the sdk's auth lock %s\n", call.name, whileHeld);
    } else if (!watch.done) {
      std::printf("%s: waits on mutex_ %s\n", call.name, whileHeld);
    } else if (!watch.answered) {
      std::printf("%s: wrong answer %s\n", call.name, whileHeld);
    } else {
      std::printf("%s: answered %s\n", call.name, whileHeld);
      passed = true;
    }
  }
  release();
  mainLoop.join();
  return passed;
}

std::string NetworkIdOf(const std::optional<urnet::ByJwt>& claims) {
  return claims && claims->NetworkId ? *claims->NetworkId : std::string("(none)");
}

#ifdef UR_STORED_SIGN_IN
// Runs `work` on a new main loop and returns when it has.
void OnMain(const std::function<void()>& work) {
  std::promise<std::thread::id> started;
  std::promise<void> go;
  std::thread mainLoop([&] {
    started.set_value(std::this_thread::get_id());
    go.get_future().wait();
    work();
  });
  watch.Reset(started.get_future().get());
  go.set_value();
  mainLoop.join();
  watch.Reset(std::thread::id());
}

// Runs `work` on a worker thread (never the main loop) and returns when it has.
void OnWorker(const std::function<void()>& work) {
  std::thread worker(work);
  worker.join();
}

void Expect(bool ok, const char* what) {
  if (ok) return;
  std::printf("%s\n", what);
  ++failures;
}

// Every read the reader was asked for before this has landed: a job of its
// own behind them (the reader runs its jobs in order).
void DrainReader(SdkHost& host) {
  std::promise<void> drained;
  host.storedSignInReader_.Post([&] { drained.set_value(); });
  if (drained.get_future().wait_for(std::chrono::seconds(30)) != std::future_status::ready) {
    std::printf("the stored sign-in's reader never drained\n");
    ++failures;
  }
}

std::string MainLoopNetworkId(SdkHost& host) {
  std::string networkId;
  OnMain([&] { networkId = NetworkIdOf(host.ParseByJwt()); });
  return networkId;
}
#endif

}  // namespace

int main() {
  auto store = std::make_shared<urnet::AuthStore>();
  store->Set("jwt:network-a:alpha", "client-a", "instance-a");
  {
    SdkHost host;
    host.asyncLocalState_.emplace(store);
    host.localState_.emplace(host.asyncLocalState_->getLocalState());
#ifdef UR_STORED_SIGN_IN
    // the launch's read (Initialize)
    host.AdoptStoredSignInLocalStateLocked();
    host.ReadStoredSignInNow();
#endif

    // The window's reads, each on the main loop while a write holds the auth
    // lock through its sync to disk.
    const Call reads[] = {
        {"ParseByJwt",
         [](SdkHost& h) {
           const std::string networkId = NetworkIdOf(h.ParseByJwt());
           if (networkId != "network-a") {
             std::printf("ParseByJwt: read network '%s', not 'network-a'\n", networkId.c_str());
           }
           return networkId == "network-a";
         }},
        {"StoredByJwt",
         [](SdkHost& h) {
           const std::string jwt = h.StoredByJwt();
           if (jwt != "jwt:network-a:alpha") {
             std::printf("StoredByJwt: read '%s'\n", jwt.c_str());
           }
           return jwt == "jwt:network-a:alpha";
         }},
#ifdef UR_STORED_SIGN_IN
        // the health poll's provider reconcile and the log upload's request
        {"StoredSignInLocked",
         [](SdkHost& h) {
           const SdkHost::StoredSignIn stored = h.StoredSignInLocked();
           return stored.known && stored.byClientJwt == "client-a" &&
                  stored.instanceId == "instance-a";
         }},
#endif
    };
    for (const Call& call : reads) {
      store->lock.lock();
      if (!Answers(host, call, "while a write holds it", [&] { store->lock.unlock(); })) {
        ++failures;
      }
#ifdef UR_STORED_SIGN_IN
      DrainReader(host);
#endif
    }

#ifdef UR_STORED_SIGN_IN
    // The publication, once the main loop's reads answer at all.
    if (failures != 0) return 1;

    // A renewal of the network's token tells nothing: the main loop's next
    // call answers it, read off the main loop after the one before.
    store->Set("jwt:network-a:alpha-renewed", "client-a", "instance-a");
    std::string jwtBefore;
    OnMain([&] { jwtBefore = host.StoredByJwt(); });
    DrainReader(host);
    std::string jwtAfter;
    OnMain([&] { jwtAfter = host.StoredByJwt(); });
    Expect(jwtBefore == "jwt:network-a:alpha" && jwtAfter == "jwt:network-a:alpha-renewed",
           "a renewal of the stored jwt does not show at the main loop's next call");

    // A listener (the device's jwt refresh) is told after its read published.
    store->Set("jwt:network-a:alpha-refreshed", "client-a2", "instance-a");
    std::string told;
    host.ReadStoredSignInOffMain([&] { told = host.PublishedStoredSignIn().byClientJwt; });
    DrainReader(host);
    Expect(told == "client-a2", "a listener is told before its read of the stored sign-in published");

    // Two reads in one sign-in: the one asked for first lands last, and never
    // shows over the newer one.
    store->HoldNextAnswer();
    OnMain([&] { host.ParseByJwt(); });  // asks a read, which reads and holds its answer
    if (!store->WaitAnswerHeld()) {
      std::printf("the main loop's read never reached the store\n");
      ++failures;
    }
    store->Set("jwt:network-a:alpha-newer", "client-a2", "instance-a");
    OnWorker([&] { host.ReadStoredSignInNow(); });
    store->ReleaseAnswer();
    DrainReader(host);
    std::string newest;
    OnMain([&] { newest = host.StoredByJwt(); });
    DrainReader(host);
    Expect(newest == "jwt:network-a:alpha-newer", "an older read shows over a newer one");

    // A replaced LocalState (another space, or the same space's new handle):
    // a read of the old one asked for before never shows.
    auto replaced = std::make_shared<urnet::AuthStore>();
    replaced->Set("jwt:network-r:replaced", "client-r", "instance-r");
    store->HoldNextAnswer();
    OnMain([&] { host.ParseByJwt(); });
    if (!store->WaitAnswerHeld()) {
      std::printf("the main loop's read of the old LocalState never reached it\n");
      ++failures;
    }
    OnWorker([&] {
      host.asyncLocalState_.emplace(replaced);
      host.localState_.emplace(host.asyncLocalState_->getLocalState());
      host.AdoptStoredSignInLocalStateLocked();
      host.ReadStoredSignInNow();
    });
    store->ReleaseAnswer();
    DrainReader(host);
    Expect(MainLoopNetworkId(host) == "network-r", "a read of a replaced LocalState shows over the new one");
    DrainReader(host);

    // A sign-in (FinishNetworkClientRegistration on the worker): its read
    // publishes before its apply tells the window, which reads it at once.
    OnWorker([&] {
      replaced->Set("jwt:network-b:beta", "client-b", "instance-b");
      host.signInEpoch_.fetch_add(1);
      host.ReadStoredSignInNow();
    });
    Expect(MainLoopNetworkId(host) == "network-b", "a sign-in's stored sign-in is not answered when it is told");
    DrainReader(host);

    // The account's sign-in isn't stored beside a client (AccountSignIn.hpp): the client
    // names the network.
    OnWorker([&] {
      replaced->Set("", "jwt:network-d:delta", "instance-d");
      host.ReadStoredSignInNow();
    });
    Expect(MainLoopNetworkId(host) == "network-d", "this device's client alone names no network");
    DrainReader(host);

    // A sign-out (Logout on the main loop), then a listener's read asked
    // before its wipe, which reads the account that is leaving.
    OnMain([&] {
      host.signInEpoch_.fetch_add(1);
      host.HoldStoredSignIn();
    });
    bool listenerTold = false;
    host.ReadStoredSignInOffMain([&] { listenerTold = true; });
    DrainReader(host);
    const std::string duringSignOut = MainLoopNetworkId(host);
    DrainReader(host);
    Expect(listenerTold, "a listener's read during a sign-out tells nothing");
    Expect(duringSignOut == "(none)",
           "a read asked between the sign-out and its wipe shows the account that left");
    // ...and its wipe (LogoutNow on the worker) ends the hold
    OnWorker([&] {
      replaced->Set("", "", "");
      host.ReadStoredSignInNow(/*wipe=*/true);
    });
    std::string afterWipe;
    OnMain([&] { afterWipe = host.StoredByJwt(); });
    DrainReader(host);
    Expect(afterWipe.empty(), "the wipe's read does not answer the sign-out");

    // A read asked before a sign-out, landing after it and its wipe, never
    // shows the account that left.
    OnWorker([&] {
      replaced->Set("jwt:network-c:gamma", "client-c", "instance-c");
      host.signInEpoch_.fetch_add(1);
      host.ReadStoredSignInNow();
    });
    replaced->HoldNextAnswer();
    OnMain([&] { host.ParseByJwt(); });
    if (!replaced->WaitAnswerHeld()) {
      std::printf("the main loop's read before the sign-out never reached the store\n");
      ++failures;
    }
    OnMain([&] {
      host.signInEpoch_.fetch_add(1);
      host.HoldStoredSignIn();
    });
    OnWorker([&] {
      replaced->Set("", "", "");
      host.ReadStoredSignInNow(/*wipe=*/true);
    });
    replaced->ReleaseAnswer();
    DrainReader(host);
    Expect(MainLoopNetworkId(host) == "(none)", "a read asked before the sign-out shows after it");
    DrainReader(host);
    host.storedSignInReader_.Stop();
#endif
  }
  return failures == 0 ? 0 : 1;
}
