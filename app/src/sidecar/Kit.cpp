// SPDX-License-Identifier: MPL-2.0
#include "sidecar/CodeText.hpp"
#include "sidecar/Kit.hpp"

#include "sidecar/KitControls.hpp"
#include "sidecar/Navigation.hpp"

#include <chrono>

#include "BrandIcons.hpp"
#include "Formatters.hpp"
#include "GlyphPath.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ThemeHost.hpp"
#include "UrMotion.hpp"

namespace urnw::sidecar {
namespace {

namespace shipped = urnw::kit;

// mmm's DESIGNSTYLE.md, "Type, spacing and shape", the pointer's set. Points at 0.75
// to the pixel, size on line height: a page's name 15 on 20, a heading 20 on 28, a
// figure 32 on 32, body 14 on 20, detail 12 on 16, caption 11 on 16, code 13 on 20.
// Semibold for a button's words and a page's name, else regular. Space is 4, 8, 12,
// 16, 24 or 32; where a control has a border, its width is taken off its padding and
// its height. Radii: 12 a card and a button, 8 what sits on a card, and full.
// tests/SidecarKitTest.cpp holds every sidecar stylesheet to these.
constexpr const char* kKitCss = R"CSS(
.ur-sc-title { font-family: "PP Neue Montreal"; font-size: 11.25pt; line-height: 15pt; font-weight: bold; color: $text; }
.ur-sc-heading { font-family: "ABC Gravity Extended"; font-size: 15pt; line-height: 21pt; font-weight: 400; color: $text; }
.ur-sc-figure { font-family: "ABC Gravity Extra Condensed"; font-size: 24pt; line-height: 24pt; color: $text; }
.ur-sc-body { font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; color: $text; }
.ur-sc-detail { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $textMuted; }
.ur-sc-caption { font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt; color: $textMuted; }
.ur-sc-code { font-family: monospace; font-size: 9.75pt; line-height: 15pt; color: $text; }
/* an exact text gives its lines their height itself (CodeText.cpp): never twice */
.ur-sc-codetext .ur-sc-code { line-height: normal; }
.ur-sc-body.ur-skeleton, .ur-sc-detail.ur-skeleton { color: transparent; }
.ur-sc-body.quiet { color: $textMuted; }

.ur-sc-bar {
  background-color: $rail; border-bottom: 1px solid $hairline;
  min-height: 40px; padding: 0 8px 0 16px;
}
.ur-sc-foot { border-top: 1px solid $hairline; padding: 12px 16px; }
.ur-sc-edge { min-height: 1px; background-color: $hairline; }

list.ur-sc-group { background-color: $card; border-radius: 12px; }
list.ur-sc-group > row { padding: 0; border-radius: 0; background: none; }
list.ur-sc-group > row:not(:first-child) { border-top: 1px solid $hairline; }
list.ur-sc-group > row:first-child { border-radius: 12px 12px 0 0; }
list.ur-sc-group > row:last-child { border-radius: 0 0 12px 12px; }
list.ur-sc-group > row:only-child { border-radius: 12px; }
list.ur-sc-group > row.activatable { transition: background-color 150ms ease; }
/* over a card, which has the ground of a lift over the page already */
list.ur-sc-group > row.activatable:hover { background-color: $liftSelect; }
list.ur-sc-group > row.activatable:active { background-color: $liftPress; }
list.ur-sc-group > row.selected { background-color: $liftSelect; }
/* inside the row: outside it the next row would cover the ring */
list.ur-sc-group > row:focus-visible { outline-offset: -2px; }
/* a card whose rows are a windowed list's cells, one of them here */
list.ur-sc-group.segment, list.ur-sc-group.segment > row:only-child { border-radius: 0; }
list.ur-sc-group.segment:not(.first) { border-top: 1px solid $hairline; }
list.ur-sc-group.segment.first, list.ur-sc-group.segment.first > row:only-child { border-radius: 12px 12px 0 0; }
list.ur-sc-group.segment.last, list.ur-sc-group.segment.last > row:only-child { border-radius: 0 0 12px 12px; }
list.ur-sc-group.segment.first.last, list.ur-sc-group.segment.first.last > row:only-child { border-radius: 12px; }
.ur-sc-row { min-height: 32px; padding: 8px 16px; }
.ur-sc-row.off .ur-sc-body { color: $textMuted; }
.ur-sc-body.danger { color: $danger; }
.ur-sc-icon { color: $textMuted; }
.ur-sc-chevron { color: $textFaint; }
/* a sheet is raised over the page, and its cards are sunk into it in light */
.ur-sc-sheet { background-color: $raised; }
/* over words that go on under it */
button.ur-sc-button.text.ur-sc-more, button.ur-sc-button.text.ur-sc-more:hover, button.ur-sc-button.text.ur-sc-more:active {
  background-color: $card; border-radius: 0; font-size: 9pt; line-height: 12pt; font-weight: 400;
}
.ur-sc-sheet button.ur-sc-button.text.ur-sc-more, .ur-sc-sheet button.ur-sc-button.text.ur-sc-more:hover, .ur-sc-sheet button.ur-sc-button.text.ur-sc-more:active {
  background-color: $raised;
}
button.ur-sc-button.text.ur-sc-more.on-page, button.ur-sc-button.text.ur-sc-more.on-page:hover, button.ur-sc-button.text.ur-sc-more.on-page:active {
  background-color: $page;
}
button.ur-sc-button.text.ur-sc-more:hover { text-decoration: underline; }
.ur-sc-sheet headerbar { background: none; box-shadow: none; }
/* a button of words alone among a dialog's words: its words stand in line with them */
.ur-sc-sheet .ur-sc-sheetwords > button.ur-sc-button.text:not(.ur-sc-more) { margin-left: -8px; margin-right: -8px; }
.ur-sc-sheet list.ur-sc-group { background-color: $sheetCard; }
.ur-sc-sheet list.ur-sc-group > row.activatable:hover { background-color: $sheetCardHover; }
.ur-sc-sheet list.ur-sc-group > row.activatable:active { background-color: $sheetCardPress; }

.ur-sc-attention { background-color: $card; border: 1px solid $amber; border-radius: 12px; padding: 11px 15px; }
.ur-sc-attention .ur-sc-body.title { color: $amber; }
entry.ur-input.error, entry.ur-input.error:focus-within { border: 1px solid $danger; }
/* the arrows of its lines that go on; the text has its own */
.ur-sc-codetext { color: $textMuted; }
/* code on its own is a card; in a card it is a panel of that card */
.ur-sc-codeblock { background-color: $card; border-radius: 8px; padding: 8px 12px; }
list.ur-sc-group .ur-sc-codeblock, .ur-sc-attention .ur-sc-codeblock, .ur-sc-bubble .ur-sc-codeblock {
  background-color: $panel;
}

button.ur-sc-button {
  border-radius: 12px; box-shadow: none; background-image: none;
  min-height: 36px; padding: 0 16px;
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; font-weight: 400;
  transition: background-color 150ms ease;
}
/* a primary's and a secondary's words are the shipped button's, 24 on 24 px */
button.ur-sc-button.primary, button.ur-sc-button.primary label,
button.ur-sc-button.secondary, button.ur-sc-button.secondary label {
  font-family: "PP NeueBit"; font-size: 18pt; line-height: 18pt; font-weight: bold;
}
button.ur-sc-button.primary { background-color: $blue; color: $onFill; border: none; }
button.ur-sc-button.primary:hover { background-color: $blueHover; }
button.ur-sc-button.primary:active { background-color: $bluePress; }
button.ur-sc-button.primary.danger { background-color: $danger; color: $onFill; }
button.ur-sc-button.primary.danger:hover { background-color: $dangerHover; }
button.ur-sc-button.primary.danger:active { background-color: $dangerPress; }
button.ur-sc-button.secondary {
  background-color: transparent; color: $text; border: 1px solid $controlLine;
  min-height: 34px; padding: 0 15px;
}
button.ur-sc-button.text { background-color: transparent; color: $blueText; border: none; padding: 0 8px; }
button.ur-sc-button.secondary.danger, button.ur-sc-button.text.danger { color: $danger; }
button.ur-sc-button.secondary:hover, button.ur-sc-button.text:hover { background-color: $hoverVeil; }
button.ur-sc-button.secondary:active, button.ur-sc-button.text:active { background-color: $pressVeil; }
/* off: the whole button at 38%, in place of the theme's half */
button.ur-sc-button:disabled { opacity: 0.38; filter: none; }
button.ur-sc-button:disabled label { filter: none; }
button.ur-sc-iconbutton, .ur-sc-iconbutton > button {
  background: none; background-image: none; border: none; box-shadow: none;
  border-radius: 999px; min-height: 32px; min-width: 32px; padding: 0; color: $textMuted;
}
button.ur-sc-iconbutton:hover, .ur-sc-iconbutton > button:hover { background-color: $hoverVeil; }
button.ur-sc-iconbutton:active, .ur-sc-iconbutton > button:active { background-color: $pressVeil; }

.ur-sc-chip {
  font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt; border-radius: 8px; padding: 4px 8px;
  color: $textMuted; background-color: alpha($textMuted, .14);
}
.ur-sc-chip.info { color: $info; background-color: alpha($blue, .14); }
.ur-sc-chip.good { color: $green; background-color: alpha($green, .14); }
.ur-sc-chip.caution { color: $amber; background-color: alpha($amber, .14); }
.ur-sc-chip.danger { color: $danger; background-color: alpha($danger, .14); }

.ur-sc-pill {
  font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt; border-radius: 999px; padding: 3px 7px;
  color: $text; border: 1px solid $textMuted;
}
.ur-sc-pill.good { color: $green; border-color: $green; }
.ur-sc-pill.quiet { color: $textMuted; border-color: $controlLine; }

.ur-sc-dot { color: $textFaint; }
.ur-sc-dot.working { color: $blueDot; }
.ur-sc-dot.waiting { color: $text; }
.ur-sc-dot.good { color: $goodMark; }
.ur-sc-dot.caution { color: $amber; }
.ur-sc-dot.failed { color: $failedMark; }
@keyframes ur-sc-pulse { from { opacity: 1; } to { opacity: 0.45; } }
.ur-sc-dot.pulse { animation: ur-sc-pulse 850ms ease-in-out infinite alternate; }

entry.ur-sc-search {
  border-radius: 999px; font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt;
  color: $text;
}
.ur-sc-segments { border: 1px solid $controlLine; border-radius: 8px; padding: 3px; }
.ur-sc-segments > button {
  background-image: none; background-color: transparent; color: $text; box-shadow: none;
  border: none; border-radius: 4px; min-height: 32px; padding: 0 24px;
  font-family: "PP Neue Montreal"; font-size: 10.5pt; line-height: 15pt; font-weight: 400;
}
.ur-sc-segments > button:checked {
  background-color: $chosen; color: $text; background-image: -gtk-icontheme("object-select-symbolic");
  background-repeat: no-repeat; background-size: 12px; background-position: 8px center;
}
.ur-sc-segments > button:dir(rtl):checked { background-position: calc(100% - 8px) 50%; }
button.ur-sc-filter {
  background-image: none; background-color: transparent; color: $text; box-shadow: none;
  border: 1px solid $controlLine; border-radius: 8px; min-height: 16px; padding: 3px 12px;
  font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; font-weight: 400;
}
button.ur-sc-filter:hover { background-color: $hoverVeil; }
button.ur-sc-filter:disabled, .ur-sc-segments > button:disabled { opacity: 0.38; filter: none; }
button.ur-sc-filter:checked {
  background-color: $chosen; color: $text; border-color: transparent; padding-left: 24px;
  background-image: -gtk-icontheme("object-select-symbolic"); background-repeat: no-repeat;
  background-size: 12px; background-position: 8px center;
}
button.ur-sc-filter:dir(rtl):checked { padding-left: 12px; padding-right: 24px; background-position: calc(100% - 8px) 50%; }

/* ---- the shell ---- */
.ur-sc-tabs.side { background-color: $rail; border-right: 1px solid $hairline; padding: 8px 0; }
.ur-sc-tabs.side:dir(rtl) { border-right: none; border-left: 1px solid $hairline; }
.ur-sc-tabs.foot { background-color: $rail; border-top: 1px solid $hairline; padding: 4px 0; }
button.ur-sc-tab {
  background: none; background-image: none; border: none; box-shadow: none; border-radius: 8px;
  margin: 0 8px; padding: 4px; min-height: 40px; color: $textMuted;
  font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt; font-weight: 400;
  transition: background-color 150ms ease;
}
.ur-sc-tabs.beside button.ur-sc-tab { padding: 4px 12px 4px 8px; font-size: 10.5pt; line-height: 15pt; }
button.ur-sc-tab:hover { background-color: $hoverVeil; color: $text; }
button.ur-sc-tab:active { background-color: $pressVeil; }
button.ur-sc-tab.selected { background-color: $liftSelect; color: $text; }
.ur-sc-badge {
  background-color: $accent; color: $onFill; border-radius: 999px;
  font-family: "PP Neue Montreal"; font-size: 8.25pt; line-height: 12pt; font-weight: 400;
  min-width: 8px; padding: 0 4px; margin: -8px 0 0 16px;
}
.ur-sc-badge:dir(rtl) { margin: -8px 16px 0 0; }
.ur-sc-tabs.beside .ur-sc-badge { margin: 0; }
.ur-sc-tab-dot {
  background-color: $accent; border-radius: 999px; min-width: 8px; min-height: 8px;
  margin: -4px 0 0 16px;
}
.ur-sc-tab-dot:dir(rtl) { margin: -4px 16px 0 0; }
.ur-sc-migration { background-color: $card; border-bottom: 1px solid $hairline; padding: 4px 8px 4px 16px; }
.ur-sc-split > .sidebar-pane { background-color: $rail; border-right: 1px solid $hairline; }
.ur-sc-split > .sidebar-pane:dir(rtl) { border-right: none; border-left: 1px solid $hairline; }
.ur-sc-split.alone > .sidebar-pane { border: none; }

/* ---- a conversation ---- */
.ur-sc-bubble { background-color: $card; border-radius: 12px; padding: 8px 12px; }
.ur-sc-bubble.mine { background-image: image(alpha($accent, .14)); }
.ur-sc-bubble.agent { background-image: image(alpha($blue, .14)); }
.ur-sc-field { background-color: $card; border-radius: 8px; }
.ur-sc-field textview, .ur-sc-field textview > text { background: none; color: $text; }
/* a field of one line is no higher than its line, whatever its scroll bar would like */
.ur-sc-field scrollbar.vertical slider { min-height: 16px; }
.ur-sc-tag { background-color: $card; border-radius: 8px; padding: 0 0 0 12px; }
/* the shipped line to type in, grown with the person's text size */
entry.ur-input.ur-sc-input, entry.ur-input.ur-sc-input:focus { font-size: 10.5pt; line-height: 15pt; }
.ur-input-label.ur-sc-input { font-size: 9pt; line-height: 12pt; margin-bottom: 6pt; }
.ur-sc-error { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $danger; }
.ur-sc-warned { font-family: "PP Neue Montreal"; font-size: 9pt; line-height: 12pt; color: $amber; }

/* ---- on a sheet: its cards are one fill, whatever they hold */
.ur-sc-sheet .ur-sc-attention, .ur-sc-sheet .ur-sc-field, .ur-sc-sheet .ur-sc-tag, .ur-sc-sheet .ur-sc-bubble,
.ur-sc-sheet .ur-sc-codeblock { background-color: $sheetCard; }
.ur-sc-sheet list.ur-sc-group .ur-sc-codeblock, .ur-sc-sheet .ur-sc-attention .ur-sc-codeblock,
.ur-sc-sheet .ur-sc-bubble .ur-sc-codeblock { background-color: $sheetPanel; }

/* what the toolkit draws, its corners and shadow its own: the fill, the type and the buttons */
popover.ur-sc-menu > contents, popover.ur-sc-menu > arrow { background-color: $card; }
.ur-sc-list { background: none; }
.ur-sc-list > row { padding: 0; background: none; border-radius: 0; }
.ur-sc-list > row:focus-visible { outline-offset: -2px; }
)CSS";

void Style(Gtk::Label& label, const char* cssClass) {
  label.add_css_class(cssClass);
  label.set_xalign(0);
}

void Wrap(Gtk::Label& label) {
  label.set_wrap(true);
  // a long path, key or address breaks where it must rather than be cut
  label.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  // and with no hyphen there, which would read as part of it
  PangoAttrList* attributes = pango_attr_list_new();
  pango_attr_list_insert(attributes, pango_attr_insert_hyphens_new(FALSE));
  gtk_label_set_attributes(label.gobj(), attributes);
  pango_attr_list_unref(attributes);
}

const char* DotClass(Dot dot) {
  switch (dot) {
    case Dot::Working:
      return "working";
    case Dot::Waiting:
      return "waiting";
    case Dot::Idle:
      return "idle";
    case Dot::Offline:
      return "offline";
    case Dot::Good:
      return "good";
    case Dot::Caution:
      return "caution";
    case Dot::Failed:
      break;
  }
  return "failed";
}

const char* ToneClass(Tone tone) {
  switch (tone) {
    case Tone::Neutral:
      return "neutral";
    case Tone::Info:
      return "info";
    case Tone::Good:
      return "good";
    case Tone::Caution:
      return "caution";
    case Tone::Danger:
      break;
  }
  return "danger";
}

// The dot alone, in its class's colour. Its words stand beside it.
class DotMark : public Gtk::DrawingArea {
 public:
  explicit DotMark(Dot dot) {
    set_content_width(8);
    set_content_height(8);
    set_valign(Gtk::Align::CENTER);
    set_halign(Gtk::Align::CENTER);
    add_css_class("ur-sc-dot");
    add_css_class(DotClass(dot));
    if (dot == Dot::Working && motion::ShouldAnimate()) add_css_class("pulse");
    shipped::MarkDecorative(*this);
    set_draw_func([this, dot](const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
      GdkRGBA color;
      gtk_widget_get_color(GTK_WIDGET(gobj()), &color);
      cr->set_source_rgba(color.red, color.green, color.blue, color.alpha);
      const double size = std::min(width, height);
      const double stroke = size / 5;
      const bool ring = dot == Dot::Waiting || dot == Dot::Offline;
      cr->set_line_width(stroke);
      cr->arc(width / 2.0, height / 2.0, ring ? (size - stroke) / 2 : size / 2, 0, 2 * G_PI);
      if (!ring) {
        cr->fill();
        return;
      }
      cr->stroke();
      if (dot == Dot::Offline) {
        cr->move_to(0, size);
        cr->line_to(size, 0);
        cr->stroke();
      }
    });
  }
};

constexpr int kSplitGap = 12;
constexpr int kUnderGap = 4;

}  // namespace

