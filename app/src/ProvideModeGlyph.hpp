// The provide indicator (apple/android parity), from the live effective provide
// mode: "●" solid dot = Network tier (also Auto while idle), "◉" dot with an
// outer ring = Public tier (amber while paused — pause stops public only),
// neutral muted = not providing. Not providing is a setting the user chose,
// not an error, so it spends no coral: red is kept for danger (windows
// 572c876). ProvideMode is a bit set (0 none, 1 network, 2
// friends-and-family, 3 public) — per-case only. One rule shared by the
// connect page's provide group and the earnings page's provide-mode row, so
// they never disagree.
//
// Header-only and free of GTK so the unit tests can build it
// (tests/ProvideModeGlyphTest.cpp); the colors are the palette's kUrGreen,
// kUrAmber and kUrTextMuted (ThemePalette.hpp), which a caller writes into
// markup for the scheme in force (HexForMarkup).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>

#include "ThemePalette.hpp"

struct ProvideModeGlyph {
  const char* glyph;
  const urnw::ThemedRgba* color;
};

inline ProvideModeGlyph ProvideModeGlyphFor(int64_t provideMode, bool paused) {
  switch (provideMode) {
    case 3:  // public
      return {"◉", paused ? &urnw::kUrAmber : &urnw::kUrGreen};
    case 1:  // network (also Auto while idle)
    case 2:  // friends-and-family
      return {"●", &urnw::kUrGreen};
    default:
      return {"●", &urnw::kUrTextMuted};
  }
}
