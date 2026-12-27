// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/PagePart.hpp"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/files/PageRow.hpp"

namespace urnw::sidecar::bot {
namespace {

// Rows that are held at once, and how near to their ends the next ones are read.
constexpr int64_t kHeld = 200;
constexpr int64_t kBefore = 75;
constexpr int64_t kNear = 25;
constexpr double kRowHeight = 32;
constexpr int kPageWidth = 760;

bool Has(Gdk::ModifierType state, Gdk::ModifierType mark) {
  return (state & mark) == mark;
}

bool IsReturn(guint key) {
  return key == GDK_KEY_Return || key == GDK_KEY_KP_Enter || key == GDK_KEY_ISO_Enter;
}

// The letter that a key types, "" for one that types none.
std::string LetterOf(guint key, Gdk::ModifierType state) {
  if (Has(state, Gdk::ModifierType::CONTROL_MASK) || Has(state, Gdk::ModifierType::ALT_MASK) ||
      Has(state, Gdk::ModifierType::SUPER_MASK))
    return {};
  const guint32 letter = gdk_keyval_to_unicode(key);
  if (letter < 0x20 || letter == 0x7f) return {};
  char utf8[6];
  return std::string(utf8, static_cast<size_t>(g_unichar_to_utf8(letter, utf8)));
}

}  // namespace

PagePart::PagePart(DocumentDoor door)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0), door_(std::move(door)) {
  EnsureDocumentCss();
  add_css_class("ur-doc");
  sheet_.append(above_);
  sheet_.append(rows_);
  sheet_.append(below_);
  sheet_.set_margin(16);
  rows_.set_size_request(280, -1);
  auto* middle = ADW_CLAMP(adw_clamp_new());
  adw_clamp_set_maximum_size(middle, kPageWidth);
  adw_clamp_set_child(middle, GTK_WIDGET(sheet_.gobj()));
  scroller_.set_child(*Glib::wrap(GTK_WIDGET(middle)));
  scroller_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller_.set_vexpand(true);
  scroller_.add_css_class("ur-sc-field");
  scroller_.get_vadjustment()->signal_value_changed().connect([this] { FitWindow(); });
  append(scroller_);

  auto keys = Gtk::EventControllerKey::create();
  keys->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
  keys->signal_key_pressed().connect(
      [this](guint key, guint, Gdk::ModifierType state) {
        return HeldKey(key, state) || Key(key, state);
      },
      false);
  add_controller(keys);

  // a pull over a row's end is the page's; within one row it stays the text's own
  auto pull = Gtk::GestureDrag::create();
  pull->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
  pull->signal_drag_begin().connect([this, pull](double x, double y) {
    const bool on = Has(pull->get_current_event_state(), Gdk::ModifierType::SHIFT_MASK);
    const auto at = PlaceAt(x, y);
    if (on && at && pressed_ && at->index != pressed_->index) {
      Choose(anchor_.value_or(*pressed_), *at);
      pull->set_state(Gtk::EventSequenceState::CLAIMED);
      return;
    }
    DropChosen();
    pressed_ = at;
  });
  pull->signal_drag_update().connect([this, pull](double x, double y) {
    double left = 0;
    double top = 0;
    if (!pressed_ || !pull->get_start_point(left, top)) return;
    const auto at = PlaceAt(left + x, top + y);
    if (!at || (!anchor_ && at->index == pressed_->index)) return;
    pull->set_state(Gtk::EventSequenceState::CLAIMED);
    Choose(*pressed_, *at);
  });
  rows_.add_controller(pull);
  rows_.set_focusable(true);
  MakeTools();
}

PagePart::~PagePart() = default;

void PagePart::Act(std::function<void(const DocumentDoor::Controller&)> act) {
  door_.act(std::move(act));
  Read();
}

void PagePart::ActAndGo(std::function<void(const DocumentDoor::Controller&)> act) {
  goes_ = true;
  Act(std::move(act));
}