void ReleaseChildren(Gtk::Widget& container) {
  if (!container.gobj()) return;
  while (Gtk::Widget* child = container.get_first_child()) child->unparent();
}

void ReleaseChildrenWith(Gtk::Widget& container) {
  container.signal_destroy().connect(
      sigc::bind(sigc::ptr_fun(&ReleaseChildren), std::ref(container)));
}

void EnsureKitCss() {
  static bool installed = false;
  if (installed) return;
  installed = true;
  // over both of the app's own stylesheets (UrTheme.cpp, Ui.cpp)
  theme::AddStylesheet(kKitCss, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 3);
}

Gtk::Widget* MakeIcon(const Icon& icon, int sizePx) {
  constexpr double kBox = 24;
  std::vector<std::vector<glyph::Segment>> paths;
  for (const IconPath& path : icon) {
    // tests/SidecarNavigationTest.cpp reads every one
    if (auto segments = glyph::ParsePath(path.data)) paths.push_back(*std::move(segments));
  }
  auto* area = Gtk::make_managed<Gtk::DrawingArea>();
  area->set_content_width(sizePx);
  area->set_content_height(sizePx);
  area->set_valign(Gtk::Align::CENTER);
  shipped::MarkDecorative(*area);
  area->set_draw_func([area, paths = std::move(paths)](const Cairo::RefPtr<Cairo::Context>& cr,
                                                       int width, int height) {
    GdkRGBA color;
    gtk_widget_get_color(GTK_WIDGET(area->gobj()), &color);
    cr->set_source_rgba(color.red, color.green, color.blue, color.alpha);
    cr->scale(width / kBox, height / kBox);
    for (const auto& segments : paths) {
      TraceSegments(cr, segments);
      cr->fill();
    }
  });
  return area;
}

