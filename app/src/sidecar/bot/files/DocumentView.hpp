// A file that is more than plain text, between the bar and the foot of the file screen
// (T44): why it can only be read, its copy in another app, what an act was refused for, and
// the document itself as the sdk says to draw it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <functional>
#include <memory>
#include <string>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/files/DocumentParts.hpp"

namespace urnw::sidecar::bot {

class GridPart;
class PagePart;
class PdfPart;
class PicturePart;

// The folder that copies for other apps are made in, for this person alone. "" for none.
std::string ElsewhereFolder();

class DocumentView : public Gtk::Box {
 public:
  explicit DocumentView(DocumentDoor door);
  ~DocumentView() override;

  // Whether the sdk draws this file as more than its text.
  static bool Draws(const urnet::FileEditorView& view);
  void Show(const urnet::FileEditorView& view, const std::string& name);
  // What is still typed goes to the sdk, before the page is left or the file is saved.
  void Flush();
  // Out of what is begun in it: a selection, a cell, a tool.
  bool StepBack();
  // The tools of what is drawn, for the line over it. Null where it has none.
  Gtk::Widget* tools();

 private:
  void DrawLines(const urnet::FileEditorView& view);
  void DrawFacts(const urnet::FileEditorView& view, const std::string& name);
  void Refuse(const urnet::FileDocument& document);
  void HandOver(const std::string& path);

  const DocumentDoor door_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::string path_;  // the file that is drawn
  std::string shows_;
  Gtk::Label* readOnly_ = nullptr;
  KeyedGroup elsewhere_;
  Gtk::Label* refused_ = nullptr;
  std::string refusedId_;
  int64_t refusedAt_ = -1;
  sigc::connection refusing_;
  Gtk::Stack body_;
  PagePart* page_ = nullptr;
  GridPart* grid_ = nullptr;
  PicturePart* picture_ = nullptr;
  PdfPart* pdf_ = nullptr;
  KeyedGroup facts_;
  Gtk::Label* kept_ = nullptr;
  std::string handed_;  // the copy that another app has
  Gtk::Label* noApp_ = nullptr;
  sigc::connection front_;
};

}  // namespace urnw::sidecar::bot
