// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/GridPart.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ThemePalette.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr double kEdge = 6;
constexpr double kLeastWidth = 48;
constexpr int64_t kColumnsAround = 6;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

bool Has(Gdk::ModifierType state, Gdk::ModifierType mark) { return (state & mark) == mark; }

void SetColor(const Cairo::RefPtr<Cairo::Context>& cr, const Rgba& of, double alpha = 1) {
  cr->set_source_rgba(of.r, of.g, of.b, alpha);
}

}  // namespace

GridPart::GridPart(DocumentDoor door)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), door_(std::move(door)) {
  EnsureDocumentCss();
  set_direction(Gtk::TextDirection::LTR);
  auto* head = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  name_.set_size_request(56, -1);
  name_.set_xalign(0);
  name_.add_css_class("ur-sc-body");
  head->append(name_);
  line_.set_hexpand(true);
  line_.add_css_class("ur-sc-field");
  head->append(line_);
  append(*head);
  result_ = MakeWords({}, "ur-sc-detail");
  append(*result_);
  old_ = MakeWords(T_("file_doc_old_results",
                      "Some results are from before your change. Another app calculates them "
                      "when it opens the file."), "ur-sc-detail");
  append(*old_);

  area_.set_hexpand(true);
  area_.set_vexpand(true);
  area_.set_focusable(true);
  area_.set_focus_on_click(true);
  area_.set_draw_func([this](const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    Draw(cr, width, height);
  });
  area_.signal_resize().connect([this](int, int) {
    Measure();
    Read();
  });
  over_.set_child(area_);
  inCell_.set_halign(Gtk::Align::START);
  inCell_.set_valign(Gtk::Align::START);
  inCell_.set_visible(false);
  inCell_.add_css_class("ur-sc-field");
  over_.add_overlay(inCell_);
  auto* frame = Gtk::make_managed<Gtk::Grid>();
  frame->add_css_class("ur-sc-field");
  frame->attach(over_, 0, 0);
  auto* downBar = Gtk::make_managed<Gtk::Scrollbar>(down_, Gtk::Orientation::VERTICAL);
  auto* acrossBar = Gtk::make_managed<Gtk::Scrollbar>(across_, Gtk::Orientation::HORIZONTAL);
  frame->attach(*downBar, 1, 0);
  frame->attach(*acrossBar, 0, 1);
  append(*frame);
  sheetLine_.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::NEVER);
  sheetLine_.set_child(sheetBox_);
  sheetBox_.add_css_class("ur-doc-tools");
  append(sheetLine_);

  for (const auto& adjustment : {across_, down_}) {
    adjustment->signal_value_changed().connect([this] {
      PlaceEntry();
      area_.queue_draw();
      Read();
    });
  }
  auto wheel = Gtk::EventControllerScroll::create();
  wheel->set_flags(Gtk::EventControllerScroll::Flags::BOTH_AXES);
  wheel->signal_scroll().connect(
      [this](double dx, double dy) {
        down_->set_value(down_->get_value() + dy * 3);
        across_->set_value(across_->get_value() + dx * 48);
        return true;
      },
      false);
  area_.add_controller(wheel);

  auto press = Gtk::GestureClick::create();
  press->set_button(0);
  press->signal_pressed().connect([this, press](int count, double x, double y) {
    const Hit hit = HitAt(x, y);
    if (hit.row < 0 && hit.column < 0) return;
    Leave();
    area_.grab_focus();
    const bool second = press->get_current_button() == GDK_BUTTON_SECONDARY;
    const Range now = range();
    const bool within =
        (hit.row < 0 || (hit.row >= now.row && hit.row < now.row + now.rows)) &&
        (hit.column < 0 || (hit.column >= now.column && hit.column < now.column + now.columns)) &&
        (hit.row >= 0 || now.rows == grid_.row_count) &&
        (hit.column >= 0 || now.columns == grid_.column_count);
    if (Has(press->get_current_event_state(), Gdk::ModifierType::SHIFT_MASK)) {
      if (hit.row >= 0) toRow_ = hit.row;
      if (hit.column >= 0) toColumn_ = hit.column;
      area_.queue_draw();
    } else if (!second || !within) {
      const int64_t row = std::max<int64_t>(0, hit.row);
      const int64_t column = std::max<int64_t>(0, hit.column);
      Act([row, column](const DocumentDoor::Controller& c) { c.chooseCell(row, column); });
      grid_.row = row;
      grid_.column = column;
      // a name takes its whole row or column
      toRow_ = hit.row < 0 ? grid_.row_count - 1 : row;
      toColumn_ = hit.column < 0 ? grid_.column_count - 1 : column;
      area_.queue_draw();
    }
    if (second) {
      OpenMenu(hit, x, y);
    } else if (count == 2 && hit.row >= 0 && hit.column >= 0) {
      Open(std::nullopt);
    }
  });
  area_.add_controller(press);
  auto pull = Gtk::GestureDrag::create();
  pull->signal_drag_update().connect([this, pull](double x, double y) {
    double left = 0;
    double top = 0;
    if (isOpen_ || !pull->get_start_point(left, top)) return;
    const Hit from = HitAt(left, top);
    const Hit to = HitAt(left + x, top + y);
    if (from.row >= 0 && to.row >= 0) toRow_ = to.row;
    if (from.column >= 0 && to.column >= 0) toColumn_ = to.column;
    area_.queue_draw();
  });
  area_.add_controller(pull);

  auto keys = Gtk::EventControllerKey::create();
  keys->signal_key_pressed().connect(
      [this](guint key, guint, Gdk::ModifierType state) { return Key(key, state); }, false);
  area_.add_controller(keys);
  for (Gtk::Entry* entry : {&line_, &inCell_}) {
    auto writing = Gtk::EventControllerKey::create();
    writing->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    writing->signal_key_pressed().connect(
        [this, entry](guint key, guint, Gdk::ModifierType state) {
          return EntryKey(*entry, key, state);
        },
        false);
    entry->add_controller(writing);
  }
  line_.signal_changed().connect([this] {
    if (!settingLine_) lineTyped_ = true;
  });
  // left by a press elsewhere: what was typed stands
  line_.property_has_focus().signal_changed().connect([this] {
    if (!line_.has_focus()) Flush();
  });
}