// ---- buttons -------------------------------------------------------------------

Gtk::Button* MakeButton(ButtonKind kind, const Action& action) {
  auto* button = Gtk::make_managed<Gtk::Button>(action.label);
  button->add_css_class("ur-sc-button");
  button->add_css_class(kind == ButtonKind::Primary     ? "primary"
                        : kind == ButtonKind::Secondary ? "secondary"
                                                        : "text");
  if (action.danger) button->add_css_class("danger");
  button->set_valign(Gtk::Align::CENTER);
  button->set_sensitive(action.enabled);
  button->signal_clicked().connect([run = action.run] {
    if (run) run();
  });
  return button;
}

void WrapButton(Gtk::Button& button) {
  if (auto* words = dynamic_cast<Gtk::Label*>(button.get_child())) {
    words->set_wrap(true);
    words->set_justify(Gtk::Justification::CENTER);
  }
}

void SetButtonContent(Gtk::Button& button, Gtk::Widget& content, const Glib::ustring& name) {
  button.set_child(content);
  // GTK named it by the label that is gone now, and asks that one first
  gtk_accessible_reset_relation(GTK_ACCESSIBLE(button.gobj()), GTK_ACCESSIBLE_RELATION_LABELLED_BY);
  shipped::SetAccessibleLabel(button, name);
}

