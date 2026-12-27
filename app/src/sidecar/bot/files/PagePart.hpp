// A file as a readable page: Markdown and documents, one row under the other, each a text
// of its own (the paper's sections 2 and 3). Rows are read as they come near, and an act
// answers with the row to write on in. A selection over several rows is the page's own.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/AfterPaint.hpp"
#include "sidecar/bot/files/DocumentParts.hpp"

namespace urnw::sidecar::bot {

class PageRow;

class PagePart : public Gtk::Box {
 public:
  explicit PagePart(DocumentDoor door);
  ~PagePart() override;

  // Another moment of the file, or another file.
  void Show(const urnet::FileEditorView& view);
  void Clear();
  // Out of a selection over rows. False where there is none.
  bool StepBack();
  Gtk::Widget& tools() { return toolLine_; }

 private:
  friend class PageRow;
  // A place in the page: a row, and in its text in UTF-16.
  struct Place {
    int64_t index = 0;
    int64_t id = 0;
    int64_t at = 0;
  };

  void Read();
  void Take(const urnet::FilePageRowList& rows, const urnet::FileEditorView& view, int64_t acts);
  void Follow(const urnet::FileEditorView& view);
  void FitWindow();
  void Act(std::function<void(const DocumentDoor::Controller&)> act);
  // One after which the person writes on in the row that the sdk names.
  void ActAndGo(std::function<void(const DocumentDoor::Controller&)> act);
  void Selected(int64_t id, int64_t row, int64_t column, int64_t start, int64_t end);

  PageRow* RowAt(int64_t index) const;
  bool RowKey(PageRow& row, guint key, Gdk::ModifierType state);
  // Another row's text, from the end or the start of this one.
  bool GoFrom(int64_t index, bool down);

  void MakeTools();
  void DrawTools();
  void AskLink();

  // ---- over rows
  std::optional<Place> PlaceAt(double x, double y) const;
  std::pair<Place, Place> chosen() const;  // the earlier one first
  void Choose(const Place& from, const Place& to);
  void DropChosen();
  void DrawChosen();
  void PutInPlace(const std::string& text);
  void Copy(bool cut);
  void Paste();
  bool Key(guint key, Gdk::ModifierType state);
  bool HeldKey(guint key, Gdk::ModifierType state);

  const DocumentDoor door_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);

  Gtk::ScrolledWindow scroller_;
  Gtk::Box sheet_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box above_;  // as high as the rows that aren't there, about
  Gtk::Box rows_{Gtk::Orientation::VERTICAL, 4};
  Gtk::Box below_;
  std::map<int64_t, PageRow*> byId_;
  std::vector<PageRow*> inOrder_;
  int64_t from_ = 0;
  int64_t count_ = 0;
  int64_t wantFrom_ = 0;
  bool reading_ = false;
  bool again_ = false;
  bool editable_ = false;
  bool codes_ = false;  // Markdown has code
  urnet::FilePage page_;
  int64_t focused_ = -1;  // the FocusRevision that was followed
  int64_t found_ = -1;
  std::optional<urnet::FileFound> toFind_;
  bool goes_ = false;     // an act decides where the person writes on
  std::string typed_;     // what was typed until then
  AfterPaint settling_;

  std::optional<Place> anchor_;
  std::optional<Place> head_;
  std::optional<Place> pressed_;
  bool copying_ = false;

  Gtk::ScrolledWindow toolLine_;
  Gtk::Box toolBox_{Gtk::Orientation::HORIZONTAL, 4};
  Gtk::Box chosenBox_{Gtk::Orientation::HORIZONTAL, 4};
  ChoiceButton* kind_ = nullptr;
  std::map<std::string, Gtk::ToggleButton*> styles_;
  Gtk::Button* link_ = nullptr;
  Gtk::Button* lessDeep_ = nullptr;
  Gtk::Button* deeper_ = nullptr;
  ChoiceButton* add_ = nullptr;
  std::vector<Gtk::Button*> changing_;
  bool settingTools_ = false;
};

}  // namespace urnw::sidecar::bot
