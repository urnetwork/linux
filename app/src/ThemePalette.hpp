// The app's two color schemes (owner, 2026-12-07): the dark one it has always
// had, and the light one, the "dim" column of the approved map (design1207,
// Palette.dc.html) as the light-theme review settled it (theme-review-1207,
// "All of it"), with the Appearance setting that picks one: Dark, the
// default, Light, or Auto, which follows the desktop's color scheme.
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
// Dark values are the palette as it was: dark stays identical, but for the
// focus ring the review gave both schemes. Light values are the map's and
// the review's: the page #DCDFE4, raised surfaces and cards on the page
// #E9EBEF (cards in a sheet #DCDFE4), text #101010 and #4A4D52, the action
// blue #2A60FF darkening to #2152E6 and #1A47CC under the pointer, hover one
// step up the ladder #DCDFE4 > #E4E7EB > #E9EBEF > #F1F3F7 and never past it,
// hairlines of ink at 16%, the pink link #A417B4, the active tab #C320D9;
// every text color at least 4.5:1 and every mark 3:1 on #DCDFE4 and #E9EBEF.
// ThemePaletteTest pins both, with those floors.
//
// Pure: no GTK, so the tests read it as the app does. Every read and write
// happens on the GTK main loop.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cmath>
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
inline constexpr ThemedRgba kUrGreen{RgbHex(0x87FB67), RgbHex(0x185710)};  // success text
inline constexpr ThemedRgba kUrPink{RgbHex(0xED8FFF), RgbHex(0xA417B4)};  // the map's link
// the error voice: the danger red in light, one step over (#A0221B) so a live
// switch's span recolor tells the two apart (kSpanColors)
inline constexpr ThemedRgba kUrCoral{RgbHex(0xFF6C58), RgbHex(0xA0221B)};
inline constexpr ThemedRgba kUrMutedCoral{RgbHex(0xC8604F), RgbHex(0xA04030)};  // the blocked series
inline constexpr ThemedRgba kUrAmber{RgbHex(0xF5C242), RgbHex(0x734A00)};  // idle/none
// Blue dots and chart series (the used data, the P2P transport): #0039DE in
// light (5.9:1 on the page); in dark, where #0039DE is a fill only (2.1:1 on
// a card), the status dot's blue (3.4:1 on a card), one step under its
// #2A60FF so a live switch's span recolor tells the two apart (kSpanColors;
// the dark-theme review)
inline constexpr ThemedRgba kUrElectricBlue{RgbHex(0x2A60FE), RgbHex(0x0039DE)};
// transport bar carriers (apple urLightBlue / urYellow): H1 and whodis pump
inline constexpr ThemedRgba kUrLightBlue{RgbHex(0xD6E6F4), RgbHex(0x245785)};
inline constexpr ThemedRgba kUrYellow{RgbHex(0xE6EA23), RgbHex(0x575808)};
// Surfaces and text:
inline constexpr ThemedRgba kUrBackground{RgbHex(0x101010), RgbHex(0xDCDFE4)};
inline constexpr ThemedRgba kUrCardBackground{RgbHex(0x1C1C1C), RgbHex(0xDCDFE4)};
inline constexpr ThemedRgba kUrText{RgbHex(0xFFFFFF), RgbHex(0x101010)};
// Body text in a span: the primary text, white in dark (the dark-theme
// review: one primary text, #FFFFFF), the page's ink in light.
inline constexpr ThemedRgba kUrBodyText{RgbHex(0xFFFFFF), RgbHex(0x101010)};
inline constexpr ThemedRgba kUrTextMuted{RgbHex(0x989898), RgbHex(0x4A4D52)};
// Faint text, placeholders and faint icons: in dark the secondary grey (the
// dark-theme review: #5A5A5A was 2.5:1 on a card), one step over its #989898
// so a live switch's span recolor tells the two apart (kSpanColors).
inline constexpr ThemedRgba kUrTextFaint{RgbHex(0x989899), RgbHex(0x5C6066)};
// Decoration, never text: progress tracks, the empty part of a bar,
// dividers and disabled content, #5A5A5A in dark as faint text was; in light
// faint text's #5C6066, one step over (#5C6067) for the span recolor.
inline constexpr ThemedRgba kUrDecor{RgbHex(0x5A5A5A), RgbHex(0x5C6067)};
// borders + chart axis: the hairline, ink at 16% in light
inline constexpr ThemedRgba kUrBorderBase{RgbHex(0xFFFFFF, 0.12), RgbHex(0x101010, 0.16)};
// Danger and error text: one red, the coral, in dark (the dark-theme review;
// #F8523B is gone), one step over its #FF6C58 so a live switch's span recolor
// tells danger from the coral (kSpanColors); #A0221A in light.
inline constexpr ThemedRgba kUrDanger{RgbHex(0xFF6C59), RgbHex(0xA0221A)};
inline constexpr ThemedRgba kUrAccent{RgbHex(0xEFF7BB), RgbHex(0x4F5C00)};
// The connect status dot while idle, the one color the map keeps in both
// schemes (3.7:1 on the light page, an icon).
inline constexpr ThemedRgba kUrStatusBlue = Fixed(RgbHex(0x2A60FF));
// Pro gold. The ONE entitlement colour (the Account plan value, the account
// avatar's Pro ring); nothing else may wear it.
inline constexpr ThemedRgba kProGold{RgbHex(0xFFC400), RgbHex(0x6A5100)};
inline constexpr ThemedRgba kProGoldLight{RgbHex(0xFFE082), RgbHex(0x6A5100)};
// Referral gold. The ur.io referral-panel palette, used only for the referral
// king-frog moments -- deliberately a warmer gold than kProGold so the Pro
// value keeps its meaning (and distinct from kUrAmber, a status colour).
// kReferralGold is drawn only (panel washes, strokes, the progress track), so
// its light value stays golden over the light page; the others are text.
inline constexpr ThemedRgba kReferralGold{RgbHex(0xF5B93C), RgbHex(0xC8901A)};
// gold text is #6A5100 in light; the referral gold one step over (#6A5101),
// as the Pro gold is in the spans too (kSpanColors)
inline constexpr ThemedRgba kReferralGoldLight{RgbHex(0xFFD76A), RgbHex(0x6A5101)};
inline constexpr ThemedRgba kReferralGoldPale{RgbHex(0xFFE38A), RgbHex(0x6A5100)};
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
inline constexpr ThemedRgba kUrConnectShapeHover{RgbHex(0x242424), RgbHex(0xF1F3F7)};
// The connect shape's outer edge, a 1 px hairline on its stepped silhouette
// (the owner, 2026-12-07: "a light gray outline around the connect shape"):
// the hairline role, ink at 16% in light (a light grey, about #BBBEC2, on the
// page) and white at 12% in dark as it was; under the pointer, on the #F1F3F7
// fill, the hairline's hover in light, ink at 24%, and dark unchanged.
inline constexpr ThemedRgba kUrConnectShapeEdge = kUrBorderBase;
inline constexpr ThemedRgba kUrConnectShapeEdgeHover{RgbHex(0xFFFFFF, 0.12), RgbHex(0x101010, 0.24)};
// The connect screen's connected green: the added providers' dots inside the
// connect shape and the status dot beside "Connected to N providers" under
// it, one entry so the two cannot drift; the brand green on the dark scheme,
// as it was, the dim green on the light one ("the green dot next to
// 'connected to N providers' should match the dot color in the connector
// shape, dim green"). 4.1:1 on the shape and 3.7:1 on the page, a mark.
inline constexpr ThemedRgba kUrConnectedGreen{RgbHex(0x87FB67), RgbHex(0x1B8308)};
// A failed connection: the status dot under the connect shape and the failed
// providers' dots inside it, one role (the light-theme review); the coral in
// dark, as it was, and the map's coral icon in light (3.2:1 on the page).
inline constexpr ThemedRgba kUrFailed{RgbHex(0xFF6C58), RgbHex(0xE5351D)};
// The connect status dot while connecting: the yellow in dark, as it was, and
// the review's #9C7000 in light (3.3:1 on the page, a mark).
inline constexpr ThemedRgba kUrConnecting{RgbHex(0xE6EA23), RgbHex(0x9C7000)};
// The connect grid's grey dots. In light both the providers in evaluation and
// the evaluated, unchosen ones (not added) are the grid's grey #A9AEB6 (the
// owner, the light-theme review). In dark this is the not-added dots' slate
// #6B7280 (3.5:1 on the shape; the owner: a provider not added did not fail),
// while the dots in evaluation draw the lime #EFF7BB, not this entry
// (ConnectCanvas.cpp kDotColorsDark).
inline constexpr ThemedRgba kUrGridDot{RgbHex(0x6B7280), RgbHex(0xA9AEB6)};
// The connected illustration's light blue circle: the brand light blue
// #D6E6F4 in both schemes (the dark-theme review: dark had the windows blend
// #DAE2F9).
inline constexpr ThemedRgba kUrConnectedLightBlue{RgbHex(0xD6E6F4), RgbHex(0xD6E6F4)};
// The 1 px ring around each of the connected illustration's circles in light,
// ink at 24%, so the pale ones keep an edge on the white shape (the owner);
// none in dark.
inline constexpr ThemedRgba kUrConnectedRing{RgbHex(0x101010, 0.0), RgbHex(0x101010, 0.24)};
// The one focus ring: 2 px with a 2 px gap, the focus blue in light (5.95:1)
// and the light blue in dark (the review gave both schemes).
inline constexpr ThemedRgba kUrFocusRing{RgbHex(0xD6E6F4), RgbHex(0x0039DE)};
// The speed check's progress ring (owner 2026-12-07: "a progress spinner next
// to latency and speed ... the same idea as app download indicators in the
// app stores"): the arc in the action blue, the blue role the filled controls
// and the queued spinner take ($blue), on a track in the hairline role.
inline constexpr ThemedRgba kUrProgressArc{RgbHex(0x638BFC), RgbHex(0x2A60FF)};
inline constexpr ThemedRgba kUrProgressTrack = kUrBorderBase;
// The compute balance bar's parts beside its neutral track (kUrDecor, as the transfer
// balance's bar has it). It begins with the storage that the plan includes, in the green,
// full for what is used and light for what is left (6.5:1 and 3.7:1 on the light page,
// 13:1 and 3.5:1 on the dark card); then what was used in the pink and what is set aside in
// the amber (3.5:1 and 3.3:1 on the light page). Marks, never text, and in no span.
inline constexpr ThemedRgba kUrComputeStorageUsed = kUrGreen;
inline constexpr ThemedRgba kUrComputeStorageLeft = Fixed(RgbHex(0x1B8308));
inline constexpr ThemedRgba kUrComputeUsed{RgbHex(0xED8FFF), RgbHex(0xC320D9)};
inline constexpr ThemedRgba kUrComputeSetAside{RgbHex(0xF5C242), RgbHex(0x9C7000)};

