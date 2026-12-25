// What another page leaves for the message to support: it is filled in, and the person reads
// it, changes it and sends it, or not. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <utility>

namespace urnw::sidecar::support {

inline std::string& LeftText() {
  static std::string text;
  return text;
}

// Call it before the way to Support.
inline void WriteNext(std::string text) { LeftText() = std::move(text); }

// The draft with what was left for it. What the person had begun stays, over it, and the
// same text isn't written twice.
inline std::string WithLeftText(const std::string& draft, const std::string& left) {
  if (left.empty() || draft.find(left) != std::string::npos) return draft;
  return draft.empty() ? left : draft + "\n\n" + left;
}

}  // namespace urnw::sidecar::support
