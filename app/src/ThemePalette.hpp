// The app's two color schemes (owner, 2026-12-07): the dark one it has always
// had, and the light one, the "dim" column of the approved map (design1207,
// Palette.dc.html), with the Appearance setting that picks one: Dark, Light,
// or Auto, the default, which follows the desktop's color scheme.
//
// A light theme changes colors only: every stylesheet keeps its rules and
// metrics, and only the colors they name change. So a stylesheet names a color
// by its role, `$name`, and RenderCss writes it out for a scheme from
// kCssTokens. A cairo drawing or a pango span reads a ThemedRgba, whose value
// is the scheme's in force at the read, so it reads where it draws and never
// once at construction. The theme host (ThemeHost.hpp) is the one writer of
// the scheme: on a change it renders every stylesheet again, recolors the
// spans already on screen (RemapMarkupColors) and redraws every widget.
//
// Dark values are the palette as it was: dark stays identical. Light values
// are the map's (page #DCDFE4, raised surfaces #E9EBEF, cards #DCDFE4, text
// #101010 and #4A4D52, the action blue #2A60FF, the pink link #A417B4, the
// active tab #C320D9, the coral icon #E5351D), and for every color the map
// does not cover, values derived to keep text at 4.5:1 and icons at 3:1
// against the light surfaces they sit on. ThemePaletteTest pins both.
//
// Pure: no GTK, so the tests read it as the app does. Every read and write
// happens on the GTK main loop.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace urnw {

// Plain sRGB color for cairo drawing (the widget styles use CSS instead:
// both pull from this one palette; keep them in sync).
struct Rgba {
  double r = 0;
  double g = 0;
  double b = 0;
  double a = 1;
  constexpr Rgba WithAlpha(double alpha) const { return Rgba{r, g, b, alpha}; }
};

// 0xRRGGBB as an Rgba.
constexpr Rgba RgbHex(std::uint32_t rgb, double alpha = 1.0) {
  return Rgba{((rgb >> 16) & 0xFF) / 255.0, ((rgb >> 8) & 0xFF) / 255.0, (rgb & 0xFF) / 255.0,
              alpha};
}

// "#rrggbb", lower case, the alpha dropped: the form a pango span carries.
inline std::string HexOf(const Rgba& color) {
  char buf[8];
  std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", static_cast<int>(color.r * 255 + 0.5),
                static_cast<int>(color.g * 255 + 0.5), static_cast<int>(color.b * 255 + 0.5));
  return buf;
}

namespace theme {

enum class Scheme { Dark, Light };

namespace detail {
inline Scheme& SchemeSlot() {
  static Scheme scheme = Scheme::Dark;
  return scheme;
}
}  // namespace detail

// The scheme in force: dark until the theme host reads the style manager.
inline Scheme CurrentScheme() { return detail::SchemeSlot(); }
inline bool LightInForce() { return CurrentScheme() == Scheme::Light; }
// The theme host's write, and the tests'.
inline void SetCurrentScheme(Scheme scheme) { detail::SchemeSlot() = scheme; }

// The Appearance setting. Auto follows the desktop's color scheme (the XDG
// portal's org.freedesktop.appearance color-scheme, read by libadwaita's
// style manager, live). Dark is the default (owner 2026-12-07: "The default
// app should be dark mode"), the sdk's for nothing stored too: a fresh install
// is dark from its first frame and never follows the desktop until asked to.
enum class Appearance { Dark, Light, Auto };
inline constexpr Appearance kDefaultAppearance = Appearance::Dark;

// The stored form.
inline const char* AppearanceName(Appearance appearance) {
  switch (appearance) {
    case Appearance::Dark:
      return "dark";
    case Appearance::Light:
      return "light";
    case Appearance::Auto:
      break;
  }
  return "auto";
}

// A stored value back; anything unknown, or nothing, is the default (dark).
inline Appearance ParseAppearance(std::string_view name) {
  if (name == "dark") return Appearance::Dark;
  if (name == "light") return Appearance::Light;
  if (name == "auto") return Appearance::Auto;
  return kDefaultAppearance;
}

// What the theme host asks libadwaita's style manager for. FollowDesktop is
// its default scheme, which is light unless the desktop prefers dark: GNOME's
// "Default" style says no preference and draws light, so Auto reads it as light.
enum class StyleRequest { ForceDark, ForceLight, FollowDesktop };

inline StyleRequest StyleRequestFor(Appearance appearance) {
  switch (appearance) {
    case Appearance::Dark:
      return StyleRequest::ForceDark;
    case Appearance::Light:
      return StyleRequest::ForceLight;
    case Appearance::Auto:
      break;
  }
  return StyleRequest::FollowDesktop;
}

}  // namespace theme