// ---- its rows --------------------------------------------------------------------------

void PagePart::Clear() {
  byId_.clear();
  inOrder_.clear();
  while (auto* child = rows_.get_first_child()) rows_.remove(*child);
  from_ = count_ = wantFrom_ = 0;
  focused_ = found_ = -1;
  goes_ = false;
  typed_.clear();
  toFind_.reset();
  anchor_ = head_ = pressed_ = std::nullopt;
  page_ = {};
}

void PagePart::Show(const urnet::FileEditorView& view) {
  if (!view.document || !view.document->page) return;
  const auto& found = view.document->found;
  if (found && found->revision != found_) {
    found_ = found->revision;
    toFind_ = *found;
    if (found->row_index < from_ || found->row_index >= from_ + count_)
      wantFrom_ = std::max<int64_t>(0, found->row_index - kBefore);
  }
  Read();
}

void PagePart::Read() {
  if (std::exchange(reading_, true)) {
    again_ = true;
    return;
  }
  again_ = false;
  door_.rows(wantFrom_, kHeld,
             [this, from = wantFrom_, alive = std::weak_ptr<bool>(alive_)](
                 const urnet::FilePageRowList& rows, const urnet::FileEditorView& view,
                 int64_t acts) {
               if (alive.expired()) return;
               reading_ = false;
               // what the person did since then isn't in it
               if (acts != door_.acts() || from != wantFrom_) {
                 Read();
                 return;
               }
               from_ = from;
               Take(rows, view, acts);
               if (again_) Read();
             });
}

void PagePart::Take(const urnet::FilePageRowList& rows, const urnet::FileEditorView& view, int64_t) {
  if (!view.document || !view.document->page) return;
  page_ = *view.document->page;
  editable_ = view.editable;
  codes_ = view.document->kind_id == urnet::FileDocumentMarkdown;

  // the first row in sight stays where it is, whatever comes above it
  auto adjustment = scroller_.get_vadjustment();
  int64_t kept = 0;
  double before = 0;
  for (PageRow* row : inOrder_) {
    const auto bounds = BoundsIn(*row, sheet_);
    if (!bounds || bounds->y + bounds->height < adjustment->get_value()) continue;
    kept = row->row().id;
    before = bounds->y - adjustment->get_value();
    break;
  }

  std::set<int64_t> stay;
  for (const auto& row : rows) stay.insert(row.id);
  for (auto it = byId_.begin(); it != byId_.end();) {
    if (stay.count(it->first)) {
      ++it;
    } else {
      rows_.remove(*it->second);
      it = byId_.erase(it);
    }
  }
  inOrder_.clear();
  Gtk::Widget* last = nullptr;
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto& each = rows[i];
    PageRow*& row = byId_[each.id];
    if (!row) {
      const int64_t id = each.id;
      PageRow::Acts acts;
      acts.edit = [this, id](int64_t at, int64_t column, int64_t start, int64_t end,
                             const std::string& text) {
        if (at >= 0) {
          Act([=](const DocumentDoor::Controller& c) {
            c.editTableCell(id, at, column, start, end, text);
          });
          return;
        }
        const auto* edited = byId_[id];
        const auto edit = [=](const DocumentDoor::Controller& c) {
          c.editRow(id, start, end, text);
        };
        // lines that were put in become rows
        if (text.find('\n') != std::string::npos && edited && !edited->isCode()) {
          ActAndGo(edit);
        } else {
          Act(edit);
        }
      };
      acts.moved = [this, id](int64_t at, int64_t column, int64_t start, int64_t end) {
        Selected(id, at, column, start, end);
      };
      acts.check = [this, id](bool on) {
        Act([id, on](const DocumentDoor::Controller& c) { c.checkRow(id, on); });
      };
      acts.tableRow = [this, id](int64_t at, bool add) {
        Act([=](const DocumentDoor::Controller& c) { c.changeTableRow(id, at, add); });
      };
      acts.tableColumn = [this, id](int64_t column, bool add) {
        Act([=](const DocumentDoor::Controller& c) { c.changeTableColumn(id, column, add); });
      };
      acts.remove = [this, id] {
        ActAndGo([id](const DocumentDoor::Controller& c) { c.removeRow(id); });
      };
      acts.link = [this](const std::string& target) { AskFileLink(*this, target); };
      acts.picture = door_.picture;
      acts.key = [this, id](guint key, Gdk::ModifierType state) {
        const auto it = byId_.find(id);
        return it != byId_.end() && RowKey(*it->second, key, state);
      };
      row = Gtk::make_managed<PageRow>(std::move(acts));
      rows_.append(*row);
    }
    row->index = from_ + static_cast<int64_t>(i);
    row->Show(each, editable_);
    if (last) {
      rows_.reorder_child_after(*row, *last);
    } else {
      rows_.reorder_child_at_start(*row);
    }
    last = row;
    inOrder_.push_back(row);
  }
  count_ = static_cast<int64_t>(rows.size());
  const double each =
      count_ > 0 && rows_.get_height() > 0 ? rows_.get_height() / static_cast<double>(count_)
                                           : kRowHeight;
  const auto high = [each](int64_t rowCount) {
    return static_cast<int>(std::min(each * static_cast<double>(std::max<int64_t>(0, rowCount)),
                                     1e7));
  };
  above_.set_size_request(-1, high(from_));
  below_.set_size_request(-1, high(page_.row_count - from_ - count_));
  settling_.Once(*this, [this, kept, before] {
    const auto it = byId_.find(kept);
    if (it == byId_.end()) return;
    if (const auto bounds = BoundsIn(*it->second, sheet_)) {
      const double now = bounds->y - before;
      if (std::abs(now - scroller_.get_vadjustment()->get_value()) > 1)
        scroller_.get_vadjustment()->set_value(now);
    }
  });
  DrawChosen();
  DrawTools();
  Follow(view);
}

