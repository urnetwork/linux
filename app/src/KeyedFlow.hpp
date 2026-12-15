// The watchdog of a keyed api call: one a screen sends with an idempotency key
// (the sdk's keyed operations: an email change and its confirmation, a wallet
// disconnect and its code, an auth code, a reset link). The Account and
// Earnings pages carry one per keyed action; the sdk call it guards runs on
// an sdk thread, and every answer reaches Settle on the main loop.
//
//   - Begin starts the call (a call out before it is dropped) and arms its
//     timer.
//   - After Settings::giveUpMs the timer gives the call up: the screen says
//     it failed, and the give-up is final (the token is retired, so a late
//     answer is dropped).
//   - Settle takes the call's answer: true once, for the call still out.
//   - Abandon drops the call without a verdict (the session changed under it).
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
  // How long a keyed call may go unanswered before it is given up on, in ms:
  // 20 s, the app's give-up for an api call (docs/parity/CONTRACT.md rule 3).
  // Non-positive never gives up.
  int giveUpMs = 0;
};

inline Settings DefaultSettings() {
  Settings settings;
  settings.giveUpMs = 20 * 1000;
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

  // A keyed call begins, and its token is answered: the call out before it,
  // if any, is dropped, and `onGiveUp` runs if no answer settles this one
  // within giveUpMs.
  uint32_t Begin(std::function<void()> onGiveUp) {
    uint32_t token = ++state_->generation;
    if (token == 0) token = ++state_->generation;  // 0 is no call
    state_->running = true;
    if (schedule_ && 0 < settings_.giveUpMs) {
      schedule_(settings_.giveUpMs, [state = std::weak_ptr<State>(state_), token,
                                     onGiveUp = std::move(onGiveUp)] {
        const std::shared_ptr<State> live = state.lock();
        if (!live || live->generation != token) return;  // settled or dropped
        // retired: an answer after the give-up must not undo what the screen
        // already said
        ++live->generation;
        live->running = false;
        if (onGiveUp) onGiveUp();
      });
    }
    return token;
  }

  // The call's answer: false when it was dropped or given up on, and the
  // caller must then do nothing.
  bool Settle(uint32_t token) {
    if (token == 0 || state_->generation != token) return false;
    ++state_->generation;
    state_->running = false;
    return true;
  }

  // The call out is dropped without a verdict.
  void Abandon() {
    ++state_->generation;
    state_->running = false;
  }

  // A call is out.
  bool Running() const { return state_->running; }
  // ...and its screen says it is still working: never, today.
  bool Slow() const { return false; }

 private:
  struct State {
    uint32_t generation = 0;
    bool running = false;
  };
  Settings settings_;
  Schedule schedule_;
  std::shared_ptr<State> state_ = std::make_shared<State>();
};

}  // namespace urnw::keyed
