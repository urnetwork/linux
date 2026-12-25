// When the name of a Team's own role is put into its field again (TM5).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <utility>

namespace urnw::sidecar::account {

// What is typed goes to the draft letter by letter, and an answer can be letters behind what
// stands in the field. So the field keeps what was typed, and takes the role's name when it is
// opened, after Discard, when somebody else saved another name, and where nothing can be typed.
class TeamNameFill {
 public:
  void Discarded() { discarded_ = true; }

  // Whether the field takes the name of this answer. `edits` is what the draft holds, and
  // `may` whether the person can type.
  bool Takes(const std::string& name, int64_t edits, bool may) {
    const bool saved = edits == 0 && (discarded_ || saved_ != name);
    if (edits == 0) {
      discarded_ = false;
      saved_ = name;
    }
    return std::exchange(off_, !may) || !may || saved;
  }

 private:
  bool off_ = true;  // nothing could be typed until now
  bool discarded_ = false;
  std::string saved_;
};

}  // namespace urnw::sidecar::account