// To where the person writes on, and to what Find went to.
void PagePart::Follow(const urnet::FileEditorView& view) {
  const bool first = focused_ < 0;
  const bool rose = !first && page_.focus_revision != focused_;
  if (rose) {
    auto* row = RowAt(page_.focus_row);
    if (!row && page_.focus_row >= 0 && page_.focus_row < page_.row_count) {
      wantFrom_ = std::max<int64_t>(0, page_.focus_row - kBefore);
      Read();
      return;
    }
    DropChosen();
    if (row && row->field()) row->field()->GoTo(page_.focus_at);
  }
  focused_ = page_.focus_revision;
  if (std::exchange(goes_, false) && !typed_.empty()) {
    const std::string typed = std::exchange(typed_, {});
    if (auto* row = RowAt(page_.focus_row); row && row->field())
      row->field()->get_buffer()->insert_interactive_at_cursor(typed, true);
  }
  typed_.clear();

  if (!toFind_ || !view.document->found) return;
  auto* row = RowAt(toFind_->row_index);
  if (!row) return;
  const auto found = *std::exchange(toFind_, std::nullopt);
  auto* field = found.row >= 0 ? row->cell(found.row, found.column) : row->field();
  if (field) field->Mark(found.start, found.end);
  settling_.Once(*this, [this, id = row->row().id] {
    const auto it = byId_.find(id);
    if (it == byId_.end()) return;
    if (const auto bounds = BoundsIn(*it->second, sheet_))
      scroller_.get_vadjustment()->set_value(bounds->y - scroller_.get_height() / 3.0);
  });
}