// A palette color in both schemes. It converts to the Rgba of the scheme in
// force at the conversion, so a drawing or a span reads it where it draws.
struct ThemedRgba {
  Rgba dark;
  Rgba light;
  constexpr Rgba For(theme::Scheme scheme) const {
    return scheme == theme::Scheme::Light ? light : dark;
  }
  Rgba Get() const { return For(theme::CurrentScheme()); }
  operator Rgba() const { return Get(); }
  constexpr ThemedRgba WithAlpha(double alpha) const {
    return ThemedRgba{dark.WithAlpha(alpha), light.WithAlpha(alpha)};
  }
};

// One color in both schemes: what stays the same in light (a status dot the
// map keeps, a data color, ink on a fill that keeps its color).
constexpr ThemedRgba Fixed(const Rgba& color) { return ThemedRgba{color, color}; }

// ---- the palette (apple app dark theme parity in dark; exact values) -------
// Series/semantic colors:
inline constexpr ThemedRgba kUrGreen{RgbHex(0x87FB67), RgbHex(0x176103)};
inline constexpr ThemedRgba kUrPink{RgbHex(0xED8FFF), RgbHex(0xA417B4)};  // the map's link
inline constexpr ThemedRgba kUrCoral{RgbHex(0xFF6C58), RgbHex(0xA01C04)};
inline constexpr ThemedRgba kUrMutedCoral{RgbHex(0xC8604F), RgbHex(0x8D392C)};
inline constexpr ThemedRgba kUrAmber{RgbHex(0xF5C242), RgbHex(0x6E5006)};  // idle/none
inline constexpr ThemedRgba kUrElectricBlue = Fixed(RgbHex(0x0039DE));  // 5.9:1 on the light page
// transport bar carriers (apple urLightBlue / urYellow): H1 and whodis pump
inline constexpr ThemedRgba kUrLightBlue{RgbHex(0xD6E6F4), RgbHex(0x245785)};
inline constexpr ThemedRgba kUrYellow{RgbHex(0xE6EA23), RgbHex(0x575808)};
// Surfaces and text:
inline constexpr ThemedRgba kUrBackground{RgbHex(0x101010), RgbHex(0xDCDFE4)};
inline constexpr ThemedRgba kUrCardBackground{RgbHex(0x1C1C1C), RgbHex(0xDCDFE4)};
inline constexpr ThemedRgba kUrText{RgbHex(0xFFFFFF), RgbHex(0x101010)};
// Body text in a span: off-white, never pure white, in dark (kUrText is pure
// white); the page's ink in light.
inline constexpr ThemedRgba kUrBodyText{RgbHex(0xF8F8F8), RgbHex(0x101010)};
inline constexpr ThemedRgba kUrTextMuted{RgbHex(0x989898), RgbHex(0x4A4D52)};
inline constexpr ThemedRgba kUrTextFaint{RgbHex(0x5A5A5A), RgbHex(0x5C6067)};
// borders + chart axis
inline constexpr ThemedRgba kUrBorderBase{RgbHex(0xFFFFFF, 0.12), RgbHex(0x101010, 0.12)};
inline constexpr ThemedRgba kUrDanger{RgbHex(0xF8523B), RgbHex(0x9F1A08)};
inline constexpr ThemedRgba kUrAccent{RgbHex(0xEFF7BB), RgbHex(0x4F5A0B)};
// The connect status dot while idle, the one color the map keeps in both
// schemes (3.7:1 on the light page, an icon).
inline constexpr ThemedRgba kUrStatusBlue = Fixed(RgbHex(0x2A60FF));
// Pro gold. The ONE entitlement colour (the Account plan value, the account
// avatar's Pro ring); nothing else may wear it.
inline constexpr ThemedRgba kProGold{RgbHex(0xFFC400), RgbHex(0x6A5100)};
inline constexpr ThemedRgba kProGoldLight{RgbHex(0xFFE082), RgbHex(0x6B5200)};
// Referral gold. The ur.io referral-panel palette, used only for the referral
// king-frog moments -- deliberately a warmer gold than kProGold so the Pro
// value keeps its meaning (and distinct from kUrAmber, a status colour).
// kReferralGold is drawn only (panel washes, strokes, the progress track), so
// its light value stays golden over the light page; the others are text.
inline constexpr ThemedRgba kReferralGold{RgbHex(0xF5B93C), RgbHex(0xC8901A)};
inline constexpr ThemedRgba kReferralGoldLight{RgbHex(0xFFD76A), RgbHex(0x6E5000)};
inline constexpr ThemedRgba kReferralGoldPale{RgbHex(0xFFE38A), RgbHex(0x6B5100)};
inline constexpr ThemedRgba kReferralGoldInk = Fixed(RgbHex(0x241A05));  // ink on a gold fill
// Text that was white over a dark image or illustration (the login
// carousel's headline over its photos): white on the dark scheme, and on the
// light one the bright pink, never the light scheme's ink (owner 2026-12-07:
// "if there was white text and it is over a dark image, use pink not black"),
// with a soft dark halo behind just its letters there (kOverImageHalo).
inline constexpr ThemedRgba kUrOverImageText{RgbHex(0xFFFFFF), RgbHex(0xED8FFF)};
// That halo on the light scheme, a text-shadow (the image itself is never
// darkened): eight 3 px blacks for the letters' edges and two 6 px for the
// glow. It holds the pink at 4.5:1 or better on every pixel within 1 px of
// every glyph: 5.67:1 at the worst, over LoginCarousel1-3.jpg with the
// headline laid out in its own faces at every size the carousel takes,
// blending black as GTK does on an SDR display (in sRGB). None on the dark
// scheme, which is as it was.
inline constexpr const char* kOverImageHalo =
    "0 0 3px #000000, 0 0 3px #000000, 0 0 3px #000000, 0 0 3px #000000, "
    "0 0 3px #000000, 0 0 3px #000000, 0 0 3px #000000, 0 0 3px #000000, "
    "0 0 6px #000000, 0 0 6px #000000";