void SetButtonBusy(Gtk::Button& button, bool busy) {
  button.set_sensitive(!busy);
  shipped::SetBusy(button, busy);
}

Gtk::Button* MakeIconButton(const char* iconName, const Glib::ustring& name,
                            std::function<void()> run) {
  auto* button = Gtk::make_managed<Gtk::Button>();
  button->set_icon_name(iconName);
  button->add_css_class("ur-sc-iconbutton");
  button->set_valign(Gtk::Align::CENTER);
  button->set_tooltip_text(name);
  shipped::SetAccessibleLabel(*button, name);
  button->signal_clicked().connect([run = std::move(run)] {
    if (run) run();
  });
  return button;
}

Gtk::MenuButton* MakeMenuButton(const std::vector<Action>& actions) {
  auto menu = Gio::Menu::create();
  auto group = Gio::SimpleActionGroup::create();
  for (size_t i = 0; i < actions.size(); ++i) {
    const std::string name = "a" + std::to_string(i);
    const auto run = [run = actions[i].run] {
      if (run) run();
    };
    auto item = actions[i].checked ? group->add_action_bool(name, run, *actions[i].checked)
                                   : group->add_action(name, run);
    item->set_enabled(actions[i].enabled);
    menu->append(actions[i].label, "kit." + name);
  }
  auto* button = Gtk::make_managed<Gtk::MenuButton>();
  button->insert_action_group("kit", group);
  button->set_menu_model(menu);
  if (auto* popover = button->get_popover()) popover->add_css_class("ur-sc-menu");
  button->set_icon_name("view-more-symbolic");
  button->add_css_class("ur-sc-iconbutton");
  button->set_valign(Gtk::Align::CENTER);
  const Glib::ustring name = T_("more_options", "More options");
  button->set_tooltip_text(name);
  shipped::SetAccessibleLabel(*button, name);
  return button;
}

Gtk::Widget* MakeActions(const std::vector<Action>& actions) {
  // one under the other where a line has no room for both, and never wider than the page
  auto* box = Gtk::make_managed<WrapBox>();
  const size_t shown = ActionsShown(actions.size());
  for (size_t i = 0; i < shown; ++i) {
    auto* button = MakeButton(i == 0 ? ButtonKind::Secondary : ButtonKind::Text, actions[i]);
    WrapButton(*button);
    box->Append(*button);
  }
  if (shown < actions.size()) {
    box->Append(*MakeMenuButton({actions.begin() + static_cast<std::ptrdiff_t>(shown),
                                 actions.end()}));
  }
  return box;
}

// ---- status and chips ----------------------------------------------------------

Gtk::Widget* MakeStatus(Dot dot, const Glib::ustring& words) {
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  box->append(*Gtk::make_managed<DotMark>(dot));
  auto* label = Gtk::make_managed<Gtk::Label>(words);
  Style(*label, "ur-sc-detail");
  Wrap(*label);
  box->append(*label);
  return box;
}

Gtk::Label* MakeChip(const Glib::ustring& text, Tone tone) {
  auto* chip = Gtk::make_managed<Gtk::Label>(text);
  chip->add_css_class("ur-sc-chip");
  chip->add_css_class(ToneClass(tone));
  chip->set_valign(Gtk::Align::CENTER);
  chip->set_halign(Gtk::Align::START);
  return chip;
}

Gtk::Label* MakePill(const Pill& pill) {
  auto* label = Gtk::make_managed<Gtk::Label>(pill.text);
  label->add_css_class("ur-sc-pill");
  if (pill.tone == PillTone::Good) label->add_css_class("good");
  if (pill.tone == PillTone::Quiet) label->add_css_class("quiet");
  label->set_valign(Gtk::Align::CENTER);
  label->set_halign(Gtk::Align::START);
  return label;
}

// ---- rows ----------------------------------------------------------------------

SplitBox::SplitBox() {
  set_hexpand(true);
  ReleaseChildrenWith(*this);
}

SplitBox::~SplitBox() {
  // what is still in it: a start that was its owner's member may be gone already
  ReleaseChildren(*this);
}

void SplitBox::SetStart(Gtk::Widget& start) {
  if (start_) start_->unparent();
  start_ = &start;
  start.insert_at_start(*this);
}

void SplitBox::SetEnd(Gtk::Widget* end) {
  if (end_) end_->unparent();
  end_ = end;
  if (end) end->insert_at_end(*this);
  queue_resize();
}

bool SplitBox::EndUnder(int width) const {
  if (!end_ || !end_->get_visible() || width < 0) return false;
  return EndGoesUnder(MeasureOf(*start_, Gtk::Orientation::HORIZONTAL, -1, true),
                      MeasureOf(*end_, Gtk::Orientation::HORIZONTAL, -1, true), kSplitGap, width);
}

Gtk::SizeRequestMode SplitBox::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
}

