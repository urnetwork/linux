// The progress of a keyed api call: one a screen sends with an idempotency
// key (the sdk's keyed operations: an email change and its confirmation, a
// wallet disconnect and its code, an auth code, a reset link). The Account
// and Earnings pages carry one per keyed action; the sdk call it follows runs
// on an sdk thread, and every answer reaches Settle on the main loop.
//
// The sdk's keyed operation is the only cut-off (owner decision 8,
// 2026-12-15): it lasts up to 60 s and then answers outcome_unknown or
// in_progress, which the screen words as "couldn't confirm" with a re-check.
// An app timer under it would report a call still running as failed, drop
// its real answer, and invite a second operation under a new key. So:
//
//   - Begin starts the call, unless one is out: a second keyed call while the
//     first runs would be a second operation.
//   - After Settings::slowNoticeMs, onSlow tells the screen to say it is still
//     working. The notice settles nothing.
//   - Settle takes the call's answer whenever it comes: true once, for the
//     call still out. Navigating away does not drop it.
//   - Abandon drops the call without a verdict, only when the session changed
//     under it: its answer belongs to the account that left.
//
// Pure C++17 (no GTK, no SDK): the main loop's timer is injected as Schedule,
// so tests/KeyedFlowTest.cpp runs it on a manual clock. A timer that fires
// after the flow is gone does nothing. Main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>

namespace urnw::keyed {

// The flow's tunables (connect/CODESTYLE.md "Tunables live in settings").
struct Settings {
  // How long a keyed call runs before its screen says it is still working, in
  // ms: about 10 s (owner decision 8). The notice ends nothing. Non-positive
  // shows none.
  int slowNoticeMs = 0;
};

inline Settings DefaultSettings() {
  Settings settings;
  settings.slowNoticeMs = 10 * 1000;
  return settings;
}

// Runs `fire` once, `delayMs` from now, on the main loop.
using Schedule = std::function<void(int delayMs, std::function<void()> fire)>;

class Flow {
 public:
  Flow(Settings settings, Schedule schedule)
      : settings_(settings), schedule_(std::move(schedule)) {}
  explicit Flow(Schedule schedule) : Flow(DefaultSettings(), std::move(schedule)) {}
  Flow(const Flow&) = delete;
  Flow& operator=(const Flow&) = delete;

  // A keyed call begins, and its token is answered; 0, and nothing begins,
  // while one is out. `onSlow` runs once if the call is still out after
  // slowNoticeMs.
  uint32_t Begin(std::function<void()> onSlow) {
    if (state_->running) return 0;
    uint32_t token = ++state_->generation;
    if (token == 0) token = ++state_->generation;  // 0 is no call
    state_->running = true;
    state_->slow = false;
    if (schedule_ && 0 < settings_.slowNoticeMs) {
      schedule_(settings_.slowNoticeMs, [state = std::weak_ptr<State>(state_), token,
                                         onSlow = std::move(onSlow)] {
        const std::shared_ptr<State> live = state.lock();
        if (!live || live->generation != token || !live->running) return;
        live->slow = true;
        if (onSlow) onSlow();
      });
    }
    return token;
  }

  // The call's answer: true once, for the call still out, however late; false
  // when it was abandoned, and the caller must then do nothing.
  bool Settle(uint32_t token) {
    if (token == 0 || state_->generation != token || !state_->running) return false;
    state_->running = false;
    state_->slow = false;
    return true;
  }

  // The session changed: the call out is dropped without a verdict.
  void Abandon() {
    ++state_->generation;
    state_->running = false;
    state_->slow = false;
  }

  // A call is out.
  bool Running() const { return state_->running; }
  // ...and has run past slowNoticeMs.
  bool Slow() const { return state_->running && state_->slow; }

 private:
  struct State {
    uint32_t generation = 0;
    bool running = false;
    bool slow = false;
  };
  Settings settings_;
  Schedule schedule_;
  std::shared_ptr<State> state_ = std::make_shared<State>();
};

}  // namespace urnw::keyed
