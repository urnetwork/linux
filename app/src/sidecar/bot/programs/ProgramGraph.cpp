// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ProgramGraph.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/WorkLine.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

// the least a cell may be wide, at the usual text size
constexpr double kCellWide = 152;
constexpr double kLine = 1.5;
constexpr double kDash = 4;
constexpr double kBend = 8;
constexpr double kArrow = 6;

struct At {
  double x = 0;
  double y = 0;
};

Gtk::Label* MakeLines(const std::string& text, const char* style, int lines) {
  auto* label = MakeWords(text, style);
  label->set_lines(lines);
  label->set_ellipsize(Pango::EllipsizeMode::END);
  return label;
}

// From corner to corner, each rounded.
void Path(const Cairo::RefPtr<Cairo::Context>& cr, const std::vector<At>& corners) {
  cr->move_to(corners.front().x, corners.front().y);
  for (size_t i = 1; i + 1 < corners.size(); ++i) {
    const At& from = corners[i - 1];
    const At& at = corners[i];
    const At& to = corners[i + 1];
    const double before = std::hypot(at.x - from.x, at.y - from.y);
    const double after = std::hypot(to.x - at.x, to.y - at.y);
    if (before == 0 || after == 0) continue;
    const double bend = std::min({kBend, before / 2, after / 2});
    const At start{at.x - (at.x - from.x) / before * bend, at.y - (at.y - from.y) / before * bend};
    const At end{at.x + (to.x - at.x) / after * bend, at.y + (to.y - at.y) / after * bend};
    cr->line_to(start.x, start.y);
    cr->curve_to(at.x, at.y, at.x, at.y, end.x, end.y);
  }
  cr->line_to(corners.back().x, corners.back().y);
}

// The arrow, its point where the line meets the box.
void Arrow(const Cairo::RefPtr<Cairo::Context>& cr, const At& from, const At& end) {
  const double length = std::hypot(end.x - from.x, end.y - from.y);
  if (length == 0) return;
  const At back{(end.x - from.x) / length * kArrow, (end.y - from.y) / length * kArrow};
  const At side{-back.y / 1.5, back.x / 1.5};
  cr->move_to(end.x, end.y);
  cr->line_to(end.x - back.x + side.x, end.y - back.y + side.y);
  cr->line_to(end.x - back.x - side.x, end.y - back.y - side.y);
  cr->close_path();
  cr->fill();
}

}  // namespace

ProgramGraph::ProgramGraph(Acts acts) : acts_(std::move(acts)) {
  EnsureBotCss();
  // the lines are in the quiet text's colour
  add_css_class("ur-sc-icon");
  set_hexpand(true);
  ReleaseChildrenWith(*this);
}

ProgramGraph::~ProgramGraph() {
  telling_.disconnect();
  ReleaseChildren(*this);
}

void ProgramGraph::Forget() {
  columns_ = 0;
  queue_allocate();
}

void ProgramGraph::Show(const urnet::SidecarProgramGraph& graph,
                        const std::vector<urnet::SidecarProgramNode>& nodes,
                        const std::vector<urnet::SidecarProgramEdge>& edges) {
  graph_ = graph;
  std::vector<Box> held = std::exchange(boxes_, {});
  Gtk::Widget* before = nullptr;
  for (const auto& each : ValuesOf(graph.boxes)) {
    const bool folded = each.folded_count > 0;
    Box box;
    box.key = (folded ? "fold " : "agent ") + each.name;
    box.x = each.x;
    box.y = each.y;

    std::string title;
    std::string detail;
    std::string lines;
    std::optional<Dot> dot;
    std::string word;
    if (folded) {
      title = Format(TN_("bot_harnesses_agents", "{} agent", "{} agents",
                         static_cast<unsigned long>(each.folded_count)),
                     CountText(each.folded_count));
      if (each.folded_running_count > 0) {
        dot = Dot::Working;
        word = Format(TN_("program_status_agents_running", "{} agent running", "{} agents running",
                          static_cast<unsigned long>(each.folded_running_count)),
                      CountText(each.folded_running_count));
      }
    } else {
      title = Shown(each.name);
      lines = EdgeWords(edges, each.name);
      for (const auto& node : nodes) {
        if (node.name != each.name) continue;
        detail = NodeWords(node);
        dot = WorkDot(node.activity);
        word = WorkActivityWord(node.activity);
      }
    }

    // the same agent keeps its button, and the focus with it
    const auto found = std::find_if(held.begin(), held.end(),
                                    [&](const Box& other) { return other.key == box.key; });
    if (found != held.end()) {
      box.button = found->button;
      box.shown = found->shown;
      held.erase(found);
    } else {
      box.button = Gtk::make_managed<Gtk::Button>();
      box.button->add_css_class("ur-bot-agent");
      box.button->signal_clicked().connect([this, folded, name = each.name] {
        // its own copy: what it does may take the box away
        if (const auto run = folded ? acts_.fold : acts_.agent) run(name);
      });
    }
    if (before) {
      box.button->insert_after(*this, *before);
    } else {
      box.button->insert_at_start(*this);
    }
    before = box.button;

    const std::string shown = title + "\n" + detail + "\n" + word + "\n" + lines;
    if (shown != box.shown) {
      box.shown = shown;
      auto* column = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
      column->set_valign(Gtk::Align::CENTER);
      column->append(*MakeLines(title, "ur-sc-body", 2));
      if (!detail.empty()) column->append(*MakeLines(detail, "ur-sc-detail", 3));
      if (dot && !word.empty()) column->append(*MakeStatus(*dot, word));
      box.button->set_child(*column);
      kit::SetAccessibleLabel(*box.button, JoinFacts({title, detail, word, lines}));
    }
    boxes_.push_back(std::move(box));
  }
  for (const Box& gone : held) gone.button->unparent();
  queue_resize();
}