void SplitBox::measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                             int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  minimum = natural = 0;
  if (!start_) return;
  const bool ends = end_ && end_->get_visible();
  if (orientation == Gtk::Orientation::HORIZONTAL) {
    minimum = MeasureOf(*start_, orientation, -1, false);
    natural = MeasureOf(*start_, orientation, -1, true);
    if (!ends) return;
    minimum = std::max(minimum, MeasureOf(*end_, orientation, -1, false));
    natural += kSplitGap + MeasureOf(*end_, orientation, -1, true);
    return;
  }
  if (!ends) {
    minimum = natural = MeasureOf(*start_, orientation, forSize, true);
    return;
  }
  if (EndUnder(forSize)) {
    minimum = natural = MeasureOf(*start_, orientation, forSize, true) + kUnderGap +
                        MeasureOf(*end_, orientation, forSize, true);
    return;
  }
  const int endWidth = MeasureOf(*end_, Gtk::Orientation::HORIZONTAL, -1, true);
  const int startWidth =
      forSize < 0 ? -1
                  : std::max(forSize - kSplitGap - endWidth,
                             MeasureOf(*start_, Gtk::Orientation::HORIZONTAL, -1, false));
  minimum = natural = std::max(MeasureOf(*start_, orientation, startWidth, true),
                               MeasureOf(*end_, orientation, -1, true));
}

void SplitBox::size_allocate_vfunc(int width, int height, int) {
  if (!start_) return;
  if (!end_ || !end_->get_visible()) {
    start_->size_allocate(Gtk::Allocation(0, 0, width, height), -1);
    return;
  }
  const bool rtl = get_direction() == Gtk::TextDirection::RTL;
  if (EndUnder(width)) {
    const int startHeight = MeasureOf(*start_, Gtk::Orientation::VERTICAL, width, true);
    start_->size_allocate(Gtk::Allocation(0, 0, width, startHeight), -1);
    // from the start's own edge, whole
    const int endWidth = std::min(width, MeasureOf(*end_, Gtk::Orientation::HORIZONTAL, -1, true));
    end_->size_allocate(Gtk::Allocation(rtl ? width - endWidth : 0, startHeight + kUnderGap,
                                        endWidth, height - startHeight - kUnderGap),
                        -1);
    return;
  }
  const int endWidth = std::min(width, MeasureOf(*end_, Gtk::Orientation::HORIZONTAL, -1, true));
  const int startWidth =
      std::max(width - kSplitGap - endWidth, MeasureOf(*start_, Gtk::Orientation::HORIZONTAL, -1, false));
  start_->size_allocate(Gtk::Allocation(rtl ? width - startWidth : 0, 0, startWidth, height), -1);
  end_->size_allocate(Gtk::Allocation(rtl ? 0 : width - endWidth, 0, endWidth, height), -1);
}

ListAndDetail::ListAndDetail(Gtk::Widget& list, Gtk::Widget& detail)
    : list_(list), detail_(detail), line_(shipped::MakePaneVRule()) {
  set_hexpand(true);
  set_vexpand(true);
  for (Gtk::Widget* part : {&list_, line_, &detail_}) part->insert_at_end(*this);
  detail_.set_child_visible(false);
  line_->set_child_visible(false);
  ReleaseChildrenWith(*this);
}

ListAndDetail::~ListAndDetail() {
  telling_.disconnect();
  ReleaseChildren(*this);
}

void ListAndDetail::SetOpen(bool open) {
  if (open_ == open) return;
  open_ = open;
  // at once: the focus may go back to it before the layout that follows
  if (!open) list_.set_child_visible(true);
  queue_resize();
}

bool ListAndDetail::Beside(int width) const {
  return open_ && DetailGoesBeside(width, TextScale()) &&
         PageFits(width - ListWidth() - 1, LeastWidth(detail_), form_ == Form::Detail,
                  TextScale());
}

int ListAndDetail::ListWidth() const {
  return std::max(ScaledDip(kListDip, TextScale()), LeastWidth(list_));
}

Gtk::SizeRequestMode ListAndDetail::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
}

void ListAndDetail::measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum,
                                  int& natural, int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  const Gtk::Widget& shown = open_ ? detail_ : list_;
  if (orientation == Gtk::Orientation::VERTICAL && Beside(forSize)) {
    const int list = ListWidth();
    const int rest = forSize - list - 1;
    minimum = std::max(MeasureOf(list_, orientation, list, false),
                       MeasureOf(detail_, orientation, rest, false));
    natural = std::max(MeasureOf(list_, orientation, list, true),
                       MeasureOf(detail_, orientation, rest, true));
    return;
  }
  minimum = MeasureOf(shown, orientation, forSize, false);
  natural = MeasureOf(shown, orientation, forSize, true);
}

void ListAndDetail::size_allocate_vfunc(int width, int height, int) {
  const bool beside = Beside(width);
  const bool rtl = get_direction() == Gtk::TextDirection::RTL;
  const int list = beside ? ListWidth() : width;
  list_.set_child_visible(!open_ || beside);
  line_->set_child_visible(beside);
  detail_.set_child_visible(open_);
  if (!open_ || beside) {
    list_.size_allocate(Gtk::Allocation(rtl ? width - list : 0, 0, list, height), -1);
  }
  if (beside) {
    line_->size_allocate(Gtk::Allocation(rtl ? width - list - 1 : list, 0, 1, height), -1);
  }
  if (open_) {
    const int rest = beside ? width - list - 1 : width;
    detail_.size_allocate(Gtk::Allocation(rtl ? 0 : width - rest, 0, rest, height), -1);
  }
  const Form form = !open_ ? Form::List : beside ? Form::Beside : Form::Detail;
  if (form == form_) return;
  form_ = form;
  // what hears it changes widgets, which a layout under way may not
  telling_.disconnect();
  telling_ = Glib::signal_idle().connect([this] {
    if (onForm) onForm(form_);
    return false;
  });
}

Row::Row(const Glib::ustring& title) {
  set_activatable(false);
  line_.add_css_class("ur-sc-row");
  icon_.add_css_class("ur-sc-icon");
  icon_.set_valign(Gtk::Align::CENTER);
  icon_.set_visible(false);
  shipped::MarkDecorative(icon_);
  line_.append(icon_);

  words_.set_valign(Gtk::Align::CENTER);
  Style(title_, "ur-sc-body");
  Wrap(title_);
  title_.set_ellipsize(Pango::EllipsizeMode::END);
  title_.set_lines(TitleLines(TextScale()));
  title_.set_has_tooltip(true);
  title_.signal_query_tooltip().connect(
      [this](int, int, bool, const Glib::RefPtr<Gtk::Tooltip>& tooltip) {
        if (!title_.get_layout()->is_ellipsized()) return false;
        tooltip->set_text(title_.get_text());
        return true;
      },
      false);
  words_.append(title_);
  Style(note_, "ur-sc-detail");
  Wrap(note_);
  note_.set_visible(false);
  words_.append(note_);
  split_.SetStart(words_);
  line_.append(split_);

  chevron_.set_from_icon_name("go-next-symbolic");
  chevron_.set_pixel_size(16);
  chevron_.add_css_class("ur-sc-chevron");
  chevron_.set_visible(false);
  shipped::MarkDecorative(chevron_);
  spinner_.set_visible(false);
  spinner_.set_valign(Gtk::Align::CENTER);
  line_.append(spinner_);
  line_.append(chevron_);
  set_child(line_);
  SetTitle(title);
}

