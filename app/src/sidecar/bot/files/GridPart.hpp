// A table or a workbook (the paper's section 4): the chosen cell's line over a grid that is
// drawn from the cells in sight, and the sheets at the foot. What a cell says, where a move
// ends and what a sum gives is the sdk's. A sheet lies from the left in every language.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "sidecar/bot/files/DocumentParts.hpp"

namespace urnw::sidecar::bot {

class GridPart : public Gtk::Box {
 public:
  explicit GridPart(DocumentDoor door);

  void Show(const urnet::FileEditorView& view);
  void Clear();
  // Writes what stands in an open cell, before the page is left or saved.
  void Flush();
  bool StepBack();

 private:
  struct Hit {
    int64_t row = -1;  // -1 on a column's name, and the other way round
    int64_t column = -1;
  };
  // The chosen cells, from the sdk's own to where the person drew.
  struct Range {
    int64_t row = 0;
    int64_t column = 0;
    int64_t rows = 1;
    int64_t columns = 1;
  };

  void Read();
  void Take(const urnet::FileGridRowList& rows, const urnet::FileEditorView& view);
  void Act(std::function<void(const DocumentDoor::Controller&)> act);

  // ---- where things are, in pixels of the drawing
  void Measure();
  int64_t frozenRows() const;
  int64_t frozenColumns() const;
  double ColumnLeft(int64_t column) const;
  double RowTop(int64_t row) const;
  int64_t firstRow() const;
  Hit HitAt(double x, double y) const;
  Range range() const;
  void BringIn(int64_t row, int64_t column);

  void Draw(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height);
  void DrawCells(const Cairo::RefPtr<Cairo::Context>& cr, int64_t fromRow, int64_t toRow,
                 int64_t fromColumn, int64_t toColumn);
  void DrawText(const Cairo::RefPtr<Cairo::Context>& cr, const std::string& text, double x,
                double y, double width, double height, const std::string& align, bool bold,
                bool italic);

  // ---- writing
  void Open(const std::optional<std::string>& typed);  // in the cell itself
  void PlaceEntry();
  void Write(const std::string& text, const char* move);
  void Leave();
  bool Key(guint key, Gdk::ModifierType state);
  bool EntryKey(Gtk::Entry& entry, guint key, Gdk::ModifierType state);
  void Copy(bool cut);
  void Paste();
  void ClearChosen();
  void OpenMenu(const Hit& hit, double x, double y);
  void DrawSheets();
  void AskSheetName(int64_t sheet, const std::string& name);

  const DocumentDoor door_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  urnet::FileGrid grid_;
  bool editable_ = false;
  std::map<std::pair<int64_t, int64_t>, urnet::FileGridCell> cells_;
  std::set<int64_t> hidden_;  // rows
  std::vector<double> lefts_;  // of the columns, and the end
  double rowHeight_ = 28;
  double nameWidth_ = 48;
  bool reading_ = false;
  bool again_ = false;
  bool goes_ = false;  // a move that the sdk hasn't answered
  std::string typed_;  // what was typed until then
  int64_t toRow_ = 0;  // the other corner of the chosen cells
  int64_t toColumn_ = 0;
  std::string cell_;
  int64_t found_ = -1;
  std::string sheets_;

  Gtk::Label name_;
  Gtk::Entry line_;
  Gtk::Label* result_ = nullptr;
  Gtk::Label* old_ = nullptr;
  Gtk::Overlay over_;
  Gtk::DrawingArea area_;
  Gtk::Entry inCell_;
  bool isOpen_ = false;
  bool settingLine_ = false;
  bool lineTyped_ = false;
  Glib::RefPtr<Gtk::Adjustment> across_ = Gtk::Adjustment::create(0, 0, 1);
  Glib::RefPtr<Gtk::Adjustment> down_ = Gtk::Adjustment::create(0, 0, 1);
  Gtk::ScrolledWindow sheetLine_;
  Gtk::Box sheetBox_{Gtk::Orientation::HORIZONTAL, 4};
};

}  // namespace urnw::sidecar::bot
