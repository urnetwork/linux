// Compiled with the actual SdkHost methods LowDataWarningRegression.py
// extracts: the low-data warning's two decisions and, where the code has it,
// DecideLowDataWarning, the balance store's ask, with the real OrderedWorker,
// over a fake sdk. Its decisions run under the LocalState's auth lock, as the
// sdk's do (low_data_warning.go, writeSignedIn), which a write of the stored
// sign-in holds through its sync to disk; the auth lock tells when the main
// loop waits on it, and every decision is logged in the order made.
//
// The store's ask is made on the main loop for one balance while a write
// holds the auth lock (a barrier, not a sleep): it must answer. Then one more
// balance is asked. The decisions must come in the order asked, the warning
// before its end for each balance, and their answers back on the main loop in
// that order. The 30 s bound only ends a run that does neither.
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
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "ConnectCommandQueue.hpp"
#include "OrderedWorker.hpp"

// What the main loop waits on, told to the test's thread. Only the main
// loop's waits count, never the decider's.
struct Watch {
  std::mutex lock;
  std::condition_variable changed;
  std::thread::id mainLoop;
  int authWaiting = 0;
  bool done = false;

  void Reset(std::thread::id thread) {
    std::lock_guard<std::mutex> guard(lock);
    mainLoop = thread;
    authWaiting = 0;
    done = false;
  }
  bool OnMainLoop() {
    std::lock_guard<std::mutex> guard(lock);
    return mainLoop == std::this_thread::get_id();
  }
  void Count(int delta) {
    {
      std::lock_guard<std::mutex> guard(lock);
      if (mainLoop != std::this_thread::get_id()) return;
      authWaiting += delta;
    }
    changed.notify_all();
  }
};
Watch watch;

// The decisions as the fake sdk made them, in order.
std::mutex decisionsLock;
std::vector<std::string> decisions;

// The decider's answers, run on the test's thread as the main loop.
std::mutex postedLock;
std::deque<std::function<void()>> posted;
void PostToMain(std::function<void()> apply) {
  std::lock_guard<std::mutex> guard(postedLock);
  posted.push_back(std::move(apply));
}
void g_message(const char*, ...) {}

namespace urnet {
struct SubscriptionBalanceResult {
  std::string balance_id;
  int64_t balance_byte_count = 0;
};
struct LowDataWarning {
  int64_t Percent = 0;
  std::string BalanceId;
};

// The LocalState's auth lock and the warning's state beside the stored
// sign-in: a write holds the lock through its sync, a decision takes it.
struct AuthStore {
  std::mutex lock;
  std::set<std::string> warned;  // guarded by lock: the balances warned once
  std::string lastWarned;        // guarded by lock: the balance the last warning was for
};

class LocalState {
 public:
  explicit LocalState(std::shared_ptr<AuthStore> store) : store(std::move(store)) {}
  std::unique_lock<std::mutex> TakeAuthLock() const {
    std::unique_lock<std::mutex> guard(store->lock, std::try_to_lock);
    if (!guard.owns_lock()) {
      watch.Count(1);
      guard.lock();
      watch.Count(-1);
    }
    return guard;
  }
  std::shared_ptr<AuthStore> store;
};

void Decided(const std::string& decision) {
  std::lock_guard<std::mutex> guard(decisionsLock);
  decisions.push_back(decision);
}

// Once per balance below the threshold: the sdk's once per threshold per
// balance period, kept under the auth lock.
inline std::optional<LowDataWarning> lowDataWarningForBalance(
    const LocalState& localState, const std::optional<SubscriptionBalanceResult>& result) {
  std::unique_lock<std::mutex> guard = localState.TakeAuthLock();
  Decided("warning " + result->balance_id);
  AuthStore& store = *localState.store;
  if (10 <= result->balance_byte_count || store.warned.count(result->balance_id)) {
    return std::nullopt;
  }
  store.warned.insert(result->balance_id);
  store.lastWarned = result->balance_id;
  return LowDataWarning{2, result->balance_id};
}

// Over once a balance other than the one warned arrived.
inline bool lowDataWarningEndedForBalance(const LocalState& localState,
                                          const std::optional<SubscriptionBalanceResult>& result) {
  std::unique_lock<std::mutex> guard = localState.TakeAuthLock();
  Decided("ended " + result->balance_id);
  const AuthStore& store = *localState.store;
  return !store.lastWarned.empty() && store.lastWarned != result->balance_id;
}
}  // namespace urnet

namespace urnw {

class SdkHost {
 public:
#ifdef UR_LOW_DATA_DECIDED
  using LowDataWarningDecided =
      std::function<void(std::optional<urnet::LowDataWarning> warning, bool ended)>;
  void DecideLowDataWarning(urnet::SubscriptionBalanceResult result, LowDataWarningDecided done);
  static std::optional<urnet::LowDataWarning> LowDataWarningForBalance(
      const urnet::LocalState& localState, const urnet::SubscriptionBalanceResult& result);
  static bool LowDataWarningEndedForBalance(const urnet::LocalState& localState,
                                            const urnet::SubscriptionBalanceResult& result);
#else
  std::optional<urnet::LowDataWarning> LowDataWarningForBalance(
      const urnet::SubscriptionBalanceResult& result);
  bool LowDataWarningEndedForBalance(const urnet::SubscriptionBalanceResult& result);
#endif
  bool CommandsBusy() const { return commands_.Busy(); }
  static bool OnMainLoop() { return watch.OnMainLoop(); }