// The next rows, before the person comes to the last that is held.
void PagePart::FitWindow() {
  if (inOrder_.empty() || page_.row_count <= count_) return;
  auto adjustment = scroller_.get_vadjustment();
  const double each = std::max(1.0, rows_.get_height() / static_cast<double>(count_));
  const auto rowAt = [&](double y) {
    const double within = y - above_.get_height();
    return within < 0 ? static_cast<int64_t>(y / each)
                      : from_ + static_cast<int64_t>(within / each);
  };
  const int64_t first = rowAt(adjustment->get_value());
  const int64_t last = rowAt(adjustment->get_value() + adjustment->get_page_size());
  const bool nearStart = from_ > 0 && first - kNear < from_;
  const bool nearEnd = from_ + count_ < page_.row_count && last + kNear > from_ + count_;
  if (!nearStart && !nearEnd) return;
  const int64_t from = std::clamp<int64_t>(first - kBefore, 0,
                                           std::max<int64_t>(0, page_.row_count - kHeld));
  if (from == wantFrom_) return;
  wantFrom_ = from;
  Read();
}

PageRow* PagePart::RowAt(int64_t index) const {
  const int64_t at = index - from_;
  return at >= 0 && at < static_cast<int64_t>(inOrder_.size()) ? inOrder_[static_cast<size_t>(at)]
                                                               : nullptr;
}

void PagePart::Selected(int64_t id, int64_t row, int64_t column, int64_t start, int64_t end) {
  // its own fields move the cursor too as they take a text
  Act([=](const DocumentDoor::Controller& c) { c.selectRow(id, row, column, start, end); });
}

bool PagePart::GoFrom(int64_t index, bool down) {
  for (int64_t at = index + (down ? 1 : -1);; at += down ? 1 : -1) {
    auto* row = RowAt(at);
    if (!row) return false;
    if (auto* field = row->field()) {
      field->GoTo(down ? 0 : field->length());
      return true;
    }
  }
}

// ---- the keys in a row's own text --------------------------------------------------------

