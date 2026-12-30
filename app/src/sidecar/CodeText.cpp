// SPDX-License-Identifier: MPL-2.0
#include "sidecar/CodeText.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "sidecar/Kit.hpp"
#include "sidecar/Measure.hpp"

namespace urnw::sidecar {
namespace {

// the least of its lines
constexpr int kLeastColumns = 8;
constexpr double kArrowSide = 6;
constexpr double kArrowGap = 3;
constexpr double kArrowStroke = 1.25;
constexpr int kLineDip = 20;  // the line of .ur-sc-code (Kit.cpp), at a text size of 1

// The stylesheet gives the label its lines' height. What measures them is told it too, or
// the lines that are measured stand lower than the ones that are drawn.
PangoAttribute* LineHeight() {
  return pango_attr_line_height_new_absolute(
      static_cast<int>(std::lround(kLineDip * TextScale() * PANGO_SCALE)));
}
// Thai is the first script of Unicode that is written without spaces
constexpr char32_t kFirstWithoutSpaces = 0x0E00;

// The arrow of a line that goes on: down and back at its end, down and on where the word
// begins again.
void Arrow(cairo_t* cr, double x, double y, bool atEnd, bool mirrored) {
  const double side = kArrowSide;
  cairo_save(cr);
  cairo_translate(cr, mirrored ? x + side : x, y);
  if (mirrored) cairo_scale(cr, -1, 1);
  const double tip = atEnd ? 0 : side;
  const double barb = side * (atEnd ? 0.35 : 0.65);
  cairo_move_to(cr, side - tip, 0);
  cairo_line_to(cr, side - tip, side * 0.6);
  cairo_line_to(cr, tip, side * 0.6);
  cairo_move_to(cr, barb, side * 0.25);
  cairo_line_to(cr, tip, side * 0.6);
  cairo_line_to(cr, barb, side * 0.95);
  cairo_stroke(cr);
  cairo_restore(cr);
}

}  // namespace

CodeText::CodeText(const Glib::ustring& text) {
  add_css_class("ur-sc-codetext");
  label_.add_css_class("ur-sc-code");
  label_.set_xalign(0);
  label_.set_yalign(0);
  label_.set_wrap(true);
  label_.set_wrap_mode(Pango::WrapMode::CHAR);
  // selectable, and still no stop on the way through the page's controls
  label_.set_selectable(true);
  label_.set_focusable(false);
  // It reads from the left in every language. The groups of "04271 55830" have no letter to
  // say so, and an app that reads from the right would turn their order round.
  set_direction(Gtk::TextDirection::LTR);
  label_.set_direction(Gtk::TextDirection::LTR);
  label_.insert_at_end(*this);
  ReleaseChildrenWith(*this);
  SetText(text);
}

CodeText::~CodeText() {
  g_clear_object(&layout_);
  ReleaseChildren(*this);
}

void CodeText::SetText(const Glib::ustring& text) {
  if (layout_ && label_.get_text() == text) return;
  // what gave the old lines goes first: it is by place
  gtk_label_set_attributes(label_.gobj(), nullptr);
  label_.set_text(text);
  lines_.width = -1;
  g_clear_object(&layout_);
  queue_resize();
}

void CodeText::Shape() const {
  PangoContext* context =
      gtk_widget_get_pango_context(GTK_WIDGET(const_cast<GtkLabel*>(label_.gobj())));
  const guint serial = pango_context_get_serial(context);
  if (layout_ && serial == serial_) return;
  g_clear_object(&layout_);
  at_.width = -1;
  serial_ = serial;
  layout_ = pango_layout_new(context);
  const std::string text = label_.get_text().raw();
  pango_layout_set_text(layout_, text.c_str(), static_cast<int>(text.size()));

  chars_.clear();
  bytes_.clear();
  for (const char* at = text.c_str(); at < text.c_str() + text.size(); at = g_utf8_next_char(at)) {
    chars_.push_back(g_utf8_get_char(at));
    bytes_.push_back(static_cast<size_t>(at - text.c_str()));
  }
  bytes_.push_back(text.size());

  widths_.assign(chars_.size(), 0);
  between_.assign(chars_.size(), false);
  PangoLayoutIter* iter = pango_layout_get_iter(layout_);
  do {
    const auto byte = static_cast<size_t>(pango_layout_iter_get_index(iter));
    const auto at = std::lower_bound(bytes_.begin(), bytes_.end(), byte);
    if (at == bytes_.end() || *at != byte || byte == text.size()) continue;
    PangoRectangle extents;
    pango_layout_iter_get_char_extents(iter, &extents);
    widths_[static_cast<size_t>(at - bytes_.begin())] = std::abs(extents.width);
  } while (pango_layout_iter_next_char(iter));
  pango_layout_iter_free(iter);

  int count = 0;
  const PangoLogAttr* marks = pango_layout_get_log_attrs_readonly(layout_, &count);
  widest_ = 0;
  for (size_t i = 0; i < chars_.size() && static_cast<int>(i) < count; ++i) {
    if (i > 0 && !marks[i].is_cursor_position && chars_[i] != U'\n') {
      // one that belongs to the character before it
      size_t base = i - 1;
      while (base > 0 && widths_[base] == 0) --base;
      widths_[base] += std::exchange(widths_[i], 0);
    } else {
      // no character is taken for a part of another
      widths_[i] = std::max(widths_[i], 1);
    }
    between_[i] = i > 0 && marks[i].is_line_break && chars_[i - 1] >= kFirstWithoutSpaces &&
                  chars_[i] >= kFirstWithoutSpaces;
    widest_ = std::max(widest_, widths_[i]);
  }
  int height = 0;
  pango_layout_get_pixel_size(layout_, &natural_, &height);
}

// Its lines are the rule's, by three things that change no character of the text. No other
// place may break. The spaces at a line's end take no room. And the last of them would take
// a whole line: a place to break is not yet a break, and Pango would put "rm -rf /srv/web/"
// on one line where it fits, with a path that goes on. A space that a line ends with is
// drawn without a width, so nobody sees one. It is widened by its letter spacing: a shape
// keeps its own size in the line's, and the line would then never fit.
PangoAttrList* CodeText::Kept(const std::vector<CodeBreak>& breaks) const {
  PangoAttrList* list = pango_attr_list_new();
  pango_attr_list_insert(list, pango_attr_insert_hyphens_new(FALSE));
  pango_attr_list_insert(list, LineHeight());
  const auto put = [&](PangoAttribute* attribute, size_t start, size_t end) {
    attribute->start_index = static_cast<guint>(bytes_[start]);
    attribute->end_index = static_cast<guint>(bytes_[end]);
    pango_attr_list_insert(list, attribute);
  };
  const auto noRoom = [] {
    const PangoRectangle nothing = {0, 0, 0, 0};
    return pango_attr_shape_new(&nothing, &nothing);
  };
  auto next = breaks.begin();
  for (size_t start = 0, i = 1; i <= chars_.size(); ++i) {
    const bool wraps = next != breaks.end() && next->at == i;
    if (wraps) ++next;
    if (!wraps && chars_[i - 1] != U'\n' && i < chars_.size()) continue;
    put(pango_attr_allow_breaks_new(FALSE), start, i);
    size_t end = chars_[i - 1] == U'\n' ? i - 1 : i;
    size_t spaces = end;
    while (spaces > start && IsSpace(chars_[spaces - 1])) --spaces;
    if (start < spaces && spaces < end) {
      if (wraps) put(pango_attr_letter_spacing_new(at_.width * PANGO_SCALE), --end, i);
      if (spaces < end) put(noRoom(), spaces, end);
    }
    start = i;
  }
  return list;
}

// For a width that the rule's lines don't fit: Pango wraps as it does, and still not after
// the slash that begins a path.
PangoAttrList* CodeText::Guarded() const {
  PangoAttrList* list = pango_attr_list_new();
  pango_attr_list_insert(list, pango_attr_insert_hyphens_new(FALSE));
  pango_attr_list_insert(list, LineHeight());
  for (size_t start = 0, i = 1; i < chars_.size(); ++i) {
    if (chars_[i - 1] == U'\n') start = i;
    if (!EndsAtFirstSlash(chars_, start, i)) continue;
    PangoAttribute* whole = pango_attr_allow_breaks_new(FALSE);
    whole->start_index = static_cast<guint>(bytes_[i - 1]);
    whole->end_index = static_cast<guint>(bytes_[i + 1]);
    pango_attr_list_insert(list, whole);
  }
  return list;
}

namespace {
// Whether a line begins at each of these characters.
bool LinesBeginAt(PangoLayout* layout, const std::vector<CodeBreak>& breaks,
                  const std::vector<size_t>& bytes) {
  auto next = breaks.begin();
  for (GSList* at = pango_layout_get_lines_readonly(layout); at && next != breaks.end();
       at = at->next) {
    const auto start = static_cast<size_t>(static_cast<PangoLayoutLine*>(at->data)->start_index);
    if (start == bytes[next->at]) ++next;
  }
  return next == breaks.end();
}
}  // namespace

const CodeText::Lines& CodeText::At(int width) const {
  Shape();
  if (at_.width == width) return at_;
  at_.width = width;
  at_.breaks = CodeBreaks(chars_, widths_, width * PANGO_SCALE, between_);
  const auto fits = [&](PangoAttrList* list, PangoWrapMode wrap) {
    pango_layout_set_attributes(layout_, list);
    pango_attr_list_unref(list);
    pango_layout_set_wrap(layout_, wrap);
    pango_layout_set_width(layout_, width * PANGO_SCALE);
    int across = 0;
    pango_layout_get_pixel_size(layout_, &across, &at_.height);
    return across <= width;
  };
  // a tab at a line's end takes no spacing, so the lines are looked at too
  at_.byRule = !guarded_ && fits(Kept(at_.breaks), PANGO_WRAP_CHAR) &&
               LinesBeginAt(layout_, at_.breaks, bytes_);
  if (!at_.byRule) fits(Guarded(), PANGO_WRAP_WORD_CHAR);
  return at_;
}

Gtk::SizeRequestMode CodeText::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
}

