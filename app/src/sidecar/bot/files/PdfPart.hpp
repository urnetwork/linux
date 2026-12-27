// A PDF file (the paper's section 6): its pages as the system's own web view draws them,
// where there is one, and beside them the form, notes and drawings. A note and a signature
// are put on a page in a sheet that shows that page's outline and its fields. Where the pages
// can't be drawn, the form still stands. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/files/DocumentParts.hpp"

namespace urnw::sidecar::bot {

struct PagePoint {
  double x = 0;
  double y = 0;
};

// The outline of one page, with its fields and what was put on it, in points of the page.
class PageOutline : public Gtk::DrawingArea {
 public:
  explicit PageOutline(std::function<void(PagePoint at)> pressed);
  void Show(const urnet::FilePdf& pdf, int64_t page);
  // A drawing over it: its strokes, at a place and a size.
  void SetDrawing(std::vector<std::vector<PagePoint>> strokes, const std::string& color,
                  double width);
  PagePoint size() const { return size_; }

 private:
  double scale() const;
  PagePoint origin() const;
  void Draw(const Cairo::RefPtr<Cairo::Context>& cr);

  const std::function<void(PagePoint)> pressed_;
  PagePoint size_{595, 842};
  std::vector<urnet::FilePdfField> fields_;
  std::vector<urnet::FilePdfAdded> added_;
  std::vector<std::vector<PagePoint>> strokes_;
  std::string color_;
  double width_ = 1;
};

class PdfPart : public Gtk::Box {
 public:
  explicit PdfPart(DocumentDoor door);
  ~PdfPart() override;

  void Show(const urnet::FileEditorView& view);
  void Clear();
  // Another file's name, for a screen reader.
  void SetName(const std::string& name);
  bool StepBack();
  Gtk::Widget& tools() { return toolLine_; }

 private:
  struct Field {
    std::string key;
    Gtk::Entry* line = nullptr;
    Gtk::TextView* lines = nullptr;
    Gtk::CheckButton* check = nullptr;
    ChoiceButton* choice = nullptr;
  };

  void Act(std::function<void(const DocumentDoor::Controller&)> act);
  void ReadFile();
  void DrawForm();
  void DrawAdded();
  void PaintWords();
  void Fill(const std::string& name, const std::string& text);
  void AskNote();
  void AskSign();

  const DocumentDoor door_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  urnet::FilePdf pdf_;
  bool editable_ = false;
  int64_t fileRevision_ = -1;
  std::string painted_;  // the words that were painted last
  std::string shape_;    // of the form that is drawn
  bool setting_ = false;

  Gtk::Box line_{Gtk::Orientation::HORIZONTAL, 12};
  Gtk::Widget* pages_ = nullptr;  // the web view, null without one
  Gtk::ScrolledWindow side_;
  Gtk::Box sideBox_{Gtk::Orientation::VERTICAL, 12};
  Gtk::Box form_{Gtk::Orientation::VERTICAL, 12};
  std::vector<Field> fields_;
  Gtk::Label* addedTitle_ = nullptr;
  KeyedGroup added_;
  Gtk::ScrolledWindow toolLine_;
  Gtk::Box toolBox_{Gtk::Orientation::HORIZONTAL, 4};
  Gtk::ToggleButton* fill_ = nullptr;
  Gtk::Button* note_ = nullptr;
  Gtk::Button* sign_ = nullptr;
  Gtk::Label* found_ = nullptr;  // the page that Find went to
  bool folded_ = false;
};

// `words` black on nothing, as a PNG file. Empty where it can't be painted.
FileBytes PaintedWords(Gtk::Widget& by, const urnet::FileWords& words);

}  // namespace urnw::sidecar::bot