// The connect screen's connect shape (the connect hero's lit globe), resting
// and hovered: the ground lifted by 0x0C and 0x14 in dark, as it was; on the
// light scheme the white of the map's connect shape, hovered toward white
// (the owner's revised light connect screen, 2026-12-07: "actually use a white
// connector shape"). The page's ink holds 15.9:1 on it, and the light connect
// circle #2A60FF 4.2:1.
inline constexpr ThemedRgba kUrConnectShape{RgbHex(0x1C1C1C), RgbHex(0xE9EBEF)};
inline constexpr ThemedRgba kUrConnectShapeHover{RgbHex(0x242424), RgbHex(0xF4F5F7)};
// The connect screen's connected green: the added providers' dots inside the
// connect shape and the status dot beside "Connected to N providers" under
// it, one entry so the two cannot drift; the brand green on the dark scheme,
// as it was, the dim green on the light one ("the green dot next to
// 'connected to N providers' should match the dot color in the connector
// shape, dim green"). 4.1:1 on the shape and 3.7:1 on the page, a mark.
inline constexpr ThemedRgba kUrConnectedGreen{RgbHex(0x87FB67), RgbHex(0x1B8308)};

namespace theme {

// Every palette color a pango span may carry. A span's color is written once,
// when its markup is set, so the live switch recolors the spans on screen by
// these pairs (RemapMarkupColors). One dark color per light color and back:
// ThemePaletteTest holds the list to that, so a recolor is never ambiguous.
inline constexpr const ThemedRgba* kSpanColors[] = {
    &kUrGreen,     &kUrPink,     &kUrCoral,       &kUrMutedCoral, &kUrAmber,      &kUrElectricBlue,
    &kUrLightBlue, &kUrYellow,   &kUrBodyText,    &kUrTextMuted,  &kUrTextFaint,  &kUrDanger,
    &kUrAccent,    &kUrStatusBlue, &kProGold,     &kProGoldLight, &kReferralGoldLight,
    &kReferralGoldPale,
};

// `markup` with each palette color of a span's color attribute (foreground,
// fgcolor, color) written for `to` where it was written for `from`. Anything
// else, a data color included, stays as it was.
inline std::string RemapMarkupColors(std::string_view markup, Scheme from, Scheme to) {
  if (from == to) return std::string(markup);
  auto isHex = [](char c) {
    return ('0' <= c && c <= '9') || ('a' <= c && c <= 'f') || ('A' <= c && c <= 'F');
  };
  auto lower = [](char c) { return ('A' <= c && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
  auto isNameChar = [](char c) { return ('a' <= c && c <= 'z') || c == '_'; };
  std::string out;
  out.reserve(markup.size());
  size_t copied = 0;
  for (size_t at = markup.find('='); at != std::string_view::npos; at = markup.find('=', at + 1)) {
    // the attribute's name, ending where the '=' and any spaces before it start
    size_t nameEnd = at;
    while (0 < nameEnd && markup[nameEnd - 1] == ' ') --nameEnd;
    size_t nameStart = nameEnd;
    while (0 < nameStart && isNameChar(markup[nameStart - 1])) --nameStart;
    const std::string_view name = markup.substr(nameStart, nameEnd - nameStart);
    if (name != "foreground" && name != "fgcolor" && name != "color") continue;
    // the value: a quote, then #rrggbb, then the same quote
    size_t value = at + 1;
    while (value < markup.size() && markup[value] == ' ') ++value;
    if (markup.size() < value + 9) continue;
    const char quote = markup[value];
    if ((quote != '\'' && quote != '"') || markup[value + 1] != '#' ||
        markup[value + 8] != quote) {
      continue;
    }
    std::string hex = "#";
    bool valid = true;
    for (size_t i = value + 2; i < value + 8; ++i) {
      if (!isHex(markup[i])) valid = false;
      hex.push_back(lower(markup[i]));
    }
    if (!valid) continue;
    for (const ThemedRgba* color : kSpanColors) {
      if (HexOf(color->For(from)) != hex) continue;
      out.append(markup.substr(copied, value + 1 - copied));
      out.append(HexOf(color->For(to)));
      copied = value + 8;
      break;
    }
  }
  out.append(markup.substr(copied));
  return out;
}

// ---- the stylesheets' color roles ------------------------------------------
// A stylesheet names each color by its role, `$name`, and RenderCss writes the
// role's value for the scheme. A value is any CSS color, so a role can sit
// inside alpha() and mix() as the literal it replaced did. The dark values are
// the literals the stylesheets carried.
struct CssToken {
  const char* name;
  const char* dark;
  const char* light;
};

inline constexpr CssToken kCssTokens[] = {
    // surfaces: the page, what sits raised on it (sheets, the nav rail, pane
    // and group headers, the status strip), a card, and the fills a row,
    // a nav item or a floating notice lifts to (light lifts toward white)
    {"page", "#101010", "#DCDFE4"},
    {"raised", "#151515", "#E9EBEF"},
    {"card", "#1C1C1C", "#DCDFE4"},
    {"lift", "#1C1C1C", "#F2F3F6"},
    {"lift2", "#242424", "#F7F8FA"},
    {"lift3", "#2A2A2A", "#FCFCFD"},
    // text, and the ink of hairlines, tints and skeletons (inside alpha())
    {"text", "#F8F8F8", "#101010"},
    {"textBright", "#FFFFFF", "#101010"},
    {"textMuted", "#989898", "#4A4D52"},
    {"textFaint", "#5A5A5A", "#5C6067"},
    {"textInput", "#D3D3D3", "#22252A"},
    {"textHover", "#C8C8C8", "#2B2E33"},
    {"line", "#FFFFFF", "#101010"},
    {"shade", "#000000", "#FFFFFF"},
    // the action blue: a fill, its text and links, and the ink on a fill
    // (dark ink on the dark scheme's blue, white on the light one's)
    {"blue", "#638BFC", "#2A60FF"},
    {"blueText", "#638BFC", "#0B3FD9"},
    {"blueTextHover", "#8AA9FF", "#0731A8"},
    {"blueSoftText", "#C4D3FE", "#0A3AC2"},
    {"onFill", "#101010", "#FFFFFF"},
    // states and accents as text, icons and tints
    {"pink", "#ED8FFF", "#A417B4"},
    {"green", "#87FB67", "#176103"},
    {"amber", "#F5C242", "#6E5006"},
    {"danger", "#F8523B", "#9F1A08"},
    {"coral", "#FF6C58", "#A01C04"},
    {"coralFill", "#FF6C58", "#D42A10"},
    {"gold", "#FFC400", "#6A5100"},
    {"goldLine", "#FFC400", "#9B7700"},
    {"goldLight", "#FFE082", "#6B5200"},
    {"refGold", "#F5B93C", "#704E06"},
    {"refGoldLight", "#FFD76A", "#6E5000"},
    {"warn", "#E6EA23", "#575808"},
    {"info", "#D6E6F4", "#245785"},
    // the pale accent: the selected nav item's bar takes the map's active tab
    // color in light, and a primary fill the light action blue, as the pale
    // lime has no edge against a light surface
    {"accent", "#EFF7BB", "#C320D9"},
    {"accentFill", "#EFF7BB", "#2A60FF"},
    {"accentFillHover", "#F5FBD1", "#2152E6"},
    {"accentFillActive", "#D9E3A3", "#1A47CC"},
    {"accentLine", "#EFF7BB", "#2A60FF"},
    // the Advanced row's chips (design1207 Drawer.dc.html): a pill in the
    // info blue on this fill
    {"chipFill", "#2B2B2B", "#CDD1D8"},
    // text over a dark image (kUrOverImageText): white, and the bright pink
    // on the light scheme, never its ink, with the halo behind its letters
    // there (kOverImageHalo; a text-shadow, not a color)
    {"overImageText", "#FFFFFF", "#ED8FFF"},
    {"overImageHalo", "none", kOverImageHalo},
};

inline const CssToken* FindCssToken(std::string_view name) {
  for (const CssToken& token : kCssTokens) {
    if (name == token.name) return &token;
  }
  return nullptr;
}

inline bool IsCssTokenChar(char c) {
  return ('a' <= c && c <= 'z') || ('A' <= c && c <= 'Z') || ('0' <= c && c <= '9');
}

// The names of the `$name` roles `stylesheet` uses, in order, repeats included.
inline std::vector<std::string> CssTokenNames(std::string_view stylesheet) {
  std::vector<std::string> names;
  for (size_t at = stylesheet.find('$'); at != std::string_view::npos;
       at = stylesheet.find('$', at + 1)) {
    size_t end = at + 1;
    while (end < stylesheet.size() && IsCssTokenChar(stylesheet[end])) ++end;
    names.emplace_back(stylesheet.substr(at + 1, end - at - 1));
  }
  return names;
}

// `stylesheet` with every `$name` written as the role's value for `scheme`. A
// name with no role stays as it is, so GTK's parser reports it (and
// ThemePaletteTest fails on it first).
inline std::string RenderCss(std::string_view stylesheet, Scheme scheme) {
  std::string out;
  out.reserve(stylesheet.size());
  size_t copied = 0;
  for (size_t at = stylesheet.find('$'); at != std::string_view::npos;
       at = stylesheet.find('$', at + 1)) {
    size_t end = at + 1;
    while (end < stylesheet.size() && IsCssTokenChar(stylesheet[end])) ++end;
    const CssToken* token = FindCssToken(stylesheet.substr(at + 1, end - at - 1));
    if (!token) continue;
    out.append(stylesheet.substr(copied, at - copied));
    out.append(scheme == Scheme::Light ? token->light : token->dark);
    copied = end;
  }
  out.append(stylesheet.substr(copied));
  return out;
}

}  // namespace theme
}  // namespace urnw
