// The component kit — the GTK port of windows:UrComponents.{h,cpp} plus the
// pane-shell styles at the foot of App.xaml. Every Windows-parity destination
// is assembled from THESE builders so the pages come out of one kit rather
// than seven re-inventions: one row species per list, one group rhythm, one
// status-field shape. CSS classes live in UrTheme.cpp's pane-shell block;
// each builder applies the class of the same role, so a pane built here and
// the styles are one system.
//
// Accessibility carries over from the Windows kit: decorative marks (dots,
// glyphs beside a label that says the same word) are hidden from the
// accessibility tree; value fields re-announce as "Label, value"; a button
// whose content is a box gets an explicit accessible label from its caller.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

namespace urnw::kit {

// A pane's edge to its content and a card's edge to its text (DESIGNSTYLE): the
// one inset of rows, headers, notes and whatever stands in a pane beside them.
// The stylesheets write it as 16px.
inline constexpr int kPaneInset = 16;

// ---- the one desktop breakpoint (windows UrComponents.h) -------------------
// Below it: the centred single column; at or above: the horizontal pane
// composition. Home additionally folds at 640 and grows a third pane at 1800.
inline constexpr double kWideBreakpointDip = 1000.0;
inline constexpr double kUltraWideDip = 1800.0;

// Set a line's text AND its visibility in one call: an empty string collapses
// the element instead of leaving a row of nothing behind (a box spends its
// spacing on a child that drew nothing).
void SetTextOrCollapse(Gtk::Label& line, const Glib::ustring& text);

// Mark a widget decorative: hidden from the accessibility tree (the windows
// kit's AccessibilityView::Raw).
void MarkDecorative(Gtk::Widget& widget);
// Give a widget an explicit accessible label (a button whose content is a box
// has NO automatic name).
void SetAccessibleLabel(Gtk::Widget& widget, const Glib::ustring& label);

// One choice of a linked row in a pane, whose words can be longer than its
// share of the row: they end in "…" there and the tooltip has them whole. The
// caller groups the row's choices.
Gtk::ToggleButton* MakeSegment(const Glib::ustring& text);

// A row of choices that goes on on the next line where they do not fit one: a
// group to assistive tech, named `label`. It selects nothing itself: its
// choices are buttons the caller groups.
Gtk::FlowBox* MakeChoiceFlow(const Glib::ustring& label);
// Add `choice` at the end. Hiding the returned wrapper closes its place up.
Gtk::FlowBoxChild* AppendChoice(Gtk::FlowBox& flow, Gtk::Widget& choice);

// A 1px rule in the border token (horizontal).
Gtk::Widget* MakeDivider();
// The vertical rule BETWEEN two panes.
Gtk::Widget* MakePaneVRule();

// A section header above a card: symbolic icon + 16 SemiBold label.
Gtk::Widget* MakeSectionHeader(const char* iconName, const Glib::ustring& text);

// "There is nothing here yet": a large muted glyph over one sentence, centred
// — never a bare dash (a dash cannot distinguish nothing / not loaded /
// failed). The Card variant is for a panel with no card around it already.
Gtk::Widget* MakeEmptyState(const char* iconName, const Glib::ustring& text);
Gtk::Widget* MakeEmptyStateCard(const char* iconName, const Glib::ustring& text);
// The empty state of a pane that FILLS: one centred muted line mid-pane,
// never a short card (windows MakePaneEmptyLine).
Gtk::Label* MakePaneEmptyLine(const Glib::ustring& text);

// PageHeader: page title in the display face + optional muted description.
Gtk::Widget* MakePageHeader(const Glib::ustring& title,
                            const Glib::ustring& description = {});

// MetricCard: a boxed stat tile — muted caption over a big condensed value.
struct MetricCard {
  Gtk::Widget* root = nullptr;
  Gtk::Label* label = nullptr;
  Gtk::Label* value = nullptr;
};
MetricCard MakeMetricCard(const Glib::ustring& label, const Glib::ustring& value = {});

// SettingsCard: leading icon, title + optional description, trailing slot for
// a control or chevron (point the control's accessible label at the title).
struct SettingsCard {
  Gtk::Widget* root = nullptr;
  Gtk::Label* title = nullptr;
  Gtk::Label* description = nullptr;
  Gtk::Box* trailing = nullptr;
};
SettingsCard MakeSettingsCard(const char* iconName, const Glib::ustring& title,
                              const Glib::ustring& description = {});

// CopyField: caption, value (optionally masked), copy button that writes the
// FULL value — the masked display never reaches the clipboard.
struct CopyField {
  Gtk::Widget* root = nullptr;
  Gtk::Label* value = nullptr;
  Gtk::Button* copy = nullptr;
};
CopyField MakeCopyField(const Glib::ustring& label, const Glib::ustring& value,
                        bool masked = false);

// PlanUsageCard: plan name + value, a host for a UsageBar, a legend row.
struct PlanUsageCard {
  Gtk::Widget* root = nullptr;
  Gtk::Label* planValue = nullptr;
  Gtk::Box* usageBarHost = nullptr;
  Gtk::Box* legend = nullptr;
};
PlanUsageCard MakePlanUsageCard(const Glib::ustring& planLabel,
                                const Glib::ustring& planValue = {});

// ---- the persistent status strip -------------------------------------------
// One field: optional 8px state dot, an 11sp caption (the field's NAME,
// hidden at narrow widths at no cost to a screen reader), the value beside
// it. SetStatusFieldValue rewrites the announced name as "Label, value".
struct StatusField {
  Gtk::Widget* root = nullptr;
  Gtk::Label* dot = nullptr;      // colored ● markup; null unless withDot
  Gtk::Label* caption = nullptr;  // null when label was empty
  Gtk::Label* value = nullptr;
  Glib::ustring name;
};
StatusField MakeStatusField(const Glib::ustring& label, bool withDot = false,
                            const Glib::ustring& accessibleName = {});
void SetStatusFieldValue(StatusField& field, const Glib::ustring& value);
// paint the field's dot (markup ●) in a color; no-op without a dot
void SetStatusFieldDot(StatusField& field, const std::string& colorHex);
Gtk::Widget* MakeStatusSeparator();

// ---- the pane shell --------------------------------------------------------
// A pane: full-bleed vertical column on the page fill; opens with a 40px
// header strip (title + right meta) and scrolls independently underneath.
struct Pane {
  Gtk::Box* root = nullptr;     // the whole pane column
  Gtk::Label* title = nullptr;  // header title
  Gtk::Label* meta = nullptr;   // header right-aligned figure
  Gtk::Box* header = nullptr;   // append header actions here
  Gtk::Box* content = nullptr;  // scrolled content column (append rows/groups)
  Gtk::ScrolledWindow* scroller = nullptr;  // the pane's own scroller, around content
};
Pane MakePane(const Glib::ustring& title, const Glib::ustring& meta = {});

// One of more (DESIGNSTYLE "Controls"): the platform's radio button drawn as a row with a
// check at its end. `content` takes the line; without one, the words.
void MakeChoice(Gtk::CheckButton& button, Gtk::Widget& content);

// A change on its way (DESIGNSTYLE "Controls"): the same switch, at the value
// asked for and never dimmed. It takes no second press, is told as busy, and
// after a second only its drawing turns into a ring.
void SetSwitchWaiting(Gtk::Switch& toggle, bool waiting);
Gtk::CheckButton* MakeChoiceRow(const Glib::ustring& words);

// On or off is always a switch, at the end of its words; a press on the words
// turns it too.
Gtk::Box* MakeSwitchRow(const Glib::ustring& words, Gtk::Switch& toggle);

// The 28px strip that opens a group inside a pane: letterspaced caption left,
// optional count right, optional trailing icon-command slot.
struct PaneGroupHeader {
  Gtk::Widget* root = nullptr;
  Gtk::Label* title = nullptr;
  Gtk::Label* meta = nullptr;
  Gtk::Box* trailing = nullptr;
};
// The way back: a chevron and the name of the page it leads to, at the start of
// a header's line.
Gtk::Button* MakeBackLink(const Glib::ustring& page);
PaneGroupHeader MakePaneGroupHeader(const Glib::ustring& title,
                                    const Glib::ustring& meta = {});

// The row itself: fixed height, bottom hairline, the pane's inset.
Gtk::Box* MakePaneRow(int height);

// key on the left, value hard right, one line each, both trimmed (34px).
struct PaneKeyValueRow {
  Gtk::Widget* root = nullptr;
  Gtk::Label* key = nullptr;
  Gtk::Label* value = nullptr;
};
PaneKeyValueRow MakePaneKeyValueRow(const Glib::ustring& key,
                                    const Glib::ustring& value = {}, int height = 34);

// A list row: leading state dot, a title that trims, a right-aligned figure
// (36px). One row species per pane layout.
struct PaneListRow {
  Gtk::Widget* root = nullptr;
  Gtk::Label* dot = nullptr;
  Gtk::Label* title = nullptr;
  Gtk::Label* meta = nullptr;
};
PaneListRow MakePaneListRow(int height = 36);

// The SAME row, selectable: identical grid on a button root, plus the 2px
// leading accent marker. Selection rides THREE channels: fill step, accent
// bar (a shape, not color-alone), and the accessible name gaining
// ", selected". The caller MUST SetAccessibleLabel the root.
struct PaneListRowButton {
  Gtk::Button* root = nullptr;
  Gtk::Label* dot = nullptr;
  Gtk::Label* title = nullptr;
  Gtk::Label* meta = nullptr;
  Gtk::Box* marker = nullptr;  // the 2px leading accent bar
};
PaneListRowButton MakePaneListRowButton(int height = 36);
void SetPaneListRowSelected(PaneListRowButton& row, bool selected);

// The leading icon a two-line row may carry (`leading` below; the Account
// pane gives every row one): 16px, then the 10px the row button's grid keeps
// between its parts, so icon rows of either species put their titles in one
// column. A line under them with no icon of its own (the Profile group's auth
// and status lines) insets by kRowIconInset to stay in that column.
inline constexpr int kRowIconPx = 16;
inline constexpr int kRowIconGap = 12;
inline constexpr int kRowIconInset = kRowIconPx + kRowIconGap;

// The two-line row: title + one TRIMMED explanation line, trailing control
// slot (44px — a list of explained rows picks the tall height throughout).
// `leading`, when given, is the row's icon in front of the title: muted
// (.ur-row-icon) and hidden from the accessibility tree, the title naming the
// row.
struct PaneTwoLineRow {
  Gtk::Widget* root = nullptr;
  Gtk::Label* title = nullptr;
  Gtk::Label* note = nullptr;
  Gtk::Box* trailing = nullptr;
};
PaneTwoLineRow MakePaneTwoLineRow(const Glib::ustring& title,
                                  const Glib::ustring& note = {}, int height = 44,
                                  Gtk::Widget* leading = nullptr);

// The same two-line row as a button (opens something): trailing muted value +
// chevron, same metrics, same hairline, the same optional leading icon.
struct PaneTwoLineRowButton {
  Gtk::Button* root = nullptr;
  Gtk::Label* title = nullptr;
  Gtk::Label* note = nullptr;
  Gtk::Label* value = nullptr;
};
PaneTwoLineRowButton MakePaneTwoLineRowButton(const Glib::ustring& title,
                                              const Glib::ustring& note = {},
                                              int height = 44,
                                              Gtk::Widget* leading = nullptr);

// A table row: N star-weighted cells, one fixed height, bottom hairline. The
// leading `textColumns` cells read left as text; the rest read right as
// figures. Its header strip shares the weights so the columns stay aligned.
struct PaneTableRow {
  Gtk::Widget* root = nullptr;
  std::vector<Gtk::Label*> cells;
};
PaneTableRow MakePaneTableRow(const std::vector<int>& weights, int height = 36,
                              size_t textColumns = 1);
Gtk::Widget* MakePaneTableHeader(const std::vector<int>& weights,
                                 const std::vector<Glib::ustring>& titles,
                                 size_t textColumns = 1);

// Turns one leading text cell of a table row into a two-line stack: `top`, which
// takes the cell's place in `row.cells` so callers keep addressing the row's text
// by index, over `bottom` (a tag or badge, hidden while empty). Rows built with
// it need a height that fits two lines (52 rather than 36).
struct PaneTableStack {
  Gtk::Box* root = nullptr;
  Gtk::Label* top = nullptr;
  Gtk::Label* bottom = nullptr;
};
PaneTableStack MakePaneTableStack(PaneTableRow& row, size_t index);

// The search field row at the top of a list pane (40px, squared off).
struct PaneSearchRow {
  Gtk::Widget* root = nullptr;
  Gtk::Entry* box = nullptr;
};
PaneSearchRow MakePaneSearchRow(const Glib::ustring& placeholder);

// ---- validation + snackbar -------------------------------------------------
enum class ValidationState { NotChecked, Validating, Valid, Invalid };
// Renders text on a field's supporting line in the state's color: danger for
// Invalid, brand green for Valid, muted otherwise. Empty text still applies
// the color so a cleared line cannot flash the previous verdict.
void ApplySupportingText(Gtk::Label& line, const Glib::ustring& text,
                         ValidationState state);

// A transient bar that dismisses itself — but only when what it says is safe
// to miss: Info/Success time out (4s), Warning/Error stay until dismissed
// (the message is often the user's only diagnostic). Owns a bottom-centered
// revealer the window overlays across its content.
class Snackbar {
 public:
  static constexpr int kDefaultDurationMs = 4000;
  static constexpr int kPersistent = 0;
  enum class Severity { Info, Success, Warning, Error, Gold };

