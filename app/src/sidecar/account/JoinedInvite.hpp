// The invitation that the person joined a Team with, for the page that asks to be let in
// with it (TM2). Opening the Team signs this app out of the network it is in, so no page
// can hand it on. It is a secret: it stays in this process alone, in no route, saved state
// or log, until it was used, this device is in, or the person signs out.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

namespace urnw::sidecar::account {

class JoinedInvite {
 public:
  static JoinedInvite& Held() {
    static JoinedInvite held;
    return held;
  }

  JoinedInvite() = default;
  JoinedInvite(const JoinedInvite&) = delete;
  JoinedInvite& operator=(const JoinedInvite&) = delete;
  ~JoinedInvite() { Drop(); }

  void Keep(const std::string& invite) {
    Drop();
    invite_ = invite;
  }
  const std::string& text() const { return invite_; }
  void Drop() {
    for (char& c : invite_) static_cast<volatile char&>(c) = 0;
    invite_.clear();
  }

 private:
  std::string invite_;
};

}  // namespace urnw::sidecar::account
