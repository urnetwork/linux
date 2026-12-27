// A picture (the paper's section 5): the file's own, turned, cut and drawn on as the sdk
// says, and the tools to do it. The pixels are changed by the sdk as it saves.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/bot/files/DocumentParts.hpp"

namespace urnw::sidecar::bot {

class PicturePart : public Gtk::Box {
 public:
  explicit PicturePart(DocumentDoor door);

  void Show(const urnet::FileEditorView& view);
  void Clear();
  bool StepBack();
  Gtk::Widget& tools() { return toolLine_; }

 private:
  struct Point {
    double x = 0;
    double y = 0;
  };

  void Act(std::function<void(const DocumentDoor::Controller&)> act);
  void ReadFile();
  void SetTool(const std::string& tool);
  void DrawTools();
  void Zoom(double by, double x, double y);
  double scale() const;
  Point origin() const;  // of the picture in the drawing
  Point InPicture(double x, double y) const;

  void Draw(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height);
  // The picture without its marks, in its own pixels as it is shown.
  void DrawPixels(const Cairo::RefPtr<Cairo::Context>& cr);
  void DrawMark(const Cairo::RefPtr<Cairo::Context>& cr, const std::string& kind,
                const std::string& color, double width, const std::vector<Point>& points);
  void Finish();  // what was drawn is told

  const DocumentDoor door_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  urnet::FilePicture picture_;
  bool editable_ = false;
  int64_t fileRevision_ = -1;
  Glib::RefPtr<Gdk::Pixbuf> pixels_;
  bool unread_ = false;

  std::string tool_;  // a FilePicture value, "crop" or ""
  size_t color_ = 0;
  size_t width_ = 1;
  std::vector<Point> drawn_;
  std::optional<std::pair<Point, Point>> cut_;
  double zoom_ = 1;
  Point moved_;
  Point movedFrom_;
  double zoomedFrom_ = 1;

  Gtk::DrawingArea area_;
  Gtk::Label* location_ = nullptr;
  Gtk::Label* blurs_ = nullptr;
  Gtk::ScrolledWindow toolLine_;
  Gtk::Box toolBox_{Gtk::Orientation::HORIZONTAL, 4};
  std::map<std::string, Gtk::ToggleButton*> toolButtons_;
  std::vector<Gtk::Button*> turns_;
  ChoiceButton* colors_ = nullptr;
  ChoiceButton* widths_ = nullptr;
  Gtk::Button* cancel_ = nullptr;
  Gtk::Button* done_ = nullptr;
  bool settingTools_ = false;
};

// Reads a picture upright, by its own orientation. Null for what this system can't read.
Glib::RefPtr<Gdk::Pixbuf> UprightOf(const FileBytes& content);

}  // namespace urnw::sidecar::bot