  Snackbar();
  Gtk::Widget& root();  // overlay this at the window bottom-center

  // onDismissed runs when the user closes this message, and only then: not
  // when it times out, another message replaces it, or Hide() takes it off.
  void Show(const Glib::ustring& message, Severity severity = Severity::Info,
            std::optional<int> durationMs = std::nullopt,
            std::function<void()> onDismissed = nullptr);
  void Hide();

 private:
  // the close: the message's onDismissed, then Hide()
  void Dismiss();

  Gtk::Revealer revealer_;
  Gtk::Box bar_{Gtk::Orientation::HORIZONTAL, 12};
  Gtk::Label message_;
  sigc::connection timer_;
  std::function<void()> onDismissed_;
};

// ---- DESIGNSTYLE "Placeholders, not pop-in" -----------------------------------
//
// A skeleton stands in for content that arrives after first paint, in the
// content's OWN box, so a section never opens shorter than it settles and a
// drawer can be pulled fully open on first show. The bar IS the label it
// becomes: `sizer` is the text the real value will show (or a representative
// width), rendered transparent under the faint rounded fill, so the two share
// one set of metrics. Shimmers only while it is on screen and animations are on
// (motion::ShouldAnimate).
Gtk::Label* MakeSkeletonLabel(const Glib::ustring& sizer, const char* textCssClass);
// The dot form of the same bar (a chip's status dot), `size` square.
Gtk::Widget* MakeSkeletonDot(int size);
// Toggle the skeleton on an existing widget (the value column of a row that
// keeps its key): on = faint bar over transparent text, off = as styled.
void SetSkeleton(Gtk::Widget& widget, bool on);
// The accessible BUSY state (aria-busy) on the container that is loading.
void SetBusy(Gtk::Widget& widget, bool busy);

}  // namespace urnw::kit