bool PagePart::RowKey(PageRow& row, guint key, Gdk::ModifierType state) {
  using Controller = DocumentDoor::Controller;
  auto* field = row.field();
  if (!field) return false;
  const bool shift = Has(state, Gdk::ModifierType::SHIFT_MASK);
  const bool control = Has(state, Gdk::ModifierType::CONTROL_MASK);
  const int64_t id = row.row().id;
  const int64_t at = field->cursor();
  const bool alone = !field->hasSelection();

  if (control) {
    const auto style = [&](const char* kind) {
      if (!editable_) return true;
      const auto& styles = ValuesOf(page_.style_ids);
      const bool on = std::find(styles.begin(), styles.end(), kind) == styles.end();
      Act([kind = std::string(kind), on](const Controller& c) { c.styleSelection(kind, on); });
      return true;
    };
    switch (gdk_keyval_to_lower(key)) {
      case GDK_KEY_b:
        return style(urnet::FileMarkBold);
      case GDK_KEY_i:
        return style(urnet::FileMarkItalic);
      case GDK_KEY_u:
        return page_.can_underline && style(urnet::FileMarkUnderline);
      case GDK_KEY_x:
        return shift && style(urnet::FileMarkStrike);
      case GDK_KEY_k:
        AskLink();
        return true;
      case GDK_KEY_a: {
        Gtk::TextBuffer::iterator start;
        Gtk::TextBuffer::iterator end;
        field->get_buffer()->get_selection_bounds(start, end);
        const bool whole = field->length() == 0 || (start.is_start() && end.is_end());
        if (!whole || page_.row_count < 2 || inOrder_.empty()) return false;
        const auto* lastRow = inOrder_.back();
        Choose({inOrder_.front()->index, inOrder_.front()->row().id, 0},
               {lastRow->index, lastRow->row().id,
                lastRow->field() ? lastRow->field()->length() : 1});
        return true;
      }
      default:
        return false;
    }
  }
  if (key == GDK_KEY_Up || key == GDK_KEY_Down || key == GDK_KEY_Left || key == GDK_KEY_Right) {
    const bool down = key == GDK_KEY_Down || key == GDK_KEY_Right;
    const bool leaves = key == GDK_KEY_Up     ? field->inFirstLine()
                        : key == GDK_KEY_Down ? field->inLastLine()
                                              : at == (down ? field->length() : 0);
    if (!leaves) return false;
    if (!shift) return (alone || key == GDK_KEY_Up || key == GDK_KEY_Down) && GoFrom(row.index, down);
    const auto* next = RowAt(row.index + (down ? 1 : -1));
    if (!next) return false;
    Gtk::TextBuffer::iterator start;
    Gtk::TextBuffer::iterator end;
    FileOffsets units;
    units.Reset(field->text());
    int64_t from = at;
    if (field->get_buffer()->get_selection_bounds(start, end))
      from = units.ToUnits(down ? start.get_offset() : end.get_offset());
    const auto* text = const_cast<PageRow*>(next)->field();
    Choose({row.index, id, from},
           {next->index, next->row().id, down ? (text ? text->length() : 1) : 0});
    return true;
  }
  if (!editable_ || !row.row().can_edit) return false;
  if (IsReturn(key)) {
    if (row.isCode()) return false;
    if (shift) {
      field->get_buffer()->erase_selection(true, true);
      field->get_buffer()->insert_interactive_at_cursor("\u2028", true);
      return true;
    }
    int64_t from = at;
    int64_t to = at;
    Gtk::TextBuffer::iterator start;
    Gtk::TextBuffer::iterator end;
    if (field->get_buffer()->get_selection_bounds(start, end)) {
      FileOffsets units;
      units.Reset(field->text());
      from = units.ToUnits(start.get_offset());
      to = units.ToUnits(end.get_offset());
    }
    ActAndGo([=](const Controller& c) { c.editRow(id, from, to, "\n"); });
    return true;
  }
  if (key == GDK_KEY_BackSpace && alone && at == 0) {
    ActAndGo([id](const Controller& c) { c.joinRow(id); });
    return true;
  }
  if (key == GDK_KEY_Delete && alone && at == field->length()) {
    if (const auto* next = RowAt(row.index + 1))
      ActAndGo([id = next->row().id](const Controller& c) { c.joinRow(id); });
    return true;
  }
  const bool back = key == GDK_KEY_ISO_Left_Tab || (key == GDK_KEY_Tab && shift);
  if (back || key == GDK_KEY_Tab) {
    if (page_.selected_row_id != id || !(back ? page_.can_outdent : page_.can_indent)) return false;
    Act([id, back](const Controller& c) { c.indentRow(id, !back); });
    return true;
  }
  return false;
}

// Between an act and the row that it leads to: letters wait for that row.
bool PagePart::HeldKey(guint key, Gdk::ModifierType state) {
  if (!goes_) return false;
  const std::string letter = IsReturn(key) ? "\n" : LetterOf(key, state);
  if (letter.empty()) return false;
  typed_ += letter;
  return true;
}

// ---- a selection over rows ---------------------------------------------------------------

std::optional<PagePart::Place> PagePart::PlaceAt(double x, double y) const {
  if (inOrder_.empty()) return std::nullopt;
  for (PageRow* row : inOrder_) {
    const auto bounds = BoundsIn(*row, rows_);
    if (!bounds) continue;
    if (y > bounds->y + bounds->height && row != inOrder_.back()) continue;
    Place place{row->index, row->row().id, 0};
    auto* field = row->field();
    if (!field || row->isCode()) {
      place.at = y > bounds->y + bounds->height / 2 ? 1 : 0;
      return place;
    }
    if (const auto in = BoundsIn(*field, rows_))
      place.at = field->At(static_cast<int>(x - in->x), static_cast<int>(y - in->y));
    return place;
  }
  return std::nullopt;
}