void GridPart::Act(std::function<void(const DocumentDoor::Controller&)> act) {
  door_.act(std::move(act));
  Read();
}

void GridPart::Clear() {
  isOpen_ = false;
  inCell_.set_visible(false);
  cells_.clear();
  hidden_.clear();
  lefts_.clear();
  grid_ = {};
  goes_ = lineTyped_ = false;
  typed_.clear();
  cell_.clear();
  toRow_ = toColumn_ = 0;
  found_ = -1;
  down_->set_value(0);
  across_->set_value(0);
}

// ---- reading -----------------------------------------------------------------------------

void GridPart::Show(const urnet::FileEditorView& view) {
  if (!view.document || !view.document->grid) return;
  const bool first = lefts_.empty();
  editable_ = view.editable;
  if (first) {
    grid_ = *view.document->grid;
    toRow_ = grid_.row;
    toColumn_ = grid_.column;
    Measure();
  }
  Read();
}

void GridPart::Read() {
  if (lefts_.empty()) return;
  if (std::exchange(reading_, true)) {
    again_ = true;
    return;
  }
  again_ = false;
  // what is in sight, and one screen around it
  const int64_t page = std::max<int64_t>(
      1, static_cast<int64_t>(std::max(area_.get_height(), 200) / rowHeight_) + 1);
  const int64_t from = std::max<int64_t>(0, firstRow() - page);
  const int64_t rows = 3 * page + static_cast<int64_t>(hidden_.size());
  int64_t left = 0;
  int64_t right = grid_.column_count;
  for (int64_t column = 0; column < grid_.column_count; ++column) {
    if (ColumnLeft(column + 1) < nameWidth_) left = column;
    if (ColumnLeft(column) > std::max(area_.get_width(), 400)) {
      right = column;
      break;
    }
  }
  left = frozenColumns() > 0 ? 0 : std::max<int64_t>(0, left - kColumnsAround);
  right = std::min<int64_t>(grid_.column_count, right + kColumnsAround);
  const auto got = [this, alive = std::weak_ptr<bool>(alive_)](
                       const urnet::FileGridRowList& list, const urnet::FileEditorView& view,
                       int64_t acts, const std::shared_ptr<urnet::FileGridRowList>& frozen) {
    if (alive.expired()) return;
    reading_ = false;
    if (acts != door_.acts()) {
      Read();
      return;
    }
    urnet::FileGridRowList all = frozen ? *frozen : urnet::FileGridRowList();
    all.insert(all.end(), list.begin(), list.end());
    Take(all, view);
    if (again_) Read();
  };
  const int64_t stays = from > 0 ? frozenRows() : 0;
  if (stays == 0) {
    door_.cells(from, rows, left, right - left,
                [got](const urnet::FileGridRowList& list, const urnet::FileEditorView& view,
                      int64_t acts) { got(list, view, acts, nullptr); });
    return;
  }
  auto frozen = std::make_shared<urnet::FileGridRowList>();
  door_.cells(0, stays, left, right - left,
              [frozen](const urnet::FileGridRowList& list, const urnet::FileEditorView&, int64_t) {
                *frozen = list;
              });
  door_.cells(from, rows, left, right - left,
              [got, frozen](const urnet::FileGridRowList& list, const urnet::FileEditorView& view,
                            int64_t acts) { got(list, view, acts, frozen); });
}

