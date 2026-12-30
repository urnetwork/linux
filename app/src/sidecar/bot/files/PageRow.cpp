// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/PageRow.hpp"

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr int kIndent = 24;
constexpr int kPageWidth = 720;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// What the widgets of a row are made for: the kinds that are a line of text share theirs,
// so a field keeps the keyboard as the person makes a heading of it.
std::string MadeFor(const std::string& kind) {
  if (kind == urnet::FileRowText || kind == urnet::FileRowHeading ||
      kind == urnet::FileRowBullet || kind == urnet::FileRowNumber || kind == urnet::FileRowCheck)
    return urnet::FileRowText;
  if (kind == urnet::FileRowSource) return urnet::FileRowCode;
  return kind;
}

}  // namespace

PageRow::PageRow(Acts acts) : Gtk::Box(Gtk::Orientation::HORIZONTAL, 8), acts_(std::move(acts)) {
  append(quotes_);
}

bool PageRow::isCode() const { return MadeFor(row_.kind_id) == urnet::FileRowCode; }

MarkedField* PageRow::cell(int64_t row, int64_t column) const {
  for (const Cell& each : cells_) {
    if (each.row == row && each.column == column) return each.field;
  }
  return nullptr;
}

void PageRow::MakeRow(const std::string& kind) {
  if (kind == kind_) return;
  kind_ = kind;
  while (auto* child = get_last_child()) {
    if (child == &quotes_) break;
    remove(*child);
  }
  label_ = language_ = words_ = nullptr;
  check_ = nullptr;
  field_ = nullptr;
  table_ = nullptr;
  picture_ = nullptr;
  address_ = nullptr;
  cells_.clear();
  shape_.clear();
  pictureShown_.clear();
  isText_ = kind == urnet::FileRowText || kind == urnet::FileRowCode;

  if (isText_) {
    label_ = Gtk::make_managed<Gtk::Label>();
    label_->add_css_class("ur-sc-body");
    label_->set_valign(Gtk::Align::START);
    append(*label_);
    check_ = Gtk::make_managed<Gtk::CheckButton>();
    check_->set_valign(Gtk::Align::START);
    check_->signal_toggled().connect([this] {
      if (!setting_) acts_.check(check_->get_active());
    });
    append(*check_);
    MarkedField::Acts acts;
    acts.edit = [this](int64_t start, int64_t end, const std::string& text) {
      acts_.edit(-1, -1, start, end, text);
    };
    acts.moved = [this](int64_t start, int64_t end) { acts_.moved(-1, -1, start, end); };
    acts.link = acts_.link;
    acts.picture = acts_.picture;
    acts.key = acts_.key;
    field_ = Gtk::make_managed<MarkedField>(std::move(acts));
    if (kind == urnet::FileRowText) {
      append(*field_);
      return;
    }
    // code keeps its lines, and is read sideways
    field_->set_monospace(true);
    field_->set_wrap_mode(Gtk::WrapMode::NONE);
    auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    box->set_hexpand(true);
    language_ = MakeWords({}, "ur-sc-detail");
    language_->set_xalign(1);
    box->append(*language_);
    auto* wide = Gtk::make_managed<Gtk::ScrolledWindow>();
    wide->set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::NEVER);
    wide->set_child(*field_);
    box->append(*wide);
    append(*box);
    return;
  }
  if (kind == urnet::FileRowTable) {
    auto* wide = Gtk::make_managed<Gtk::ScrolledWindow>();
    wide->set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::NEVER);
    wide->set_hexpand(true);
    table_ = Gtk::make_managed<Gtk::Grid>();
    wide->set_child(*table_);
    append(*wide);
    return;
  }
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  box->set_hexpand(true);
  append(*box);
  if (kind == urnet::FileRowLine) {
    auto* rule = Gtk::make_managed<Gtk::Separator>();
    rule->set_margin_top(12);
    rule->set_margin_bottom(12);
    box->append(*rule);
  } else if (kind == urnet::FileRowPicture) {
    picture_ = Gtk::make_managed<Gtk::Picture>();
    picture_->set_can_shrink(true);
    picture_->set_halign(Gtk::Align::START);
    box->append(*picture_);
    words_ = MakeWords({}, "ur-sc-detail");
    box->append(*words_);
    // one that isn't in the file is never loaded: its address is there to open
    address_ = MakeButton(ButtonKind::Text, {{}, [this] { acts_.link(row_.target); }});
    address_->set_halign(Gtk::Align::START);
    WrapButton(*address_);
    box->append(*address_);
  } else {
    words_ = MakeWords({}, "ur-sc-detail");
    box->append(*words_);
  }
  if (kind == urnet::FileRowKept) return;
  // a picture and a rule go by a second click
  auto second = Gtk::GestureClick::create();
  second->set_button(GDK_BUTTON_SECONDARY);
  second->signal_pressed().connect([this](int, double x, double y) {
    if (row_.can_edit)
      OpenMenuAt(*this, x, y, {{T_("file_doc_delete", "Delete"), acts_.remove, true}});
  });
  box->add_controller(second);
}

