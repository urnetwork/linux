// SPDX-License-Identifier: MPL-2.0
#include "OptimizeRow.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include <gtk/gtk.h>
#include <urnetwork_sdk.hpp>

#include "AdvancedPresentation.hpp"  // SpeedRingName: "Optimizing…, 40%"
#include "GlyphPath.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ProgressRing.hpp"
#include "ThemeHost.hpp"
#include "ThemePalette.hpp"

namespace urnw {
namespace {

static_assert(std::string_view(urnet::OptimizeStateHidden) == optimize::kStateHidden &&
                  std::string_view(urnet::OptimizeStateWaiting) == optimize::kStateWaiting &&
                  std::string_view(urnet::OptimizeStateReady) == optimize::kStateReady &&
                  std::string_view(urnet::OptimizeStateRunning) == optimize::kStateRunning &&
                  std::string_view(urnet::OptimizeStateDone) == optimize::kStateDone,
              "the Optimize row's states are the sdk's");
static_assert(std::string_view(urnet::OptimizeResultRemoved) == optimize::kResultRemoved &&
                  std::string_view(urnet::OptimizeResultNone) == optimize::kResultNone &&
                  std::string_view(urnet::OptimizeResultFailed) == optimize::kResultFailed,
              "the Optimize row's results are the sdk's");

// the mark's side, the ring's too: the line's text height and a little
constexpr int kMarkPx = 16;
// the marks' path data draws in a 16 x 16 box
constexpr double kMarkBox = 16.0;
constexpr double kMarkStroke = 1.5;
constexpr double kCheckStroke = 1.8;
constexpr int kLineHeight = 28;

// A mark's segments, read from its path data once, on first use. One that does
// not read draws nothing (tests/OptimizePresentationTest.cpp reads every one).
const std::vector<glyph::Segment>& MarkSegments(optimize::Mark mark) {
  static std::array<std::optional<std::vector<glyph::Segment>>, optimize::kMarkCount> cache;
  std::optional<std::vector<glyph::Segment>>& slot = cache[static_cast<size_t>(mark)];
  if (!slot) {
    std::optional<std::vector<glyph::Segment>> parsed = glyph::ParsePath(optimize::MarkPath(mark));
    slot = parsed ? std::move(*parsed) : std::vector<glyph::Segment>();
  }
  return *slot;
}

}  // namespace

// The gauge and the notice in the line's own color, the check in the connected
// green; read at each draw, so a scheme switch recolors it. Decorative: the
// line it sits in is named with what it shows.
class OptimizeRow::MarkIcon : public Gtk::Widget {
 public:
  MarkIcon() {
    set_valign(Gtk::Align::CENTER);
    kit::MarkDecorative(*this);
    theme::OnSchemeChanged(sigc::track_obj([this] { queue_draw(); }, *this));
  }

  void SetMark(optimize::Mark mark) {
    set_visible(!optimize::MarkPath(mark).empty());
    if (mark == mark_) return;
    mark_ = mark;
    queue_draw();
  }

 protected:
  void measure_vfunc(Gtk::Orientation, int, int& minimum, int& natural, int& minimum_baseline,
                     int& natural_baseline) const override {
    minimum = natural = kMarkPx;
    minimum_baseline = natural_baseline = -1;
  }

  void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override {
    const std::vector<glyph::Segment>& segments = MarkSegments(mark_);
    const double w = get_width();
    const double h = get_height();
    if (segments.empty() || w <= 0 || h <= 0) return;
    const graphene_rect_t bounds{{0, 0}, {static_cast<float>(w), static_cast<float>(h)}};
    auto cr = snapshot->append_cairo(&bounds);
    const bool check = mark_ == optimize::Mark::Check;
    if (check) {
      const Rgba color = kUrConnectedGreen.Get();
      cr->set_source_rgba(color.r, color.g, color.b, color.a);
    } else {
      GdkRGBA color;
      gtk_widget_get_color(GTK_WIDGET(gobj()), &color);
      cr->set_source_rgba(color.red, color.green, color.blue, color.alpha);
    }
    const double side = std::min(w, h);
    cr->translate((w - side) / 2.0, (h - side) / 2.0);
    cr->scale(side / kMarkBox, side / kMarkBox);
    cr->set_line_width(check ? kCheckStroke : kMarkStroke);
    cr->set_line_cap(Cairo::Context::LineCap::ROUND);
    cr->set_line_join(Cairo::Context::LineJoin::ROUND);
    cr->begin_new_path();
    for (const glyph::Segment& segment : segments) {
      switch (segment.kind) {
        case glyph::Segment::Kind::Move:
          cr->move_to(segment.x, segment.y);
          break;
        case glyph::Segment::Kind::Line:
          cr->line_to(segment.x, segment.y);
          break;
        case glyph::Segment::Kind::Curve:
          cr->curve_to(segment.x1, segment.y1, segment.x2, segment.y2, segment.x, segment.y);
          break;
        case glyph::Segment::Kind::Close:
          cr->close_path();
          break;
      }
    }
    cr->stroke();
  }