std::pair<PagePart::Place, PagePart::Place> PagePart::chosen() const {
  const bool turned = head_->index < anchor_->index ||
                      (head_->index == anchor_->index && head_->at < anchor_->at);
  return turned ? std::pair(*head_, *anchor_) : std::pair(*anchor_, *head_);
}

void PagePart::Choose(const Place& from, const Place& to) {
  const bool begins = !anchor_;
  anchor_ = from;
  head_ = to;
  if (begins) {
    // no row's own selection beside it, and the keys come to the page
    rows_.grab_focus();
    for (PageRow* row : inOrder_) {
      if (auto* field = row->field(); field && field->hasSelection()) {
        auto buffer = field->get_buffer();
        buffer->place_cursor(buffer->get_insert()->get_iter());
      }
    }
    DrawTools();
  }
  DrawChosen();
  double top = scroller_.get_vadjustment()->get_value();
  if (auto* row = RowAt(to.index)) {
    if (const auto bounds = BoundsIn(*row, sheet_)) {
      const double seen = scroller_.get_height();
      if (bounds->y + bounds->height > top + seen)
        top = bounds->y + bounds->height - seen;
      if (bounds->y < top) top = bounds->y;
      scroller_.get_vadjustment()->set_value(top);
    }
  }
}

void PagePart::DropChosen() {
  if (!anchor_) return;
  anchor_ = head_ = std::nullopt;
  DrawChosen();
  DrawTools();
}

void PagePart::DrawChosen() {
  for (PageRow* row : inOrder_) {
    if (!anchor_) {
      row->SetChosen(false, 0, 0);
      continue;
    }
    const auto [from, to] = chosen();
    const bool within = row->index >= from.index && row->index <= to.index;
    const int64_t length = row->field() && !row->isCode() ? row->field()->length() : 1;
    const int64_t start = row->index == from.index ? from.at : 0;
    const int64_t end = row->index == to.index ? to.at : length;
    row->SetChosen(within && (end > start || length == 0), start, end);
  }
}

bool PagePart::StepBack() {
  if (!anchor_) return false;
  const Place at = *head_;
  DropChosen();
  if (auto* row = RowAt(at.index); row && row->field()) row->field()->GoTo(at.at);
  return true;
}

void PagePart::PutInPlace(const std::string& text) {
  if (!anchor_ || !editable_) return;
  const auto [from, to] = chosen();
  // if the act is refused all of it stays chosen: only a risen focus drops it
  ActAndGo([from = from, to = to, text](const DocumentDoor::Controller& c) {
    c.editRows(from.id, from.at, to.id, to.at, text);
  });
}

void PagePart::Copy(bool cut) {
  if (!anchor_ || std::exchange(copying_, true)) return;
  const auto [from, to] = chosen();
  door_.copied(
      [from = from, to = to](const DocumentDoor::Controller& c) {
        return c.copyRows(from.id, from.at, to.id, to.at);
      },
      [this, cut, alive = std::weak_ptr<bool>(alive_)](const std::string& text) {
        if (alive.expired()) return;
        copying_ = false;
        // cut takes out only what the clipboard has
        if (CopyText(*this, text) && cut) PutInPlace("");
      });
}

void PagePart::Paste() {
  get_clipboard()->read_text_async(
      [this, clipboard = get_clipboard(),
       alive = std::weak_ptr<bool>(alive_)](const Glib::RefPtr<Gio::AsyncResult>& result) {
        std::string text;
        try {
          text = clipboard->read_text_finish(result).raw();
        } catch (const Glib::Error&) {
          return;  // it holds no text
        }
        if (!alive.expired() && !text.empty()) PutInPlace(text);
      });
}

