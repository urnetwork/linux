// SPDX-License-Identifier: MPL-2.0
#include "UrTheme.hpp"

#include <fontconfig/fontconfig.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <pango/pangocairo.h>

#include <string>

#include "RuntimePaths.hpp"
#include "ThemeHost.hpp"

namespace urnw {
namespace {

// The brand palette + component styles (windows:App.xaml Ur* resources /
// UrColors.h). Values are normative — see docs/linux_agent_help.md §8.1. A
// template in both schemes (ThemePalette.hpp): every color is a role, `$name`,
// written out for the scheme in force, and the few literals left keep their
// color in both (the white single sign-on pill, the gold button, the
// destructive fill under dark ink).
// ThemePalette.hpp's Rgba constants are the cairo-drawing side of the same
// palette.
constexpr const char* kBrandCss = R"(
/* ---- surfaces --------------------------------------------------------- */
window.background { background-color: $page; color: $text; }
headerbar {
  background-color: $rail; background-image: none; color: $text;
  min-height: 48px; box-shadow: none; border: none; border-bottom: 1px solid $hairline;
  padding: 0 8px;
}
headerbar windowhandle > box { padding: 0; }
.ur-sheet { background-color: $raised; }

/* ---- the wordmark + brand type ---------------------------------------- */
.ur-wordmark { font-family: "PP NeueBit"; font-size: 18pt; line-height: 18pt; font-weight: bold; color: $text; }
/* display face: page titles / step headings (windows UrHeadingFontFamily) */
.ur-heading { font-family: "ABC Gravity Extended"; color: $text; }
.ur-step-heading { font-family: "ABC Gravity Extended"; font-size: 15pt; line-height: 21pt; font-weight: 400; color: $text; }
.ur-heading-condensed { font-family: "ABC Gravity Extra Condensed"; color: $text; }
/* body face for everything (windows UrBodyFontFamily) */
.ur-body { font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; color: $text; }
.ur-body-large { font-family: "PP Neue Montreal"; font-size: 15pt; line-height: 21pt; color: $text; }
.ur-caption { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $textMuted; }
.ur-label-faint { color: $textFaint; }
.ur-decor { color: $decor; }
.ur-error-text { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $coral; }
.ur-danger-text { color: $danger; }

/* ---- URButton --------------------------------------------------------
   DESIGNSTYLE "Buttons": 36 high, radius 12, 16 at the sides, PP NeueBit
   Bold 24. The primary is the blue fill and darkens under the pointer; the
   secondary is one control outline and no fill; disabled is 38%. */
button.ur-btn {
  border-radius: 12px; min-height: 36px; padding: 0 16px;
  font-family: "PP NeueBit"; font-size: 18pt; line-height: 18pt; font-weight: bold;
  border: none; box-shadow: none; background-image: none;
  transition: background-color 150ms ease;
}
button.ur-btn label { font-family: "PP NeueBit"; font-size: 18pt; line-height: 18pt; font-weight: bold; }
button.ur-btn-primary { background-color: $blue; color: $onFill; }
button.ur-btn-primary:hover { background-color: $blueHover; }
button.ur-btn-primary:active { background-color: $bluePress; }
button.ur-btn-primary:disabled { background-color: $blue; color: $onFill; opacity: 0.38; }
button.ur-btn-secondary {
  background-color: transparent; color: $text; border: 1px solid $controlLine;
  min-height: 34px; padding: 0 15px;
}
button.ur-btn-secondary:hover { background-color: $hoverVeil; }
button.ur-btn-secondary:active { background-color: $pressVeil; }
button.ur-btn-secondary:disabled { opacity: 0.38; }
button.ur-btn-secondary image { color: $text; }
/* other brands' surfaces stay white in both: the single sign-on buttons and
   the login tiles (the wallets' marks among them) */
button.ur-btn.ur-btn-secondary.ur-sso-btn, button.ur-btn.ur-btn-secondary.ur-tile {
  background-color: #ffffff; color: #000000; box-shadow: none; border: none;
  min-height: 36px; padding: 0 16px;
}
button.ur-btn.ur-btn-secondary.ur-sso-btn:hover, button.ur-btn.ur-btn-secondary.ur-tile:hover {
  background-color: mix(#ffffff, #000000, 0.08); box-shadow: none;
}
button.ur-btn.ur-btn-secondary.ur-sso-btn:active, button.ur-btn.ur-btn-secondary.ur-tile:active {
  background-color: mix(#ffffff, #000000, 0.12);
}
button.ur-btn.ur-btn-secondary.ur-sso-btn:disabled, button.ur-btn.ur-btn-secondary.ur-tile:disabled {
  background-color: #ffffff; color: #000000;
}
button.ur-btn.ur-btn-secondary.ur-sso-btn image, button.ur-btn.ur-btn-secondary.ur-tile image {
  color: #000000;
}

/* ---- the single sign-on stack (SsoButtons.hpp) -----------------------------
   Google, Apple, Microsoft and X are one button: the SECONDARY pill above, its
   mark at 18px immediately left of the label, the two centred as one group 8px
   apart. Pinned here so the four never drift apart: only the mark and the
   label differ. No border: Microsoft's guide suggests a 1px grey one on a
   white button, left out so the four match. */
button.ur-btn.ur-btn-secondary.ur-sso-btn { min-height: 36px; padding: 0 16px; border: none; border-radius: 12px; }
button.ur-btn.ur-sso-btn label { font-family: "PP NeueBit"; font-size: 18pt; line-height: 18pt; font-weight: bold; }
/* a service the server switched off: it looks disabled, and a press says why */
.ur-sso-off { opacity: 0.38; }

/* ---- login tiles (LOGIN_STACK_SPEC) ----------------------------------------
   The less common ways in, four per row with each row filled: a SECONDARY
   pill in square form, the mark over a small caption. The caption overrides
   the pill's NeueBit label face (button.ur-btn label above). */
button.ur-btn.ur-tile { min-height: 64px; padding: 8px 4px; }
button.ur-btn.ur-tile label.ur-tile-caption {
  font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt;
}

/* ---- the toolkit's dialog (AdwMessageDialog), its corners and shadow its
   own: the fill, the type and the buttons */
window.messagedialog { background-color: $raised; }
window.messagedialog label.title-2, window.messagedialog label.heading {
  font-family: "ABC Gravity Extended"; font-size: 15pt; line-height: 21pt; font-weight: 400;
}
window.messagedialog label.body {
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt;
}
window.messagedialog .response-area button, window.messagedialog .response-area button label {
  font-family: "PP NeueBit"; font-size: 18pt; line-height: 18pt; font-weight: bold;
}
window.messagedialog .response-area button {
  border: 1px solid $controlLine; border-radius: 12px; background-color: transparent; color: $text;
}
window.messagedialog button.suggested-action { background-color: $blue; color: $onFill; }
window.messagedialog button.destructive-action { background-color: $danger; color: $onFill; }

/* ---- URTextInput (android URTextInput.kt / windows TextControl* keys): the one
   field's words; its edges are the controls block's */
.ur-input-label { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $textMuted; margin-bottom: 8px; }
entry.ur-input, entry.ur-input:focus {
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; color: $text;
}
entry.ur-input text placeholder { color: $textFaint; }
/* the multi-line variant (the seedphrase box) is the same field */
textview.ur-input-multi {
  background: none; background-color: transparent;
  border: 1px solid $controlLine; border-radius: 8px;
  font-family: monospace; font-size: 9.75pt; line-height: 15pt; color: $text;
  caret-color: $text; padding: 8px 12px;
}
textview.ur-input-multi:focus-within { border: 1px solid $blue; }
textview.ur-input-multi:disabled { opacity: 0.38; }
textview.ur-input-multi > text { background: none; color: $text; }

/* ---- UrCard (windows UrCardStyle): tinted, hairline edge, radius 12 ---- */
.ur-card-bordered {
  background-color: $card;
  border: 1px solid $hairline;
  border-radius: 12px; padding: 16px;
}

/* what URnetwork's service on this computer needs (ServiceSetup.cpp), as the web
   app's extension banner: tinted with the failure's color, one action. The same
   words stand in its dialog. */
.ur-service-banner {
  background-color: alpha($coral, .1); border: 1px solid alpha($coral, .35);
  border-radius: 12px; padding: 16px;
}
.ur-service-title { font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; font-weight: 400; color: $text; }
.ur-service-body { font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; color: $textMuted; }
.ur-service-error { font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; color: $coral; }
.ur-service-banner button.ur-pane-primary { margin: 8px 0 0 0; }
.ur-service-dialog .ur-service-title { font-size: 15pt; line-height: 21pt; }
.ur-service-dialog .ur-service-body, .ur-service-dialog .ur-service-error { font-size: 10.5pt; line-height: 15pt; }
.ur-service-dialog button.ur-pane-primary, .ur-service-dialog button.ur-pane-secondary { margin: 0; }
.ur-service-round { background-color: alpha($coral, .1); border-radius: 999px; padding: 16px; }
.ur-service-command {
  font-family: monospace; font-size: 9.75pt; line-height: 15pt; color: $text;
  background-color: $card; border-radius: 8px; padding: 16px;
}

/* the quiet text affordance (Change Network API): a real button rendering
   as muted 12px text — focusable, unlike a bare label */
button.ur-quiet-link {
  background: none; border: none; box-shadow: none; padding: 0; min-height: 32px;
  font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $textMuted;
}
button.ur-quiet-link:hover { color: $text; }

/* Real hyperlinks (markdown spans parsed into <a href>, GtkLinkButton) carry
   the brand ACTION BLUE — and no visited state. Left to the platform they
   render Adwaita blue and then turn PURPLE once followed, which is a colour
   this product does not own. Windows' Hyperlink runs are BlueMedium always. */
:link, :visited { color: $blueText; }
:link:hover, :visited:hover { color: $blueTextHover; }
button.link, button.link label { color: $blueText; }
button.link:hover label { color: $blueTextHover; }

/* the carousel's headline rides over the globe's photos: white on the dark
   scheme, the bright pink on the light one with a soft dark halo behind its letters,
   never the light scheme's ink (ThemePalette.hpp kUrOverImageText and
   kOverImageHalo; none on dark) */
.ur-carousel-headline { color: $overImageText; text-shadow: $overImageHalo; font-weight: bold; }

/* ================= THE PANE SHELL (windows App.xaml R3/R4) =================
   A destination is 2-3 full-bleed vertical panes separated by 1px rules,
   never gaps. Every pane opens with a 40px header strip and scrolls
   independently; content is 28px group headers over uniform fixed-height
   rows with bottom hairlines and a 12px inset. No radius, no margin, no
   shadow inside a pane — a row's separation is its hairline and its hover
   fill. Fills are the existing #101010/#151515/#1C1C1C ramp. */
.ur-pane { background-color: $page; }
/* a pane list's bottom edge fade (windows ecf805b): 28px into the pane fill.
   GTK draws the bottom undershoot only while content continues below the
   viewport, which is exactly while the list overflows, so the fade needs no
   code and dissolves at the last row. */
scrolledwindow.ur-fade-bottom > undershoot.bottom {
  background-image: linear-gradient(to top, $page, alpha($page, 0) 28px);
}
.ur-pane-header {
  background-color: $raised;
  border-bottom: 1px solid $hairline;
  min-height: 40px; padding: 0 16px;
}
button.ur-back-link { background: none; background-image: none; border: none; box-shadow: none;
  min-height: 32px; padding: 0; color: $blueText;
  font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; font-weight: 400; }
button.ur-back-link label, button.ur-back-link image { color: $blueText; }
.ur-pane-title { font-family: "PP Neue Montreal"; font-size: 11.25pt; line-height: 15pt; font-weight: bold; color: $text; }
.ur-pane-meta { font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt; color: $textMuted; }
.ur-group-header {
  background-color: $raised;
  border-top: 1px solid $hairline;
  border-bottom: 1px solid $hairline;
  min-height: 32px; padding: 0 16px;
}
.ur-group-trailing > *:dir(ltr):first-child { margin-left: 8px; }
.ur-group-trailing > *:dir(rtl):first-child { margin-right: 8px; }
.ur-group-title {
  font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $textMuted;
}
/* the two halves of a key/value row; the row label of a list pane */
.ur-key { font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; color: $textMuted; }
.ur-value { font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; font-weight: 400; color: $text; }
.ur-row-title { font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; font-weight: 400; color: $text; }
.ur-row-note { font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt; color: $textMuted; }
/* a pane row's leading icon (the kit's two-line rows): the muted tint android
   and apple give their Account rows' icons; a disabled row dims it with the
   rest of the row */
.ur-row-icon { color: $textMuted; }
/* the "Learn more" link inside a note: link blue like every link, no underline */
.ur-learn-more link { color: $blueText; text-decoration-line: none; }
/* TONE ON TOP OF A ROW CLASS. This provider outranks the one Ui.cpp installs
   (APPLICATION + 1), so a bare `.dim-label` added beside `.ur-value` LOSES and
   the label renders full white — every muted meta/value the kit builds was
   coming out #F8F8F8. Two-class selectors settle it inside one provider,
   independent of declaration order. */
.ur-value.dim-label,
.ur-row-title.dim-label { color: $textMuted; }
.ur-value.ur-label-faint,
.ur-row-title.ur-label-faint,
.ur-pane-meta.ur-label-faint { color: $textFaint; }
/* ...and a STATE beats a tone. A lime figure (money that arrived, the payout
   wallet's total) or a danger figure carries a third class, so it outranks
   the muted default it is layered on. The same holds for a supporting line
   built on the note or key face (kit::ApplySupportingText's verdicts under an
   address field): .ur-row-note and .ur-key come later in this sheet than the
   bare state classes, so without a two-class rule an invalid verdict rendered
   in the note's grey. */
.ur-value.ur-value-on, .ur-value.dim-label.ur-value-on,
.ur-row-title.ur-value-on, .ur-row-title.dim-label.ur-value-on,
.ur-row-note.ur-value-on, .ur-key.ur-value-on { color: $green; }
.ur-value.ur-danger-text, .ur-value.dim-label.ur-danger-text,
.ur-row-title.ur-danger-text, .ur-row-title.dim-label.ur-danger-text,
.ur-row-note.ur-danger-text, .ur-key.ur-danger-text { color: $danger; }
/* ...and the error voice on a row's note line, the extender row's state in
   its error state: .ur-row-note comes after .ur-error-text in this sheet and
   wins the tie, so the pair takes the coral here and keeps the note's 11px. */
.ur-row-note.ur-error-text { color: $coral; }
/* the signed-in user's own row in the earnings leaderboard: card fill against
   the pane, never an accent — the rank is the emphasis, not the row */
.ur-earn-own-row { background-color: $card; }
/* the rank and tier beside the points board's position indicator while it is
   dragged: card fill, hairline edge, right-aligned lines */
.ur-earn-scrub {
  background-color: $card; border: 1px solid $hairline;
  border-radius: 8px; padding: 8px 12px;
}
/* the status chip on a history row (unclaimed / claimed / expired) */
.ur-earn-tag { background-color: alpha($text, .04); border-radius: 8px; padding: 4px 8px;
  font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt; color: $textMuted; }
/* the two gold tiles on the earnings page (unclaimed SN25α, Top 200): gold
   words and edge on a faint fill; the referral gold is that panel's alone */
.ur-earn-gold-tile {
  background-color: alpha($gold, .14); border: 1px solid alpha($gold, .45);
  border-radius: 12px; padding: 16px;
}
.ur-earn-gold-text { color: $gold; }
button.ur-earn-gold-button {
  background-color: $blue; color: $onFill; border: none; border-radius: 12px;
  padding: 0 16px; min-height: 36px;
  font-family: "PP NeueBit"; font-size: 18pt; line-height: 18pt; font-weight: bold;
}
button.ur-earn-gold-button:hover { background-color: $blueHover; }
button.ur-earn-gold-button:active { background-color: $bluePress; }
button.ur-earn-gold-button:disabled { opacity: 0.38; }
/* the wallet address, in the code face */
.ur-earn-address { font-family: monospace; font-size: 9.75pt; line-height: 15pt; color: $text; }
/* ---- the Protocol board (ProtocolBoard.cpp, apple/LEADERTOP.md) --------
   The primary blue (#638BFC) marks the Top 200 line, the tint of the rows
   inside it, a rise, "You" and the claim button; amber (#F5C242) marks a
   fall and "close to the line". The banner is the neutral style, never the
   error style. */
.ur-protocol-banner {
  background-color: alpha($blue, .10); border: 1px solid alpha($blue, .35);
  border-radius: 8px; padding: 8px 16px;
}
.ur-protocol-banner-icon { color: $blueText; }
.ur-protocol-banner-text { font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; color: $info; }
.ur-protocol-inside { background-color: alpha($blue, .06); }
button.ur-pane-row.ur-protocol-inside { background-color: alpha($blue, .06); }
button.ur-pane-row.ur-protocol-inside:hover { background-color: mix($page, $blue, .14); }
button.ur-pane-row.ur-earn-own-row { background-color: $card; }
button.ur-pane-row.ur-earn-own-row:hover { background-color: $liftPress; }
/* a claimed row is a button: its text keeps the list's weight */
button.ur-protocol-row { font-weight: normal; }
/* a row that cannot be measured is dimmed by colour, never opacity (the
   dark-theme review: opacity took its secondary text to 2.8:1): its text
   takes the secondary colour, its marks keep theirs */
.ur-protocol-dimmed label, .ur-protocol-dimmed .ur-row-title,
.ur-protocol-dimmed .ur-value { color: $textMuted; }
.ur-protocol-rule { border-top: 2px dashed $blue; min-height: 0; }
.ur-protocol-line { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; font-weight: 400; color: $blueText; }
.ur-protocol-chip {
  border: 1px solid alpha($line, .30); border-radius: 999px; padding: 0 8px;
  font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt; font-weight: 400; color: $text;
}
.ur-protocol-chip.ur-protocol-chip-likely { color: $green; border-color: alpha($green, .45); }
.ur-protocol-chip.ur-protocol-chip-borderline {
  color: $amber; border-color: alpha($amber, .50); background-color: alpha($amber, .10);
}
.ur-protocol-chip.ur-protocol-chip-muted { color: $textMuted; border-color: alpha($line, .18); }
.ur-protocol-uid {
  background-color: alpha($blue, .18); border-radius: 8px; padding: 0 8px;
  font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt; font-weight: 400; color: $info;
}
.ur-protocol-you { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; font-weight: 400; color: $blueText; }
.ur-protocol-arrow { font-size: 8.25pt; line-height: 12pt; color: $textFaint; }
.ur-protocol-arrow.ur-protocol-trend-up, .ur-key.ur-protocol-trend-up { color: $blueText; }
.ur-protocol-arrow.ur-protocol-trend-down, .ur-key.ur-protocol-trend-down { color: $amber; }
.ur-protocol-borderline { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $amber; }
.ur-protocol-prompt {
  background-color: $raised; border: 1px solid $hairline;
  border-radius: 8px; padding: 16px;
}
.ur-protocol-prompt button.ur-pane-primary,
.ur-protocol-prompt button.ur-pane-secondary { margin: 4px 0 0 0; }
.ur-col-header {
  font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt;
  letter-spacing: 0.7px; color: $textFaint;
}
/* a row that opens something: same metrics as a static row, hover = a fill
   step (never an outline), pressed one step further (windows
   UrPaneRowButtonStyle) */
button.ur-pane-row {
  background: none; background-image: none; border: none; box-shadow: none;
  border-bottom: 1px solid $hairline; border-radius: 0;
  padding: 0 16px; min-height: 48px;
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; font-weight: 400; color: $text;
  transition: background-color 150ms ease;
}
button.ur-pane-row:hover { background-color: $hover; }
button.ur-pane-row:active { background-color: $press; }
button.ur-pane-row:disabled { opacity: 0.38; }
button.ur-pane-row.selected { background-color: $hover; }
/* the icon-only command riding in a pane/group header: 32 to press, no chrome
   until hovered; every instance must carry an accessible name */
button.ur-pane-action {
  background: none; border: none; box-shadow: none; border-radius: 8px;
  min-height: 32px; min-width: 32px; padding: 0;
}
button.ur-pane-action:hover { background-color: $liftHover; }
/* THE PANE'S PRIMARY ACTION (windows UrPaneActionPrimaryStyle): blue fill,
   #101010 content (contrast 5.9:1 at 14sp — white fails AA there), radius 4,
   height 40, 12px inset all round, body face SemiBold. The outlined twin is
   the connected state's Disconnect: quiet = you are fine. */
button.ur-pane-primary {
  background-color: $blue; color: $onFill;
  border: none; border-radius: 12px; box-shadow: none; background-image: none;
  min-height: 36px; margin: 16px; padding: 0 16px;
  font-family: "PP NeueBit"; font-size: 18pt; line-height: 18pt; font-weight: bold;
  transition: background-color 150ms ease;
}
/* in a row the row has the pane's inset: a button adds no margin to it, and words that
   are a button begin where the words above them do */
.ur-row-inner button.ur-pane-primary, .ur-row-inner button.ur-pane-secondary { margin-left: 0; margin-right: 0; }
.ur-row-inner button.text-button.flat { padding-left: 0; padding-right: 0; }
button.ur-pane-primary:hover { background-color: $blueHover; }
button.ur-pane-primary:active { background-color: $bluePress; }
button.ur-pane-primary:disabled { opacity: 0.38; }
button.ur-pane-secondary {
  background-color: transparent; color: $text;
  border: 1px solid $controlLine; border-radius: 12px; box-shadow: none;
  min-height: 34px; margin: 16px; padding: 0 15px;
  font-family: "PP NeueBit"; font-size: 18pt; line-height: 18pt; font-weight: bold;
  transition: background-color 150ms ease;
}
button.ur-pane-secondary:hover { background-color: $hoverVeil; }
button.ur-pane-secondary:active { background-color: $pressVeil; }
/* the vertical rule BETWEEN two panes; the horizontal one between rows */
.ur-vrule { background-color: $hairline; }
/* the search field at the top of a list pane: the one search field, its glyph inside */
.ur-pane-search-box {
  border: 1px solid $controlLine; border-radius: 999px; padding: 0 12px; margin: 4px 0; min-height: 30px;
}
.ur-pane-search-box:focus-within { border: 1px solid $blue; }
entry.ur-pane-search, entry.ur-pane-search:focus {
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; color: $text;
}

/* ---- the persistent status strip (windows UrStatusStrip*) ------------- */
.ur-status-strip {
  background-color: $raised;
  border-top: 1px solid $hairline;
  padding: 8px 16px;
}
.ur-status-caption { font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt; color: $textFaint; }
.ur-status-value { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $textMuted; }
.ur-status-value.ur-status-mode { color: $blueText; }

/* ---- the stat tile (windows UrStatLabel/UrStatValue) ------------------- */
.ur-stat-label { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $textMuted; }
.ur-stat-value {
  font-family: "ABC Gravity Extra Condensed"; font-size: 24pt; line-height: 24pt; color: $text;
}

/* ---- the left navigation rail (windows NavigationView skin) ------------
   The page colour in dark and raised in light ($rail), with a hairline edge
   against the page; items 44px; the selected destination wears a card-fill
   pill and a 3px accent bar, the active tab's pink (painted by the item's
   leading marker box, not by CSS alone; lime is for earnings, the dark-theme
   review). */
.ur-nav { background-color: $rail; border-right: 1px solid $hairline; }
button.ur-nav-item {
  background: none; background-image: none; border: none; box-shadow: none;
  border-radius: 8px; min-height: 48px; padding: 0 12px 0 8px; margin: 0 8px;
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; color: $textMuted;
  transition: background-color 150ms ease, color 150ms ease;
}
button.ur-nav-item:hover { background-color: $liftHover; color: $text; }
button.ur-nav-item:active { background-color: $liftSelect; }
button.ur-nav-item.selected { background-color: $liftSelect; color: $text; }
button.ur-nav-item.selected:hover { background-color: $liftPress; }
button.ur-nav-item image { color: inherit; }
button.ur-nav-item:dir(rtl) { padding: 0 8px 0 12px; }
/* the compact rail (48px): the accent bar and the icon alone */
.ur-nav.compact button.ur-nav-item { padding: 0 4px; margin: 0 4px; }
.ur-nav-accent { background-color: $accent; border-radius: 999px; }

/* ---- the window-level mode notice + snackbar surfaces ------------------ */
.ur-mode-notice {
  background-color: $card; border-bottom: 1px solid $hairline;
  padding: 8px 16px; font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $textMuted;
}
/* the snackbar: #101010 with #E9EBEF text in light, a floating surface's
   hairline and shadow; its words and its dismiss icon take its ink */
.ur-snackbar {
  background-color: $snackFill; border: 1px solid $hairline; box-shadow: $floatShadow;
  border-radius: 8px; padding: 12px 16px;
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; color: $snackText;
}
.ur-snackbar label, .ur-snackbar button, .ur-snackbar image { color: $snackText; }
.ur-snackbar-error { border-color: alpha($coral, .5); }
.ur-snackbar-success { border-color: alpha($green, .4); }
/* the referral gold toast (Ui.hpp kReferralGold) */
.ur-snackbar-gold { border-color: alpha($refGold, .6); }
/* the usage bar's referral row: a flat button that opens the Referrals page,
   drawn like the plain rows above it (no chrome, no padding) until hovered */
button.ur-usage-referral-row {
  background: none; background-image: none; border: none; box-shadow: none;
  border-radius: 8px; padding: 0; min-height: 0;
  transition: background-color 150ms ease;
}
button.ur-usage-referral-row:hover { background-color: $liftHover; }
button.ur-usage-referral-row:active { background-color: $liftPress; }
/* the compute balance bar (sidecar/ComputeBar.hpp), whole one flat button */
button.ur-compute-bar {
  background: none; background-image: none; border: none; box-shadow: none;
  border-radius: 12px; padding: 0; min-height: 48px; font-weight: normal;
  transition: background-color 150ms ease;
}
button.ur-compute-bar:hover { background-color: $liftHover; }
button.ur-compute-bar:active { background-color: $liftPress; }

/* ---- DESIGNSTYLE "Placeholders, not pop-in": the shared skeleton --------
   A faint rounded bar in the EXACT box of the content it stands in for. On a
   label the text is the sizer: the value the row will show, rendered
   transparent under the fill, so the bar has the label's own metrics and can
   never be a different height from what replaces it. The shimmer is a slow
   opacity breath on a second class that PaneKit::SetSkeleton adds only while
   the bar is on screen and gtk-enable-animations is on (the reduce-motion
   setting). */
.ur-skeleton { background-color: alpha($line, 0.08); border-radius: 8px; }
.ur-skeleton, .ur-value.ur-skeleton, .ur-key.ur-skeleton, .ur-caption-11.ur-skeleton,
.ur-value.dim-label.ur-skeleton { color: transparent; }
.ur-skeleton-dot { border-radius: 999px; }
@keyframes ur-skeleton-shimmer {
  0% { opacity: 1; } 50% { opacity: 0.45; } 100% { opacity: 1; }
}
.ur-skeleton-shimmer { animation: ur-skeleton-shimmer 1.8s ease-in-out infinite; }
/* ---- the one-tap Bittensor key (BittensorKeyScreen.cpp, EarningsPage.cpp,
   ClaimRelay.cpp; the approved mocks). The destructive action is the danger
   coral with DARK text: white on coral fails contrast (2.8:1), #101010 passes
   (6.8:1). The notices are tinted boxes: light blue for information, yellow for
   a warning, coral for a failure, the referral gold for Top 200, and green with
   a green hairline for URnetwork's claim (4d). */
.ur-key-strong { font-weight: 400; color: $text; }
button.ur-key-link {
  background: none; border: none; box-shadow: none; padding: 4px 0; min-height: 0;
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; font-weight: 400; color: $info;
}
button.ur-key-link:hover { color: $textBright; }
button.ur-key-link:disabled { opacity: 0.38; }
.ur-key-notice { border-radius: 8px; padding: 16px; }
.ur-key-notice-info { background-color: alpha($info, .12); }
.ur-key-notice-warn { background-color: alpha($warn, .12); }
.ur-key-notice-danger { background-color: alpha($danger, .12); }
.ur-key-notice-gold { background-color: alpha($refGold, .12); }
.ur-key-notice-green {
  background-color: alpha($green, .08); border: 1px solid alpha($green, .35);
}
.ur-key-icon-info { color: $info; }
.ur-key-icon-warn { color: $warn; }
.ur-key-icon-danger { color: $danger; }
.ur-key-icon-gold { color: $refGold; }
.ur-key-icon-green { color: $green; }
.ur-key-muted-icon { color: $textMuted; }
.ur-key-warn-text { color: $warn; }
.ur-key-dot-green { color: $green; font-size: 10px; }
.ur-key-dot-amber { color: $amber; font-size: 10px; }
.ur-key-disclaimer-boxed { background-color: $card; border-radius: 8px; padding: 16px; }
.ur-key-disclaimer-text { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $text; }
/* how many of the picked devices have signed (the Top 200 screen) */
progressbar.ur-key-progress > trough { min-height: 6px; background-color: $hairline; border-radius: 999px; }
progressbar.ur-key-progress > trough > progress {
  min-height: 6px; background-color: $blue; background-image: none; border: none; border-radius: 999px;
}
/* the backup banner that leads Earnings: the card fill, a yellow hairline */
button.ur-key-banner {
  background-color: $card; background-image: none; box-shadow: none;
  border: 1px solid alpha($warn, .6); border-radius: 12px; padding: 16px;
}
button.ur-key-banner:hover { background-color: $liftPress; }
/* the cover over the hidden words */
button.ur-key-cover {
  background-color: $card; background-image: none; box-shadow: none;
  border: 1px solid alpha($textMuted, .3); border-radius: 8px; min-height: 180px;
}
button.ur-key-cover:hover { background-color: $liftPress; }
.ur-key-words { border: 1px solid alpha($textMuted, .3); border-radius: 8px; padding: 16px; }
.ur-key-word-cell { background-color: $card; border-radius: 8px; padding: 8px 8px; }
.ur-key-word { font-family: monospace; font-size: 9.75pt; line-height: 15pt; color: $text; }
.ur-key-word-number { font-family: monospace; font-size: 8.25pt; line-height: 12pt; color: $textMuted; }
entry.ur-key-word-field { font-family: monospace; }
button.ur-key-primary, button.ur-key-light, button.ur-key-destructive,
button.ur-key-destructive-outline, button.ur-key-outline {
  background-image: none; box-shadow: none; border-radius: 12px; min-height: 36px;
  padding: 0 16px; font-family: "PP NeueBit"; font-size: 18pt; line-height: 18pt; font-weight: bold;
}
button.ur-key-primary { background-color: $blue; color: $onFill; border: none; }
button.ur-key-destructive { background-color: $danger; color: $onFill; border: none; }
button.ur-key-light, button.ur-key-outline, button.ur-key-destructive-outline {
  background-color: transparent; color: $text; border: 1px solid $controlLine;
  min-height: 34px; padding: 0 15px;
}
button.ur-key-destructive-outline { color: $danger; }
button.ur-key-primary:disabled, button.ur-key-light:disabled, button.ur-key-destructive:disabled,
button.ur-key-destructive-outline:disabled, button.ur-key-outline:disabled { opacity: 0.38; }

/* ---- cards in a sheet (the light-theme review) ----------------------------
   A card on the page is the raised #E9EBEF; in a sheet, which is raised, its
   cards are #DCDFE4, one step down, and their hover one and two steps up. */
.ur-sheet .ur-card, .ur-sheet .ur-card-bordered, .ur-sheet .ur-banner,
.ur-sheet .ur-key-disclaimer-boxed, .ur-sheet .ur-key-word-cell,
.ur-sheet button.ur-key-banner, .ur-sheet button.ur-key-cover {
  background-color: $sheetCard;
}
.ur-sheet .ur-card-tappable:hover, .ur-sheet button.ur-key-banner:hover,
.ur-sheet button.ur-key-cover:hover { background-color: $sheetCardHover; }
.ur-sheet .ur-card-tappable:active { background-color: $sheetCardPress; }

/* ---- tabs (the payment-method row): the words over a thin line, the
   choice's thicker and in the action blue, with no box around them. The ring
   sits inside, where no neighbour covers it. */
button.ur-tab {
  padding: 8px 12px; border-radius: 0; background: none;
  box-shadow: inset 0 -1px $hairline;
}
button.ur-tab:hover { background-color: $hover; }
button.ur-tab:active { background-color: $press; }
button.ur-tab:checked { background: none; box-shadow: inset 0 -3px $blue; }
button.ur-tab:checked:hover { background-color: $hover; }
button.ur-tab:focus-visible { outline-offset: -4px; }

/* kit::MakeChoiceFlow: its wrappers add nothing around a choice */
flowbox.ur-choice-flow, flowbox.ur-choice-flow > flowboxchild { padding: 0; min-width: 0; min-height: 0; }

/* ---- segments (a row of linked toggles): the choice is the chosen fill
   under the primary text. libadwaita's own is one grey on another, 2.1:1 in dark and 1.5:1 in
   light. The ring sits inside, in the ink on the fill. */
.linked { border: 1px solid $controlLine; border-radius: 8px; padding: 3px; }
.linked > button {
  border: none; min-height: 32px; border-radius: 4px; box-shadow: none; background-color: transparent;
  background-image: none; color: $text;
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; font-weight: 400;
}
.linked > button:hover { background-color: $hover; }
.linked > button:active { background-color: $press; }
.linked > button:checked { background-color: $chosen; color: $text; }
.linked > button:checked:hover, .linked > button:checked:active { background-color: $chosen; }
.linked > button:focus-visible { outline-offset: -4px; }
/* in a header row the control is 32 high, with the same space above and below */
.ur-pane-header .linked > button { min-height: 24px; padding-top: 0; padding-bottom: 0; }

/* ---- controls (DESIGNSTYLE "Controls: one look for each kind"): the whole of each, so
   nothing of the desktop's theme is left. A state changes a colour or a position, never the
   shape; not available is the same control at 38%. */
switch, switch:hover, switch:active, switch:checked, switch:disabled {
  min-width: 40px; min-height: 20px; padding: 0; margin: 0; border: none; border-radius: 999px;
  background-color: $controlOff; background-image: none; box-shadow: none; color: transparent;
}
switch:hover { background-image: image(alpha($text, .08)); }
switch:active { background-image: image(alpha($text, .12)); }
switch:checked { background-color: $blue; background-image: none; }
switch:checked:hover { background-color: $blueHover; }
switch:checked:active { background-color: $bluePress; }
switch:disabled { opacity: 0.38; }
switch > image { color: transparent; -gtk-icon-size: 1px; min-width: 0; min-height: 0; margin: 0; padding: 0; }
switch > slider, switch:hover > slider, switch:active > slider, switch:checked > slider,
switch:disabled > slider {
  min-width: 12px; min-height: 12px; padding: 0; margin: 4px; border: none;
  border-radius: 999px; background-color: $switchThumb; background-image: none; box-shadow: none;
  outline: none;
}
/* a slow change: the same element, its drawing given way to a ring of 16 */
@keyframes ur-spin { to { transform: rotate(1turn); } }
switch.ur-busy, switch.ur-busy:checked, switch.ur-busy:hover {
  background: none; background-color: transparent;
}
switch.ur-busy > slider, switch.ur-busy:checked > slider {
  min-width: 12px; min-height: 12px; margin: 2px; background: none;
  border: 2px solid $textMuted; border-top-color: transparent; animation: ur-spin 1s linear infinite;
}

checkbutton > check {
  min-width: 12px; min-height: 12px; margin: 0 8px 0 0; padding: 0; border: 2px solid $controlOff;
  border-radius: 4px; background-color: transparent; background-image: none; box-shadow: none;
  color: transparent; -gtk-icon-source: none; -gtk-icon-size: 12px; -gtk-icon-shadow: none;
}
checkbutton > check:dir(rtl) { margin: 0 0 0 8px; }
checkbutton:hover > check { background-image: image(alpha($text, .08)); }
checkbutton:active > check { background-image: image(alpha($text, .12)); }
checkbutton > check:checked, checkbutton > check:indeterminate {
  background-color: $blue; background-image: none; border-color: $blue; color: $onFill;
  -gtk-icon-source: -gtk-icontheme("object-select-symbolic");
}
checkbutton > check:indeterminate { -gtk-icon-source: -gtk-icontheme("list-remove-symbolic"); }
checkbutton:hover > check:checked { background-color: $blueHover; border-color: $blueHover; }
checkbutton:active > check:checked { background-color: $bluePress; border-color: $bluePress; }
checkbutton:disabled { opacity: 0.38; }
/* one of more: a row with a check at its end. It is the platform's radio button, without its
   ring, so it speaks and takes the keys as one */
checkbutton.ur-choice > radio {
  min-width: 0; min-height: 0; margin: 0; padding: 0; border: none; box-shadow: none;
  background: none; opacity: 0; -gtk-icon-source: none;
}
checkbutton.ur-choice { min-height: 32px; border-radius: 8px; padding: 0 8px; }
checkbutton.ur-choice:hover { background-color: $hover; }
checkbutton.ur-choice:active { background-color: $press; }
checkbutton.ur-choice image.ur-choice-check { color: $blueText; opacity: 0; }
checkbutton.ur-choice:checked image.ur-choice-check { opacity: 1; }

scale, scale:hover { padding: 8px; margin: 0; min-height: 4px; min-width: 4px; }
scale > trough {
  min-height: 4px; min-width: 4px; margin: 0; padding: 0; border: none; border-radius: 999px;
  background-color: $controlOff; background-image: none; box-shadow: none; outline: none;
}
scale > trough > highlight {
  min-height: 4px; min-width: 4px; margin: 0; border: none; border-radius: 999px;
  background-color: $blue; background-image: none; box-shadow: none;
}
scale > trough > slider {
  min-width: 16px; min-height: 16px; margin: -6px; padding: 0; border: none; border-radius: 999px;
  background-color: $blue; background-image: none; box-shadow: none;
}
scale > trough > slider:hover { background-color: $blueHover; }
scale > trough > slider:active { background-color: $bluePress; }
scale:disabled { opacity: 0.38; }

/* not available is 38% once: the theme's own fading of an insensitive widget goes, on the
   control, its words and the row that holds it, whose title takes the secondary colour */
switch:disabled, checkbutton:disabled, checkbutton:disabled > label, checkbutton:disabled > check,
entry:disabled, scale:disabled, dropdown:disabled, dropdown > button:disabled, .linked > button:disabled,
list.ur-sc-group > row:disabled, checkbutton:disabled *, dropdown:disabled *, entry:disabled * { filter: none; }
/* so with every button that fades itself: the theme halves one that is off, and 38% of a half
   is a fifth, too little to read its words */
button.ur-btn-primary:disabled, button.ur-btn-secondary:disabled, button.text-button:disabled,
button.suggested-action:disabled, button.ur-earn-gold-button:disabled, button.ur-pane-row:disabled, button.ur-pane-primary:disabled,
button.ur-key-link:disabled, button.ur-key-primary:disabled, button.ur-key-light:disabled,
button.ur-key-destructive:disabled, button.ur-key-destructive-outline:disabled, button.ur-key-outline:disabled,
button.ur-advanced-step:disabled, button.ur-advanced-link:disabled { filter: none; }
checkbutton, dropdown > button { color: $text; }
checkbutton:disabled > label { opacity: 1; }
dropdown:disabled { opacity: 1; }
.linked > button:disabled { opacity: 0.38; }
list.ur-sc-group > row:disabled { opacity: 1; }
list.ur-sc-group > row:disabled .ur-sc-body { color: $textMuted; }

/* a ring of a 2px line: 16 beside words and in a button, 24 alone */
spinner {
  min-width: 12px; min-height: 12px; padding: 0; margin: 0; border: 2px solid $textMuted;
  border-top-color: transparent; border-radius: 999px; background: none; box-shadow: none;
  color: $textMuted; -gtk-icon-source: none; opacity: 0;
}
spinner:checked { opacity: 1; animation: ur-spin 1s linear infinite; }
spinner.ur-spinner-alone { min-width: 20px; min-height: 20px; }
button spinner { border-color: currentColor; border-top-color: transparent; }

/* one field: radius 8, all four edges, no fill; the search field has the full radius */
entry, entry:focus, entry:focus-within, entry:disabled {
  background: none; background-color: transparent; border: 1px solid $controlLine;
  border-radius: 8px; box-shadow: none; outline: none; min-height: 30px; padding: 0 12px;
  caret-color: $text;
}
entry:focus-within { border: 1px solid $blue; }
entry.error, entry.error:focus-within { border: 1px solid $danger; }
entry:disabled { opacity: 0.38; }
entry > text { background: none; }
entry > text > placeholder { color: $textFaint; }
entry.search, entry.ur-sc-search { border-radius: 999px; }
/* the pane's search field: the box around the glyph and the line is the field */
entry.ur-pane-search, entry.ur-pane-search:focus, entry.ur-pane-search:focus-within {
  border: none; min-height: 0; padding: 0;
}
/* one of a long list: a field with a chevron */
dropdown > button {
  background: none; background-image: none; background-color: transparent; border: 1px solid $controlLine;
  border-radius: 8px; box-shadow: none; min-height: 30px; padding: 0 8px 0 12px;
}
/* the ring follows the widget's own corners, so it has the field's */
dropdown { border-radius: 8px; }
dropdown > button:hover { background-color: $hoverVeil; }
dropdown > button:disabled { opacity: 0.38; }

/* a segment that is chosen says so with a check before its words */
.linked > button { padding-left: 24px; padding-right: 24px; }
.linked > button:checked {
  background-image: -gtk-icontheme("object-select-symbolic"); background-repeat: no-repeat;
  background-size: 12px; background-position: 8px center;
}
.linked > button:dir(rtl):checked { background-position: calc(100% - 8px) 50%; }

/* ---- the one focus ring (the light-theme review): 2 px with a 2 px gap, the
   focus blue in light and the light blue in dark, wherever the keyboard's
   focus shows */
*:focus-visible {
  outline-style: solid; outline-width: 2px; outline-offset: 2px; outline-color: $focusRing;
}
)";

void AddFontFile(const std::string& dir, const char* file) {
  const std::string path = dir + "/" + file;
  if (!g_file_test(path.c_str(), G_FILE_TEST_IS_REGULAR)) {
    g_warning("brand font missing: %s (text will render in a fallback face)", path.c_str());
    return;
  }
  if (!FcConfigAppFontAddFile(nullptr, reinterpret_cast<const FcChar8*>(path.c_str()))) {
    g_warning("fontconfig refused brand font: %s", path.c_str());
  }
}

}  // namespace

void LoadBrandFonts() {
  static bool loaded = false;
  if (loaded) return;
  loaded = true;
#ifdef UR_PKGDATADIR
  const std::string installed = std::string(UR_PKGDATADIR) + "/fonts";
#else
  const std::string installed = "/usr/share/urnetwork/fonts";
#endif
  std::string dir = ResolveRuntimePath(installed, G_FILE_TEST_IS_DIR, "assets/fonts");
  if (dir.empty()) {
    g_warning("brand font directory not found (looked under %s) -- brand faces unavailable",
              installed.c_str());
    return;
  }
  AddFontFile(dir, "abcgravity_extended.otf");
  AddFontFile(dir, "abcgravity_extra_condensed.otf");
  AddFontFile(dir, "pp_neue_bit_bold.ttf");
  AddFontFile(dir, "pp_neue_montreal_regular.ttf");
  AddFontFile(dir, "pp_neue_montreal_bold.ttf");

  // Self-verify: a wrong family name (or a registration the font map cannot
  // see) fails SILENTLY to the fallback face — the windows failure mode this
  // message exists to catch in a log instead of a screenshot diff.
  PangoFontMap* map = pango_cairo_font_map_get_default();
  PangoContext* ctx = pango_font_map_create_context(map);
  PangoFontDescription* want = pango_font_description_from_string("PP NeueBit Bold 24");
  PangoFont* font = pango_font_map_load_font(map, ctx, want);
  char* got = font ? pango_font_description_to_string(pango_font_describe(font)) : nullptr;
  g_message("brand fonts: dir=%s, PP NeueBit resolves to '%s'", dir.c_str(),
            got ? got : "(nothing)");
  g_free(got);
  pango_font_description_free(want);
  if (font) g_object_unref(font);
  g_object_unref(ctx);
}

namespace {

// the hicolor tree the packaging installs (meson: datadir/icons/hicolor/...)
std::string BrandIconDir() {
#ifdef UR_PKGDATADIR
  // UR_PKGDATADIR is <prefix>/share/urnetwork; the icons live beside it
  const std::string installed = std::string(UR_PKGDATADIR) + "/../icons";
#else
  const std::string installed = "/usr/share/icons";
#endif
  return ResolveRuntimePath(installed, G_FILE_TEST_IS_DIR, "packaging/icons");
}

}  // namespace

void RegisterBrandIcons() {
  static bool registered = false;
  if (registered) return;
  const std::string dir = BrandIconDir();
  if (dir.empty()) {
    g_warning("brand icons: hicolor dir not found -- the app icon will be blank");
    return;
  }
  registered = true;
  if (auto* display = gdk_display_get_default()) {
    GtkIconTheme* theme = gtk_icon_theme_get_for_display(display);
    gtk_icon_theme_add_search_path(theme, dir.c_str());
  }
}

Glib::RefPtr<Gdk::Texture> BrandLogoTexture() {
  static Glib::RefPtr<Gdk::Texture> cached;
  static bool tried = false;
  if (tried) return cached;
  tried = true;
  const std::string dir = BrandIconDir();
  if (dir.empty()) return cached;
  for (const char* size : {"256x256", "48x48"}) {
    const std::string path =
        dir + "/hicolor/" + size + "/apps/" + kAppIconName + ".png";
    if (!g_file_test(path.c_str(), G_FILE_TEST_IS_REGULAR)) continue;
    try {
      cached = Gdk::Texture::create_from_filename(path);
      return cached;
    } catch (const Glib::Error& e) {
      g_warning("brand logo: %s failed to load: %s", path.c_str(), e.what());
    }
  }
  g_warning("brand logo: no %s.png under %s", kAppIconName, dir.c_str());
  return cached;
}

void EnsureBrandCss() {
  static bool installed = false;
  if (installed) return;
  installed = true;
  theme::AddStylesheet(kBrandCss, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
}

}  // namespace urnw
