// What this computer has to do with a network whose deletion the person confirmed here
// (D-UI-141). Free of GTK and of the sdk's header, so the unit tests reach it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

namespace urnw::sidecar {

enum class Erase {
  Nothing,      // this computer keeps nothing of theirs
  Ask,          // `ur` erases it, and answers
  Unreachable,  // something may be here, and nobody can be asked to erase it
};

// `open` is whether this network has the shell at all, `reason` the host's for having no
// sidecar.
inline Erase EraseOf(bool attached, bool open, std::string_view reason) {
  if (attached) return Erase::Ask;
  if (!open) return Erase::Nothing;
  // never set up here, or by somebody else, whose data stays
  for (const std::string_view none : {"not_installed", "unsupported", "not_paired",
                                      "other_sign_in", "no_device", "signed_out"}) {
    if (reason == none) return Erase::Nothing;
  }
  return Erase::Unreachable;
}

// The answers that are none of the sdk's.
inline constexpr const char* kEraseUnreachable = "unreachable";
inline constexpr const char* kEraseNoAnswer = "no_answer";

// Whether the sign-in page has to say that something stayed. `code` is "" where nothing did.
// A colleague's `ur` keeps what is theirs, and nothing is wrong with that.
inline bool SaysSomethingStayed(std::string_view code) {
  return !code.empty() && code != "other_member";
}

}  // namespace urnw::sidecar