bool PagePart::Key(guint key, Gdk::ModifierType state) {
  if (!anchor_) return false;
  const bool shift = Has(state, Gdk::ModifierType::SHIFT_MASK);
  if (Has(state, Gdk::ModifierType::CONTROL_MASK)) {
    switch (gdk_keyval_to_lower(key)) {
      case GDK_KEY_c:
        Copy(false);
        return true;
      case GDK_KEY_x:
        if (editable_) Copy(true);
        return true;
      case GDK_KEY_v:
        if (editable_) Paste();
        return true;
      default:
        return false;
    }
  }
  if (key == GDK_KEY_Escape) return StepBack();
  if (key == GDK_KEY_BackSpace || key == GDK_KEY_Delete) {
    PutInPlace("");
    return true;
  }
  if (key == GDK_KEY_Up || key == GDK_KEY_Down || key == GDK_KEY_Left || key == GDK_KEY_Right) {
    const bool down = key == GDK_KEY_Down || key == GDK_KEY_Right;
    if (!shift) return StepBack();
    if (const auto* row = RowAt(head_->index + (down ? 1 : -1))) {
      auto* field = row->field();
      const bool past = down ? row->index > anchor_->index : row->index >= anchor_->index;
      Choose(*anchor_, {row->index, row->row().id,
                        past ? (field && !row->isCode() ? field->length() : 1) : 0});
    }
    return true;
  }
  const std::string letter = IsReturn(key) ? "\n" : LetterOf(key, state);
  if (letter.empty()) return false;
  PutInPlace(letter);
  return true;
}

// ---- the tools ---------------------------------------------------------------------------

void PagePart::MakeTools() {
  using Controller = DocumentDoor::Controller;
  toolLine_.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::NEVER);
  toolLine_.set_hexpand(true);
  auto* both = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
  both->add_css_class("ur-doc-tools");
  both->append(toolBox_);
  both->append(chosenBox_);
  toolLine_.set_child(*both);
  kit::SetAccessibleLabel(toolBox_, T_("file_doc_tools", "Formatting"));

  kind_ = Gtk::make_managed<ChoiceButton>(T_("file_doc_tools", "Formatting"));
  toolBox_.append(*kind_);
  const auto style = [this](const char* kind, const char* icon) {
    auto* button = Gtk::make_managed<Gtk::ToggleButton>();
    button->add_css_class("flat");
    button->set_focus_on_click(false);
    const std::string words = FileStyleWords(kind);
    if (icon) {
      button->set_icon_name(icon);
    } else {
      button->set_label(words);
    }
    button->set_tooltip_text(words);
    kit::SetAccessibleLabel(*button, words);
    button->signal_toggled().connect([this, button, id = std::string(kind)] {
      if (settingTools_) return;
      Act([id, on = button->get_active()](const Controller& c) { c.styleSelection(id, on); });
    });
    toolBox_.append(*button);
    styles_[kind] = button;
  };
  style(urnet::FileMarkBold, "format-text-bold-symbolic");
  style(urnet::FileMarkItalic, "format-text-italic-symbolic");
  style(urnet::FileMarkStrike, "format-text-strikethrough-symbolic");
  style(urnet::FileMarkUnderline, "format-text-underline-symbolic");
  style(urnet::FileMarkCode, nullptr);
  const auto tool = [this](const char* icon, const Glib::ustring& name,
                           std::function<void()> run) {
    auto* button = MakeIconButton(icon, name, std::move(run));
    button->set_focus_on_click(false);
    toolBox_.append(*button);
    return button;
  };
  link_ = tool("insert-link-symbolic", T_("file_doc_style_link", "Link"), [this] { AskLink(); });
  lessDeep_ = tool("format-indent-less-symbolic", T_("file_doc_less_deep", "Outdent"), [this] {
    Act([id = page_.selected_row_id](const Controller& c) { c.indentRow(id, false); });
  });
  deeper_ = tool("format-indent-more-symbolic", T_("file_doc_deeper", "Indent"), [this] {
    Act([id = page_.selected_row_id](const Controller& c) { c.indentRow(id, true); });
  });
  add_ = Gtk::make_managed<ChoiceButton>(T_("file_doc_add", "Add"));
  toolBox_.append(*add_);

  const auto act = [this](const Glib::ustring& name, bool changes, std::function<void()> run) {
    auto* button = MakeButton(ButtonKind::Text, {name, std::move(run)});
    button->set_focus_on_click(false);
    chosenBox_.append(*button);
    if (changes) changing_.push_back(button);
  };
  act(T_("file_doc_cut", "Cut"), true, [this] { Copy(true); });
  act(T_("file_doc_copy", "Copy"), false, [this] { Copy(false); });
  act(T_("file_doc_paste", "Paste"), true, [this] { Paste(); });
  act(T_("file_doc_delete", "Delete"), true, [this] { PutInPlace(""); });
  DrawTools();
}