void Row::Read() {
  Glib::ustring reading = title_.get_text();
  for (const Glib::ustring& part :
       {pill_ ? pill_->get_text() : Glib::ustring(), note_.get_text(), cautionWords_,
        endReading_}) {
    if (!part.empty()) reading += ". " + part;
  }
  shipped::SetAccessibleLabel(*this, reading);
}

void Row::SetTitle(const Glib::ustring& title) {
  title_.set_text(title);
  title_.set_visible(true);
  if (exact_) exact_->set_visible(false);
  Read();
}

void Row::SetExact(const Glib::ustring& text) {
  if (!exact_) {
    exact_ = Gtk::make_managed<CodeText>();
    if (heading_) {
      words_.insert_child_after(*exact_, *heading_);
    } else {
      words_.insert_child_after(*exact_, title_);
    }
  }
  exact_->SetText(text);
  exact_->set_visible(true);
  // for its reading alone
  title_.set_text(text);
  title_.set_visible(false);
  Read();
}

void Row::SetNote(const Glib::ustring& note) {
  line_.remove_css_class("off");
  shipped::SetTextOrCollapse(note_, note);
  Read();
}

void Row::SetCaution(const Glib::ustring& words) {
  if (words == cautionWords_) return;
  cautionWords_ = words;
  if (caution_) words_.remove(*caution_);
  caution_ = words.empty() ? nullptr : MakeStatus(Dot::Caution, words);
  if (caution_) words_.append(*caution_);
  Read();
}

void Row::SetPill(const std::optional<Pill>& pill) {
  const std::string id =
      pill ? std::to_string(static_cast<int>(pill->tone)) + pill->text.raw() : std::string();
  if (id == pillId_) return;
  pillId_ = id;
  if (pill_) {
    pill_->unparent();
    pill_ = nullptr;
  }
  if (pill) {
    if (!heading_) {
      heading_ = Gtk::make_managed<WrapBox>();
      words_.remove(title_);
      heading_->Append(title_);
      words_.prepend(*heading_);
    }
    pill_ = MakePill(*pill);
    heading_->Append(*pill_);
  }
  Read();
}

void Row::ShowWhole() {
  title_.set_lines(-1);
  title_.set_ellipsize(Pango::EllipsizeMode::NONE);
}

void Row::SetTitleLines(int lines) {
  title_.set_ellipsize(Pango::EllipsizeMode::END);
  title_.set_lines(std::max(lines, TitleLines(TextScale())));
}

void Row::SetNoteLines(int lines) {
  note_.set_lines(lines);
  note_.set_ellipsize(lines < 0 ? Pango::EllipsizeMode::NONE : Pango::EllipsizeMode::END);
}

void Row::SetIcon(Gtk::Widget& icon) {
  while (auto* child = icon_.get_first_child()) icon_.remove(*child);
  icon_.append(icon);
  icon_.set_visible(true);
}

void Row::ClearIcon() {
  while (auto* child = icon_.get_first_child()) icon_.remove(*child);
  icon_.set_visible(false);
}
void Row::SetIcon(const char* iconName) {
  auto* image = Gtk::make_managed<Gtk::Image>();
  image->set_from_icon_name(iconName);
  image->set_pixel_size(24);
  SetIcon(*image);
}

// A snapshot sets every row again: an end that says the same stays as it is, its
// pulse and all.
bool Row::HasEnd(const std::string& end) {
  if (endId_ == end) return true;
  endId_ = end;
  return false;
}

void Row::SetEnd(Gtk::Widget* end, const Glib::ustring& reading) {
  switch_ = nullptr;
  check_ = nullptr;
  split_.SetEnd(end);
  endReading_ = reading;
  Read();
}

void Row::SetRole(GtkAccessibleRole role) {
  // a role is settled once a screen reader has met the row
  if (!get_mapped()) g_object_set(gobj(), "accessible-role", role, nullptr);
}

void Row::SetChecked(bool checked) {
  gtk_accessible_update_state(GTK_ACCESSIBLE(gobj()), GTK_ACCESSIBLE_STATE_CHECKED,
                              checked ? GTK_ACCESSIBLE_TRISTATE_TRUE : GTK_ACCESSIBLE_TRISTATE_FALSE,
                              -1);
}

void Row::SetValue(const Glib::ustring& value) {
  chevron_.set_visible(false);
  if (HasEnd("value " + value)) return;
  if (value.empty()) {
    SetEnd(nullptr, {});
    return;
  }
  auto* label = Gtk::make_managed<Gtk::Label>(value);
  Style(*label, "ur-sc-detail");
  Wrap(*label);
  label->set_valign(Gtk::Align::CENTER);
  SetEnd(label, value);
}

void Row::SetGo(const Glib::ustring& value, const Glib::ustring& reading) {
  SetValue(value);
  chevron_.set_visible(true);
  endReading_ = reading.empty() ? value : reading;
  Read();
}

void Row::SetStatus(Dot dot, const Glib::ustring& words, bool goes) {
  chevron_.set_visible(goes);
  if (HasEnd(std::string("status ") + DotClass(dot) + " " + words)) return;
  auto* status = MakeStatus(dot, words);
  status->set_valign(Gtk::Align::CENTER);
  SetEnd(status, words);
}

void Row::SetChip(const Glib::ustring& text, Tone tone) {
  chevron_.set_visible(false);
  if (HasEnd(std::string("chip ") + ToneClass(tone) + " " + text)) return;
  SetEnd(MakeChip(text, tone), text);
}

void Row::SetSwitch(bool on, std::function<void(bool on)> onToggled) {
  onToggled_ = std::move(onToggled);
  if (!HasEnd("switch")) {
    chevron_.set_visible(false);
    auto* control = Gtk::make_managed<Gtk::Switch>();
    control->set_valign(Gtk::Align::CENTER);
    // the row is the control: one stop, for the keyboard and a screen reader
    control->set_can_focus(false);
    control->set_can_target(false);
    shipped::MarkDecorative(*control);
    SetEnd(control, {});
    switch_ = control;
    SetRole(GTK_ACCESSIBLE_ROLE_SWITCH);
    OnPress([this] {
      const bool turned = !switch_->get_active();
      switch_->set_active(turned);
      SetChecked(turned);
      asked_ = turned;
      askedAt_ = g_get_monotonic_time();
      // its own copy: what it does may set this switch again
      if (const auto toggled = onToggled_) toggled(turned);
      // put straight back: it asks first, so nothing is on its way yet
      if (switch_ && !waiting_ && switch_->get_active() != turned) asked_.reset();
    });
  }
  switch_->set_active(on);
  SetChecked(on);
}