void GridPart::Take(const urnet::FileGridRowList& rows, const urnet::FileEditorView& view) {
  if (!view.document || !view.document->grid) return;
  const urnet::FileGrid before = std::exchange(grid_, *view.document->grid);
  editable_ = view.editable;
  cells_.clear();
  for (const auto& row : rows) {
    if (row.is_hidden) {
      hidden_.insert(row.row);
    } else {
      hidden_.erase(row.row);
    }
    for (const auto& cell : ValuesOf(row.cells)) cells_[{row.row, cell.column}] = cell;
  }
  if (before.sheet_id != grid_.sheet_id) {
    hidden_.clear();
    down_->set_value(0);
    across_->set_value(0);
  }
  Measure();
  const bool moved = before.row != grid_.row || before.column != grid_.column ||
                     before.sheet_id != grid_.sheet_id;
  const bool answered = std::exchange(goes_, false);
  if (moved || answered) {
    toRow_ = grid_.row;
    toColumn_ = grid_.column;
    BringIn(grid_.row, grid_.column);
  }

  name_.set_text(Shown(grid_.cell));
  if (!lineTyped_ && line_.get_text().raw() != grid_.input) {
    settingLine_ = true;
    line_.set_text(grid_.input);
    settingLine_ = false;
  }
  line_.set_editable(editable_);
  const std::string cellName = Format(T_("file_doc_cell",
                                         "Cell {}"), InSentence(Shown(grid_.cell)));
  kit::SetAccessibleLabel(line_, cellName);
  SetWords(*result_, grid_.result.empty() ? std::string() : "= " + Shown(grid_.result));
  result_->set_visible(!grid_.result.empty());
  old_->set_visible(grid_.old_count > 0);
  const auto at = cells_.find({grid_.row, grid_.column});
  const std::string said =
      JoinFacts({cellName, at == cells_.end() ? std::string() : Shown(at->second.text)});
  kit::SetAccessibleLabel(area_, said);
  if (said != cell_ && !cell_.empty() && area_.has_focus()) Announce(area_, said);
  cell_ = said;

  const auto& found = view.document->found;
  if (found && found->revision != found_) {
    found_ = found->revision;
    if (found->row >= 0 && found->column >= 0) BringIn(found->row, found->column);
  }
  DrawSheets();
  PlaceEntry();
  area_.queue_draw();
  if (!typed_.empty()) Open(std::exchange(typed_, {}));
}

// ---- places ------------------------------------------------------------------------------

void GridPart::Measure() {
  int letter = 8;
  int height = 16;
  area_.create_pango_layout("0")->get_pixel_size(letter, height);
  rowHeight_ = std::max(28.0, height + 2 * kEdge);
  int names = 0;
  area_.create_pango_layout(CountText(grid_.row_count))->get_pixel_size(names, height);
  nameWidth_ = std::max(48.0, names + 2 * kEdge);
  const double most = std::max(kLeastWidth, area_.get_width() * 0.6);
  lefts_.assign(1, 0);
  const auto& columns = ValuesOf(grid_.columns);
  for (int64_t at = 0; at < grid_.column_count; ++at) {
    const bool known = at < static_cast<int64_t>(columns.size());
    const double width =
        !known ? kLeastWidth * 1.5
        : columns[static_cast<size_t>(at)].is_hidden
            ? 0
            : std::clamp(columns[static_cast<size_t>(at)].width * letter + 16, kLeastWidth, most);
    lefts_.push_back(lefts_.back() + width);
  }
  const double seen = std::max(1.0, area_.get_width() - nameWidth_);
  across_->configure(std::min(across_->get_value(), std::max(0.0, lefts_.back() - seen)), 0,
                     lefts_.back(), 48, seen, std::min(seen, lefts_.back()));
  const double page =
      std::max(1.0, std::floor((area_.get_height() - rowHeight_) / rowHeight_) -
                        static_cast<double>(frozenRows()));
  const double all = static_cast<double>(grid_.row_count - frozenRows());
  down_->configure(std::min(down_->get_value(), std::max(0.0, all - page)), 0, std::max(all, page),
                   1, page, page);
}

// They stay only while they leave half of the page to the rest.
int64_t GridPart::frozenRows() const {
  const bool fits = static_cast<double>(grid_.frozen_row_count + 1) * rowHeight_ <=
                    std::max(area_.get_height(), 200) / 2.0;
  return fits ? grid_.frozen_row_count : 0;
}

int64_t GridPart::frozenColumns() const {
  const auto count = static_cast<size_t>(grid_.frozen_column_count);
  if (count == 0 || count >= lefts_.size()) return 0;
  return nameWidth_ + lefts_[count] <= std::max(area_.get_width(), 400) / 2.0
             ? grid_.frozen_column_count
             : 0;
}

int64_t GridPart::firstRow() const {
  return frozenRows() + static_cast<int64_t>(std::llround(down_->get_value()));
}

double GridPart::ColumnLeft(int64_t column) const {
  const auto at = static_cast<size_t>(
      std::clamp<int64_t>(column, 0, static_cast<int64_t>(lefts_.size()) - 1));
  return nameWidth_ + lefts_[at] - (column < frozenColumns() ? 0 : across_->get_value());
}