void CodeText::measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                             int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  Shape();
  if (orientation == Gtk::Orientation::HORIZONTAL) {
    natural = natural_;
    minimum = std::min(natural_, kLeastColumns * PANGO_PIXELS_CEIL(widest_));
  } else {
    minimum = natural = At(forSize < 0 ? natural_ : forSize).height;
  }
}

void CodeText::size_allocate_vfunc(int width, int height, int) {
  const Lines& lines = At(width);
  if (lines_.width < 0 || lines_.byRule != lines.byRule || lines_.breaks != lines.breaks ||
      (lines.byRule && lines_.width != width)) {
    PangoAttrList* list = lines.byRule ? Kept(lines.breaks) : Guarded();
    label_.set_wrap_mode(lines.byRule ? Pango::WrapMode::CHAR : Pango::WrapMode::WORD_CHAR);
    gtk_label_set_attributes(label_.gobj(), list);
    pango_attr_list_unref(list);
    MeasureOf(label_, Gtk::Orientation::VERTICAL, width, false);
  }
  lines_ = lines;
  label_.size_allocate(Gtk::Allocation(0, 0, width, height), -1);
  // The label has the lines that were measured. Were that ever not so, a part of the text
  // could be cut, and it is better wrapped by Pango's own rule than cut.
  const int stand = pango_layout_get_line_count(gtk_label_get_layout(label_.gobj()));
  const int measured = pango_layout_get_line_count(layout_);
  if (stand == measured || guarded_) return;
  g_critical("an exact text has %d lines and was measured with %d", stand, measured);
  guarded_ = true;
  at_.width = lines_.width = -1;
  queue_resize();
}