  std::mutex mutex_;
  std::optional<urnet::LocalState> localState_;
  ConnectCommandQueue commands_{[](ConnectCommandQueue::Apply) {}};
  std::mutex storedSignInMutex_;
  std::shared_ptr<urnet::LocalState> storedSignInLocalState_;
  // declared last, so it stops before the members its jobs read
  OrderedWorker lowDataDecider_;
};

// @ACTUAL_METHODS@

}  // namespace urnw

using urnw::SdkHost;

namespace {

int failures = 0;

struct Answer {
  std::string balanceId;
  bool warned = false;
  bool ended = false;
};
std::vector<Answer> answers;  // on the test's thread, as the main loop

// The balance store's ask for one balance, as SubscriptionBalance.cpp makes
// it on the main loop.
void Ask(SdkHost& host, const urnet::SubscriptionBalanceResult& balance) {
#ifdef UR_LOW_DATA_DECIDED
  host.DecideLowDataWarning(balance, [id = balance.balance_id](
                                         std::optional<urnet::LowDataWarning> warning, bool ended) {
    answers.push_back(Answer{id, warning.has_value(), ended});
  });
#else
  const std::optional<urnet::LowDataWarning> warning = host.LowDataWarningForBalance(balance);
  const bool ended = host.LowDataWarningEndedForBalance(balance);
  answers.push_back(Answer{balance.balance_id, warning.has_value(), ended});
#endif
}

// Makes the ask on a new main loop and reports whether it answered or waits
// on the auth lock; release ends the write once the ask settled.
bool Answers(SdkHost& host, const urnet::SubscriptionBalanceResult& balance,
             const std::function<void()>& release) {
  std::promise<std::thread::id> started;
  std::promise<void> go;
  std::thread mainLoop([&] {
    started.set_value(std::this_thread::get_id());
    go.get_future().wait();
    Ask(host, balance);
    {
      std::lock_guard<std::mutex> guard(watch.lock);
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
      return watch.done || 0 < watch.authWaiting;
    });
    if (!settled) {
      std::printf("the low data warning ask: neither answered nor waited in 30 s\n");
    } else if (!watch.done) {
      std::printf("the low data warning ask: waits on the sdk's auth lock while a write holds it\n");
    } else {
      std::printf("the low data warning ask: answered while a write holds the auth lock\n");
      passed = true;
    }
  }
  release();
  mainLoop.join();
  watch.Reset(std::thread::id());
  return passed;
}

// Every decision asked has been made, and its answer run on this thread.
void Drain(SdkHost& host) {
  (void)host;
#ifdef UR_LOW_DATA_DECIDED
  std::promise<void> drained;
  host.lowDataDecider_.Post([&] { drained.set_value(); });
  if (drained.get_future().wait_for(std::chrono::seconds(30)) != std::future_status::ready) {
    std::printf("the low data warning's decisions never drained\n");
    ++failures;
  }
#endif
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

}  // namespace

int main() {
  auto store = std::make_shared<urnet::AuthStore>();
  {
    SdkHost host;
    host.localState_.emplace(store);
    host.storedSignInLocalState_ = std::make_shared<urnet::LocalState>(store);

    // a balance with little left, asked while a write of the stored sign-in
    // holds the auth lock through its sync
    store->lock.lock();
    if (!Answers(host, urnet::SubscriptionBalanceResult{"balance-a", 5},
                 [&] { store->lock.unlock(); })) {
      ++failures;
    }
    // then the next balance period's
    if (!Answers(host, urnet::SubscriptionBalanceResult{"balance-b", 100}, [] {})) ++failures;
    Drain(host);
  }

  const std::vector<std::string> want = {"warning balance-a", "ended balance-a",
                                         "warning balance-b", "ended balance-b"};
  if (decisions != want) {
    std::printf("the decisions did not come in the order asked:");
    for (const std::string& decision : decisions) std::printf(" [%s]", decision.c_str());
    std::printf("\n");
    ++failures;
  }
  const bool answered = answers.size() == 2 && answers[0].balanceId == "balance-a" &&
                        answers[0].warned && !answers[0].ended &&
                        answers[1].balanceId == "balance-b" && !answers[1].warned &&
                        answers[1].ended;
  if (!answered) {
    std::printf("the answers did not come back in the order asked:");
    for (const Answer& answer : answers) {
      std::printf(" [%s warned=%d ended=%d]", answer.balanceId.c_str(), answer.warned, answer.ended);
    }
    std::printf("\n");
    ++failures;
  }
  return failures == 0 ? 0 : 1;
}