void Row::SetChoice(bool chosen) {
  if (!HasEnd("choice")) {
    chevron_.set_visible(false);
    auto* check = Gtk::make_managed<Gtk::Image>();
    check->set_from_icon_name("object-select-symbolic");
    check->set_pixel_size(16);
    shipped::MarkDecorative(*check);
    SetEnd(check, {});
    check_ = check;
    SetRole(GTK_ACCESSIBLE_ROLE_RADIO);
  }
  check_->set_opacity(chosen ? 1 : 0);
  SetChecked(chosen);
}

void Row::SetAction(const Action& action) {
  chevron_.set_visible(false);
  // "Remove, sam-phone": the word alone names no row
  const Glib::ustring name = action.label + ", " + title_.get_text();
  const std::string id = "action " + std::string(action.danger ? "!" : "") + name.raw();
  if (HasEnd(id)) {
    *act_ = action.run;
    if (auto* button = split_.end()) button->set_sensitive(action.enabled);
    return;
  }
  act_ = std::make_shared<std::function<void()>>(action.run);
  Action shown = action;
  shown.run = [act = act_] {
    if (const auto run = *act) run();
  };
  auto* button = MakeButton(ButtonKind::Text, shown);
  shipped::SetAccessibleLabel(*button, name);
  SetEnd(button, {});
}

void Row::SetMenu(const std::vector<Action>& actions) {
  chevron_.set_visible(false);
  endId_ = "menu";
  SetEnd(MakeMenuButton(actions), {});
}

void Row::SetMore(const std::string& of, const std::vector<Action>& actions) {
  if (more_ && moreOf_ == of) return;
  if (more_) line_.remove(*more_);
  more_ = nullptr;
  moreOf_ = of;
  if (actions.empty()) return;
  more_ = MakeMenuButton(actions);
  line_.append(*more_);
}

void Row::SetBusy(bool busy) {
  // a switch's row keeps its switch, at the value asked for: only its drawing
  // gives way to a ring (kit::SetSwitchWaiting)
  if (switch_) {
    if (busy && !waiting_ && !JustAsked()) asked_.reset();
    if (busy && asked_) {
      switch_->set_active(*asked_);
      SetChecked(*asked_);
    } else if (!busy && waiting_) {
      asked_.reset();  // what was on its way has arrived, or failed
    }
    waiting_ = busy;
    shipped::SetSwitchWaiting(*switch_, busy);
  } else {
    spinner_.set_visible(busy);
    spinner_.set_spinning(busy);
  }
  set_activatable(!busy && static_cast<bool>(press_));
  shipped::SetBusy(*this, busy);
}

void Row::SetSaving(bool saving) {
  SetBusy(saving && (waiting_ || JustAsked()));
  if (saving) set_activatable(false);
}

bool Row::JustAsked() const {
  return asked_ && g_get_monotonic_time() - askedAt_ < G_USEC_PER_SEC;
}

void Row::OnPress(std::function<void()> press) {
  press_ = std::move(press);
  set_activatable(static_cast<bool>(press_));
}

void Row::SetOff(const Glib::ustring& why) {
  SetNote(why);
  line_.add_css_class("off");
  set_activatable(false);
}

void Row::SetDanger(bool danger) {
  if (danger) {
    title_.add_css_class("danger");
  } else {
    title_.remove_css_class("danger");
  }
}

void Row::SetSelected(bool selected) {
  if (selected) {
    add_css_class("selected");
  } else {
    remove_css_class("selected");
  }
  gtk_accessible_update_state(GTK_ACCESSIBLE(gobj()), GTK_ACCESSIBLE_STATE_SELECTED,
                              selected ? TRUE : FALSE, -1);
}

void Row::Press() {
  // its own copy: what it does may take this row away
  if (const auto press = press_) press();
}

Group::Group() {
  add_css_class("ur-sc-group");
  set_selection_mode(Gtk::SelectionMode::NONE);
  // so a row's fill and focus stay inside the card's corners
  set_overflow(Gtk::Overflow::HIDDEN);
  signal_row_activated().connect([](Gtk::ListBoxRow* row) {
    if (auto* pressed = dynamic_cast<Row*>(row)) pressed->Press();
  });
}

void Group::AddBlock(Gtk::Widget& block) {
  auto* row = Gtk::make_managed<Gtk::ListBoxRow>();
  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  line->add_css_class("ur-sc-row");
  block.set_vexpand(true);
  line->append(block);
  row->set_child(*line);
  row->set_activatable(false);
  row->set_focusable(false);
  append(*row);
}

void Group::Clear() { gtk_list_box_remove_all(gobj()); }

// ---- words ---------------------------------------------------------------------

Gtk::Label* MakeSectionTitle(const Glib::ustring& title) {
  auto* label = Gtk::make_managed<Gtk::Label>(title);
  g_object_set(label->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
  gtk_accessible_update_property(GTK_ACCESSIBLE(label->gobj()), GTK_ACCESSIBLE_PROPERTY_LEVEL, 2,
                                 -1);
  Style(*label, "ur-sc-detail");
  Wrap(*label);
  label->set_margin_start(16);
  label->set_margin_end(16);
  return label;
}

Gtk::Label* MakeNote(const Glib::ustring& text) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  Style(*label, "ur-sc-detail");
  Wrap(*label);
  label->set_margin_start(16);
  label->set_margin_end(16);
  return label;
}

Gtk::Label* MakeParagraph(const Glib::ustring& text) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  Style(*label, "ur-sc-body");
  Wrap(*label);
  label->set_selectable(true);
  // selectable, and still no stop on the way through the page's controls
  label->set_focusable(false);
  return label;
}

Gtk::Widget* MakeCode(const Glib::ustring& text) {
  auto* code = Gtk::make_managed<CodeText>(text);
  code->add_css_class("ur-sc-codeblock");
  return code;
}

Gtk::Widget* MakeFact(const Glib::ustring& name, Gtk::Label& value) {
  auto* line = Gtk::make_managed<SplitBox>();
  auto* start = Gtk::make_managed<Gtk::Label>(name);
  Style(*start, "ur-sc-detail");
  Wrap(*start);
  if (value.get_text().find('\n') != Glib::ustring::npos) {
    // each line of it at the far edge, and the name beside the first
    value.set_justify(Gtk::Justification::RIGHT);
    start->set_yalign(0);
  }
  gtk_accessible_update_relation(GTK_ACCESSIBLE(value.gobj()),
                                 GTK_ACCESSIBLE_RELATION_LABELLED_BY, start->gobj(), value.gobj(),
                                 nullptr, -1);
  line->SetStart(*start);
  line->SetEnd(&value);
  return line;
}