void PageRow::Show(const urnet::FilePageRow& row, bool editable) {
  const bool same = row_.id == row.id && row_.revision == row.revision && !kind_.empty();
  const bool canEdit = editable && row.can_edit;
  row_ = row;
  MakeRow(MadeFor(row.kind_id));
  if (field_) field_->set_editable(canEdit);
  if (check_) check_->set_sensitive(canEdit);
  if (same) {
    for (const Cell& cell : cells_) cell.field->set_editable(canEdit);
    return;
  }
  while (auto* child = quotes_.get_first_child()) quotes_.remove(*child);
  for (int64_t i = 0; i < std::min<int64_t>(row.quote, 8); ++i) {
    auto* line = Gtk::make_managed<Gtk::Box>();
    line->add_css_class("ur-doc-quote");
    quotes_.append(*line);
  }
  quotes_.set_visible(row.quote > 0);
  set_margin_start(static_cast<int>(std::min<int64_t>(row.indent, 12)) * kIndent);
  if (isText_) DrawText(canEdit);
  if (table_) DrawTable(canEdit);
  if (picture_) DrawPicture();
  if (row.kind_id == urnet::FileRowKept) SetWords(*words_, FileKeptWords(row.kept_id));
}

void PageRow::DrawText(bool) {
  const std::string& kind = row_.kind_id;
  const bool numbered = kind == urnet::FileRowNumber;
  label_->set_visible(numbered || kind == urnet::FileRowBullet);
  label_->set_text(numbered ? Shown(row_.label) : "\u2022");
  check_->set_visible(kind == urnet::FileRowCheck);
  setting_ = true;
  check_->set_active(row_.is_checked);
  setting_ = false;
  kit::SetAccessibleLabel(*check_, Shown(row_.text));
  for (int level = 1; level <= 6; ++level) field_->remove_css_class("ur-doc-h" + std::to_string(level));
  if (kind == urnet::FileRowHeading)
    field_->add_css_class("ur-doc-h" + std::to_string(std::clamp<int64_t>(row_.level, 1, 6)));
  kit::SetAccessibleLabel(*field_, FileRowWords(kind, row_.level));
  field_->set_justification(row_.align_id == "center"  ? Gtk::Justification::CENTER
                            : row_.align_id == "right" ? Gtk::Justification::RIGHT
                                                       : Gtk::Justification::LEFT);
  if (language_) {
    const bool code = kind == urnet::FileRowCode;
    SetWords(*language_, Shown(row_.language));
    language_->set_visible(code && !row_.language.empty());
    auto* box = language_->get_parent();
    if (code) {
      box->add_css_class("ur-doc-code");
      field_->remove_css_class("ur-bot-muted");
    } else {
      box->remove_css_class("ur-doc-code");
      field_->add_css_class("ur-bot-muted");
    }
  }
  field_->Take(row_.text, row_.marks);
}

