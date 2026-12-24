// What the page of unsaved work (T85) decides by itself. Free of GTK and of the sdk's
// header, so the unit tests reach it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace urnw::sidecar::bot {

// Only a repository that the controller says can be pushed offers a push: a way this version
// doesn't know offers nothing.
inline bool KeptOffersPush(std::string_view way) { return way == "pushes"; }

// Whether anything may be begun on a folder now: one act at a time, and none on one that
// something works in.
inline bool KeptIsFree(bool busy, std::string_view act) { return !busy && act.empty(); }

// Whether a notice says besides that the folder went, which "deleted" says already.
inline bool KeptAddsGone(std::string_view notice, bool folderGone) {
  return folderGone && !notice.empty() && notice != "deleted";
}

}  // namespace urnw::sidecar::bot
