// What the window shows of the requests for private input (DESIGN-UI.md T42), and whether
// that is still the same one: what was typed belongs to one request as it was read, and
// never goes with another. GTK-free: tests/SidecarPrivateInputTest.cpp.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

namespace urnw::sidecar::settings {

struct PrivateShown {
  enum class Kind {
    Nothing,
    Request,
    Ended,  // the last one ended without the person's word, and nothing was sent
  };
  Kind kind = Kind::Nothing;
  std::string request;
  int64_t version = 0;  // of the request, which rises as it changes
  std::string why;      // it ended

  bool operator==(const PrivateShown& other) const {
    return kind == other.kind && request == other.request && version == other.version &&
           why == other.why;
  }
  bool operator!=(const PrivateShown& other) const { return !(*this == other); }
};

// Of the controller's snapshot (any type with its fields), or null for no controller. While
// the device is locked nothing is asked, and nothing that was typed stays.
template <typename Snapshot>
PrivateShown PrivateShownOf(const Snapshot* snapshot, bool locked) {
  if (!snapshot || locked) return {};
  if (!snapshot->answer.empty())
    return {PrivateShown::Kind::Request, snapshot->request_id, snapshot->request_version, {}};
  if (!snapshot->ended_reason.empty())
    return {PrivateShown::Kind::Ended, {}, 0, snapshot->ended_reason};
  return {};
}

// How a value that is typed may be used again: once, which is how each begins, or one of
// the two, which exclude each other.
enum class PrivateUse { Once, Run, Save };
inline PrivateUse Switched(PrivateUse use, bool on) { return on ? use : PrivateUse::Once; }

// Whether the end of a call is out of sight, so its length is said.
inline bool IsLongCall(int64_t charCount) { return 600 < charCount; }

}  // namespace urnw::sidecar::settings
