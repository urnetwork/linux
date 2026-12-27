// The light theme and the Appearance setting in the app (owner, 2026-12-07).
// The surfaces need GTK and the SDK, so this reads their sources with the
// comments blanked (WiringSource.hpp), so prose cannot satisfy a contract;
// the palette itself is pure and runs in ThemePaletteTest.cpp.
//
// The contracts: the theme starts from the value the sdk keeps, before any
// stylesheet, and nothing forces the dark scheme any more; every themed
// stylesheet is installed through the theme host, which renders it again at
// a switch, and names only known roles; no span carries a color literal, so
// every span color is one the live switch can recolor; the Settings row's
// toggles only write, and the value in force comes back through the host's
// handler, which the window binds and replays; and the host's listener
// follows the network space's local state wherever it is replaced.
//
// SPDX-License-Identifier: MPL-2.0
#include <filesystem>
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "ThemePalette.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
namespace theme = urnw::theme;

// Each needle occurs after the one before it.
bool InOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

// The text between `begin` (exclusive) and the first `end` after it.
std::string Between(const std::string& text, const std::string& begin, const std::string& end) {
  const size_t start = text.find(begin);
  if (start == std::string::npos) return {};
  const size_t from = start + begin.size();
  const size_t stop = text.find(end, from);
  return stop == std::string::npos ? std::string() : text.substr(from, stop - from);
}

// Every source file of the app, by its path under src/.
std::vector<std::string> SourceFiles() {
  std::vector<std::string> files;
  for (const auto& entry : std::filesystem::recursive_directory_iterator(UR_SRC_DIR)) {
    const std::string name = std::filesystem::relative(entry.path(), UR_SRC_DIR).generic_string();
    const std::string extension = entry.path().extension().string();
    if (extension == ".cpp" || extension == ".hpp") files.push_back(name);
  }
  return files;
}

// The themed stylesheets: the file, where its template starts and ends.
struct Sheet {
  const char* file;
  const char* begin;
  const char* end;
};
const Sheet kSheets[] = {
    {"UrTheme.cpp", "constexpr const char* kBrandCss = R\"(", ")\";"},
    {"Ui.cpp", "constexpr const char* kDrawerCss = R\"(", ")\";"},
    {"ConnectPage.cpp", "constexpr const char* kPageCss = R\"CSS(", ")CSS\";"},
    {"ReferralPanel.cpp", "theme::AddStylesheet(R\"css(", ")css\","},
    {"AdvancedSheet.cpp", "constexpr const char* kSheetCss = R\"CSS(", ")CSS\";"},
    // the notice pills, on the notice pill's roles since the light-theme review
    {"SlowInternetPill.cpp", "constexpr const char* kPillCss = R\"CSS(", ")CSS\";"},
    {"KillSwitchNotice.cpp", "constexpr const char* kNoticeCss = R\"CSS(", ")CSS\";"},
    // the sidecar's kit and shell
    {"sidecar/Kit.cpp", "constexpr const char* kKitCss = R\"CSS(", ")CSS\";"},
    // the pill stack's mode pill, post-quantum readout and toast
    {"ConnectPillStack.cpp", "constexpr const char* kStackCss = R\"CSS(", ")CSS\";"},
};

}  // namespace

// The theme starts from the sdk's value, after adw_init and before the first
// stylesheet, and nothing forces the dark scheme.
UR_TEST(ThemeWiring_StartsFromTheSdksValueBeforeAnyStylesheet) {
  const std::string main = wiring::ReadCode("main.cpp");
  UR_EXPECT_TRUE(InOrder(main, {"adw_init();", "urnw::theme::Start(host->CurrentAppearance());",
                                "urnw::LoadBrandFonts();", "urnw::EnsureBrandCss();",
                                "window = std::make_shared<urnw::MainWindow>(*host);"}));
  for (const std::string& file : SourceFiles()) {
    const std::string code = wiring::ReadCode(file);
    UR_EXPECT_TRUE_MSG(file + " forces a color scheme",
                       !wiring::Contains(code, "ADW_COLOR_SCHEME_FORCE_DARK") ||
                           file == "ThemeHost.cpp");
    UR_EXPECT_TRUE_MSG(file + " sets libadwaita's color scheme",
                       !wiring::Contains(code, "adw_style_manager_set_color_scheme") ||
                           file == "ThemeHost.cpp");
  }
  // the host follows the style manager's dark, and asks it for the setting
  const std::string host = wiring::ReadCode("ThemeHost.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void Start(Appearance appearance) {"),
                         {"g_signal_connect(manager, \"notify::dark\"",
                          "adw_style_manager_set_color_scheme(manager, ColorSchemeFor(appearance));",
                          "ApplyScheme(adw_style_manager_get_dark(manager)"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "AdwColorScheme ColorSchemeFor("),
                         {"ADW_COLOR_SCHEME_FORCE_DARK", "ADW_COLOR_SCHEME_FORCE_LIGHT",
                          "return ADW_COLOR_SCHEME_DEFAULT;"}));
  // a switch renders the stylesheets again, recolors the spans of every
  // window and redraws, then tells the listeners
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void ApplyScheme(Scheme scheme) {"),
                         {"SetCurrentScheme(scheme);", "Load(sheet, scheme);",
                          "gtk_window_get_toplevels()", "Refresh(window, from, scheme);",
                          "Changed().emit();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void Refresh(GtkWidget* widget,"),
                         {"RemapMarkupColors(markup, from, to)", "gtk_label_set_label(",
                          "gtk_widget_queue_draw(widget);", "Refresh(child, from, to);"}));
}