Gtk::Widget* MakeFacts(const std::vector<std::pair<Glib::ustring, Glib::ustring>>& facts) {
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  box->set_valign(Gtk::Align::CENTER);  // one alone is lower than its card
  for (const auto& [name, value] : facts) box->append(*MakeFact(name, *MakeParagraph(value)));
  return box;
}

Gtk::Widget* MakeAttention(const AttentionParts& parts) {
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  box->add_css_class("ur-sc-attention");
  auto* title = Gtk::make_managed<Gtk::Label>(parts.title);
  g_object_set(title->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
  Style(*title, "ur-sc-body");
  title->add_css_class("title");
  Wrap(*title);
  box->append(*title);
  if (!parts.text.empty()) box->append(*MakeParagraph(parts.text));
  if (!parts.command.empty()) box->append(*MakeCode(parts.command));
  if (!parts.actions.empty()) box->append(*MakeActions(parts.actions));
  return box;
}

// ---- what a read shows -----------------------------------------------------------

Gtk::Widget* MakeSkeletonRows(int count, int lines) {
  auto* group = Gtk::make_managed<Group>();
  for (int i = 0; i < count; ++i) {
    auto* words = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    words->set_valign(Gtk::Align::CENTER);
    // the two lines' own metrics, of lengths that read as rows. Nothing in them
    // is a value, and a screen reader is told only that it loads
    std::vector<Gtk::Label*> bars = {
        shipped::MakeSkeletonLabel(i % 2 ? "xxxxxxxxxxxxxxxxxxxx" : "xxxxxxxxxxxxxx", "ur-sc-body")};
    if (lines > 1) {
      bars.push_back(shipped::MakeSkeletonLabel(
          i % 2 ? "xxxxxxxxxxxxxxxxxxxxxxxx" : "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", "ur-sc-detail"));
    }
    for (Gtk::Label* bar : bars) {
      bar->set_halign(Gtk::Align::START);
      words->append(*bar);
    }
    group->AddBlock(*words);
  }
  shipped::MarkDecorative(*group);
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  shipped::SetBusy(*box, true);
  shipped::SetAccessibleLabel(*box, T_("loading", "Loading..."));
  box->append(*group);
  return box;
}

ReadBox::ReadBox(Gtk::Widget& content, int skeletonRows)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), content_(content) {
  Style(staleLine_, "ur-sc-detail");
  Wrap(staleLine_);
  staleLine_.set_hexpand(true);
  stale_.set_margin_start(16);
  stale_.append(staleLine_);
  stale_.append(*MakeButton(ButtonKind::Text, {T_("retry", "Retry"), [this] {
                                                 if (retry_) retry_();
                                               }}));
  stale_.set_visible(false);
  append(stale_);

  stack_.set_hhomogeneous(false);
  stack_.set_vhomogeneous(false);
  // data that lands does not move
  stack_.set_transition_type(Gtk::StackTransitionType::NONE);
  stack_.add(*MakeSkeletonRows(skeletonRows), "loading");
  stack_.add(content, "content");

  message_.set_valign(Gtk::Align::CENTER);
  message_.set_margin_top(32);
  message_.set_margin_bottom(32);
  sentence_.add_css_class("ur-sc-body");
  sentence_.add_css_class("quiet");
  Wrap(sentence_);
  sentence_.set_justify(Gtk::Justification::CENTER);
  sentence_.set_max_width_chars(48);
  message_.append(sentence_);
  action_ = MakeButton(ButtonKind::Text, {{}, [this] {
                                            // its own copy: it may show another state
                                            if (const auto run = run_) run();
                                          }});
  action_->set_halign(Gtk::Align::CENTER);
  message_.append(*action_);
  other_ = MakeButton(ButtonKind::Text, {{}, [this] {
                                           if (const auto run = runOther_) run();
                                         }});
  other_->set_halign(Gtk::Align::CENTER);
  message_.append(*other_);
  stack_.add(message_, "message");
  append(stack_);
}

void ReadBox::Show(const ReadView& view, const std::optional<Action>& empty) {
  if (view.body == ReadBody::Message) {
    ShowMessage(view.message, view.retry ? Action{T_("retry", "Retry"), retry_}
                                         : empty.value_or(Action{}));
  } else if (view.body == ReadBody::Content) {
    stack_.set_visible_child(content_);
  } else {
    stack_.set_visible_child("loading");
  }
  ShowStaleness(view);
}

// The quiet line over content, or over an empty answer, that is from earlier. Over
// a failed read it is the reason.
void ReadBox::ShowStaleness(const ReadView& view) {
  std::string line;
  if (view.stale != Staleness::None && view.body != ReadBody::Loading) {
    std::string updated;
    if (view.updatedAtMillis > 0) {
      const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::system_clock::now().time_since_epoch())
                              .count();
      updated = Format(
          T_("widget_updated_ago", "Updated {}"),
          InOwnDigits(RelativeTime(std::max<int64_t>(0, now - view.updatedAtMillis) / 1000)));
    }
    line = JoinFacts({view.stale == Staleness::Offline ? T_("network_menu_offline", "Offline") : "",
                      updated});
  }
  staleLine_.set_text(line);
  // a sentence in the content's place has a Retry of its own
  stale_.get_last_child()->set_visible(view.retry && view.body == ReadBody::Content);
  if (!line.empty() && !stale_.get_visible()) Announce(*this, line);
  stale_.set_visible(!line.empty());
}

void ReadBox::ShowMessage(const Glib::ustring& sentence, const std::optional<Action>& action,
                          const std::optional<Action>& other) {
  const bool isNew = stack_.get_visible_child() != &message_ || sentence_.get_text() != sentence;
  stale_.set_visible(false);
  sentence_.set_text(sentence);
  run_ = action ? action->run : nullptr;
  action_->set_label(action ? action->label : Glib::ustring());
  action_->set_visible(action && !action->label.empty());
  runOther_ = other ? other->run : nullptr;
  other_->set_label(other ? other->label : Glib::ustring());
  other_->set_visible(other && !other->label.empty());
  stack_.set_visible_child(message_);
  if (isNew) Announce(*this, sentence);
}

void Announce(Gtk::Widget& from, const Glib::ustring& text) {
  if (text.empty() || !from.get_mapped()) return;
#if GTK_CHECK_VERSION(4, 14, 0)
  gtk_accessible_announce(GTK_ACCESSIBLE(from.gobj()), text.c_str(),
                          GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
#endif
}

}  // namespace urnw::sidecar
