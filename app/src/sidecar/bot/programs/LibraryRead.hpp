// How the search of the Skills page (T54) shows what it finds in SkillHub's library. Free of
// GTK and of the sdk's header, so the unit tests reach it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>

#include "sidecar/ReadState.hpp"

namespace urnw::sidecar::bot {

// Whether the library's part is there: not without a search, and not where the library isn't
// on this device.
template <typename Read>
bool ShowsLibrary(const std::optional<Read>& read) {
  return read && read->state != "unavailable";
}

// The rows of the search before stay until the new ones come. That it found nothing is no
// answer to this one.
template <typename Read>
ReadView OfThisSearch(ReadView view, const Read& read) {
  if (read.refreshing && read.state == "empty") return {};
  return view;
}

}  // namespace urnw::sidecar::bot