// Every themed stylesheet goes through the theme host and names only known
// roles; the two that keep their colors in both schemes (the black island of
// the slow-internet pill and the kill switch notice) carry no roles.
UR_TEST(ThemeWiring_EveryThemedStylesheetIsATemplateTheHostInstalls) {
  for (const Sheet& sheet : kSheets) {
    const std::string raw = wiring::ReadRaw(sheet.file);
    const std::string css = Between(raw, sheet.begin, sheet.end);
    UR_EXPECT_TRUE_MSG(std::string(sheet.file) + ": no stylesheet found", !css.empty());
    std::vector<std::string> names = theme::CssTokenNames(css);
    UR_EXPECT_TRUE_MSG(std::string(sheet.file) + " names no role", !names.empty());
    for (const std::string& name : names) {
      UR_EXPECT_TRUE_MSG(std::string(sheet.file) + " names an unknown role $" + name,
                         theme::FindCssToken(name) != nullptr);
    }
    // written out, a scheme leaves no role behind, and the two differ
    const std::string dark = theme::RenderCss(css, theme::Scheme::Dark);
    const std::string light = theme::RenderCss(css, theme::Scheme::Light);
    UR_EXPECT_TRUE(dark.find('$') == std::string::npos);
    UR_EXPECT_TRUE(light.find('$') == std::string::npos);
    UR_EXPECT_TRUE(dark != light);
    UR_EXPECT_TRUE_MSG(std::string(sheet.file) + " installs its stylesheet past the theme host",
                       wiring::Contains(wiring::ReadCode(sheet.file), "theme::AddStylesheet("));
  }
  // the notice pills name no color of their own: black in dark and the raised
  // fill in light come from the pill's role
  for (const char* pill : {"SlowInternetPill.cpp", "KillSwitchNotice.cpp"}) {
    const std::string code = wiring::ReadRaw(pill);
    UR_EXPECT_TRUE(wiring::Contains(code, "background-color: $pillFill;"));
    UR_EXPECT_FALSE(wiring::Contains(code, "#000000"));
    UR_EXPECT_FALSE(wiring::Contains(code, "#F5C242"));
  }
  // no other stylesheet is loaded anywhere
  for (const std::string& file : SourceFiles()) {
    if (file == "ThemeHost.cpp") continue;
    const std::string code = wiring::ReadCode(file);
    UR_EXPECT_TRUE_MSG(file + " loads a stylesheet of its own",
                       !wiring::Contains(code, "gtk_css_provider_load_from_string") &&
                           !wiring::Contains(code, "load_from_data(") &&
                           !wiring::Contains(code, "CssProvider::create("));
  }
}

// A span's color is written once, so every span color comes from the palette
// (HexForMarkup), which the live switch recolors: no span names a literal.
UR_TEST(ThemeWiring_NoSpanCarriesAColorLiteral) {
  for (const std::string& file : SourceFiles()) {
    const std::string code = wiring::ReadCode(file);
    for (const char* literal : {"foreground='#", "foreground=\\\"#", "fgcolor='#"}) {
      UR_EXPECT_TRUE_MSG(file + " writes a span color literal: " + literal,
                         !wiring::Contains(code, literal));
    }
  }
  // the provide indicator's colors are the palette's
  const std::string glyph = wiring::ReadCode("ProvideModeGlyph.hpp");
  UR_EXPECT_TRUE(wiring::Contains(glyph, "const urnw::ThemedRgba* color;"));
  UR_EXPECT_FALSE(wiring::Contains(glyph, "\"#"));
}