int ProgramGraph::BoxWide(int width) const {
  if (graph_.width <= 0) return width;
  return std::max(1, static_cast<int>(std::lround(width / graph_.width * graph_.box_width)));
}

int ProgramGraph::BoxHigh(int boxWidth) const {
  int high = 0;
  for (const Box& box : boxes_) {
    const int least = LeastWidth(*box.button);
    high = std::max(high, MeasureOf(*box.button, Gtk::Orientation::VERTICAL,
                                    std::max(boxWidth, least), true));
  }
  return high;
}

Gtk::SizeRequestMode ProgramGraph::get_request_mode_vfunc() const {
  return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
}

void ProgramGraph::measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum,
                                 int& natural, int& minimumBaseline, int& naturalBaseline) const {
  minimumBaseline = naturalBaseline = -1;
  if (orientation == Gtk::Orientation::HORIZONTAL) {
    minimum = 0;
    natural = static_cast<int>(std::ceil(graph_.width * kCellWide));
    return;
  }
  const int width =
      forSize > 0 ? forSize : static_cast<int>(std::ceil(graph_.width * kCellWide));
  const double row = graph_.box_height > 0 ? BoxHigh(BoxWide(width)) / graph_.box_height : 0;
  minimum = natural = static_cast<int>(std::ceil(row * graph_.height));
}

void ProgramGraph::size_allocate_vfunc(int width, int height, int) {
  const int columns = std::max(1, static_cast<int>(width / (kCellWide * std::max(1.0, TextScale()))));
  if (width > 0 && columns != columns_) {
    columns_ = columns;
    telling_.disconnect();
    // nothing may ask for another layout while this one is made
    telling_ = Glib::signal_idle().connect(
        [this] {
          if (acts_.columns) acts_.columns(columns_);
          return false;
        },
        Glib::PRIORITY_HIGH_IDLE + 15);
  }
  if (graph_.width <= 0 || graph_.height <= 0) return;
  const bool fromRight = get_direction() == Gtk::TextDirection::RTL;
  const double cell = width / graph_.width;
  const double row = height / graph_.height;
  const int high = static_cast<int>(std::lround(row * graph_.box_height));
  for (const Box& box : boxes_) {
    const int wide = std::max(BoxWide(width), LeastWidth(*box.button));
    const int start = static_cast<int>(std::lround(box.x * cell));
    box.button->size_allocate(
        Gtk::Allocation(fromRight ? width - start - wide : start,
                        static_cast<int>(std::lround(box.y * row)), wide, high),
        -1);
  }
}

void ProgramGraph::snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) {
  const int width = get_width();
  const int height = get_height();
  if (width > 0 && height > 0 && graph_.width > 0 && graph_.height > 0) {
    // under the boxes, which they never cross
    const graphene_rect_t bounds =
        GRAPHENE_RECT_INIT(0, 0, static_cast<float>(width), static_cast<float>(height));
    DrawLines(snapshot->append_cairo(&bounds), width, height);
  }
  for (const Box& box : boxes_) snapshot_child(*box.button, snapshot);
}

void ProgramGraph::DrawLines(const Cairo::RefPtr<Cairo::Context>& cr, int width,
                             int height) const {
  const bool fromRight = get_direction() == Gtk::TextDirection::RTL;
  const Gdk::RGBA color = get_color();
  cr->set_source_rgba(color.get_red(), color.get_green(), color.get_blue(), color.get_alpha());
  cr->set_line_width(kLine);
  cr->set_line_cap(Cairo::Context::LineCap::ROUND);
  for (const auto& line : ValuesOf(graph_.lines)) {
    std::vector<At> corners;
    for (const auto& point : ValuesOf(line.points)) {
      const double x = point.x * width / graph_.width;
      corners.push_back({fromRight ? width - x : x, point.y * height / graph_.height});
    }
    if (corners.size() < 2) continue;
    if (line.launches) {
      cr->unset_dash();
    } else {
      cr->set_dash(std::vector<double>{kDash, kDash}, 0);
    }
    Path(cr, corners);
    cr->stroke();
    Arrow(cr, corners[corners.size() - 2], corners.back());
  }
}

}  // namespace urnw::sidecar::bot
