// What earlier sign-ins left on this computer, on the page where nobody is signed in (owner
// decision 1471): a button only where something is left, a question before anything goes, and
// an erase by the person's yes alone. Free of GTK and the SDK. Main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace urnw::sidecar::account {

struct LeftNetwork {
  std::string id;         // what the erase takes for it
  std::string networkId;  // with the name empty too: nobody can say whose it is
  std::string name;
  bool enrolled = false;         // ur is in it, and is signed out of it by the erase
  int64_t byteCount = 0;         // 0 where it isn't known
  int64_t lastUsedAtMillis = 0;  // 0 where it isn't known
  bool chosen = true;            // it goes with the yes
};
struct LeftHere {
  std::vector<LeftNetwork> networks;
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
    std::function<void(uint64_t call, std::vector<std::string> ids)> erase;
    std::function<void()> changed;
    // what was chosen went: what the app keeps beside it goes too, but for the networks that
    // the person left out
    std::function<void(const std::vector<std::string>& stayed)> erased;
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
    // an erase takes the names of what it erases, so without any there is nothing to offer
    const bool offers = some && !left.networks.empty();
    left_ = offers ? std::move(left) : LeftHere{};
    Set(offers ? Phase::Offer : Phase::None);
  }

  // The person's presses.
  void Ask() {
    if (phase_ != Phase::Offer) return;
    for (LeftNetwork& network : left_.networks) network.chosen = true;
    Set(Phase::Question);
  }
  void Choose(const std::string& id, bool chosen) {
    if (phase_ != Phase::Question && phase_ != Phase::Failed) return;
    for (LeftNetwork& network : left_.networks)
      if (network.id == id) network.chosen = chosen;
    calls_.changed();
  }
  bool hasChosen() const { return !Chosen().empty(); }
  void Cancel() {
    if (phase_ == Phase::Question || phase_ == Phase::Failed) Set(Phase::Offer);
    if (phase_ == Phase::Done) {
      // one that was left out is still here, and so is its button
      Set(Phase::None);
      Look();
    }
  }
  void Erase() {
    if (phase_ != Phase::Question && phase_ != Phase::Failed) return;
    std::vector<std::string> ids = Chosen();
    if (ids.empty()) return;
    const uint64_t call = ++call_;
    Set(Phase::Erasing);
    calls_.erase(call, std::move(ids));
  }
  void OnErased(uint64_t call, bool ok, bool inUse) {
    if (call != call_ || phase_ != Phase::Erasing) return;
    if (ok) {
      std::vector<std::string> stayed;
      for (const LeftNetwork& network : left_.networks)
        if (!network.chosen) stayed.push_back(network.networkId);
      calls_.erased(stayed);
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
  std::vector<std::string> Chosen() const {
    std::vector<std::string> ids;
    for (const LeftNetwork& network : left_.networks)
      if (network.chosen) ids.push_back(network.id);
    return ids;
  }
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