double GridPart::RowTop(int64_t row) const {
  if (row < frozenRows()) return rowHeight_ * static_cast<double>(row + 1);
  const int64_t first = firstRow();
  // hidden ones take no place
  const auto between = [this](int64_t from, int64_t to) {
    return static_cast<double>(to - from -
                               std::distance(hidden_.lower_bound(from), hidden_.lower_bound(to)));
  };
  const double from = rowHeight_ * static_cast<double>(frozenRows() + 1);
  return row >= first ? from + rowHeight_ * between(first, row)
                      : from - rowHeight_ * between(row, first);
}

GridPart::Hit GridPart::HitAt(double x, double y) const {
  Hit hit;
  if (lefts_.empty()) return hit;
  if (x >= nameWidth_) {
    const double edge = ColumnLeft(frozenColumns()) + across_->get_value();
    for (int64_t column = x < edge ? 0 : frozenColumns(); column < grid_.column_count; ++column) {
      if (x < ColumnLeft(column + 1) || (column + 1 == frozenColumns() && x < edge)) {
        hit.column = column;
        break;
      }
    }
    if (hit.column < 0) hit.column = grid_.column_count - 1;
  }
  if (y >= rowHeight_) {
    const double edge = rowHeight_ * static_cast<double>(frozenRows() + 1);
    int64_t row = y < edge ? static_cast<int64_t>(y / rowHeight_) - 1 : firstRow();
    while (y >= edge && row + 1 < grid_.row_count &&
           (hidden_.count(row) || RowTop(row) + rowHeight_ <= y))
      ++row;
    hit.row = std::clamp<int64_t>(row, 0, std::max<int64_t>(0, grid_.row_count - 1));
  }
  return hit;
}

GridPart::Range GridPart::range() const {
  Range range;
  range.row = std::min(grid_.row, toRow_);
  range.column = std::min(grid_.column, toColumn_);
  range.rows = std::abs(grid_.row - toRow_) + 1;
  range.columns = std::abs(grid_.column - toColumn_) + 1;
  return range;
}

void GridPart::BringIn(int64_t row, int64_t column) {
  if (row >= frozenRows()) {
    const auto at = static_cast<double>(row - frozenRows());
    if (at < down_->get_value()) down_->set_value(at);
    if (at >= down_->get_value() + down_->get_page_size())
      down_->set_value(at - down_->get_page_size() + 1);
  }
  if (column >= frozenColumns() && column + 1 < static_cast<int64_t>(lefts_.size())) {
    const double stays = lefts_[static_cast<size_t>(frozenColumns())];
    const double left = lefts_[static_cast<size_t>(column)];
    const double right = lefts_[static_cast<size_t>(column + 1)];
    if (right - across_->get_value() > across_->get_page_size())
      across_->set_value(right - across_->get_page_size());
    if (left - stays < across_->get_value()) across_->set_value(left - stays);
  }
}

// ---- drawing -----------------------------------------------------------------------------

void GridPart::DrawText(const Cairo::RefPtr<Cairo::Context>& cr, const std::string& text, double x,
                        double y, double width, double height, const std::string& align, bool bold,
                        bool italic) {
  if (text.empty() || width <= 2 * kEdge) return;
  auto layout = area_.create_pango_layout(text);
  if (bold || italic) {
    auto font = area_.get_pango_context()->get_font_description();
    if (bold) font.set_weight(Pango::Weight::BOLD);
    if (italic) font.set_style(Pango::Style::ITALIC);
    layout->set_font_description(font);
  }
  layout->set_single_paragraph_mode(true);
  layout->set_ellipsize(Pango::EllipsizeMode::END);
  layout->set_width(static_cast<int>((width - 2 * kEdge) * Pango::SCALE));
  layout->set_alignment(align == "right"    ? Pango::Alignment::RIGHT
                        : align == "center" ? Pango::Alignment::CENTER
                                            : Pango::Alignment::LEFT);
  int wide = 0;
  int high = 0;
  layout->get_pixel_size(wide, high);
  cr->move_to(x + kEdge, y + (height - high) / 2);
  layout->show_in_cairo_context(cr);
}

