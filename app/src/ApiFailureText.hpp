// What a screen says about a keyed api call that has not answered yet, as a
// store key and its English (the gettext msgid; po/ is generated from the
// localization store, never edited by hand).
//
// Dependency-free so the unit tests run it without GTK or the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

namespace urnw {

// A line a screen shows: a store key and its English.
struct ApiLine {
  const char* key;
  const char* english;
};

// A keyed call still running past keyed::Settings::slowNoticeMs (owner
// decision 8: "Show 'Still working…' after about 10 s"). Nothing has failed:
// the sdk's operation is still out, and its answer is applied when it comes.
inline constexpr ApiLine kStillWorking{"api_still_working", "Still working…"};

}  // namespace urnw
