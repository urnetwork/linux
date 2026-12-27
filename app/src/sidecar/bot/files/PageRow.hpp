// One row of a page (PagePart.hpp): a text with what stands before it, a table, a picture,
// a rule, or a part that stays in the file unseen.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <functional>
#include <string>
#include <vector>

#include "sidecar/bot/files/DocumentParts.hpp"

namespace urnw::sidecar::bot {

class PageRow : public Gtk::Box {
 public:
  // `row` and `column` are of a table's cell, -1 outside of one.
  struct Acts {
    std::function<void(int64_t row, int64_t column, int64_t start, int64_t end,
                       const std::string& text)>
        edit;
    std::function<void(int64_t row, int64_t column, int64_t start, int64_t end)> moved;
    std::function<void(bool on)> check;
    std::function<void(int64_t row, bool add)> tableRow;
    std::function<void(int64_t column, bool add)> tableColumn;
    std::function<void()> remove;
    std::function<void(const std::string& target)> link;
    std::function<void(const std::string& key, std::function<void(const FileBytes&)>)> picture;
    std::function<bool(guint key, Gdk::ModifierType state)> key;  // in the row's own text
  };
  explicit PageRow(Acts acts);

  void Show(const urnet::FilePageRow& row, bool editable);
  const urnet::FilePageRow& row() const { return row_; }
  // Its own text, null for a row that is taken whole.
  MarkedField* field() const { return isText_ ? field_ : nullptr; }
  MarkedField* cell(int64_t row, int64_t column) const;
  bool isCode() const;
  // The part of a selection over rows in it, or none.
  void SetChosen(bool chosen, int64_t start, int64_t end);

  int64_t index = 0;  // where it stands in the page

 private:
  void MakeRow(const std::string& kind);
  void DrawText(bool editable);
  void DrawTable(bool editable);
  void DrawPicture();
  void OpenCellMenu(Gtk::Widget& over, double x, double y, int64_t row, int64_t column);

  struct Cell {
    int64_t row = 0;
    int64_t column = 0;
    MarkedField* field = nullptr;
  };

  const Acts acts_;
  urnet::FilePageRow row_;
  std::string kind_;
  std::string shape_;  // of the table that is drawn
  std::string pictureShown_;
  bool isText_ = false;
  bool setting_ = false;
  Gtk::Box quotes_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Label* label_ = nullptr;
  Gtk::CheckButton* check_ = nullptr;
  Gtk::Label* language_ = nullptr;
  MarkedField* field_ = nullptr;
  Gtk::Grid* table_ = nullptr;
  std::vector<Cell> cells_;
  Gtk::Picture* picture_ = nullptr;
  Gtk::Label* words_ = nullptr;
  Gtk::Button* address_ = nullptr;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace urnw::sidecar::bot
