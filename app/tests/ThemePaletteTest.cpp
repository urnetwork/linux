// The two color schemes (ThemePalette.hpp; owner, 2026-12-07): dark stays as
// it was, light is the approved map's dim column, every light text color keeps
// 4.5:1 and every light icon 3:1 against the surfaces it sits on, a span's
// palette color recolors to the other scheme and back without ambiguity, and
// the Appearance setting defaults to Auto, which follows the desktop.
// SPDX-License-Identifier: MPL-2.0
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "ThemePalette.hpp"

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

// The light surfaces a role can sit on: the page, a raised surface, a card,
// and the lifted fills of a hovered, selected or pressed row.
std::vector<std::string> LightSurfaces() {
  return {"page", "raised", "card", "lift", "lift2", "lift3"};
}

}  // namespace

// Every role's dark value is the literal the stylesheets carried, so the dark
// scheme renders exactly as it did.
UR_TEST(ThemePalette_DarkStaysAsItWas) {
  const std::vector<std::pair<const char*, const char*>> dark = {
      {"page", "#101010"},          {"raised", "#151515"},        {"card", "#1C1C1C"},
      {"lift", "#1C1C1C"},          {"lift2", "#242424"},         {"lift3", "#2A2A2A"},
      {"text", "#F8F8F8"},          {"textBright", "#FFFFFF"},    {"textMuted", "#989898"},
      {"textFaint", "#5A5A5A"},     {"textInput", "#D3D3D3"},     {"textHover", "#C8C8C8"},
      {"line", "#FFFFFF"},          {"shade", "#000000"},         {"blue", "#638BFC"},
      {"blueText", "#638BFC"},      {"blueTextHover", "#8AA9FF"}, {"blueSoftText", "#C4D3FE"},
      {"onFill", "#101010"},        {"pink", "#ED8FFF"},          {"green", "#87FB67"},
      {"amber", "#F5C242"},         {"danger", "#F8523B"},        {"coral", "#FF6C58"},
      {"coralFill", "#FF6C58"},     {"gold", "#FFC400"},          {"goldLine", "#FFC400"},
      {"goldLight", "#FFE082"},     {"refGold", "#F5B93C"},       {"refGoldLight", "#FFD76A"},
      {"warn", "#E6EA23"},          {"info", "#D6E6F4"},          {"accent", "#EFF7BB"},
      {"accentFill", "#EFF7BB"},    {"accentFillHover", "#F5FBD1"},
      {"accentFillActive", "#D9E3A3"}, {"accentLine", "#EFF7BB"},
      {"chipFill", "#2B2B2B"},      {"overImageText", "#FFFFFF"}, {"overImageHalo", "none"},
  };
  UR_EXPECT_EQ(dark.size(), sizeof(theme::kCssTokens) / sizeof(theme::kCssTokens[0]));
  for (const auto& [name, value] : dark) {
    THEME_EXPECT_TEXT(std::string(value), Token(name, theme::Scheme::Dark));
  }

  // and the drawing palette's dark values are the ones it had
  const std::vector<std::pair<const ThemedRgba*, const char*>> palette = {
      {&urnw::kUrGreen, "#87fb67"},          {&urnw::kUrPink, "#ed8fff"},
      {&urnw::kUrCoral, "#ff6c58"},          {&urnw::kUrMutedCoral, "#c8604f"},
      {&urnw::kUrAmber, "#f5c242"},          {&urnw::kUrElectricBlue, "#0039de"},
      {&urnw::kUrLightBlue, "#d6e6f4"},      {&urnw::kUrYellow, "#e6ea23"},
      {&urnw::kUrBackground, "#101010"},     {&urnw::kUrCardBackground, "#1c1c1c"},
      {&urnw::kUrText, "#ffffff"},           {&urnw::kUrBodyText, "#f8f8f8"},
      {&urnw::kUrTextMuted, "#989898"},      {&urnw::kUrTextFaint, "#5a5a5a"},
      {&urnw::kUrBorderBase, "#ffffff"},     {&urnw::kUrDanger, "#f8523b"},
      {&urnw::kUrAccent, "#eff7bb"},         {&urnw::kUrStatusBlue, "#2a60ff"},
      {&urnw::kProGold, "#ffc400"},          {&urnw::kProGoldLight, "#ffe082"},
      {&urnw::kReferralGold, "#f5b93c"},     {&urnw::kReferralGoldLight, "#ffd76a"},
      {&urnw::kReferralGoldPale, "#ffe38a"}, {&urnw::kReferralGoldInk, "#241a05"},
      {&urnw::kUrOverImageText, "#ffffff"},  {&urnw::kUrConnectShape, "#1c1c1c"},
      {&urnw::kUrConnectShapeHover, "#242424"}, {&urnw::kUrConnectedGreen, "#87fb67"},
  };
  for (const auto& [color, hex] : palette) THEME_EXPECT_TEXT(std::string(hex), urnw::HexOf(color->dark));
  UR_EXPECT_NEAR(0.12, urnw::kUrBorderBase.dark.a, 1e-9);
}

// The light values the approved map names (design1207 Palette.dc.html, the dim
// column): the surfaces, the two text colors, the button blue, the pink link,
// the active tab, and the status dot it keeps.
UR_TEST(ThemePalette_LightIsTheApprovedMap) {
  const theme::Scheme light = theme::Scheme::Light;
  THEME_EXPECT_TEXT(std::string("#DCDFE4"), Token("page", light));
  THEME_EXPECT_TEXT(std::string("#E9EBEF"), Token("raised", light));
  THEME_EXPECT_TEXT(std::string("#DCDFE4"), Token("card", light));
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
  THEME_EXPECT_TEXT(std::string("#f4f5f7"), urnw::HexOf(urnw::kUrConnectShapeHover.light));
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
  THEME_EXPECT_TEXT(std::string("<span fgcolor=\"#176103\">a</span><span color='#4a4d52'>b</span>"),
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
  THEME_EXPECT_TEXT(std::string(".a { color: #F8F8F8; background-color: alpha(#FFFFFF, .12); }\n"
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