void GridPart::DrawCells(const Cairo::RefPtr<Cairo::Context>& cr, int64_t fromRow, int64_t toRow,
                         int64_t fromColumn, int64_t toColumn) {
  const Rgba line(kUrBorderBase);
  cr->set_line_width(1);
  const Range chosen = range();
  // the ground and the lines first, then the words, since a cell may stand over others
  for (int64_t row = fromRow; row < toRow; ++row) {
    if (hidden_.count(row)) continue;
    const double top = RowTop(row);
    if (top > area_.get_height()) break;
    for (int64_t column = fromColumn; column < toColumn; ++column) {
      const double left = ColumnLeft(column);
      const double width = lefts_[static_cast<size_t>(column + 1)] -
                           lefts_[static_cast<size_t>(column)];
      if (width <= 0 || left > area_.get_width()) continue;
      if (row >= chosen.row && row < chosen.row + chosen.rows && column >= chosen.column &&
          column < chosen.column + chosen.columns && chosen.rows * chosen.columns > 1) {
        SetColor(cr, Rgba(kUrElectricBlue), 0.2);
        cr->rectangle(left, top, width, rowHeight_);
        cr->fill();
      }
      SetColor(cr, line);
      cr->rectangle(left + 0.5, top + 0.5, width, rowHeight_);
      cr->stroke();
    }
  }
  for (const auto& [at, cell] : cells_) {
    const auto [row, column] = at;
    // one that another stands over isn't drawn
    if ((cell.row_count == 0 && cell.column_count == 0) || hidden_.count(row)) continue;
    const int64_t rows = std::max<int64_t>(1, cell.row_count);
    const int64_t columns = std::max<int64_t>(1, cell.column_count);
    if (row >= toRow || row + rows <= fromRow || column >= toColumn ||
        column + columns <= fromColumn || column >= grid_.column_count)
      continue;
    const double left = ColumnLeft(column);
    const double top = RowTop(row);
    const auto end = static_cast<size_t>(std::min<int64_t>(column + columns, grid_.column_count));
    const double width = lefts_[end] - lefts_[static_cast<size_t>(column)];
    const double height = rowHeight_ * static_cast<double>(rows);
    if (left > area_.get_width() || left + width < nameWidth_ || top > area_.get_height()) continue;
    if (rows * columns > 1) {
      SetColor(cr, Rgba(kUrCardBackground));
      cr->rectangle(left + 1, top + 1, width - 1, height - 1);
      cr->fill();
      SetColor(cr, line);
      cr->rectangle(left + 0.5, top + 0.5, width, height);
      cr->stroke();
    }
    SetColor(cr, cell.is_error ? Rgba(kUrDanger) : cell.is_old ? Rgba(kUrTextMuted) : Rgba(kUrText));
    cr->save();
    cr->rectangle(left, top, width, height);
    cr->clip();
    DrawText(cr, Shown(cell.text), left, top, width, height, cell.align_id, cell.is_bold,
             cell.is_italic);
    if (cell.is_old) {
      cr->arc(left + width - 5, top + 5, 2, 0, 2 * G_PI);
      cr->fill();
    }
    cr->restore();
  }
}

void GridPart::Draw(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
  if (lefts_.empty()) return;
  const int64_t first = firstRow();
  const int64_t last = std::min<int64_t>(
      grid_.row_count,
      first + static_cast<int64_t>(height / rowHeight_) + 2 + static_cast<int64_t>(hidden_.size()));
  const double stayTop = rowHeight_ * static_cast<double>(frozenRows() + 1);
  const double stayLeft =
      nameWidth_ + lefts_[static_cast<size_t>(frozenColumns())];
  const auto part = [&](double x, double y, double toX, double toY, int64_t fromRow, int64_t toRow,
                        int64_t fromColumn, int64_t toColumn) {
    if (toX <= x || toY <= y || fromRow >= toRow || fromColumn >= toColumn) return;
    cr->save();
    cr->rectangle(x, y, toX - x, toY - y);
    cr->clip();
    DrawCells(cr, fromRow, toRow, fromColumn, toColumn);
    cr->restore();
  };
  part(stayLeft, stayTop, width, height, first, last, frozenColumns(), grid_.column_count);
  part(stayLeft, rowHeight_, width, stayTop, 0, frozenRows(), frozenColumns(), grid_.column_count);
  part(nameWidth_, stayTop, stayLeft, height, first, last, 0, frozenColumns());
  part(nameWidth_, rowHeight_, stayLeft, stayTop, 0, frozenRows(), 0, frozenColumns());

  // the chosen cell, around all that it stands over
  const auto at = cells_.find({grid_.row, grid_.column});
  const int64_t rows = at == cells_.end() ? 1 : std::max<int64_t>(1, at->second.row_count);
  const int64_t columns = at == cells_.end() ? 1 : std::max<int64_t>(1, at->second.column_count);
  if (!hidden_.count(grid_.row) && grid_.column < grid_.column_count) {
    cr->save();
    cr->rectangle(grid_.column < frozenColumns() ? nameWidth_ : stayLeft,
                  grid_.row < frozenRows() ? rowHeight_ : stayTop, width, height);
    cr->clip();
    SetColor(cr, Rgba(kUrFocusRing));
    cr->set_line_width(2);
    const auto end = static_cast<size_t>(
        std::min<int64_t>(grid_.column + columns, grid_.column_count));
    cr->rectangle(ColumnLeft(grid_.column) + 1, RowTop(grid_.row) + 1,
                  lefts_[end] - lefts_[static_cast<size_t>(grid_.column)] - 1,
                  rowHeight_ * static_cast<double>(rows) - 1);
    cr->stroke();
    cr->restore();
  }

  // the names of the columns and the rows
  const auto& names = ValuesOf(grid_.columns);
  const auto name = [&](const std::string& text, double x, double y, double wide) {
    SetColor(cr, Rgba(kUrCardBackground));
    cr->rectangle(x, y, wide, rowHeight_);
    cr->fill();
    SetColor(cr, Rgba(kUrBorderBase));
    cr->set_line_width(1);
    cr->rectangle(x + 0.5, y + 0.5, wide, rowHeight_);
    cr->stroke();
    SetColor(cr, Rgba(kUrTextMuted));
    DrawText(cr, text, x, y, wide, rowHeight_, "center", false, false);
  };
  const auto columnNames = [&](double from, int64_t fromColumn, int64_t toColumn) {
    cr->save();
    cr->rectangle(from, 0, width, rowHeight_);
    cr->clip();
    for (int64_t column = fromColumn; column < toColumn; ++column) {
      const auto place = static_cast<size_t>(column);
      const double wide = lefts_[place + 1] - lefts_[place];
      const double left = ColumnLeft(column);
      if (wide <= 0 || left > width || place >= names.size()) continue;
      name(Shown(names[place].name), left, 0, wide);
    }
    cr->restore();
  };
  columnNames(stayLeft, frozenColumns(), grid_.column_count);
  columnNames(nameWidth_, 0, frozenColumns());
  const auto rowNames = [&](double from, int64_t fromRow, int64_t toRow) {
    cr->save();
    cr->rectangle(0, from, nameWidth_, height);
    cr->clip();
    for (int64_t row = fromRow; row < toRow; ++row) {
      if (!hidden_.count(row)) name(std::to_string(row + 1), 0, RowTop(row), nameWidth_);
    }
    cr->restore();
  };
  rowNames(stayTop, first, last);
  rowNames(rowHeight_, 0, frozenRows());
  name({}, 0, 0, nameWidth_);
}