// The Settings row: Dark, Light and Auto as linked toggles over the line that
// says what Auto does; a toggle only writes, once per selection and never
// under the echo guard, and the value in force comes back through the host's
// handler, which the window binds and then replays.
UR_TEST(ThemeWiring_TheSettingsRowOnlyWrites) {
  const std::string page = wiring::ReadCode("SettingsPage.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "SettingsPage::SettingsPage(SdkHost& host)"),
                         {"BuildGeneralSection(*paneA_.content);",
                          "BuildAppearanceSection(*paneA_.content);",
                          "BuildConnectionsSection(*paneA_.content);"}));
  const std::string build =
      wiring::FunctionBody(page, "void SettingsPage::BuildAppearanceSection(Gtk::Box& host) {");
  UR_EXPECT_TRUE(InOrder(build, {"T_(\"appearance\", \"Appearance\")", "add_css_class(\"linked\");",
                                 "T_(\"appearance_dark\", \"Dark\")",
                                 "T_(\"appearance_light\", \"Light\")",
                                 "T_(\"appearance_auto\", \"Auto\")",
                                 "if (applyingAppearance_ || !button->get_active()) return;",
                                 "host_.SetAppearance(appearance);",
                                 "T_(\"appearance_auto_note\",",
                                 "\"Auto follows your device's light or dark setting.\"",
                                 "SetAppearance(host_.CurrentAppearance());"}));
  UR_EXPECT_FALSE(wiring::Contains(build, "theme::ApplyAppearance"));
  UR_EXPECT_TRUE(InOrder(
      wiring::FunctionBody(page, "void SettingsPage::SetAppearance(theme::Appearance appearance) {"),
      {"applyingAppearance_ = true;", "appearanceDark_->set_active(true);",
       "appearanceLight_->set_active(true);", "appearanceAuto_->set_active(true);",
       "applyingAppearance_ = false;"}));

  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(InOrder(window, {"host_.SetAppearanceHandler([this](theme::Appearance appearance) {",
                                  "theme::ApplyAppearance(appearance);",
                                  "settingsPage_->SetAppearance(appearance);",
                                  "host_.RefreshAppearance();"}));
}

// The host keeps the value in the sdk's local state, publishes a tap at once,
// re-reads at the sdk's signal, and follows the local state where it is
// replaced: the launch and the network server switch. The private extender
// now saves in place (sdk 15713b85), so it replaces nothing.
UR_TEST(ThemeWiring_TheHostKeepsItInTheSdk) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(host, "theme::Appearance SdkHost::CurrentAppearance() {"),
      "localState_->getAppearance()"));
  // before any local state (the launch's first frame) the default, dark,
  // never the desktop's
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(host, "theme::Appearance SdkHost::CurrentAppearance() {"),
      "theme::AppearanceName(theme::kDefaultAppearance)"));
  UR_EXPECT_FALSE(wiring::Contains(
      wiring::FunctionBody(host, "theme::Appearance SdkHost::CurrentAppearance() {"),
      "urnet::AppearanceAuto"));
  UR_EXPECT_TRUE(
      InOrder(wiring::FunctionBody(host, "void SdkHost::SetAppearance(theme::Appearance appearance) {"),
              {"KeepOnMain<std::string>(\"CurrentAppearance\", name);",
               "RunCommand(ConnectCommandQueue::Kind::Device,", "localState_->setAppearance(name);",
               "RefreshAppearance();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::AdoptAppearanceLocalStateLocked() {"),
                         {"appearanceSub_.reset();", "localState_->addAppearanceChangeListener(",
                          "PostToMain([this] { RefreshAppearance(); })"}));
  const std::string replaced = "localState_ = asyncLocalState_->getLocalState();";
  UR_EXPECT_EQ(2u, wiring::CountOf(host, replaced));
  for (size_t at = host.find(replaced); at != std::string::npos; at = host.find(replaced, at + 1)) {
    const std::string after = host.substr(at, 400);
    UR_EXPECT_TRUE_MSG("a local state adopted without its appearance listener",
                       wiring::Contains(after, "AdoptAppearanceLocalStateLocked();"));
  }
}

