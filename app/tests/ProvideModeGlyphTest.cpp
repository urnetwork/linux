// The provide indicator (ProvideModeGlyph.hpp): green for the Network tier,
// a ring for Public (amber while paused), and a neutral muted dot when not
// providing, which is a setting and not an error. The colours are the
// palette's (ThemePalette.hpp), so the rule cannot drift from them, and in the
// dark scheme they are the hex the indicator has always drawn.
// The Connect page and the Earnings page draw by the one rule; they need GTK,
// so the wiring case reads their sources.
// SPDX-License-Identifier: MPL-2.0
#include <fstream>
#include <sstream>
#include <string>

#include "ProvideModeGlyph.hpp"
#include "TestHarness.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadGlyphSource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

// The glyph and the palette color, by name for the failure.
bool GlyphIs(const char* glyph, const urnw::ThemedRgba& color, const char* colorName,
             const ProvideModeGlyph& visual) {
  if (std::string(glyph) == visual.glyph && &color == visual.color) return true;
  UR_FAIL(std::string("got ") + visual.glyph + ", wanted " + glyph + " in " + colorName);
  return false;
}

}  // namespace

UR_TEST(ProvideModeGlyph_NetworkTiersAreAGreenDot) {
  UR_EXPECT_TRUE(urnw::HexOf(urnw::kUrGreen.dark) == "#87fb67");
  GlyphIs("●", urnw::kUrGreen, "kUrGreen", ProvideModeGlyphFor(1, false));
  GlyphIs("●", urnw::kUrGreen, "kUrGreen", ProvideModeGlyphFor(2, false));
  // pause stops public provide only
  GlyphIs("●", urnw::kUrGreen, "kUrGreen", ProvideModeGlyphFor(1, true));
}

UR_TEST(ProvideModeGlyph_PublicIsARingAmberWhilePaused) {
  UR_EXPECT_TRUE(urnw::HexOf(urnw::kUrAmber.dark) == "#f5c242");
  GlyphIs("◉", urnw::kUrGreen, "kUrGreen", ProvideModeGlyphFor(3, false));
  GlyphIs("◉", urnw::kUrAmber, "kUrAmber", ProvideModeGlyphFor(3, true));
}

// Not providing is muted, never the danger coral; an unknown mode reads as
// not providing.
UR_TEST(ProvideModeGlyph_NotProvidingIsMuted) {
  UR_EXPECT_TRUE(urnw::HexOf(urnw::kUrTextMuted.dark) == "#989898");
  GlyphIs("●", urnw::kUrTextMuted, "kUrTextMuted", ProvideModeGlyphFor(0, false));
  GlyphIs("●", urnw::kUrTextMuted, "kUrTextMuted", ProvideModeGlyphFor(0, true));
  GlyphIs("●", urnw::kUrTextMuted, "kUrTextMuted", ProvideModeGlyphFor(7, false));
  GlyphIs("●", urnw::kUrTextMuted, "kUrTextMuted", ProvideModeGlyphFor(-1, false));
}

// Both indicators draw by the rule; neither keeps a switch of its own.
UR_TEST(ProvideModeGlyph_BothPagesDrawByTheRule) {
  for (const char* file : {"ConnectPage.cpp", "EarningsPage.cpp"}) {
    const std::string source = ReadGlyphSource(file);
    UR_EXPECT_TRUE(!source.empty());
    if (source.find("ProvideModeGlyphFor(stats.provideMode, stats.providePaused)") ==
        std::string::npos) {
      UR_FAIL(std::string(file) + " does not draw its provide dot by ProvideModeGlyphFor");
    }
    if (source.find("switch (stats.provideMode)") != std::string::npos) {
      UR_FAIL(std::string(file) + " keeps its own provide mode switch");
    }
  }
}