// ---- writing -----------------------------------------------------------------------------

void GridPart::Open(const std::optional<std::string>& typed) {
  if (!editable_) return;
  isOpen_ = true;
  inCell_.set_text(typed.value_or(grid_.input));
  kit::SetAccessibleLabel(inCell_, Format(T_("file_doc_cell",
                                             "Cell {}"), InSentence(Shown(grid_.cell))));
  PlaceEntry();
  inCell_.grab_focus();
  inCell_.set_position(-1);
}

void GridPart::PlaceEntry() {
  if (!isOpen_ || lefts_.empty()) {
    inCell_.set_visible(false);
    return;
  }
  const auto column = static_cast<size_t>(grid_.column);
  if (column + 1 >= lefts_.size()) return;
  const double left = ColumnLeft(grid_.column);
  const double top = RowTop(grid_.row);
  const bool inSight = left >= nameWidth_ && top >= rowHeight_ &&
                       left < area_.get_width() - 24 && top < area_.get_height() - 12;
  inCell_.set_visible(inSight);
  if (!inSight) return;
  inCell_.set_margin_start(static_cast<int>(left));
  inCell_.set_margin_top(static_cast<int>(top));
  inCell_.set_size_request(
      static_cast<int>(std::max(120.0, lefts_[column + 1] - lefts_[column])),
      static_cast<int>(rowHeight_));
}

// What was typed goes into the cell that it was typed for, and then the move.
void GridPart::Write(const std::string& text, const char* move) {
  const int64_t row = grid_.row;
  const int64_t column = grid_.column;
  const bool changed = text != grid_.input;
  isOpen_ = lineTyped_ = false;
  inCell_.set_visible(false);
  goes_ = move != nullptr;
  Act([row, column, text, changed, to = std::string(move ? move : "")](
          const DocumentDoor::Controller& c) {
    if (changed) c.setCell(row, column, text);
    if (!to.empty()) c.moveCell(to);
  });
}

void GridPart::Flush() {
  if (isOpen_) {
    Write(inCell_.get_text().raw(), nullptr);
  } else if (lineTyped_) {
    Write(line_.get_text().raw(), nullptr);
  }
}

void GridPart::Leave() { Flush(); }

bool GridPart::StepBack() {
  if (!isOpen_ && !lineTyped_) return false;
  isOpen_ = lineTyped_ = false;
  inCell_.set_visible(false);
  settingLine_ = true;
  line_.set_text(grid_.input);
  settingLine_ = false;
  area_.grab_focus();
  return true;
}

bool GridPart::EntryKey(Gtk::Entry& entry, guint key, Gdk::ModifierType state) {
  const char* move = nullptr;
  if (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter) move = urnet::FileMoveBelow;
  if (key == GDK_KEY_Tab) move = urnet::FileMoveNext;
  if (key == GDK_KEY_ISO_Left_Tab ||
      (key == GDK_KEY_Tab && Has(state, Gdk::ModifierType::SHIFT_MASK)))
    move = urnet::FileMoveBack;
  if (key == GDK_KEY_Escape) return StepBack();
  if (!move) return false;
  Write(entry.get_text().raw(), move);
  area_.grab_focus();
  return true;
}