namespace theme {

// Every palette color a pango span may carry. A span's color is written once,
// when its markup is set, so the live switch recolors the spans on screen by
// these pairs (RemapMarkupColors). One dark color per light color and back:
// ThemePaletteTest holds the list to that, so a recolor is never ambiguous.
inline constexpr const ThemedRgba* kSpanColors[] = {
    &kUrGreen,     &kUrPink,     &kUrCoral,       &kUrMutedCoral, &kUrAmber,      &kUrElectricBlue,
    &kUrLightBlue, &kUrYellow,   &kUrBodyText,    &kUrTextMuted,  &kUrTextFaint,  &kUrDanger,
    &kUrAccent,    &kUrStatusBlue, &kProGold,     &kReferralGoldLight, &kUrDecor,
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
    // and group headers, the status strip), a card on the page and a card in
    // a sheet (light: #E9EBEF on the page, #DCDFE4 in a sheet, the review)
    {"page", "#101010", "#DCDFE4"},
    {"raised", "#151515", "#E9EBEF"},
    {"card", "#1C1C1C", "#E9EBEF"},
    {"sheetCard", "#1C1C1C", "#DCDFE4"},
    // the neutral hover ladder: a fill lightens one step and never past
    // #F1F3F7 (light #DCDFE4 > #E4E7EB > #E9EBEF > #F1F3F7); dark keeps the
    // #1C1C1C/#242424/#2A2A2A steps it had. On the page: hover, then press.
    // On a raised surface or a card on the page: the top of the ladder.
    // On a card in a sheet: one and two steps up from #DCDFE4.
    {"hover", "#1C1C1C", "#E4E7EB"},
    {"press", "#2A2A2A", "#E9EBEF"},
    {"liftHover", "#1C1C1C", "#F1F3F7"},
    {"liftSelect", "#242424", "#F1F3F7"},
    {"liftPress", "#2A2A2A", "#F1F3F7"},
    {"sheetCardHover", "#242424", "#E4E7EB"},
    {"sheetCardPress", "#2A2A2A", "#E9EBEF"},
    // the sidecar's kit (DESIGNSTYLE "Brighter and darker"): hover and pressed as a layer of
    // white, which lightens whatever it lies on by one step and two, in both schemes
    {"hoverVeil", "alpha(#FFFFFF, .05)", "alpha(#FFFFFF, .25)"},
    {"pressVeil", "alpha(#FFFFFF, .06)", "alpha(#FFFFFF, .45)"},
    // a panel in a card (code, a command), on the page and on a sheet
    {"panel", "#2A2A2A", "#DCDFE4"},
    {"sheetPanel", "#2A2A2A", "#E9EBEF"},
    // the sidecar's status dots: marks, never text
    {"blueDot", "#2A60FF", "#2A60FF"},
    {"goodMark", "#87FB67", "#1B8308"},
    {"failedMark", "#FF6C58", "#E5351D"},
    // the sidecar's dangerous primary under the pointer
    {"dangerHover", "mix(#FF6C58, #101010, 0.08)", "mix(#A0221A, #101010, 0.08)"},
    {"dangerPress", "mix(#FF6C58, #101010, 0.12)", "mix(#A0221A, #101010, 0.12)"},
    // text, and the ink of tints and skeletons (inside alpha())
    {"text", "#FFFFFF", "#101010"},
    {"textBright", "#FFFFFF", "#101010"},
    {"textMuted", "#989898", "#4A4D52"},
    // faint text and placeholders: the secondary grey in dark (the dark-theme
    // review); decoration (tracks, dividers, disabled) keeps #5A5A5A
    {"textFaint", "#989898", "#5C6066"},
    {"decor", "#5A5A5A", "#5C6066"},
    {"textInput", "#D3D3D3", "#22252A"},
    {"textHover", "#C8C8C8", "#2B2E33"},
    {"line", "#FFFFFF", "#101010"},
    {"shade", "#000000", "#FFFFFF"},
    // edges: a hairline (ink at 16% in light, white at 12% in dark), a card's
    // under the pointer (24%), a control's outline (35% in both, the dark-theme
    // review), and a field's resting edge and an option card's outline (the
    // control outline in dark; light keeps faint text's #5C6066)
    {"hairline", "alpha(#FFFFFF, .12)", "alpha(#101010, .16)"},
    {"hairlineHover", "alpha(#FFFFFF, .22)", "alpha(#101010, .24)"},
    {"controlLine", "alpha(#FFFFFF, .35)", "alpha(#101010, .35)"},
    {"fieldLine", "alpha(#FFFFFF, .35)", "#5C6066"},
    // the one focus ring (kUrFocusRing): 2 px with a 2 px gap
    {"focusRing", "#D6E6F4", "#0039DE"},
    // the action blue: a fill, its text and links, and the ink on a fill
    // (dark ink on the dark scheme's blue, white on the light one's); a fill
    // darkens under the pointer in both schemes, never lightening under a
    // white label (the dark-theme review: #101010 at 8% and 12% in dark,
    // #5C81E9 and #597CE0; #2152E6 and #1A47CC in light)
    {"blue", "#638BFC", "#2A60FF"},
    {"blueHover", "mix(#638BFC, #101010, 0.08)", "#2152E6"},
    {"bluePress", "mix(#638BFC, #101010, 0.12)", "#1A47CC"},
    {"paneBlueHover", "mix(#638BFC, #101010, 0.08)", "#2152E6"},
    {"paneBluePress", "mix(#638BFC, #101010, 0.12)", "#1A47CC"},
    {"blueText", "#638BFC", "#0039DE"},
    {"blueTextHover", "#8AA9FF", "#0731A8"},
    {"blueSoftText", "#C4D3FE", "#0A3AC2"},
    {"onFill", "#101010", "#FFFFFF"},
    // the app's own secondary button: white in dark as it was, #F1F3F7 with
    // a hairline in light (white belongs to other brands' buttons)
    {"secondaryFill", "#ffffff", "#F1F3F7"},
    {"secondaryHover", "mix(#ffffff, #000000, 0.08)", "#F1F3F7"},
    {"secondaryPress", "mix(#ffffff, #000000, 0.12)", "#E9EBEF"},
    {"secondaryInk", "#000000", "#101010"},
    {"secondaryEdge", "none", "inset 0 0 0 1px alpha(#101010, 0.16)"},
    {"secondaryEdgeHover", "none", "inset 0 0 0 1px alpha(#101010, 0.24)"},
    // states and accents as text, icons and tints
    {"pink", "#ED8FFF", "#A417B4"},
    {"green", "#87FB67", "#185710"},
    {"amber", "#F5C242", "#734A00"},
    // one danger red in dark, the coral (the dark-theme review)
    {"danger", "#FF6C58", "#A0221A"},
    {"coral", "#FF6C58", "#A0221A"},
    {"coralFill", "#FF6C58", "#D42A10"},
    // a destructive button's tint: 10% at rest and 15% under the pointer in
    // both schemes (light 5.06:1 and 4.68:1; dark the coral, the dark-theme
    // review), and a destructive fill with #101010 on it (6.8:1 in dark)
    {"dangerTint", "alpha(#FF6C58, .10)", "alpha(#A0221A, .10)"},
    {"dangerTintHover", "alpha(#FF6C58, .15)", "alpha(#A0221A, .15)"},
    {"dangerTintFlatHover", "alpha(#FF6C58, .15)", "alpha(#A0221A, .15)"},
    {"dangerFill", "#FF6C58", "#F8523B"},
    {"gold", "#FFC400", "#6A5100"},
    {"goldLine", "#FFC400", "#9B7700"},
    {"goldLight", "#FFE082", "#6A5100"},
    {"refGold", "#F5B93C", "#6A5100"},
    {"refGoldLight", "#FFD76A", "#6A5100"},
    {"warn", "#E6EA23", "#575808"},
    {"info", "#D6E6F4", "#245785"},
    // the navigation's selection bar: the active tab's pink in dark and the
    // map's active tab color in light; a dialog's primary fill and a selected
    // option's outline: the action blue, darkening under the pointer (lime is
    // for earnings, the dark-theme review; #101010 on the dark blue, 6.0:1)
    {"accent", "#ED8FFF", "#C320D9"},
    {"accentFill", "#638BFC", "#2A60FF"},
    {"accentFillHover", "mix(#638BFC, #101010, 0.08)", "#2152E6"},
    {"accentFillActive", "mix(#638BFC, #101010, 0.12)", "#1A47CC"},
    {"accentLine", "#638BFC", "#2A60FF"},
    // the navigation rail: the page colour behind its hairline in dark (the
    // dark-theme review), raised in light
    {"rail", "#101010", "#E9EBEF"},
    // the Advanced row's chips (design1207 Drawer.dc.html): a pill in the
    // info blue on this fill
    {"chipFill", "#2B2B2B", "#E9EBEF"},
    // the notice pills (the slow-internet pill, the pill stack's notices):
    // black in dark as they were, raised in light
    {"pillFill", "#000000", "#E9EBEF"},
    // the snackbar: #101010 with #E9EBEF text in light (15.9:1); #1C1C1C
    // with the primary white in dark (17.0:1), its edge the hairline
    {"snackFill", "#1C1C1C", "#101010"},
    {"snackText", "#FFFFFF", "#E9EBEF"},
    // the Connect page's mode switch toast (mmm design/pro-quality-speed-pill.html):
    // the light card with ink in dark (15.9:1), the dark card with white in
    // light (17.0:1)
    {"pillToastFill", "#E9EBEF", "#1C1C1C"},
    {"pillToastText", "#101010", "#FFFFFF"},
    // a floating surface's shadow in light (the snackbar): ink at 14%, blur
    // 16, 4 down; none in dark, as it was
    {"floatShadow", "none", "0 4px 16px alpha(#101010, 0.14)"},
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

// ---- data colors (the light-theme review; android DataColors.kt) ------------
// A data color, a country's from the sdk (getColorHex), as the light theme
// draws it as a mark on its page, sheets and cards: its HSL lightness lowered
// 2% at a time until it has 3:1 on both the page #DCDFE4 and the raised
// #E9EBEF; black, the last step, has. The sdk's bright colors are made for the
// dark page, which draws them as they are. Android's rule, in its arithmetic
// (8-bit channels, HSL in floats), so every app darkens a color alike.
namespace data_color {

inline double Luminance8(int r, int g, int b) {
  const auto channel = [](int c) {
    const double v = c / 255.0;
    return v < 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * channel(r) + 0.7152 * channel(g) + 0.0722 * channel(b);
}

inline double Contrast8(int r1, int g1, int b1, int r2, int g2, int b2) {
  const double l1 = Luminance8(r1, g1, b1);
  const double l2 = Luminance8(r2, g2, b2);
  return (std::max(l1, l2) + 0.05) / (std::min(l1, l2) + 0.05);
}

inline int Channel8(double value) {
  const long rounded = std::lround(value * 255.0);
  return static_cast<int>(rounded < 0 ? 0 : (rounded > 255 ? 255 : rounded));
}

inline bool Passes(int r, int g, int b) {
  return 3.0 <= Contrast8(r, g, b, 0xDC, 0xDF, 0xE4) && 3.0 <= Contrast8(r, g, b, 0xE9, 0xEB, 0xEF);
}

// The dark theme's rule (the dark-theme review): 3:1 on both a card #1C1C1C
// and a hovered card #242424; white, the last step, has.
inline bool PassesDark(int r, int g, int b) {
  return 3.0 <= Contrast8(r, g, b, 0x1C, 0x1C, 0x1C) && 3.0 <= Contrast8(r, g, b, 0x24, 0x24, 0x24);
}

// ColorUtils.RGBToHSL and HSLToColor
inline void ToHsl(int r, int g, int b, float hsl[3]) {
  const float rf = r / 255.0f, gf = g / 255.0f, bf = b / 255.0f;
  const float max = std::max(rf, std::max(gf, bf));
  const float min = std::min(rf, std::min(gf, bf));
  const float delta = max - min;
  float h = 0.0f, s = 0.0f;
  const float l = (max + min) / 2.0f;
  if (max != min) {
    if (max == rf) {
      h = std::fmod((gf - bf) / delta, 6.0f);
    } else if (max == gf) {
      h = ((bf - rf) / delta) + 2.0f;
    } else {
      h = ((rf - gf) / delta) + 4.0f;
    }
    s = delta / (1.0f - std::fabs(2.0f * l - 1.0f));
  }
  h = std::fmod(h * 60.0f, 360.0f);
  if (h < 0) h += 360.0f;
  hsl[0] = std::min(std::max(h, 0.0f), 360.0f);
  hsl[1] = std::min(std::max(s, 0.0f), 1.0f);
  hsl[2] = std::min(std::max(l, 0.0f), 1.0f);
}

inline void FromHsl(const float hsl[3], int& r, int& g, int& b) {
  const float h = hsl[0], s = hsl[1], l = hsl[2];
  const float c = (1.0f - std::fabs(2.0f * l - 1.0f)) * s;
  const float m = l - 0.5f * c;
  const float x = c * (1.0f - std::fabs(std::fmod(h / 60.0f, 2.0f) - 1.0f));
  const int segment = static_cast<int>(h) / 60;
  float rf = 0, gf = 0, bf = 0;
  switch (segment) {
    case 0: rf = c + m; gf = x + m; bf = m; break;
    case 1: rf = x + m; gf = c + m; bf = m; break;
    case 2: rf = m; gf = c + m; bf = x + m; break;
    case 3: rf = m; gf = x + m; bf = c + m; break;
    case 4: rf = x + m; gf = m; bf = c + m; break;
    default: rf = c + m; gf = m; bf = x + m; break;
  }
  r = Channel8(rf);
  g = Channel8(gf);
  b = Channel8(bf);
}

}  // namespace data_color

// The data color darkened for the light theme (its alpha kept).
inline Rgba DarkenedForLight(const Rgba& color) {
  int r = data_color::Channel8(color.r), g = data_color::Channel8(color.g),
      b = data_color::Channel8(color.b);
  if (data_color::Passes(r, g, b)) return color;
  float hsl[3];
  data_color::ToHsl(r, g, b, hsl);
  while (!data_color::Passes(r, g, b) && 0.0f < hsl[2]) {
    hsl[2] = std::max(hsl[2] - 0.02f, 0.0f);
    data_color::FromHsl(hsl, r, g, b);
  }
  return Rgba{r / 255.0, g / 255.0, b / 255.0, color.a};
}

// The data color lightened for the dark theme (its alpha kept): its HSL
// lightness raised 2% at a time, the light rule's arithmetic the other way,
// until it has 3:1 on both a card #1C1C1C and a hovered card #242424 (the
// dark-theme review: Germany's #663F46 was 1.9:1 on a card).
inline Rgba LightenedForDark(const Rgba& color) {
  int r = data_color::Channel8(color.r), g = data_color::Channel8(color.g),
      b = data_color::Channel8(color.b);
  if (data_color::PassesDark(r, g, b)) return color;
  float hsl[3];
  data_color::ToHsl(r, g, b, hsl);
  while (!data_color::PassesDark(r, g, b) && hsl[2] < 1.0f) {
    hsl[2] = std::min(hsl[2] + 0.02f, 1.0f);
    data_color::FromHsl(hsl, r, g, b);
  }
  return Rgba{r / 255.0, g / 255.0, b / 255.0, color.a};
}

// A data color in the scheme in force, read where it draws: lightened in
// dark, darkened in light, each only as far as its marks need. A color drawn
// on a surface of its own keeps the sdk's: the provider globe's marks, on its
// land.
inline Rgba ThemedDataColor(const Rgba& color) {
  return LightInForce() ? DarkenedForLight(color) : LightenedForDark(color);
}

}  // namespace theme
}  // namespace urnw