// Text that was white over a dark image (the login carousel's headline over
// its photos) is the over-image role: white on the dark scheme, the bright
// pink on the light one, never the light scheme's ink, with the halo role
// behind its letters (a text-shadow, none on dark); the photos are drawn as
// they are, never darkened (owner 2026-12-07).
UR_TEST(ThemeWiring_TextOverADarkImageIsThePink) {
  const std::string brand = wiring::ReadRaw("UrTheme.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      brand, ".ur-carousel-headline { color: $overImageText; text-shadow: $overImageHalo;"));
  UR_EXPECT_FALSE(wiring::Contains(brand, ".ur-carousel-headline { color: $text"));
  UR_EXPECT_FALSE(wiring::Contains(brand, ".ur-carousel-headline { color: #"));
  const std::string carousel = wiring::ReadCode("LoginCarousel.cpp");
  for (const char* darkening : {"gdk_memory_texture_new(", "gdk_texture_download(", "Scrim",
                                "gtk_snapshot_append_color("}) {
    UR_EXPECT_TRUE_MSG(darkening, !wiring::Contains(carousel, darkening));
  }
}

// The light connect screen as revised (the owner, 2026-12-07: "actually use a
// white connector shape, and use the dimmer dot colors. below it use the green
// dot next to 'connected to N providers' should match the dot color in the
// connector shape, dim green. only the cover colors should remain the
// undimmed brand colors"): the shape white, everything inside it the light,
// dim values (the circle the light connect circle, the failed dots the dim
// red, the grid and its in-evaluation and unchosen dots light grey, the added
// dots the connected green), the status dot under it the same green from the
// same palette entry, and the connected circles alone the brand colors.
UR_TEST(ThemeWiring_TheLightConnectScreenIsWhiteWithTheDimColors) {
  const std::string canvas = wiring::ReadCode("ConnectCanvas.cpp");
  for (const char* line : {
           "constexpr ThemedRgba kGlobeFill = kUrConnectShape;",
           "constexpr ThemedRgba kGlobeFillHover = kUrConnectShapeHover;",
           "constexpr ThemedRgba kElectric{RgbHex(0x0039DE), RgbHex(0x2A60FF)};",
           "constexpr ThemedRgba kGridLine{RgbHex(0x101010), RgbHex(0xC9CCD1)};",
           "constexpr ThemedRgba kFaint = kUrTextFaint;",
           "constexpr ThemedRgba kHairline{RgbHex(0xFFFFFF), RgbHex(0x101010)};",
           "constexpr ThemedRgba kExtenderRingFallback{RgbHex(0xF8F8F8), RgbHex(0x4A4D52)};"}) {
    UR_EXPECT_TRUE_MSG(line, wiring::Contains(canvas, line));
  }
  UR_EXPECT_FALSE(wiring::Contains(canvas, "kInnerHairline"));
  UR_EXPECT_FALSE(wiring::Contains(canvas, "kUrElectricBlue"));
  // the light dots, in the states' order (InEvaluation, EvaluationFailed,
  // NotAdded, Added): the grid's dot grey, the failed role, the grid's dot
  // grey, the connected green, each from its palette entry; never a brand
  // value nor the slate (the light-theme review: #A9AEB6 and #E5351D)
  const size_t dark = canvas.find("constexpr Argb kDotColorsDark[] = {");
  const size_t light = canvas.find("constexpr Argb kDotColorsLight[] = {");
  UR_EXPECT_TRUE(dark != std::string::npos && light != std::string::npos);
  if (dark == std::string::npos || light == std::string::npos) return;
  const std::string lightDots = canvas.substr(light, canvas.find("};", light) - light);
  UR_EXPECT_TRUE(InOrder(lightDots, {"{1.0, kUrGridDot.light.r, kUrGridDot.light.g, kUrGridDot.light.b},",
                                     "{1.0, kUrFailed.light.r, kUrFailed.light.g, kUrFailed.light.b},",
                                     "{1.0, kUrGridDot.light.r, kUrGridDot.light.g, kUrGridDot.light.b},",
                                     "{1.0, kUrConnectedGreen.light.r, kUrConnectedGreen.light.g, "
                                     "kUrConnectedGreen.light.b},"}));
  for (const char* brand : {"0xEF / 255.0, 0xF7 / 255.0, 0xBB / 255.0", "0xFF / 255.0, 0x6C / 255.0, 0x58 / 255.0",
                            "0x87 / 255.0, 0xFB / 255.0, 0x67 / 255.0", "0x6B / 255.0, 0x72 / 255.0, 0x80 / 255.0"}) {
    UR_EXPECT_TRUE_MSG(brand, !wiring::Contains(lightDots, brand));
  }
  // the dark dots as they were
  const std::string darkDots = canvas.substr(dark, canvas.find("};", dark) - dark);
  UR_EXPECT_TRUE(InOrder(darkDots, {"{1.0, 0xEF / 255.0, 0xF7 / 255.0, 0xBB / 255.0},",
                                    "{1.0, 0xFF / 255.0, 0x6C / 255.0, 0x58 / 255.0},",
                                    "{1.0, 0x6B / 255.0, 0x72 / 255.0, 0x80 / 255.0},",
                                    "{1.0, 0x87 / 255.0, 0xFB / 255.0, 0x67 / 255.0},"}));
  // the connected circles keep the brand colors, the same in both schemes
  UR_EXPECT_TRUE(wiring::Contains(canvas, "constexpr Rgb kBlobColors[] = {"));
  // the grid's lines in its grey; the wash and the orbits in ink; the rim,
  // the shape's outer edge, the light grey of the hairline role (owner
  // 2026-12-07), deeper under the pointer as the fill lightens
  const std::string palette = wiring::ReadCode("ThemePalette.hpp");
  UR_EXPECT_TRUE(wiring::Contains(palette, "inline constexpr ThemedRgba kUrConnectShapeEdge = kUrBorderBase;"));
  UR_EXPECT_TRUE(wiring::Contains(
      palette,
      "inline constexpr ThemedRgba kUrConnectShapeEdgeHover{RgbHex(0xFFFFFF, 0.12), RgbHex(0x101010, 0.24)};"));
  UR_EXPECT_TRUE(wiring::Contains(
      canvas, "const Rgba edge = hovered_ ? kUrConnectShapeEdgeHover : kUrConnectShapeEdge;"));
  const std::string draw = wiring::FunctionBody(canvas, "void ConnectCanvas::DrawCanvas(");
  UR_EXPECT_TRUE(InOrder(draw, {"cr->set_source_rgba(hairline.r, hairline.g, hairline.b, 0.04);",
                                "cr->set_source_rgb(gridLine.r, gridLine.g, gridLine.b);",
                                "cr->set_source_rgba(hairline.r, hairline.g, hairline.b, kOrbitAlpha);",
                                "cr->set_source_rgba(edge.r, edge.g, edge.b, edge.a);"}));
  // the status dot under the shape: the connected green, rendered again at a
  // scheme switch (its dark value is the brand green's, whose span pair is
  // the light green)
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "constexpr ThemedRgba kDotConnectedGreen = kUrConnectedGreen;"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "void ConnectPage::ApplyConnectStatus() {"),
                                  "case health::Dot::Green: dotColor = &kDotConnectedGreen; break;"));
  UR_EXPECT_TRUE(InOrder(page, {"schemeChanged_ = theme::OnSchemeChanged([this] {", "ApplyConnectStatus();",
                                "ApplyDnsRecommendationPill();"}));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "ConnectPage::~ConnectPage() {"),
                                  "schemeChanged_.disconnect();"));
}

