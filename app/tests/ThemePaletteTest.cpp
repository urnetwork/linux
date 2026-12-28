// The two color schemes (ThemePalette.hpp; owner, 2026-12-07): dark stays as
// it was, light is the approved map's dim column, every light text color keeps
// 4.5:1 and every light icon 3:1 against the surfaces it sits on, a span's
// palette color recolors to the other scheme and back without ambiguity, and
// the Appearance setting defaults to Auto, which follows the desktop.
// SPDX-License-Identifier: MPL-2.0
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "ThemePalette.hpp"
#include "WiringSource.hpp"

// The harness's UR_EXPECT_EQ prints numbers; text compares here.
#define THEME_EXPECT_TEXT(expected, actual)                                             \
  do {                                                                                  \
    const std::string theme_e_ = (expected);                                            \
    const std::string theme_a_ = (actual);                                              \
    if (theme_e_ != theme_a_)                                                           \
      UR_FAIL(std::string(#actual) + ": expected \"" + theme_e_ + "\", got \"" + theme_a_ + "\""); \
  } while (0)

namespace {

using urnw::Rgba;
using urnw::ThemedRgba;
namespace theme = urnw::theme;

// WCAG 2 relative luminance and contrast ratio.
double Channel(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double Luminance(const Rgba& c) {
  return 0.2126 * Channel(c.r) + 0.7152 * Channel(c.g) + 0.0722 * Channel(c.b);
}
double Contrast(const Rgba& a, const Rgba& b) {
  const double la = Luminance(a);
  const double lb = Luminance(b);
  return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}
// `over` with `color` laid on it at `alpha`, as alpha() over a surface draws.
Rgba Over(const Rgba& color, double alpha, const Rgba& over) {
  return Rgba{color.r * alpha + over.r * (1 - alpha), color.g * alpha + over.g * (1 - alpha),
              color.b * alpha + over.b * (1 - alpha), 1.0};
}

// "#RRGGBB" as an Rgba.
Rgba Hex(const std::string& hex) {
  unsigned value = 0;
  std::sscanf(hex.c_str() + 1, "%6x", &value);
  return urnw::RgbHex(value);
}

std::string Token(const char* name, theme::Scheme scheme) {
  const theme::CssToken* token = theme::FindCssToken(name);
  if (!token) {
    UR_FAIL(std::string("no css role ") + name);
    return "#000000";
  }
  return scheme == theme::Scheme::Light ? token->light : token->dark;
}

void ExpectContrast(const std::string& what, const Rgba& text, const Rgba& under, double floor) {
  const double ratio = Contrast(text, under);
  if (ratio + 1e-9 < floor) {
    char line[160];
    std::snprintf(line, sizeof(line), "%s: %.2f:1 is under %.1f:1", what.c_str(), ratio, floor);
    UR_FAIL(line);
  }
}

// The light surfaces a role can sit on: the page, a raised surface, a card on
// the page and in a sheet, and the fills of a hovered, selected or pressed
// row, every step of the ladder.
std::vector<std::string> LightSurfaces() {
  return {"page", "raised", "card", "sheetCard", "hover", "press", "liftHover", "liftSelect",
          "liftPress", "sheetCardHover", "sheetCardPress"};
}

}  // namespace

// The dark palette as the dark-theme review settled it (theme-review-dark-1208,
// the owner's "All of it"; DESIGNSTYLE at mmm c8d8df713): every role's dark
// value and the drawing palette's, so the dark scheme renders exactly this.
// What moved: primary text #FFFFFF; faint text the secondary #989898, with
// #5A5A5A kept for decoration; one danger red, the coral, on a 10% and 15%
// tint, and as a fill; control outlines white at 35%; filled blue darkening
// under the pointer, the login button's too; dialog primaries and a selected
// option the blue, the navigation's selection bar the active tab's pink (lime
// is for earnings); the rail the page colour; the snackbar's text white; the
// connected light blue #D6E6F4; blue dots and series #2A60FF.
UR_TEST(ThemePalette_TheDarkReviewIsPinned) {
  const std::vector<std::pair<const char*, const char*>> dark = {
      {"page", "#101010"},          {"raised", "#151515"},        {"card", "#1C1C1C"},
      {"sheetCard", "#1C1C1C"},     {"hover", "#1C1C1C"},         {"press", "#2A2A2A"},
      {"liftHover", "#1C1C1C"},     {"liftSelect", "#242424"},    {"liftPress", "#2A2A2A"},
      {"sheetCardHover", "#242424"}, {"sheetCardPress", "#2A2A2A"},
      {"hoverVeil", "alpha(#FFFFFF, .05)"}, {"pressVeil", "alpha(#FFFFFF, .06)"},
      {"panel", "#2A2A2A"},         {"sheetPanel", "#2A2A2A"},
      {"blueDot", "#2A60FF"},       {"goodMark", "#87FB67"},      {"failedMark", "#FF6C58"},
      {"dangerHover", "mix(#FF6C58, #101010, 0.08)"}, {"dangerPress", "mix(#FF6C58, #101010, 0.12)"},
      {"text", "#FFFFFF"},          {"textBright", "#FFFFFF"},    {"textMuted", "#989898"},
      {"textFaint", "#989898"},     {"decor", "#5A5A5A"},
      {"textInput", "#D3D3D3"},     {"textHover", "#C8C8C8"},
      {"line", "#FFFFFF"},          {"shade", "#000000"},
      {"hairline", "alpha(#FFFFFF, .12)"}, {"hairlineHover", "alpha(#FFFFFF, .22)"},
      {"controlLine", "alpha(#FFFFFF, .35)"}, {"fieldLine", "alpha(#FFFFFF, .35)"},
      {"focusRing", "#D6E6F4"},
      {"blue", "#638BFC"},
      {"blueHover", "mix(#638BFC, #101010, 0.08)"}, {"bluePress", "mix(#638BFC, #101010, 0.12)"},
      {"paneBlueHover", "mix(#638BFC, #101010, 0.08)"},
      {"paneBluePress", "mix(#638BFC, #101010, 0.12)"},
      {"blueText", "#638BFC"},      {"blueTextHover", "#8AA9FF"}, {"blueSoftText", "#C4D3FE"},
      {"onFill", "#101010"},
      {"secondaryFill", "#ffffff"}, {"secondaryHover", "mix(#ffffff, #000000, 0.08)"},
      {"secondaryPress", "mix(#ffffff, #000000, 0.12)"}, {"secondaryInk", "#000000"},
      {"secondaryEdge", "none"},    {"secondaryEdgeHover", "none"},
      {"pink", "#ED8FFF"},          {"green", "#87FB67"},
      {"amber", "#F5C242"},         {"danger", "#FF6C58"},        {"coral", "#FF6C58"},
      {"coralFill", "#FF6C58"},
      {"dangerTint", "alpha(#FF6C58, .10)"}, {"dangerTintHover", "alpha(#FF6C58, .15)"},
      {"dangerTintFlatHover", "alpha(#FF6C58, .15)"}, {"dangerFill", "#FF6C58"},
      {"gold", "#FFC400"},          {"goldLine", "#FFC400"},
      {"goldLight", "#FFE082"},     {"refGold", "#F5B93C"},       {"refGoldLight", "#FFD76A"},
      {"warn", "#E6EA23"},          {"info", "#D6E6F4"},          {"accent", "#ED8FFF"},
      {"accentFill", "#638BFC"},    {"accentFillHover", "mix(#638BFC, #101010, 0.08)"},
      {"accentFillActive", "mix(#638BFC, #101010, 0.12)"}, {"accentLine", "#638BFC"},
      {"rail", "#101010"},
      {"chipFill", "#2B2B2B"},      {"pillFill", "#000000"},
      {"snackFill", "#1C1C1C"},     {"snackText", "#FFFFFF"},
      // the Connect page's mode switch toast: the light card with ink
      {"pillToastFill", "#E9EBEF"}, {"pillToastText", "#101010"},
      {"floatShadow", "none"},
      {"overImageText", "#FFFFFF"}, {"overImageHalo", "none"},
  };
  UR_EXPECT_EQ(dark.size(), sizeof(theme::kCssTokens) / sizeof(theme::kCssTokens[0]));
  for (const auto& [name, value] : dark) {
    THEME_EXPECT_TEXT(std::string(value), Token(name, theme::Scheme::Dark));
  }
  // row arrows read (owner 2026-12-08: "Readable gray on all"): the chevrons'
  // faint text role is the readable #989898 in dark, held to 4.5:1 on every
  // dark surface (ThemePalette_DarkTextAndMarksKeepTheirFloors); decoration,
  // empty-state illustrations among it, is #5A5A5A
  THEME_EXPECT_TEXT(std::string("#989898"), Token("textFaint", theme::Scheme::Dark));
  THEME_EXPECT_TEXT(std::string("#5A5A5A"), Token("decor", theme::Scheme::Dark));
  THEME_EXPECT_TEXT(std::string("#5C6066"), Token("textFaint", theme::Scheme::Light));
  // no lime on an action or a selection: lime is for earnings
  for (const char* role : {"accent", "accentFill", "accentFillHover", "accentFillActive", "accentLine",
                           "blue", "blueHover", "bluePress"}) {
    UR_EXPECT_TRUE_MSG(std::string(role) + " is lime",
                       Token(role, theme::Scheme::Dark).find("EFF7BB") == std::string::npos);
  }

  // and the drawing palette's dark values. Three sit one step from a role's
  // value so a live switch's span recolor tells them apart (kSpanColors):
  // faint text #989899 by the secondary #989898, danger #FF6C59 by the coral
  // #FF6C58, the series blue #2A60FE by the status dot's #2A60FF.
  const std::vector<std::pair<const ThemedRgba*, const char*>> palette = {
      {&urnw::kUrGreen, "#87fb67"},          {&urnw::kUrPink, "#ed8fff"},
      {&urnw::kUrCoral, "#ff6c58"},          {&urnw::kUrMutedCoral, "#c8604f"},
      {&urnw::kUrAmber, "#f5c242"},          {&urnw::kUrElectricBlue, "#2a60fe"},
      {&urnw::kUrLightBlue, "#d6e6f4"},      {&urnw::kUrYellow, "#e6ea23"},
      {&urnw::kUrBackground, "#101010"},     {&urnw::kUrCardBackground, "#1c1c1c"},
      {&urnw::kUrText, "#ffffff"},           {&urnw::kUrBodyText, "#ffffff"},
      {&urnw::kUrTextMuted, "#989898"},      {&urnw::kUrTextFaint, "#989899"},
      {&urnw::kUrDecor, "#5a5a5a"},          {&urnw::kUrBorderBase, "#ffffff"},
      {&urnw::kUrDanger, "#ff6c59"},         {&urnw::kUrAccent, "#eff7bb"},
      {&urnw::kUrStatusBlue, "#2a60ff"},     {&urnw::kProGold, "#ffc400"},
      {&urnw::kProGoldLight, "#ffe082"},     {&urnw::kReferralGold, "#f5b93c"},
      {&urnw::kReferralGoldLight, "#ffd76a"}, {&urnw::kReferralGoldPale, "#ffe38a"},
      {&urnw::kReferralGoldInk, "#241a05"},  {&urnw::kUrOverImageText, "#ffffff"},
      {&urnw::kUrConnectShape, "#1c1c1c"},   {&urnw::kUrConnectShapeHover, "#242424"},
      {&urnw::kUrConnectShapeEdge, "#ffffff"}, {&urnw::kUrConnectShapeEdgeHover, "#ffffff"},
      {&urnw::kUrConnectedGreen, "#87fb67"}, {&urnw::kUrFailed, "#ff6c58"},
      {&urnw::kUrConnecting, "#e6ea23"},     {&urnw::kUrGridDot, "#6b7280"},
      {&urnw::kUrConnectedLightBlue, "#d6e6f4"}, {&urnw::kUrFocusRing, "#d6e6f4"},
      {&urnw::kUrProgressArc, "#638bfc"},    {&urnw::kUrProgressTrack, "#ffffff"},
      {&urnw::kUrComputeUsed, "#ed8fff"},    {&urnw::kUrComputeSetAside, "#f5c242"},
      {&urnw::kUrComputeStorageUsed, "#87fb67"}, {&urnw::kUrComputeStorageLeft, "#1b8308"},
  };
  for (const auto& [color, hex] : palette) THEME_EXPECT_TEXT(std::string(hex), urnw::HexOf(color->dark));
  UR_EXPECT_NEAR(0.12, urnw::kUrBorderBase.dark.a, 1e-9);
  UR_EXPECT_NEAR(0.12, urnw::kUrConnectShapeEdge.dark.a, 1e-9);
  UR_EXPECT_NEAR(0.12, urnw::kUrConnectShapeEdgeHover.dark.a, 1e-9);
  UR_EXPECT_NEAR(1.0, urnw::kUrDecor.dark.a, 1e-9);
  // the connected circles have no ring in dark
  UR_EXPECT_NEAR(0.0, urnw::kUrConnectedRing.dark.a, 1e-9);
  // the light values these entries keep (a one-step pair in light too: the
  // decoration grey #5C6067 by faint text's #5C6066)
  THEME_EXPECT_TEXT(std::string("#0039de"), urnw::HexOf(urnw::kUrElectricBlue.light));
  THEME_EXPECT_TEXT(std::string("#5c6066"), urnw::HexOf(urnw::kUrTextFaint.light));
  THEME_EXPECT_TEXT(std::string("#5c6067"), urnw::HexOf(urnw::kUrDecor.light));
  THEME_EXPECT_TEXT(std::string("#a0221a"), urnw::HexOf(urnw::kUrDanger.light));
  THEME_EXPECT_TEXT(std::string("#101010"), urnw::HexOf(urnw::kUrBodyText.light));
  THEME_EXPECT_TEXT(std::string("#d6e6f4"), urnw::HexOf(urnw::kUrConnectedLightBlue.light));
}

// The dark floors (DESIGNSTYLE: each app pins both palettes with the 4.5:1 and
// 3:1 floors, in dark on #101010, #151515, #1C1C1C and #242424): text at
// 4.5:1 and marks at 3:1 on the page, a sheet, a card and a hovered card; a
// chip's words on its own tint; a label on its fill, at rest and under the
// pointer; and the control outline.
UR_TEST(ThemePalette_DarkTextAndMarksKeepTheirFloors) {
  const theme::Scheme dark = theme::Scheme::Dark;
  THEME_EXPECT_TEXT(std::string("#101010"), Token("page", dark));
  THEME_EXPECT_TEXT(std::string("#151515"), Token("raised", dark));
  THEME_EXPECT_TEXT(std::string("#1C1C1C"), Token("card", dark));
  THEME_EXPECT_TEXT(std::string("#242424"), Token("liftSelect", dark));
  const std::vector<std::string> surfaces = {"#101010", "#151515", "#1C1C1C", "#242424"};
  const char* text[] = {"text",      "textBright",   "textMuted",    "textFaint",    "textInput",
                        "textHover", "blueText",     "blueTextHover", "blueSoftText", "pink",
                        "green",     "amber",        "danger",       "coral",        "gold",
                        "goldLight", "refGold",      "refGoldLight", "warn",         "info",
                        "snackText", "overImageText"};
  for (const char* role : text) {
    for (const std::string& surface : surfaces) {
      ExpectContrast(std::string(role) + " on " + surface, Hex(Token(role, dark)), Hex(surface), 4.5);
    }
  }
  // the drawing palette's text, in spans and drawn text
  const std::pair<const ThemedRgba*, const char*> spans[] = {
      {&urnw::kUrGreen, "kUrGreen"},       {&urnw::kUrPink, "kUrPink"},
      {&urnw::kUrCoral, "kUrCoral"},       {&urnw::kUrAmber, "kUrAmber"},
      {&urnw::kUrLightBlue, "kUrLightBlue"}, {&urnw::kUrYellow, "kUrYellow"},
      {&urnw::kUrText, "kUrText"},         {&urnw::kUrBodyText, "kUrBodyText"},
      {&urnw::kUrTextMuted, "kUrTextMuted"}, {&urnw::kUrTextFaint, "kUrTextFaint"},
      {&urnw::kUrDanger, "kUrDanger"},     {&urnw::kUrAccent, "kUrAccent"},
      {&urnw::kProGold, "kProGold"},       {&urnw::kProGoldLight, "kProGoldLight"},
      {&urnw::kReferralGoldLight, "kReferralGoldLight"},
      {&urnw::kReferralGoldPale, "kReferralGoldPale"},
  };
  for (const auto& [color, name] : spans) {
    for (const std::string& surface : surfaces) {
      ExpectContrast(std::string(name) + " on " + surface, color->dark, Hex(surface), 4.5);
    }
  }
  // marks: the status dot, the series blue, the provider and status dots, the
  // focus ring, the progress arc, the blocked series, the blue fill and the
  // navigation's selection bar
  const std::pair<Rgba, const char*> marks[] = {
      {urnw::kUrStatusBlue.dark, "the idle status dot"},
      {urnw::kUrElectricBlue.dark, "the series blue"},
      {urnw::kUrFailed.dark, "the failed dot"},
      {urnw::kUrConnectedGreen.dark, "the connected green"},
      {urnw::kUrConnecting.dark, "the connecting dot"},
      {urnw::kUrFocusRing.dark, "the focus ring"},
      {urnw::kUrProgressArc.dark, "the progress arc"},
      {urnw::kUrMutedCoral.dark, "the blocked series"},
      {urnw::kUrComputeUsed.dark, "the used compute"},
      {urnw::kUrComputeSetAside.dark, "the compute set aside"},
      {urnw::kUrComputeStorageUsed.dark, "the included storage used"},
      {urnw::kUrComputeStorageLeft.dark, "the included storage left"},
      {Hex(Token("blue", dark)), "the blue"},
      {Hex(Token("accent", dark)), "the selection bar"},
  };
  for (const auto& [mark, name] : marks) {
    for (const std::string& surface : surfaces) {
      ExpectContrast(std::string(name) + " on " + surface, mark, Hex(surface), 3.0);
    }
  }
  // the control outline, white at 35%, against each surface it rests on
  for (const std::string& surface : surfaces) {
    ExpectContrast("the control outline on " + surface, Over(Hex("#FFFFFF"), 0.35, Hex(surface)),
                   Hex(surface), 3.0);
  }
  // a chip's words over its own tint (Ui.cpp .ur-chip-*), on the page and a card
  const std::pair<const char*, double> chips[] = {
      {"green", 0.14}, {"gold", 0.14}, {"coral", 0.14}, {"amber", 0.14}, {"textMuted", 0.16}};
  for (const auto& [role, alpha] : chips) {
    for (const char* surface : {"#101010", "#1C1C1C"}) {
      const Rgba ink = Hex(Token(role, dark));
      ExpectContrast(std::string(role) + " chip on " + surface, ink, Over(ink, alpha, Hex(surface)), 4.5);
    }
  }
  // a destructive button's words on its tint, at rest and under the pointer
  for (const char* surface : {"#101010", "#151515", "#1C1C1C"}) {
    const Rgba danger = Hex(Token("danger", dark));
    ExpectContrast(std::string("danger on its 10% tint on ") + surface, danger,
                   Over(danger, 0.10, Hex(surface)), 4.5);
    ExpectContrast(std::string("danger on its 15% tint on ") + surface, danger,
                   Over(danger, 0.15, Hex(surface)), 4.5);
  }
  // a label on its fill: #101010 on the blue at rest, hovered (#5C81E9) and
  // pressed (#597CE0), on a dialog's primary, the coral chip and the
  // destructive fill; the white 24 px bold label on the primary at 3:1
  const Rgba ink = Hex(Token("onFill", dark));
  const Rgba blue = Hex(Token("blue", dark));
  const Rgba blueHover = Over(Hex("#101010"), 0.08, blue);
  const Rgba bluePress = Over(Hex("#101010"), 0.12, blue);
  THEME_EXPECT_TEXT(std::string("#5c81e9"), urnw::HexOf(blueHover));
  THEME_EXPECT_TEXT(std::string("#597ce0"), urnw::HexOf(bluePress));
  for (const auto& [fill, name] : std::vector<std::pair<Rgba, const char*>>{
           {blue, "the blue"}, {blueHover, "the blue hovered"}, {bluePress, "the blue pressed"},
           {Hex(Token("accentFill", dark)), "a dialog's primary"},
           {Hex(Token("coralFill", dark)), "the coral chip"},
           {Hex(Token("dangerFill", dark)), "the destructive fill"}}) {
    ExpectContrast(std::string("#101010 on ") + name, ink, fill, 4.5);
  }
  for (const Rgba& fill : {blue, blueHover, bluePress}) {
    ExpectContrast("the white 24 px label on the primary", Hex("#FFFFFF"), fill, 3.0);
  }
  ExpectContrast("info on the chip fill", Hex(Token("info", dark)), Hex(Token("chipFill", dark)), 4.5);
  ExpectContrast("the snackbar's words", Hex(Token("snackText", dark)), Hex(Token("snackFill", dark)), 4.5);
}

// The light values the approved map names (design1207 Palette.dc.html, the dim
// column): the surfaces, the two text colors, the button blue, the pink link,
// the active tab, and the status dot it keeps.
UR_TEST(ThemePalette_LightIsTheApprovedMap) {
  const theme::Scheme light = theme::Scheme::Light;
  THEME_EXPECT_TEXT(std::string("#DCDFE4"), Token("page", light));
  THEME_EXPECT_TEXT(std::string("#E9EBEF"), Token("raised", light));
  THEME_EXPECT_TEXT(std::string("#E9EBEF"), Token("card", light));
  THEME_EXPECT_TEXT(std::string("#101010"), Token("text", light));
  THEME_EXPECT_TEXT(std::string("#4A4D52"), Token("textMuted", light));
  THEME_EXPECT_TEXT(std::string("#2A60FF"), Token("blue", light));
  THEME_EXPECT_TEXT(std::string("#A417B4"), Token("pink", light));
  THEME_EXPECT_TEXT(std::string("#C320D9"), Token("accent", light));
  THEME_EXPECT_TEXT(std::string("#dcdfe4"), urnw::HexOf(urnw::kUrBackground.light));
  THEME_EXPECT_TEXT(std::string("#101010"), urnw::HexOf(urnw::kUrText.light));
  THEME_EXPECT_TEXT(std::string("#4a4d52"), urnw::HexOf(urnw::kUrTextMuted.light));
  THEME_EXPECT_TEXT(std::string("#a417b4"), urnw::HexOf(urnw::kUrPink.light));
  THEME_EXPECT_TEXT(std::string("#2a60ff"), urnw::HexOf(urnw::kUrStatusBlue.light));
}

// Text the map does not cover keeps 4.5:1, and icons and drawn marks 3:1,
// against every light surface; a chip's text against its own tint as well.
UR_TEST(ThemePalette_LightTextAndIconsKeepTheirContrast) {
  const theme::Scheme light = theme::Scheme::Light;
  const char* text[] = {"text",      "textBright",    "textMuted",    "textFaint", "textInput",
                        "textHover", "blueText",      "blueTextHover", "blueSoftText", "pink",
                        "green",     "amber",         "danger",       "coral",     "gold",
                        "goldLight", "refGold",       "refGoldLight", "warn",      "info"};
  for (const char* role : text) {
    for (const std::string& surface : LightSurfaces()) {
      ExpectContrast(std::string(role) + " on " + surface, Hex(Token(role, light)),
                     Hex(Token(surface.c_str(), light)), 4.5);
    }
  }
  // a chip's text over its own tint (Ui.cpp .ur-chip-*), on the page and raised
  const std::pair<const char*, double> chips[] = {
      {"green", 0.14}, {"gold", 0.14}, {"coral", 0.14}, {"amber", 0.14}, {"textMuted", 0.16}};
  for (const auto& [role, alpha] : chips) {
    for (const char* surface : {"page", "raised"}) {
      const Rgba ink = Hex(Token(role, light));
      ExpectContrast(std::string(role) + " chip on " + surface, ink,
                     Over(ink, alpha, Hex(Token(surface, light))), 4.5);
    }
  }
  // ink on a fill: the light action blue's white, the primary accent fill's,
  // the highlighted coral and muted chips'
  ExpectContrast("onFill on blue", Hex(Token("onFill", light)), Hex(Token("blue", light)), 4.5);
  ExpectContrast("onFill on accentFill", Hex(Token("onFill", light)),
                 Hex(Token("accentFill", light)), 4.5);
  ExpectContrast("white on coralFill", Hex("#FFFFFF"), Hex(Token("coralFill", light)), 4.5);
  ExpectContrast("onFill on textMuted", Hex(Token("onFill", light)),
                 Hex(Token("textMuted", light)), 4.5);
  ExpectContrast("info on chipFill", Hex(Token("info", light)), Hex(Token("chipFill", light)), 4.5);
  // drawn marks and lines: the action blue, the selected item's bar, the gold
  // outline, against the page and the raised surfaces they sit on
  for (const char* mark : {"blue", "accent", "goldLine"}) {
    for (const char* surface : {"page", "raised"}) {
      ExpectContrast(std::string(mark) + " on " + surface, Hex(Token(mark, light)),
                     Hex(Token(surface, light)), 3.0);
    }
  }

  // the drawing palette's text colors, in spans and drawn text
  const std::pair<const ThemedRgba*, const char*> spans[] = {
      {&urnw::kUrGreen, "kUrGreen"},
      {&urnw::kUrPink, "kUrPink"},
      {&urnw::kUrCoral, "kUrCoral"},
      {&urnw::kUrMutedCoral, "kUrMutedCoral"},
      {&urnw::kUrAmber, "kUrAmber"},
      {&urnw::kUrElectricBlue, "kUrElectricBlue"},
      {&urnw::kUrLightBlue, "kUrLightBlue"},
      {&urnw::kUrYellow, "kUrYellow"},
      {&urnw::kUrText, "kUrText"},
      {&urnw::kUrBodyText, "kUrBodyText"},
      {&urnw::kUrTextMuted, "kUrTextMuted"},
      {&urnw::kUrTextFaint, "kUrTextFaint"},
      {&urnw::kUrDanger, "kUrDanger"},
      {&urnw::kUrAccent, "kUrAccent"},
      {&urnw::kProGold, "kProGold"},
      {&urnw::kProGoldLight, "kProGoldLight"},
      {&urnw::kReferralGoldLight, "kReferralGoldLight"},
      {&urnw::kReferralGoldPale, "kReferralGoldPale"},
  };
  for (const auto& [color, name] : spans) {
    for (const std::string& surface : LightSurfaces()) {
      ExpectContrast(std::string(name) + " on " + surface, color->light,
                     Hex(Token(surface.c_str(), light)), 4.5);
    }
  }
  // the idle status dot the map keeps, an icon
  for (const char* surface : {"page", "raised"}) {
    ExpectContrast(std::string("kUrStatusBlue on ") + surface, urnw::kUrStatusBlue.light,
                   Hex(Token(surface, light)), 3.0);
  }
}

// The light-theme review (theme-review-1207, the owner's "All of it"): every
// light value it decided, pinned, with its floors: text at least 4.5:1 and
// marks 3:1 on the page #DCDFE4 and the raised #E9EBEF, and no fill of the
// app's own past #F1F3F7.
UR_TEST(ThemePalette_TheLightThemeReviewIsPinned) {
  const theme::Scheme light = theme::Scheme::Light;
  const std::vector<std::pair<const char*, const char*>> roles = {
      // cards on the page raised, cards in a sheet one step down
      {"page", "#DCDFE4"}, {"raised", "#E9EBEF"}, {"card", "#E9EBEF"}, {"sheetCard", "#DCDFE4"},
      // hover one step up the ladder #DCDFE4 > #E4E7EB > #E9EBEF > #F1F3F7
      {"hover", "#E4E7EB"}, {"press", "#E9EBEF"}, {"liftHover", "#F1F3F7"},
      {"liftSelect", "#F1F3F7"}, {"liftPress", "#F1F3F7"}, {"sheetCardHover", "#E4E7EB"},
      {"sheetCardPress", "#E9EBEF"},
      // one value per role
      {"textFaint", "#5C6066"}, {"danger", "#A0221A"}, {"coral", "#A0221A"}, {"green", "#185710"},
      {"blueText", "#0039DE"}, {"info", "#245785"}, {"amber", "#734A00"}, {"gold", "#6A5100"},
      {"goldLight", "#6A5100"}, {"refGold", "#6A5100"}, {"refGoldLight", "#6A5100"},
      {"chipFill", "#E9EBEF"}, {"pillFill", "#E9EBEF"},
      // filled controls darken
      {"blue", "#2A60FF"}, {"blueHover", "#2152E6"}, {"bluePress", "#1A47CC"},
      {"paneBlueHover", "#2152E6"}, {"paneBluePress", "#1A47CC"}, {"accentFillHover", "#2152E6"},
      {"accentFillActive", "#1A47CC"},
      // the destructive tints, the snackbar, the focus ring, the edges
      {"dangerTint", "alpha(#A0221A, .10)"}, {"dangerTintHover", "alpha(#A0221A, .15)"},
      {"snackFill", "#101010"}, {"snackText", "#E9EBEF"}, {"focusRing", "#0039DE"},
      {"hairline", "alpha(#101010, .16)"}, {"hairlineHover", "alpha(#101010, .24)"},
      {"controlLine", "alpha(#101010, .35)"},
      {"floatShadow", "0 4px 16px alpha(#101010, 0.14)"},
      // white belongs to other brands: the app's own secondary
      {"secondaryFill", "#F1F3F7"}, {"secondaryEdge", "inset 0 0 0 1px alpha(#101010, 0.16)"},
  };
  for (const auto& [name, value] : roles) THEME_EXPECT_TEXT(std::string(value), Token(name, light));
  // the focus ring and the hairline are the two the review gave dark too
  THEME_EXPECT_TEXT(std::string("#D6E6F4"), Token("focusRing", theme::Scheme::Dark));
  THEME_EXPECT_TEXT(std::string("alpha(#FFFFFF, .12)"), Token("hairline", theme::Scheme::Dark));

  // the drawing palette
  const std::vector<std::pair<const ThemedRgba*, const char*>> palette = {
      {&urnw::kUrFailed, "#e5351d"},       {&urnw::kUrConnecting, "#9c7000"},
      {&urnw::kUrComputeUsed, "#c320d9"},  {&urnw::kUrComputeSetAside, "#9c7000"},
      {&urnw::kUrComputeStorageUsed, "#185710"}, {&urnw::kUrComputeStorageLeft, "#1b8308"},
      {&urnw::kUrGridDot, "#a9aeb6"},      {&urnw::kUrConnectedLightBlue, "#d6e6f4"},
      {&urnw::kUrConnectShapeHover, "#f1f3f7"}, {&urnw::kUrFocusRing, "#0039de"},
      {&urnw::kUrDanger, "#a0221a"},       {&urnw::kUrGreen, "#185710"},
      {&urnw::kUrAmber, "#734a00"},        {&urnw::kUrTextFaint, "#5c6066"},
      {&urnw::kUrMutedCoral, "#a04030"},   {&urnw::kProGold, "#6a5100"},
      {&urnw::kProGoldLight, "#6a5100"},   {&urnw::kReferralGoldPale, "#6a5100"},
      // one step over the role's value where the span recolor needs one light
      // value per span color (kSpanColors): the error voice and the referral gold
      {&urnw::kUrCoral, "#a0221b"},        {&urnw::kReferralGoldLight, "#6a5101"},
  };
  for (const auto& [color, hex] : palette) THEME_EXPECT_TEXT(std::string(hex), urnw::HexOf(color->light));
  THEME_EXPECT_TEXT(std::string("#d6e6f4"), urnw::HexOf(urnw::kUrFocusRing.dark));
  THEME_EXPECT_TEXT(std::string("#101010"), urnw::HexOf(urnw::kUrConnectedRing.light));
  UR_EXPECT_NEAR(0.24, urnw::kUrConnectedRing.light.a, 1e-9);
  UR_EXPECT_NEAR(0.16, urnw::kUrBorderBase.light.a, 1e-9);

  // no fill of the app's own past #F1F3F7, and none white
  const double top = Luminance(Hex("#F1F3F7"));
  for (const char* fill : {"page", "raised", "card", "sheetCard", "hover", "press", "liftHover",
                           "liftSelect", "liftPress", "sheetCardHover", "sheetCardPress", "chipFill",
                           "pillFill", "secondaryFill", "secondaryHover", "secondaryPress"}) {
    const std::string value = Token(fill, light);
    UR_EXPECT_TRUE_MSG(std::string(fill) + " is past #F1F3F7", Luminance(Hex(value)) <= top + 1e-9);
    UR_EXPECT_TRUE_MSG(std::string(fill) + " is white", value != "#FFFFFF" && value != "#ffffff");
  }

  // the floors on the page and the raised surface
  const Rgba page = Hex("#DCDFE4");
  const Rgba raised = Hex("#E9EBEF");
  for (const Rgba& surface : {page, raised}) {
    // marks: 3:1
    for (const auto& [name, mark] : std::vector<std::pair<const char*, Rgba>>{
             {"the failed dot", urnw::kUrFailed.light},
             {"the connecting dot", urnw::kUrConnecting.light},
             {"the used compute", urnw::kUrComputeUsed.light},
             {"the compute set aside", urnw::kUrComputeSetAside.light},
             {"the included storage used", urnw::kUrComputeStorageUsed.light},
             {"the included storage left", urnw::kUrComputeStorageLeft.light},
             {"the connected green", urnw::kUrConnectedGreen.light},
             {"the focus ring", urnw::kUrFocusRing.light},
             {"the idle dot", urnw::kUrStatusBlue.light}}) {
      ExpectContrast(name, mark, surface, 3.0);
    }
    // a destructive button's words on its tint, at rest and under the pointer
    ExpectContrast("danger on its 10% tint", Hex("#A0221A"), Over(Hex("#A0221A"), 0.10, surface), 4.5);
    ExpectContrast("danger on its 15% tint", Hex("#A0221A"), Over(Hex("#A0221A"), 0.15, surface), 4.5);
  }
  // text on the filled and the app's own fills
  ExpectContrast("white on the blue's hover", Hex("#FFFFFF"), Hex("#2152E6"), 4.5);
  ExpectContrast("white on the blue pressed", Hex("#FFFFFF"), Hex("#1A47CC"), 4.5);
  ExpectContrast("ink on the secondary", Hex("#101010"), Hex(Token("secondaryFill", light)), 4.5);
  ExpectContrast("ink on the secondary pressed", Hex("#101010"), Hex(Token("secondaryPress", light)), 4.5);
  ExpectContrast("the snackbar's words", Hex(Token("snackText", light)), Hex(Token("snackFill", light)), 4.5);
  UR_EXPECT_NEAR(15.9, Contrast(Hex(Token("snackText", light)), Hex(Token("snackFill", light))), 0.05);
  ExpectContrast("amber on the notice pill", Hex(Token("amber", light)), Hex(Token("pillFill", light)), 4.5);
  ExpectContrast("ink on the notice pill", Hex(Token("text", light)), Hex(Token("pillFill", light)), 4.5);
  ExpectContrast("the chip's words", Hex(Token("info", light)), Hex(Token("chipFill", light)), 4.5);
}

// The sdk's country colors on the light theme (android DataColors.kt): the
// HSL lightness lowered 2% at a time until 3:1 on both the page and the raised
// surface; a color that already passes as it is; dark draws them as given.
// The two pinned results are an independent replica's of Android's
// arithmetic: the United States' #BAC5B3 (1.34:1 as given) and the green.
UR_TEST(ThemePalette_DataColorsDarkenForLight) {
  const Rgba page = Hex("#DCDFE4");
  const Rgba raised = Hex("#E9EBEF");
  for (const char* given : {"#BAC5B3", "#87FB67", "#FF6C58", "#D6E6F4", "#FFFFFF", "#ED8FFF"}) {
    const Rgba darkened = theme::DarkenedForLight(Hex(given));
    ExpectContrast(std::string(given) + " darkened, on the page", darkened, page, 3.0);
    ExpectContrast(std::string(given) + " darkened, raised", darkened, raised, 3.0);
  }
  THEME_EXPECT_TEXT(std::string("#718465"), urnw::HexOf(theme::DarkenedForLight(Hex("#BAC5B3"))));
  THEME_EXPECT_TEXT(std::string("#239204"), urnw::HexOf(theme::DarkenedForLight(Hex("#87FB67"))));
  // one that passes stays as it is, and the alpha is kept
  THEME_EXPECT_TEXT(std::string("#0039de"), urnw::HexOf(theme::DarkenedForLight(Hex("#0039DE"))));
  UR_EXPECT_NEAR(0.5, theme::DarkenedForLight(urnw::RgbHex(0xBAC5B3, 0.5)).a, 1e-9);
  // read where it draws: dark as given, light darkened
  theme::SetCurrentScheme(theme::Scheme::Dark);
  THEME_EXPECT_TEXT(std::string("#bac5b3"), urnw::HexOf(theme::ThemedDataColor(Hex("#BAC5B3"))));
  theme::SetCurrentScheme(theme::Scheme::Light);
  THEME_EXPECT_TEXT(std::string("#718465"), urnw::HexOf(theme::ThemedDataColor(Hex("#BAC5B3"))));
  theme::SetCurrentScheme(theme::Scheme::Dark);
}

// The sdk's country colors on the dark theme (the dark-theme review): the HSL
// lightness raised 2% at a time, the light rule's arithmetic the other way,
// until 3:1 on both a card #1C1C1C and a hovered card #242424; a color that
// passes stays as it is. Eleven of the sdk's 67 change, as the review found
// (Germany's #663F46, 1.9:1 on a card, becomes #985E69, 3.4:1).
UR_TEST(ThemePalette_DataColorsLightenForDark) {
  const Rgba card = Hex("#1C1C1C");
  const Rgba hover = Hex("#242424");
  const std::pair<const char*, const char*> eleven[] = {
      {"#663F46", "#985e69"}, {"#9B4A91", "#a9519e"}, {"#B41F43", "#d72550"}, {"#C6362F", "#ce3831"},
      {"#64113F", "#cd2381"}, {"#6B4D57", "#8f6774"}, {"#596869", "#627374"}, {"#813405", "#bc4c07"},
      {"#3A1772", "#8650dc"}, {"#586189", "#646e9c"}, {"#7F675B", "#856c5f"}};
  for (const auto& [given, lightened] : eleven) {
    const Rgba out = theme::LightenedForDark(Hex(given));
    THEME_EXPECT_TEXT(std::string(lightened), urnw::HexOf(out));
    ExpectContrast(std::string(given) + " lightened, on a card", out, card, 3.0);
    ExpectContrast(std::string(given) + " lightened, on a hovered card", out, hover, 3.0);
    // each needed it: under 3:1 on one of the two as the sdk gives it
    UR_EXPECT_TRUE_MSG(std::string(given) + " was under 3:1",
                       Contrast(Hex(given), card) < 3.0 || Contrast(Hex(given), hover) < 3.0);
  }
  // any color reaches the floor, black included (white, the last step, has it)
  for (const char* given : {"#000000", "#101010", "#0039DE", "#3A1772", "#7F0000", "#003300"}) {
    const Rgba out = theme::LightenedForDark(Hex(given));
    ExpectContrast(std::string(given) + " lightened, on a card", out, card, 3.0);
    ExpectContrast(std::string(given) + " lightened, on a hovered card", out, hover, 3.0);
  }
  // one that passes stays as it is, and the alpha is kept
  THEME_EXPECT_TEXT(std::string("#87fb67"), urnw::HexOf(theme::LightenedForDark(Hex("#87FB67"))));
  THEME_EXPECT_TEXT(std::string("#ed8fff"), urnw::HexOf(theme::LightenedForDark(Hex("#ED8FFF"))));
  UR_EXPECT_NEAR(0.5, theme::LightenedForDark(urnw::RgbHex(0x663F46, 0.5)).a, 1e-9);
  // read where it draws: lightened in dark, darkened in light
  theme::SetCurrentScheme(theme::Scheme::Dark);
  THEME_EXPECT_TEXT(std::string("#985e69"), urnw::HexOf(theme::ThemedDataColor(Hex("#663F46"))));
  theme::SetCurrentScheme(theme::Scheme::Light);
  THEME_EXPECT_TEXT(urnw::HexOf(theme::DarkenedForLight(Hex("#663F46"))),
                    urnw::HexOf(theme::ThemedDataColor(Hex("#663F46"))));
  theme::SetCurrentScheme(theme::Scheme::Dark);
}

// Text that was white over a dark image stays light on the light scheme: the
// bright pink, never the light scheme's ink (owner 2026-12-07: "if there was
// white text and it is over a dark image, use pink not black"), with a soft
// dark halo behind just its letters there, the image never darkened; the dark
// scheme is as it was. Measured over the login carousel's photos with the
// headline laid out in its own faces, the pink holds 5.67:1 at the worst
// pixel within 1 px of any glyph. Here the halo's shadows are modeled at 1 px
// beside a 1 px stroke, over each photo's brightest pixel under its headline
// (LoginCarousel1-3.jpg), blending black as GTK does on an SDR display.
UR_TEST(ThemePalette_TextOverADarkImageStaysLight) {
  THEME_EXPECT_TEXT(std::string("#ffffff"), urnw::HexOf(urnw::kUrOverImageText.dark));
  THEME_EXPECT_TEXT(std::string("#ed8fff"), urnw::HexOf(urnw::kUrOverImageText.light));
  THEME_EXPECT_TEXT(std::string("#FFFFFF"), Token("overImageText", theme::Scheme::Dark));
  THEME_EXPECT_TEXT(std::string("#ED8FFF"), Token("overImageText", theme::Scheme::Light));
  // never the light scheme's ink
  UR_EXPECT_TRUE(urnw::HexOf(urnw::kUrOverImageText.light) != urnw::HexOf(urnw::kUrText.light));
  // the halo: light only, a text-shadow of black blurs
  THEME_EXPECT_TEXT(std::string("none"), Token("overImageHalo", theme::Scheme::Dark));
  THEME_EXPECT_TEXT(std::string(urnw::kOverImageHalo), Token("overImageHalo", theme::Scheme::Light));
  std::vector<double> blurs;
  const std::string halo = urnw::kOverImageHalo;
  for (size_t at = 0; at < halo.size();) {
    const size_t comma = halo.find(',', at);
    const std::string shadow = halo.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
    double blur = 0;
    char color[16] = {};
    UR_EXPECT_EQ(2, std::sscanf(shadow.c_str(), " 0 0 %lfpx %15s", &blur, color));
    THEME_EXPECT_TEXT(std::string("#000000"), std::string(color));
    blurs.push_back(blur);
    if (comma == std::string::npos) break;
    at = comma + 1;
  }
  UR_EXPECT_EQ(10u, blurs.size());
  // what each shadow leaves of the image 1 px beside a 1 px stroke: a blur of
  // radius r is a Gaussian of sigma r/2 over the stroke
  const auto phi = [](double x) { return 0.5 * std::erfc(-x / std::sqrt(2.0)); };
  double keep = 1;
  for (double blur : blurs) {
    const double sigma = blur / 2;
    keep *= 1 - (phi(-1.0 / sigma) - phi(-2.0 / sigma));
  }
  for (const char* brightest : {"#F3E3C0", "#CBC8AD", "#D9CFC0"}) {
    const Rgba under = Over(Hex("#000000"), 1 - keep, Hex(brightest));
    ExpectContrast(std::string("pink beside its halo over ") + brightest,
                   urnw::kUrOverImageText.light, under, 4.5);
    // and without the halo it would not hold
    UR_EXPECT_TRUE(Contrast(urnw::kUrOverImageText.light, Hex(brightest)) < 4.5);
  }
}

// The connect screen's connect shape on the light scheme is white again, its
// hover toward white, and the connected green, the added dots' inside it and
// the status dot's under it, the dim green (the owner's revised light connect
// screen, 2026-12-07); the page stays #DCDFE4 and dark is as it was. The
// page's ink holds 15.9:1 on the shape, the light connect circle 4.2:1, the
// green 4.1:1 there and 3.7:1 on the page, the dim red 3.6:1.
UR_TEST(ThemePalette_TheConnectShapeIsWhiteWithTheDimColors) {
  THEME_EXPECT_TEXT(std::string("#e9ebef"), urnw::HexOf(urnw::kUrConnectShape.light));
  THEME_EXPECT_TEXT(std::string("#f1f3f7"), urnw::HexOf(urnw::kUrConnectShapeHover.light));
  THEME_EXPECT_TEXT(std::string("#DCDFE4"), Token("page", theme::Scheme::Light));
  THEME_EXPECT_TEXT(std::string("#87fb67"), urnw::HexOf(urnw::kUrConnectedGreen.dark));
  THEME_EXPECT_TEXT(std::string("#1b8308"), urnw::HexOf(urnw::kUrConnectedGreen.light));
  const Rgba shape = urnw::kUrConnectShape.light;
  const Rgba page = Hex(Token("page", theme::Scheme::Light));
  const Rgba circle = Hex("#2A60FF");
  const Rgba red = Hex("#E5351D");
  ExpectContrast("ink on the connect shape", urnw::kUrText.light, shape, 4.5);
  UR_EXPECT_NEAR(15.9, Contrast(urnw::kUrText.light, shape), 0.05);
  ExpectContrast("the circle on the connect shape", circle, shape, 3.0);
  UR_EXPECT_NEAR(4.2, Contrast(circle, shape), 0.05);
  ExpectContrast("the connected green on the connect shape", urnw::kUrConnectedGreen.light, shape, 3.0);
  ExpectContrast("the connected green on the page", urnw::kUrConnectedGreen.light, page, 3.0);
  UR_EXPECT_NEAR(4.1, Contrast(urnw::kUrConnectedGreen.light, shape), 0.06);
  UR_EXPECT_NEAR(3.7, Contrast(urnw::kUrConnectedGreen.light, page), 0.06);
  ExpectContrast("the dim red on the connect shape", red, shape, 3.0);
  UR_EXPECT_NEAR(3.6, Contrast(red, shape), 0.06);
}

// The connect shape's outer edge (the owner, 2026-12-07: "i thought you were
// putting a light gray outline around the connect shape on the connect
// screen?"): a 1 px hairline on the light theme's role, ink at 16%, which
// reads as a light grey, about #BBBEC2, on the #DCDFE4 page; under the
// pointer, with the #F1F3F7 fill, ink at 24%; dark keeps the rim's white at
// 12%, hovered or not.
UR_TEST(ThemePalette_TheConnectShapeHasALightGreyEdge) {
  const theme::Scheme light = theme::Scheme::Light;
  const Rgba edge = urnw::kUrConnectShapeEdge.light;
  const Rgba edgeHover = urnw::kUrConnectShapeEdgeHover.light;
  THEME_EXPECT_TEXT(std::string("#101010"), urnw::HexOf(edge));
  UR_EXPECT_NEAR(0.16, edge.a, 1e-9);
  THEME_EXPECT_TEXT(std::string("#101010"), urnw::HexOf(edgeHover));
  UR_EXPECT_NEAR(0.24, edgeHover.a, 1e-9);
  // the hairline role's values, at rest and under the pointer
  THEME_EXPECT_TEXT(std::string("alpha(#101010, .16)"), Token("hairline", light));
  THEME_EXPECT_TEXT(std::string("alpha(#101010, .24)"), Token("hairlineHover", light));
  UR_EXPECT_NEAR(urnw::kUrBorderBase.light.a, edge.a, 1e-9);
  // a light grey on the page, darker than the shape's fill it rims
  const Rgba page = Hex(Token("page", light));
  THEME_EXPECT_TEXT(std::string("#bbbec2"), urnw::HexOf(Over(edge, edge.a, page)));
  THEME_EXPECT_TEXT(std::string("#abadb1"), urnw::HexOf(Over(edgeHover, edgeHover.a, page)));
  const Rgba shape = urnw::kUrConnectShape.light;
  const Rgba shapeHover = urnw::kUrConnectShapeHover.light;
  THEME_EXPECT_TEXT(std::string("#f1f3f7"), urnw::HexOf(shapeHover));
  UR_EXPECT_TRUE(Luminance(Over(edge, edge.a, page)) < Luminance(page));
  UR_EXPECT_TRUE(Luminance(Over(edge, edge.a, shape)) < Luminance(shape));
  UR_EXPECT_TRUE(Luminance(Over(edgeHover, edgeHover.a, shapeHover)) < Luminance(shapeHover));
  // it stands out from the page more than the shape's own fill does, and
  // more under the pointer
  UR_EXPECT_TRUE(Contrast(Over(edge, edge.a, page), page) > Contrast(shape, page));
  UR_EXPECT_TRUE(Contrast(Over(edgeHover, edgeHover.a, page), page) >
                 Contrast(Over(edge, edge.a, page), page));
  // dark: the rim's white at 12%, the same under the pointer
  THEME_EXPECT_TEXT(std::string("#ffffff"), urnw::HexOf(urnw::kUrConnectShapeEdge.dark));
  THEME_EXPECT_TEXT(std::string("#ffffff"), urnw::HexOf(urnw::kUrConnectShapeEdgeHover.dark));
  UR_EXPECT_NEAR(0.12, urnw::kUrConnectShapeEdge.dark.a, 1e-9);
  UR_EXPECT_NEAR(0.12, urnw::kUrConnectShapeEdgeHover.dark.a, 1e-9);
}

// The speed check's progress (owner 2026-12-07: "a progress spinner next to
// latency and speed ... the same idea as app download indicators in the app
// stores"): the ring's arc in the action blue, the blue role's value in both
// schemes (the queued spinner takes $blue itself), on a track in the hairline
// role; the arc a mark, 3:1 at least on every surface the sheet's rows can
// sit on, in both schemes.
UR_TEST(ThemePalette_TheSpeedProgressIsTheActionBlueOnTheHairline) {
  THEME_EXPECT_TEXT(std::string("#638BFC"), Token("blue", theme::Scheme::Dark));
  THEME_EXPECT_TEXT(std::string("#2A60FF"), Token("blue", theme::Scheme::Light));
  THEME_EXPECT_TEXT(std::string("#638bfc"), urnw::HexOf(urnw::kUrProgressArc.dark));
  THEME_EXPECT_TEXT(std::string("#2a60ff"), urnw::HexOf(urnw::kUrProgressArc.light));
  UR_EXPECT_NEAR(1.0, urnw::kUrProgressArc.dark.a, 1e-9);
  UR_EXPECT_NEAR(1.0, urnw::kUrProgressArc.light.a, 1e-9);
  // the track: the hairline role, white at 12% in dark and ink at 16% in light
  THEME_EXPECT_TEXT(std::string("alpha(#FFFFFF, .12)"), Token("hairline", theme::Scheme::Dark));
  THEME_EXPECT_TEXT(std::string("alpha(#101010, .16)"), Token("hairline", theme::Scheme::Light));
  THEME_EXPECT_TEXT(std::string("#ffffff"), urnw::HexOf(urnw::kUrProgressTrack.dark));
  UR_EXPECT_NEAR(0.12, urnw::kUrProgressTrack.dark.a, 1e-9);
  THEME_EXPECT_TEXT(std::string("#101010"), urnw::HexOf(urnw::kUrProgressTrack.light));
  UR_EXPECT_NEAR(0.16, urnw::kUrProgressTrack.light.a, 1e-9);
  for (const theme::Scheme scheme : {theme::Scheme::Dark, theme::Scheme::Light}) {
    const Rgba arc = urnw::kUrProgressArc.For(scheme);
    for (const char* surface : {"page", "raised", "card", "sheetCard"}) {
      ExpectContrast(std::string("the ring's arc on ") + surface +
                         (scheme == theme::Scheme::Light ? " (light)" : " (dark)"),
                     arc, Hex(Token(surface, scheme)), 3.0);
    }
  }
}

// A span's palette color is written when its markup is set, so the live
// switch recolors it: every one maps to exactly one color in the other scheme
// and back, whatever its case, quote or attribute, and nothing else moves.
UR_TEST(ThemePalette_SpanColorsRecolorBothWays) {
  std::set<std::string> darks;
  std::set<std::string> lights;
  for (const ThemedRgba* color : theme::kSpanColors) {
    UR_EXPECT_TRUE_MSG("a dark span color twice: " + urnw::HexOf(color->dark),
                       darks.insert(urnw::HexOf(color->dark)).second);
    UR_EXPECT_TRUE_MSG("a light span color twice: " + urnw::HexOf(color->light),
                       lights.insert(urnw::HexOf(color->light)).second);
  }
  for (const ThemedRgba* color : theme::kSpanColors) {
    const std::string dark = urnw::HexOf(color->dark);
    const std::string light = urnw::HexOf(color->light);
    const std::string markup = "<span size='9216' foreground='" + dark + "'>●</span>";
    const std::string recolored =
        theme::RemapMarkupColors(markup, theme::Scheme::Dark, theme::Scheme::Light);
    THEME_EXPECT_TEXT("<span size='9216' foreground='" + light + "'>●</span>", recolored);
    THEME_EXPECT_TEXT(markup,
                 theme::RemapMarkupColors(recolored, theme::Scheme::Light, theme::Scheme::Dark));
  }
  // upper case, double quotes, the other attribute names, two spans in one label
  THEME_EXPECT_TEXT(std::string("<span fgcolor=\"#185710\">a</span><span color='#4a4d52'>b</span>"),
               theme::RemapMarkupColors(
                   "<span fgcolor=\"#87FB67\">a</span><span color='#989898'>b</span>",
                   theme::Scheme::Dark, theme::Scheme::Light));
  // a data color (a country's), text that only looks like a color, and a
  // background stay as they are
  const std::string untouched =
      "<span foreground='#3a7bd5'>●</span> #87fb67 <span background='#87fb67'>x</span>";
  THEME_EXPECT_TEXT(untouched,
               theme::RemapMarkupColors(untouched, theme::Scheme::Dark, theme::Scheme::Light));
  // the same scheme is no change
  THEME_EXPECT_TEXT(std::string("<span foreground='#87fb67'>x</span>"),
               theme::RemapMarkupColors("<span foreground='#87fb67'>x</span>",
                                        theme::Scheme::Dark, theme::Scheme::Dark));
}

// A stylesheet's roles are written out for the scheme; a name with no role
// stays, so GTK's parser reports it.
UR_TEST(ThemePalette_RenderWritesEveryRole) {
  const std::string sheet =
      ".a { color: $text; background-color: alpha($line, .12); }\n"
      ".b { border-color: mix($blue, $onFill, 0.08); color: $nosuchrole; }";
  THEME_EXPECT_TEXT(std::string(".a { color: #FFFFFF; background-color: alpha(#FFFFFF, .12); }\n"
                           ".b { border-color: mix(#638BFC, #101010, 0.08); color: $nosuchrole; }"),
               theme::RenderCss(sheet, theme::Scheme::Dark));
  THEME_EXPECT_TEXT(std::string(".a { color: #101010; background-color: alpha(#101010, .12); }\n"
                           ".b { border-color: mix(#2A60FF, #FFFFFF, 0.08); color: $nosuchrole; }"),
               theme::RenderCss(sheet, theme::Scheme::Light));
  std::string names;
  for (const std::string& name : theme::CssTokenNames(sheet)) names += name + " ";
  THEME_EXPECT_TEXT(std::string("text line blue onFill nosuchrole "), names);
}

// The Appearance setting: dark by default (owner 2026-12-07: "The default app
// should be dark mode"), and for anything it cannot read, so nothing stored
// is dark from the first frame; Auto only when asked for; the sdk's three
// words; and what the style manager is asked for.
UR_TEST(ThemePalette_AppearanceDefaultsToDark) {
  UR_EXPECT_TRUE(theme::kDefaultAppearance == theme::Appearance::Dark);
  UR_EXPECT_TRUE(theme::ParseAppearance("") == theme::Appearance::Dark);
  UR_EXPECT_TRUE(theme::ParseAppearance("system") == theme::Appearance::Dark);
  UR_EXPECT_TRUE(theme::ParseAppearance("Dark") == theme::Appearance::Dark);
  UR_EXPECT_TRUE(theme::ParseAppearance("auto") == theme::Appearance::Auto);
  UR_EXPECT_TRUE(theme::StyleRequestFor(theme::kDefaultAppearance) == theme::StyleRequest::ForceDark);
  for (const theme::Appearance appearance :
       {theme::Appearance::Dark, theme::Appearance::Light, theme::Appearance::Auto}) {
    UR_EXPECT_TRUE(theme::ParseAppearance(theme::AppearanceName(appearance)) == appearance);
  }
  // the sdk's AppearanceDark, AppearanceLight and AppearanceAuto
  THEME_EXPECT_TEXT(std::string("dark"), std::string(theme::AppearanceName(theme::Appearance::Dark)));
  THEME_EXPECT_TEXT(std::string("light"), std::string(theme::AppearanceName(theme::Appearance::Light)));
  THEME_EXPECT_TEXT(std::string("auto"), std::string(theme::AppearanceName(theme::Appearance::Auto)));
  UR_EXPECT_TRUE(theme::StyleRequestFor(theme::Appearance::Dark) == theme::StyleRequest::ForceDark);
  UR_EXPECT_TRUE(theme::StyleRequestFor(theme::Appearance::Light) == theme::StyleRequest::ForceLight);
  UR_EXPECT_TRUE(theme::StyleRequestFor(theme::Appearance::Auto) ==
                 theme::StyleRequest::FollowDesktop);
}

// A palette color reads as the scheme in force at the read.
UR_TEST(ThemePalette_AColorReadsTheSchemeInForce) {
  theme::SetCurrentScheme(theme::Scheme::Light);
  const Rgba light = urnw::kUrBackground;
  theme::SetCurrentScheme(theme::Scheme::Dark);
  const Rgba dark = urnw::kUrBackground;
  THEME_EXPECT_TEXT(std::string("#dcdfe4"), urnw::HexOf(light));
  THEME_EXPECT_TEXT(std::string("#101010"), urnw::HexOf(dark));
  UR_EXPECT_NEAR(0.35, urnw::kUrPink.WithAlpha(0.35).Get().a, 1e-9);
}

// The choice of a row of linked toggles: the action blue against the toggles
// beside it (libadwaita's fill, the text color at 10%) on every surface such a
// row sits on, and its label on the fill, at rest, hovered and pressed.
UR_TEST(ThemePalette_ASegmentsChoiceShowsInBothSchemes) {
  for (const theme::Scheme scheme : {theme::Scheme::Dark, theme::Scheme::Light}) {
    const bool light = scheme == theme::Scheme::Light;
    const Rgba blue = Hex(Token("blue", scheme));
    const Rgba ink = Hex(Token("onFill", scheme));
    const Rgba text = Hex(Token("text", scheme));
    for (const char* surface : {"page", "raised"}) {
      ExpectContrast(std::string("a segment's choice on ") + surface, blue,
                     Over(text, 0.1, Hex(Token(surface, scheme))), 3.0);
    }
    ExpectContrast("a segment's label", ink, blue, 4.5);
    // the css mixes #101010 in at 8% and 12% in dark
    const Rgba hovered = light ? Hex(Token("blueHover", scheme)) : Over(Hex("#101010"), 0.08, blue);
    const Rgba pressed = light ? Hex(Token("bluePress", scheme)) : Over(Hex("#101010"), 0.12, blue);
    ExpectContrast("a segment's label, hovered", ink, hovered, 4.5);
    ExpectContrast("a segment's label, pressed", ink, pressed, 4.5);
  }
}

// DESIGNSTYLE "Colour palettes": every colour the app defines comes from the guide's ramps,
// ladders and mixed roles. One that does not is named here with what it is for.
UR_TEST(ThemePalette_EveryColourStandsInTheGuide) {
  const std::set<std::string> guide = {
      // the ramps: blue, pink, red, yellow, green
      "#E5F2FD", "#D6E6F4", "#A4C4F4", "#638BFC", "#2A60FF", "#0039DE", "#1000CD", "#1B119A",
      "#1A1460", "#FAE7FF", "#F5CEFF", "#ED8FFF", "#E974FE", "#DC40F5", "#C320D9", "#A417B4",
      "#721778", "#4B0151", "#FFE5E1", "#FFCEC7", "#FFABA0", "#FF6C58", "#F8523B", "#E5351D",
      "#C12914", "#7B2215", "#421006", "#F9FFCF", "#EFF7BB", "#E9F37D", "#E6EA23", "#D7DC00",
      "#BFC300", "#9B9E00", "#797C00", "#444600", "#D6FFC8", "#B0FF97", "#87FB67", "#53F12A",
      "#31D70B", "#21AC04", "#1B8308", "#185710", "#063102",
      // the ladders, white and ink, chips, grid lines and idle marks
      "#101010", "#151515", "#1C1C1C", "#242424", "#2A2A2A", "#2B2B2B", "#FFFFFF", "#989898",
      "#5A5A5A", "#DCDFE4", "#E4E7EB", "#E9EBEF", "#F1F3F7", "#C9CCD1", "#A9AEB6", "#4A4D52",
      "#5C6066", "#000000",
      // the filled blue under the pointer
      "#2152E6", "#1A47CC",
      // the mixed roles
      "#A0221A", "#245785", "#F5C242", "#734A00", "#FFC400", "#6A5100", "#4F5C00", "#9C7000",
      // the referral panel's gold, and the grey of a provider not added
      "#F5B93C", "#6B7280"};
  const std::map<std::string, const char*> named = {
      // one step beside a role on purpose, so a live switch tells two spans apart (kSpanColors)
      {"#A0221B", "kSpanColors: the coral beside danger"},
      {"#6A5101", "kSpanColors: the referral gold beside the gold"},
      {"#5C6067", "kSpanColors: decoration beside faint text"},
      {"#989899", "kSpanColors: faint text beside the secondary"},
      {"#FF6C59", "kSpanColors: danger beside the coral"},
      {"#2A60FE", "kSpanColors: the series blue beside the status dot"},
      // used by the screens from before the sidecar alone: listed for them, not yet moved
      {"#D3D3D3", "old: a field's text"},        {"#22252A", "old: a field's text"},
      {"#C8C8C8", "old: text under the pointer"}, {"#2B2E33", "old: text under the pointer"},
      {"#8AA9FF", "old: a link under the pointer"}, {"#0731A8", "old: a link under the pointer"},
      {"#C4D3FE", "old: soft blue text"},        {"#0A3AC2", "old: soft blue text"},
      {"#D42A10", "old: the coral chip's fill"}, {"#9B7700", "old: the gold outline"},
      {"#FFE082", "old: the light gold"},        {"#FFD76A", "old: the referral gold's light form"},
      {"#575808", "old: the warning yellow"},    {"#C8604F", "old: the blocked series"},
      {"#A04030", "old: the blocked series"},    {"#C8901A", "old: the referral gold, drawn"},
      {"#FFE38A", "old: the referral gold, pale"}, {"#241A05", "old: ink on a gold fill"},
  };
  const auto check = [&](std::string hex, const std::string& where) {
    for (char& c : hex) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    UR_EXPECT_TRUE_MSG(where + " " + hex + " is in no table of the guide",
                       guide.count(hex) == 1 || named.count(hex) == 1);
  };
  for (const theme::CssToken& token : theme::kCssTokens) {
    for (const std::string value : {std::string(token.dark), std::string(token.light)}) {
      for (size_t at = value.find('#'); at != std::string::npos; at = value.find('#', at + 1)) {
        check(value.substr(at, 7), token.name);
      }
    }
  }
  // the drawing palette, as the header writes it
  const std::string code = urnw::testing::wiring::ReadCode("ThemePalette.hpp");
  size_t drawn = 0;
  for (size_t at = code.find("RgbHex(0x"); at != std::string::npos; at = code.find("RgbHex(0x", at + 1)) {
    check("#" + code.substr(at + 9, 6), "a drawing colour");
    ++drawn;
  }
  UR_EXPECT_TRUE(drawn > 60);
}