bool GridPart::Key(guint key, Gdk::ModifierType state) {
  const bool shift = Has(state, Gdk::ModifierType::SHIFT_MASK);
  if (Has(state, Gdk::ModifierType::CONTROL_MASK)) {
    switch (gdk_keyval_to_lower(key)) {
      case GDK_KEY_c:
        Copy(false);
        return true;
      case GDK_KEY_x:
        Copy(true);
        return true;
      case GDK_KEY_v:
        Paste();
        return true;
      case GDK_KEY_a:
        toRow_ = grid_.row_count - 1;
        toColumn_ = grid_.column_count - 1;
        area_.queue_draw();
        return true;
      default:
        return false;
    }
  }
  const char* move = nullptr;
  switch (key) {
    case GDK_KEY_Up:
      move = urnet::FileMoveUp;
      break;
    case GDK_KEY_Down:
      move = urnet::FileMoveDown;
      break;
    case GDK_KEY_Left:
      move = urnet::FileMoveLeft;
      break;
    case GDK_KEY_Right:
      move = urnet::FileMoveRight;
      break;
    case GDK_KEY_Tab:
      move = shift ? urnet::FileMoveBack : urnet::FileMoveNext;
      break;
    case GDK_KEY_ISO_Left_Tab:
      move = urnet::FileMoveBack;
      break;
    case GDK_KEY_Return:
    case GDK_KEY_KP_Enter:
      move = urnet::FileMoveBelow;
      break;
    case GDK_KEY_F2:
      Open(std::nullopt);
      return true;
    case GDK_KEY_Delete:
    case GDK_KEY_BackSpace:
      ClearChosen();
      return true;
    default:
      break;
  }
  const bool arrow = move && key != GDK_KEY_Tab && key != GDK_KEY_ISO_Left_Tab &&
                     key != GDK_KEY_Return && key != GDK_KEY_KP_Enter;
  if (arrow && shift) {
    if (key == GDK_KEY_Up) toRow_ = std::max<int64_t>(0, toRow_ - 1);
    if (key == GDK_KEY_Down) toRow_ = std::min<int64_t>(grid_.row_count - 1, toRow_ + 1);
    if (key == GDK_KEY_Left) toColumn_ = std::max<int64_t>(0, toColumn_ - 1);
    if (key == GDK_KEY_Right) toColumn_ = std::min<int64_t>(grid_.column_count - 1, toColumn_ + 1);
    BringIn(toRow_, toColumn_);
    area_.queue_draw();
    return true;
  }
  if (move) {
    goes_ = true;
    Act([to = std::string(move)](const DocumentDoor::Controller& c) { c.moveCell(to); });
    return true;
  }
  const guint32 letter = gdk_keyval_to_unicode(key);
  if (letter < 0x20 || letter == 0x7f || Has(state, Gdk::ModifierType::ALT_MASK) || !editable_)
    return false;
  char utf8[6];
  const std::string typed(utf8, static_cast<size_t>(g_unichar_to_utf8(letter, utf8)));
  // the cell that it goes into isn't known before the last move was answered
  if (goes_) {
    typed_ += typed;
  } else {
    Open(typed);
  }
  return true;
}

void GridPart::Copy(bool cut) {
  const Range of = range();
  door_.copied(
      [of](const DocumentDoor::Controller& c) {
        return c.copyCells(of.row, of.column, of.rows, of.columns);
      },
      [this, cut, of, alive = std::weak_ptr<bool>(alive_)](const std::string& text) {
        if (alive.expired() || !CopyText(*this, text) || !cut || !editable_) return;
        Act([of](const DocumentDoor::Controller& c) {
          c.clearCells(of.row, of.column, of.rows, of.columns);
        });
      });
}

void GridPart::Paste() {
  if (!editable_) return;
  const Range to = range();
  get_clipboard()->read_text_async(
      [this, to, clipboard = get_clipboard(),
       alive = std::weak_ptr<bool>(alive_)](const Glib::RefPtr<Gio::AsyncResult>& result) {
        std::string text;
        try {
          text = clipboard->read_text_finish(result).raw();
        } catch (const Glib::Error&) {
          return;  // it holds no text
        }
        if (alive.expired() || text.empty()) return;
        Act([to, text](const DocumentDoor::Controller& c) {
          c.pasteCells(to.row, to.column, text);
        });
      });
}

void GridPart::ClearChosen() {
  if (!editable_) return;
  Act([of = range()](const DocumentDoor::Controller& c) {
    c.clearCells(of.row, of.column, of.rows, of.columns);
  });
}