// The dark-theme review in the app (theme-review-dark-1208, the owner's "All
// of it"): the rail on its own role (the page colour in dark), the selection
// bar on the accent role (the active tab's pink in dark), a dialog's primary
// the action blue with dark ink, darkening under the pointer as the login
// button now does, the "Blocked" chip's ink the fill ink role (#101010 on
// the dark coral), the destructive fills one coral role, a field's resting
// edge and an option card's outline the control outline in dark, an
// unmeasurable leaderboard row dimmed by colour, never opacity, the usage
// bars' track, the queued transport and the onboarding's steps ahead in the
// decoration grey, and the country colours lightened in dark where they draw.
UR_TEST(ThemeWiring_TheDarkReviewIsInTheApp) {
  const std::string brand = wiring::ReadCode("UrTheme.cpp");
  for (const char* line : {
           ".ur-nav { background-color: $rail; border-right: 1px solid $hairline; }",
           ".ur-nav-accent { background-color: $accent; border-radius: 2px; }",
           "button.ur-btn-primary:hover { background-color: $blueHover; }",
           "button.ur-btn-primary:active { background-color: $bluePress; }",
           "border: none; border-bottom: 1px solid $fieldLine; border-radius: 0;",
           "entry.ur-input text placeholder { color: $textFaint; }",
           "button.ur-key-destructive { background-color: $dangerFill; color: #101010; border: none; }",
           ".ur-protocol-dimmed .ur-value { color: $textMuted; }",
           ".ur-snackbar label, .ur-snackbar button, .ur-snackbar image { color: $snackText; }"}) {
    UR_EXPECT_TRUE_MSG(line, wiring::Contains(brand, line));
  }
  UR_EXPECT_EQ(2u, wiring::CountOf(brand, "1px solid $fieldLine"));
  UR_EXPECT_FALSE(wiring::Contains(brand, ".ur-protocol-dimmed { opacity"));
  UR_EXPECT_FALSE(wiring::Contains(brand, "#F8523B"));
  UR_EXPECT_FALSE(wiring::Contains(brand, "solid $textFaint"));
  const std::string drawer = wiring::ReadCode("Ui.cpp");
  for (const char* line : {
           "button.suggested-action { background-color: $accentFill; color: $onFill; }",
           "button.suggested-action:hover { background-color: $accentFillHover; }",
           ".ur-chip-coral-hi { color: $onFill; background-color: $coralFill; }",
           ".ur-dot-off { color: alpha($decor, .4); }",
           "button.ur-option { background: none; border: 2px solid $fieldLine;",
           "button.ur-option:checked { border-color: $accentLine; background: none; }",
           "button.destructive-action { background-color: $dangerTint; color: $danger; }",
           "button.destructive-action:hover { background-color: $dangerTintHover; }"}) {
    UR_EXPECT_TRUE_MSG(line, wiring::Contains(drawer, line));
  }
  UR_EXPECT_FALSE(wiring::Contains(drawer, ".ur-chip-coral-hi { color: #ffffff;"));
  // decoration, never text: the bars' track, the queued transport, the steps ahead
  const std::string usage = wiring::ReadCode("UsageBar.cpp");
  UR_EXPECT_TRUE(wiring::Contains(usage, "Rgba AvailableColor() { return kUrDecor; }"));
  UR_EXPECT_TRUE(wiring::Contains(usage, "const Rgba& c = kUrDecor;"));
  const std::string account = wiring::ReadCode("AccountPage.cpp");
  UR_EXPECT_TRUE(wiring::Contains(account, "const Rgba colors[3] = {kUrElectricBlue, kUrCoral, kUrDecor};"));
  UR_EXPECT_TRUE(wiring::Contains(account, "SetSourceRgba(cr, kUrDecor, 0.35);"));
  UR_EXPECT_TRUE(wiring::Contains(account, "MakeKey(T_(\"available_data_key\", \"Available\"), kUrDecor)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("DataInfoSheet.cpp"),
                                  "T_(\"available_data_key\", \"Available\"), kUrDecor,"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("TransportPresentation.cpp"), "return kUrDecor;"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("Onboarding.cpp"), "else SetSourceRgba(cr, kUrDecor, 1);"));
  // the country colours: lightened in dark, darkened in light, where they draw
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("ThemePalette.hpp"),
                                  "return LightInForce() ? DarkenedForLight(color) : LightenedForDark(color);"));
  // row arrows read (owner 2026-12-08: "Readable gray on all"): every chevron
  // takes the faint text role, #989898 in dark, staying decorative to a screen
  // reader; empty-state illustrations stay decoration
  for (const auto& [file, chevron] : std::vector<std::pair<const char*, const char*>>{
           {"TransportBar.cpp", "chevron->add_css_class(\"ur-label-faint\");"},
           {"PaneKit.cpp", "chevron->add_css_class(\"ur-label-faint\");"},
           {"AdvancedSheet.cpp", "chevron->add_css_class(\"ur-label-faint\");"},
           {"ConnectPage.cpp", "chevron->add_css_class(\"ur-label-faint\");"},
           {"SessionsPage.cpp", "group.chevron->add_css_class(\"ur-label-faint\");"}}) {
    const std::string code = wiring::ReadCode(file);
    UR_EXPECT_TRUE_MSG(std::string(file) + " chevron", wiring::Contains(code, chevron));
  }
  UR_EXPECT_TRUE(wiring::Contains(drawer, ".ur-label-faint { color: $textFaint; }"));
  UR_EXPECT_TRUE(wiring::Contains(brand, ".ur-label-faint { color: $textFaint; }"));
  UR_EXPECT_TRUE(wiring::Contains(drawer, ".ur-decor { color: $decor; }"));
  const std::string empty = wiring::FunctionBody(
      wiring::ReadCode("PaneKit.cpp"), "Gtk::Widget* MakeEmptyState(const char* iconName, const Glib::ustring& text) {");
  UR_EXPECT_TRUE(wiring::Contains(empty, "icon->add_css_class(\"ur-decor\");"));
  UR_EXPECT_FALSE(wiring::Contains(empty, "ur-label-faint"));
}