 private:
  optimize::Mark mark_ = optimize::Mark::None;
};

OptimizeRow::OptimizeRow() {
  add_css_class("ur-optimize");
  // every page as high as the highest, so the box is the line's in each state
  // and at each text size; no transition, whatever the motion setting
  set_vhomogeneous(true);
  set_hhomogeneous(false);
  set_transition_type(Gtk::StackTransitionType::NONE);
  set_hexpand(true);

  empty_ = Gtk::make_managed<Gtk::Box>();
  empty_->set_size_request(-1, kLineHeight);
  add(*empty_);

  // One button in every state that draws, so the keyboard's focus stays on
  // the line as a tap turns it into the running ring.
  line_ = Gtk::make_managed<Gtk::Button>();
  line_->add_css_class("ur-optimize-line");
  line_->set_has_frame(false);
  line_->set_halign(Gtk::Align::START);
  line_->set_size_request(-1, kLineHeight);
  auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  icon_ = Gtk::make_managed<MarkIcon>();
  icon_->set_visible(false);
  content->append(*icon_);
  // the speed check's ring; the line is named with its percent
  ring_ = Gtk::make_managed<ProgressRing>(kMarkPx);
  kit::MarkDecorative(*ring_);
  ring_->set_visible(false);
  content->append(*ring_);
  text_ = Gtk::make_managed<Gtk::Label>();
  text_->set_xalign(0);
  // a translation longer than the rail ends in an ellipsis, whole in the
  // tooltip; it never widens the rail
  text_->set_ellipsize(Pango::EllipsizeMode::END);
  text_->set_max_width_chars(40);
  kit::MarkDecorative(*text_);
  content->append(*text_);
  line_->set_child(*content);
  line_->signal_clicked().connect([this] {
    if (!optimize::RowFor(snapshot_).tap || !on_optimize) return;
    tapped_ = true;
    on_optimize();
  });
  add(*line_);
  set_visible_child(*empty_);
}

Glib::ustring OptimizeRow::Text(optimize::Words words, int64_t removedCount) {
  switch (words) {
    case optimize::Words::Optimize:
      return T_("connect_optimize", "Optimize");
    case optimize::Words::Optimizing:
      return T_("connect_optimizing", "Optimizing…");
    case optimize::Words::Removed:
      return Format(TN_("connect_optimize_removed", "Removed {} slow provider",
                        "Removed {} slow providers", static_cast<unsigned long>(removedCount)),
                    removedCount);
    case optimize::Words::NoneSlow:
      return T_("connect_optimize_none", "No slow providers to remove");
    case optimize::Words::Failed:
      return T_("connect_optimize_failed", "Couldn't test the providers");
    case optimize::Words::None:
      break;
  }
  return {};
}

void OptimizeRow::Apply(const optimize::Snapshot& snapshot) {
  if (snapshot == snapshot_) return;  // the page's clock reads it again and again
  const bool announces = optimize::Announces(snapshot_, snapshot, tapped_);
  // the tap is answered by the next state, whatever it is
  if (snapshot.state != optimize::kStateReady) tapped_ = false;
  snapshot_ = snapshot;
  const optimize::Row row = optimize::RowFor(snapshot);
  if (!row.shows) {
    set_visible_child(*empty_);
    return;
  }
  const Glib::ustring text = Text(row.words, snapshot.removedCount);
  text_->set_text(text);
  const bool ring = row.mark == optimize::Mark::Ring;
  icon_->SetMark(row.mark);
  if (ring) ring_->SetProgress(snapshot.progress, Glib::ustring());
  ring_->set_visible(ring);
  // the pointer's hover only where a tap acts
  if (row.tap) {
    line_->add_css_class("ur-optimize-tap");
  } else {
    line_->remove_css_class("ur-optimize-tap");
  }
  // To assistive tech: the words, with the percent while a run goes, and what
  // a tap does while it does something. Where it does nothing the line is a
  // button that is off, but it keeps its place in the tab order, so neither
  // the focus nor the reading is lost as the state changes.
  const Glib::ustring hint =
      row.tap ? Glib::ustring(T_("connect_optimize_hint",
                                 "Tests the connected providers and removes slow ones."))
              : Glib::ustring();
  const Glib::ustring name =
      ring ? Glib::ustring(advanced::SpeedRingName(
                 text, optimize::SpokenPercent(snapshot.progress) / 100.0))
           : text;
  if (name != name_) {
    name_ = name;
    kit::SetAccessibleLabel(*line_, name);
  }
  line_->set_tooltip_text(row.tap ? hint : text);
  gtk_accessible_update_property(GTK_ACCESSIBLE(line_->gobj()),
                                 GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, hint.c_str(), -1);
  gtk_accessible_update_state(GTK_ACCESSIBLE(line_->gobj()), GTK_ACCESSIBLE_STATE_DISABLED,
                              row.tap ? FALSE : TRUE, -1);
  set_visible_child(*line_);
  // spoken where GTK can (4.14 and later), while the page is on screen
#if GTK_CHECK_VERSION(4, 14, 0)
  if (announces && get_mapped()) {
    gtk_accessible_announce(GTK_ACCESSIBLE(gobj()), text.c_str(),
                            GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
  }
#else
  (void)announces;
#endif
}

}  // namespace urnw