void PagePart::DrawTools() {
  using Controller = DocumentDoor::Controller;
  toolBox_.set_visible(!anchor_);
  chosenBox_.set_visible(anchor_.has_value());
  for (Gtk::Button* button : changing_) button->set_visible(editable_);
  const int64_t id = page_.selected_row_id;
  toolBox_.set_sensitive(editable_ && page_.selected_row >= 0);

  std::vector<Action> kinds;
  const auto kind = [&](const char* of, int64_t level) {
    const bool on = page_.selected_kind_id == of &&
                    (of != std::string(urnet::FileRowHeading) || page_.selected_level == level);
    kinds.push_back({FileRowWords(of, level),
                     [this, id, of = std::string(of), level] {
                       Act([=](const Controller& c) { c.setRowKind(id, of, level); });
                     },
                     false, true, on});
  };
  kind(urnet::FileRowText, 0);
  for (int64_t level = 1; level <= 3; ++level) kind(urnet::FileRowHeading, level);
  kind(urnet::FileRowBullet, 0);
  kind(urnet::FileRowNumber, 0);
  kind(urnet::FileRowCheck, 0);
  if (codes_) kind(urnet::FileRowCode, 0);
  kind_->Show(FileRowWords(page_.selected_kind_id, page_.selected_level), kinds);

  const auto& on = ValuesOf(page_.style_ids);
  settingTools_ = true;
  for (const auto& [style, button] : styles_)
    button->set_active(std::find(on.begin(), on.end(), style) != on.end());
  settingTools_ = false;
  styles_[urnet::FileMarkUnderline]->set_visible(page_.can_underline);
  styles_[urnet::FileMarkCode]->set_visible(codes_);
  lessDeep_->set_sensitive(page_.can_outdent);
  deeper_->set_sensitive(page_.can_indent);

  std::vector<Action> adds;
  for (const char* of : {urnet::FileRowTable, urnet::FileRowLine}) {
    adds.push_back({FileRowWords(of, 0), [this, id, of = std::string(of)] {
                      ActAndGo([=](const Controller& c) { c.addRow(id, of, 0); });
                    }});
  }
  add_->Show(T_("file_doc_add", "Add"), adds);
}

void PagePart::AskLink() {
  using Controller = DocumentDoor::Controller;
  if (!editable_ || page_.selected_row < 0) return;
  TextAsk ask;
  ask.title = T_("file_doc_style_link", "Link");
  ask.name = T_("file_doc_link_address", "Address");
  ask.text = page_.selected_link;
  ask.act = T_("save", "Save");
  if (!page_.selected_link.empty())
    ask.other = Action{T_("remove", "Remove"),
                       [this, alive = std::weak_ptr<bool>(alive_)] {
                         if (alive.expired()) return;
                         Act([](const Controller& c) { c.linkSelection(""); });
                       },
                       true};
  AskText(*this, ask, [this, alive = std::weak_ptr<bool>(alive_)](const std::string& address) {
    if (alive.expired()) return;
    Act([address](const Controller& c) { c.linkSelection(address); });
  });
}

}  // namespace urnw::sidecar::bot