// The profile's Appearance toggle (owner 2026-12-07: "an easy light mode/dark
// mode/auto toggle under the profile in the account screen"): the account
// page has no profile image menu, so it is a Dark / Light / Auto segmented row,
// in the order of Settings' control and every app's,
// in the Profile group, right under the profile's own lines and before Update
// password. It writes the sdk's setting as Settings' control does (which
// stays), only for a selection and never for its own showing, and the window
// hands the setting in force to both; the app's existing words.
UR_TEST(ThemeWiring_TheProfileHasTheAppearanceToggle) {
  const std::string account = wiring::ReadCode("AccountPage.cpp");
  const std::string profile = wiring::FunctionBody(account, "void AccountPage::BuildProfileGroup(Gtk::Box& host) {");
  UR_EXPECT_TRUE(InOrder(profile, {
      "statusLine_ = prose.line;",
      "T_(\"appearance\", \"Appearance\")",
      "T_(\"appearance_dark\", \"Dark\")", "T_(\"appearance_light\", \"Light\")",
      "T_(\"appearance_auto\", \"Auto\")",
      "{appearanceDark_, theme::Appearance::Dark}", "{appearanceLight_, theme::Appearance::Light}",
      "{appearanceAuto_, theme::Appearance::Auto}",
      "if (applyingAppearance_ || !button->get_active()) return;",
      "host_.SetAppearance(appearance);",
      "SetAppearance(host_.CurrentAppearance());",
      "sendResetButton_ = AddButtonRow("}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(account, "void AccountPage::SetAppearance(theme::Appearance appearance) {"),
                         {"applyingAppearance_ = true;", "appearanceDark_->set_active(true);",
                          "appearanceLight_->set_active(true);", "appearanceAuto_->set_active(true);",
                          "applyingAppearance_ = false;"}));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(InOrder(window, {"host_.SetAppearanceHandler([this](theme::Appearance appearance) {",
                                  "theme::ApplyAppearance(appearance);",
                                  "if (settingsPage_) settingsPage_->SetAppearance(appearance);",
                                  "if (accountPage_) accountPage_->SetAppearance(appearance);"}));
  // Settings keeps its own
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("SettingsPage.cpp"),
                                  "void SettingsPage::BuildAppearanceSection(Gtk::Box& host) {"));
}