void CodeText::snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) {
  snapshot_child(label_, snapshot);
  if (!layout_ || pango_layout_get_line_count(gtk_label_get_layout(label_.gobj())) < 2) return;
  graphene_rect_t bounds;
  graphene_rect_init(&bounds, -kMargin, 0, static_cast<float>(get_width() + 2 * kMargin),
                     static_cast<float>(get_height()));
  cairo_t* cr = gtk_snapshot_append_cairo(snapshot->gobj(), &bounds);
  DrawArrows(cr);
  cairo_destroy(cr);
}

void CodeText::DrawArrows(cairo_t* cr) const {
  GdkRGBA color;
  gtk_widget_get_color(GTK_WIDGET(const_cast<GtkWidget*>(gobj())), &color);
  gdk_cairo_set_source_rgba(cr, &color);
  cairo_set_line_width(cr, kArrowStroke);
  cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
  auto* label = const_cast<GtkLabel*>(label_.gobj());
  int x = 0;
  int y = 0;
  gtk_label_get_layout_offsets(label, &x, &y);
  double before = 0;  // the middle of the line before
  PangoLayoutIter* iter = pango_layout_get_iter(gtk_label_get_layout(label));
  do {
    PangoLayoutLine* line = pango_layout_iter_get_line_readonly(iter);
    int top = 0;
    int bottom = 0;
    pango_layout_iter_get_line_yrange(iter, &top, &bottom);
    const double middle = y + (top + bottom) / 2.0 / PANGO_SCALE - kArrowSide / 2;
    const auto at = static_cast<size_t>(
        std::lower_bound(bytes_.begin(), bytes_.end(), static_cast<size_t>(line->start_index)) -
        bytes_.begin());
    if (!line->is_paragraph_start && 0 < at && at < chars_.size()) {
      const bool rtl = pango_layout_line_get_resolved_direction(line) == PANGO_DIRECTION_RTL;
      const double start = -kArrowGap - kArrowSide;
      const double end = get_width() + kArrowGap;
      Arrow(cr, rtl ? start : end, before, true, rtl);
      const bool inWord = !IsSpace(chars_[at - 1]) && !between_[at];
      if (inWord) Arrow(cr, rtl ? end : start, middle, false, rtl);
    }
    before = middle;
  } while (pango_layout_iter_next_line(iter));
  pango_layout_iter_free(iter);
}

}  // namespace urnw::sidecar
