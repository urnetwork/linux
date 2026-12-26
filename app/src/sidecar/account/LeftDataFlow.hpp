// What earlier sign-ins left on this computer, on the page where nobody is signed in (owner
// decision 1471): a button only where something is left, a question before anything goes, and
// an erase by the person's yes alone. Free of GTK and the SDK. Main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace urnw::sidecar::account {

struct LeftHere {
  int64_t byteCount = 0;         // 0 where it isn't known
  int64_t lastUsedAtMillis = 0;  // 0 where it isn't known
};

class LeftDataFlow {
 public:
  enum class Phase {
    None,      // nobody is told: nothing is left, or it isn't known, or somebody is signed in
    Offer,     // the button
    Question,  // over the page
    Erasing,
    Failed,
    Done,
  };
  struct Calls {
    // each answers once, by OnLeft or OnErased with the number it was given
    std::function<void(uint64_t call)> look;
    std::function<void(uint64_t call)> erase;
    std::function<void()> changed;
    // all of it went: what the app keeps beside it goes too
    std::function<void()> erased;
  };
  explicit LeftDataFlow(Calls calls) : calls_(std::move(calls)) {}

  Phase phase() const { return phase_; }
  const LeftHere& left() const { return left_; }
  bool asks() const {
    return phase_ == Phase::Question || phase_ == Phase::Erasing || phase_ == Phase::Failed ||
           phase_ == Phase::Done;
  }

  // Nobody is signed in, or somebody is again: nothing of it shows then.
  void SetSignedOut(bool signedOut) {
    if (signedOut_ == signedOut) return;
    signedOut_ = signedOut;
    call_ += 1;
    Set(Phase::None);
  }
  // The page came, or something else erased here. A question that is open stays.
  void Look() {
    if (!signedOut_ || asks()) return;
    calls_.look(++call_);
  }
  void OnLeft(uint64_t call, bool some, LeftHere left) {
    if (call != call_ || !signedOut_ || asks()) return;
    left_ = some ? left : LeftHere{};
    Set(some ? Phase::Offer : Phase::None);
  }

  // The person's presses.
  void Ask() {
    if (phase_ == Phase::Offer) Set(Phase::Question);
  }
  void Cancel() {
    if (phase_ == Phase::Question || phase_ == Phase::Failed) Set(Phase::Offer);
    if (phase_ == Phase::Done) Set(Phase::None);
  }
  void Erase() {
    if (phase_ != Phase::Question && phase_ != Phase::Failed) return;
    const uint64_t call = ++call_;
    Set(Phase::Erasing);
    calls_.erase(call);
  }
  void OnErased(uint64_t call, bool ok, bool inUse) {
    if (call != call_ || phase_ != Phase::Erasing) return;
    if (ok) {
      calls_.erased();
      Set(Phase::Done);
    } else if (inUse) {
      // somebody has it: whether anything is left is asked again
      Set(Phase::None);
      Look();
    } else {
      Set(Phase::Failed);
    }
  }

 private:
  void Set(Phase phase) {
    if (phase_ == phase && phase != Phase::Offer) return;
    phase_ = phase;
    calls_.changed();
  }

  const Calls calls_;
  bool signedOut_ = false;
  Phase phase_ = Phase::None;
  LeftHere left_;
  uint64_t call_ = 0;  // the one whose answer counts
};

}  // namespace urnw::sidecar::account