// The light-theme review in the app (theme-review-1207, the owner's "All of
// it"): every stylesheet names the review's roles where it decided one, the
// connect hero draws the ring, the light blue, the dots' roles and the one
// focus ring, the status dot takes the failed and connecting roles, the
// country dots read the darkened data color, and nothing names a lift that
// rests or reaches past #F1F3F7.
UR_TEST(ThemeWiring_TheLightThemeReviewIsInTheApp) {
  const std::string brand = wiring::ReadRaw("UrTheme.cpp");
  for (const char* rule : {
           "button.ur-btn-primary:hover { background-color: $blueHover; }",
           "button.ur-btn-primary:active { background-color: $bluePress; }",
           "button.ur-pane-primary:hover { background-color: $paneBlueHover; }",
           "button.ur-pane-primary:active { background-color: $paneBluePress; }",
           "button.ur-btn-secondary { background-color: $secondaryFill; color: $secondaryInk; box-shadow: $secondaryEdge; }",
           "button.ur-btn.ur-btn-secondary.ur-sso-btn, button.ur-btn.ur-btn-secondary.ur-tile {",
           "button.ur-pane-row:hover { background-color: $hover; }",
           "button.ur-pane-row:active { background-color: $press; }",
           "button.ur-nav-item:hover { background-color: $liftHover; color: $text; }",
           "background-color: $snackFill; border: 1px solid $hairline; box-shadow: $floatShadow;",
           ".ur-snackbar label, .ur-snackbar button, .ur-snackbar image { color: $snackText; }",
           "background-color: $sheetCard;",
           "outline-style: solid; outline-width: 2px; outline-offset: 2px; outline-color: $focusRing;",
           "border: 1px solid $controlLine;"}) {
    UR_EXPECT_TRUE_MSG(rule, wiring::Contains(brand, rule));
  }
  const std::string drawer = wiring::ReadRaw("Ui.cpp");
  for (const char* rule : {
           ".ur-card { background-color: $card; border: 1px solid $hairline;",
           ".ur-card-tappable:hover { background-color: $liftSelect; border-color: $hairlineHover; }",
           "button.destructive-action { background-color: $dangerTint; color: $danger; }",
           "button.destructive-action:hover { background-color: $dangerTintHover; }"}) {
    UR_EXPECT_TRUE_MSG(rule, wiring::Contains(drawer, rule));
  }
  // no lift role is left, and no hairline at the old 12% in light
  for (const char* file : {"UrTheme.cpp", "Ui.cpp", "ConnectPage.cpp", "AdvancedSheet.cpp",
                           "ReferralPanel.cpp", "SlowInternetPill.cpp", "KillSwitchNotice.cpp"}) {
    const std::string css = wiring::ReadRaw(file);
    for (const std::string& name : theme::CssTokenNames(css)) {
      UR_EXPECT_TRUE_MSG(std::string(file) + " names $" + name,
                         name != "lift" && name != "lift2" && name != "lift3");
    }
  }
  UR_EXPECT_FALSE(wiring::Contains(brand, "alpha($line, .12)"));
  UR_EXPECT_FALSE(wiring::Contains(brand, "alpha($line, 0.12)"));

  // the connect hero
  const std::string canvas = wiring::ReadCode("ConnectCanvas.cpp");
  UR_EXPECT_TRUE(wiring::Contains(canvas, "constexpr ThemedRgba kFocusRing = kUrFocusRing;"));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(canvas, "void ConnectCanvas::DrawCanvas("),
                         {"const double ringSide = side + 6;",
                          "cr->set_source_rgb(focusRing.r, focusRing.g, focusRing.b);",
                          "const Rgb color = BlobColor(blobColorOrder_[i]);", "cr->fill_preserve();",
                          "const Rgba ring = kUrConnectedRing;", "cr->set_line_width(1.0);",
                          "cr->stroke();"}));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(canvas, "Rgb BlobColor(int index) {"),
                                  "const Rgba lightBlue = kUrConnectedLightBlue;"));
  // the status dot's failed and connecting roles
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "constexpr ThemedRgba kDotConnecting = kUrConnecting;"));
  UR_EXPECT_TRUE(wiring::Contains(page, "constexpr ThemedRgba kDotFailed = kUrFailed;"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "void ConnectPage::ApplyConnectStatus() {"),
                                  "case health::Dot::Coral: dotColor = &kDotFailed; break;"));
  // the country dots in the darkened data color, where they draw
  for (const char* file : {"LocationsSheet.cpp", "ProviderLocationsSheet.cpp", "ConnectPage.cpp",
                           "DnsSheet.cpp", "NetworkPage.cpp"}) {
    UR_EXPECT_TRUE_MSG(file, wiring::Contains(wiring::ReadCode(file), "theme::ThemedDataColor("));
  }
  // the span-dot views build again at a scheme switch
  for (const char* file : {"LocationsSheet.cpp", "DnsSheet.cpp", "NetworkPage.cpp"}) {
    UR_EXPECT_TRUE_MSG(file, wiring::Contains(wiring::ReadCode(file), "theme::OnSchemeChanged("));
  }
}

// A row of linked toggles shows its choice as a fill of the action blue
// (ThemePaletteTest has its contrast; libadwaita's is one grey on another), a
// payment tab as a thicker line under it, with no box, and the keyboard's ring
// sits inside each, where the next one does not cover it.
UR_TEST(ThemeWiring_TheChoiceShowsInSegmentsAndTabs) {
  const std::string css = wiring::ReadRaw("UrTheme.cpp");
  for (const char* rule : {".linked > button:checked { background-color: $blue; color: $onFill; }",
                           ".linked > button:checked:hover { background-color: $blueHover; }",
                           ".linked > button:checked:active { background-color: $bluePress; }",
                           ".linked > button:focus-visible { outline-offset: -4px; }",
                           ".linked > button:checked:focus-visible { outline-color: $onFill; }",
                           "button.ur-tab:checked { background: none; box-shadow: inset 0 -3px $blue; }",
                           "button.ur-tab:focus-visible { outline-offset: -4px; }"}) {
    UR_EXPECT_TRUE_MSG(rule, wiring::Contains(css, rule));
  }
  const std::string tab = Between(css, "button.ur-tab {", "}");
  UR_EXPECT_TRUE(wiring::Contains(tab, "border-radius: 0; background: none;"));
}