void GridPart::OpenMenu(const Hit& hit, double x, double y) {
  const Range of = range();
  std::vector<Action> actions;
  const auto rows = [&](const Glib::ustring& name, int64_t at, bool add) {
    actions.push_back({name, [this, at, count = of.rows, add] {
                         Act([=](const DocumentDoor::Controller& c) { c.changeRows(at, count, add); });
                       },
                       !add, editable_ && grid_.can_change_rows});
  };
  const auto columns = [&](const Glib::ustring& name, int64_t at, bool add) {
    actions.push_back({name, [this, at, count = of.columns, add] {
                         Act([=](const DocumentDoor::Controller& c) {
                           c.changeColumns(at, count, add);
                         });
                       },
                       !add, editable_ && grid_.can_change_columns});
  };
  if (hit.column < 0) {
    rows(T_("file_doc_row_above", "Insert row above"), of.row, true);
    rows(T_("file_doc_row_below", "Insert row below"), of.row + of.rows, true);
    rows(T_("file_doc_row_remove", "Delete row"), of.row, false);
  } else if (hit.row < 0) {
    columns(T_("file_doc_column_before", "Insert column before"), of.column, true);
    columns(T_("file_doc_column_after", "Insert column after"), of.column + of.columns, true);
    columns(T_("file_doc_column_remove", "Delete column"), of.column, false);
  } else {
    actions.push_back({T_("file_doc_copy", "Copy"), [this] { Copy(false); }});
    actions.push_back({T_("file_doc_paste", "Paste"), [this] { Paste(); }, false, editable_});
    actions.push_back({T_("file_doc_clear", "Clear"), [this] { ClearChosen(); }, false, editable_});
  }
  OpenMenuAt(area_, x, y, actions);
}

// ---- the sheets --------------------------------------------------------------------------

void GridPart::DrawSheets() {
  const auto& sheets = ValuesOf(grid_.sheets);
  sheetLine_.set_visible(!sheets.empty());
  std::string now = std::to_string(grid_.sheet_id) + (grid_.can_change_sheets ? "+" : "-") +
                    (editable_ ? "+" : "-");
  for (const auto& sheet : sheets) now += "\n" + std::to_string(sheet.id) + " " + sheet.name;
  if (now == sheets_) return;
  sheets_ = now;
  while (auto* child = sheetBox_.get_first_child()) sheetBox_.remove(*child);
  const bool changes = editable_ && grid_.can_change_sheets;
  for (const auto& sheet : sheets) {
    auto* chip = Gtk::make_managed<Gtk::ToggleButton>(Shown(sheet.name));
    chip->add_css_class("flat");
    chip->set_active(sheet.id == grid_.sheet_id);
    chip->signal_clicked().connect([this, id = sheet.id] {
      Flush();
      Act([id](const DocumentDoor::Controller& c) { c.chooseSheet(id); });
    });
    auto second = Gtk::GestureClick::create();
    second->set_button(GDK_BUTTON_SECONDARY);
    second->signal_pressed().connect(
        [this, chip, sheet, changes, many = sheets.size() > 1](int, double x, double y) {
          if (!changes) return;
          OpenMenuAt(*chip, x, y,
                     {{T_("file_doc_sheet_rename",
                          "Rename sheet"), [this, sheet] { AskSheetName(sheet.id, sheet.name); }},
                      {T_("file_doc_sheet_remove", "Delete sheet"),
                       [this, sheet] {
                         Confirm(*this,
                                 {Format(T_("file_doc_sheet_remove_title", "Delete “{}”?"),
                                         InSentence(Shown(sheet.name))),
                                  T_("file_doc_sheet_remove_body",
                                     "Its cells go with it. Formulas in other sheets that use "
                                     "them show an error. You can undo this until you close the "
                                     "file."), T_("file_doc_sheet_remove", "Delete sheet"), true},
                                 [this, id = sheet.id, alive = std::weak_ptr<bool>(alive_)] {
                                   if (alive.expired()) return;
                                   Act([id](const DocumentDoor::Controller& c) {
                                     c.removeSheet(id);
                                   });
                                 });
                       },
                       true, many}});
        });
    chip->add_controller(second);
    sheetBox_.append(*chip);
  }
  if (changes)
    sheetBox_.append(*MakeIconButton("list-add-symbolic", T_("file_doc_sheet_add", "Add sheet"),
                                     [this] {
                                       // the sdk names it, and it can be named after
                                       Flush();
                                       Act([](const DocumentDoor::Controller& c) { c.addSheet(""); });
                                     }));
}

void GridPart::AskSheetName(int64_t sheet, const std::string& name) {
  TextAsk ask;
  ask.title = T_("file_doc_sheet_rename", "Rename sheet");
  ask.name = T_("file_doc_sheet_name", "Sheet name");
  ask.text = name;
  ask.act = T_("save", "Save");
  AskText(*this, ask, [this, sheet, alive = std::weak_ptr<bool>(alive_)](const std::string& text) {
    if (alive.expired()) return;
    Act([sheet, text](const DocumentDoor::Controller& c) { c.renameSheet(sheet, text); });
  });
}

}  // namespace urnw::sidecar::bot
