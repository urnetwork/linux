// When the page of a waiting change opens a signature with the controller, and when it lets
// go of one. A signature is of what the change said as it was opened, so a change that says
// something else is opened anew, and its end has to be seen again. GTK-free:
// tests/SidecarTeamSignTest.cpp.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

namespace urnw::sidecar::account {

class SignSteps {
 public:
  // The controller's open signature: whose change it is of, and where it stands.
  struct Open {
    int64_t id = 0;
    std::string key;
    bool sending = false;
    bool failed = false;
    bool unsure = false;  // no answer came: it may be signed all the same
  };

  // Whether to open one now. `key` is the change on the page that the person may sign, ""
  // for none, and `request` all that it says.
  bool Opens(const std::string& key, const std::string& request, const Open* open) {
    const bool mine = open && open->key == key;
    if (key.empty()) {
      key_.clear();
      request_.clear();
      return false;
    }
    if (mine && open->sending) return false;
    // a try of the person's that failed may be made again; one that never opened is not
    // asked for over and over, and one that may be signed not before the page is opened anew
    const bool again = mine && open->failed && !open->unsure && open->id == confirmed_;
    if (key == key_ && request == request_ && !again) return false;
    key_ = key;
    request_ = request;
    confirmed_ = 0;
    return true;
  }

  // Whether to let go of the open signature: its page is left. Not while it is on its way.
  bool Closes(const std::string& shownKey, const Open* open) {
    if (!open || open->sending || open->key == shownKey || open->id == closed_) return false;
    closed_ = open->id;
    return true;
  }

  void Confirmed(int64_t id) { confirmed_ = id; }

 private:
  std::string key_;
  std::string request_;
  int64_t confirmed_ = 0;
  int64_t closed_ = 0;
};

// How many signatures are missing once this one is there.
inline int64_t MissingAfter(int64_t needed, int64_t signedCount) {
  return needed <= signedCount + 1 ? 0 : needed - signedCount - 1;
}

}  // namespace urnw::sidecar::account