void PageRow::DrawTable(bool editable) {
  const auto& cells = ValuesOf(row_.cells);
  std::string shape;
  for (const auto& cell : cells)
    shape += std::to_string(cell.row) + "," + std::to_string(cell.column) + "," +
             std::to_string(cell.column_count) + ";";
  if (shape != shape_) {
    shape_ = shape;
    cells_.clear();
    while (auto* child = table_->get_first_child()) table_->remove(*child);
    for (const auto& cell : cells) {
      if (cell.column_count <= 0) continue;  // another stands over it
      MarkedField::Acts acts;
      acts.edit = [this, at = cell.row, column = cell.column](int64_t start, int64_t end,
                                                               const std::string& text) {
        acts_.edit(at, column, start, end, text);
      };
      acts.moved = [this, at = cell.row, column = cell.column](int64_t start, int64_t end) {
        acts_.moved(at, column, start, end);
      };
      acts.link = acts_.link;
      acts.picture = acts_.picture;
      auto* field = Gtk::make_managed<MarkedField>(std::move(acts));
      field->add_css_class("ur-doc-cell");
      field->set_size_request(80, -1);
      auto second = Gtk::GestureClick::create();
      second->set_button(GDK_BUTTON_SECONDARY);
      second->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
      second->signal_pressed().connect(
          [this, field, at = cell.row, column = cell.column](int, double x, double y) {
            OpenCellMenu(*field, x, y, at, column);
          });
      field->add_controller(second);
      table_->attach(*field, static_cast<int>(cell.column), static_cast<int>(cell.row),
                     static_cast<int>(cell.column_count), 1);
      cells_.push_back({cell.row, cell.column, field});
    }
  }
  for (const auto& cell : cells) {
    auto* field = this->cell(cell.row, cell.column);
    if (!field) continue;
    field->set_editable(editable && cell.can_edit);
    field->Take(cell.text, cell.marks);
  }
}

void PageRow::OpenCellMenu(Gtk::Widget& over, double x, double y, int64_t row, int64_t column) {
  if (!row_.can_edit) return;
  OpenMenuAt(over, x, y,
             {{T_("file_doc_row_above", "Insert row above"), [this, row] { acts_.tableRow(row, true); }},
              {T_("file_doc_row_below", "Insert row below"), [this, row] { acts_.tableRow(row + 1, true); }},
              {T_("file_doc_row_remove", "Delete row"), [this, row] { acts_.tableRow(row, false); }},
              {T_("file_doc_column_before",
                  "Insert column before"), [this, column] { acts_.tableColumn(column, true); }},
              {T_("file_doc_column_after",
                  "Insert column after"), [this, column] { acts_.tableColumn(column + 1, true); }},
              {T_("file_doc_column_remove", "Delete column"), [this, column] { acts_.tableColumn(column, false); }}});
}

void PageRow::DrawPicture() {
  const std::string words = Shown(row_.words);
  SetWords(*words_, words);
  words_->set_visible(!words.empty());
  const bool outside = row_.picture_key.empty();
  address_->set_visible(outside && !row_.target.empty());
  address_->set_label(Shown(row_.target));
  picture_->set_visible(!outside);
  kit::SetAccessibleLabel(*picture_, words.empty() ? T_("file_doc_row_picture", "Picture") : words);
  if (outside || pictureShown_ == row_.picture_key) return;
  pictureShown_ = row_.picture_key;
  picture_->set_paintable({});
  acts_.picture(row_.picture_key, [this, key = row_.picture_key,
                                   alive = std::weak_ptr<bool>(alive_)](const FileBytes& content) {
    if (alive.expired() || !picture_ || pictureShown_ != key) return;
    const auto texture = TextureOf(content);
    if (!texture) return;
    // its own size, and never wider than the page
    const int width = row_.width > 0 ? static_cast<int>(std::min<int64_t>(row_.width, kPageWidth))
                                     : std::min(texture->get_width(), kPageWidth);
    picture_->set_size_request(
        width, texture->get_width() > 0 ? width * texture->get_height() / texture->get_width() : -1);
    picture_->set_paintable(texture);
  });
}

void PageRow::SetChosen(bool chosen, int64_t start, int64_t end) {
  if (auto* text = field(); text && !isCode()) {
    text->SetChosen(chosen ? start : 0, chosen ? end : 0);
  } else if (chosen) {
    add_css_class("ur-doc-chosen");
  } else {
    remove_css_class("ur-doc-chosen");
  }
}

}  // namespace urnw::sidecar::bot
