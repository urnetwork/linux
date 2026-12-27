// What the parts of a document (DocumentView.hpp) share: the way to the sdk's file editor,
// a text that takes marks, a menu where the pointer is, and the words. A part draws rows,
// cells and marks, and tells what the person did. It holds no copy of a file, and what may
// be done to one is the sdk's word. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/Kit.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/files/FileText.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

void EnsureDocumentCss();

using FileBytes = std::vector<uint8_t>;

// Everything goes to the sdk on one worker, in the order that it was asked in. An answer
// comes back on the main loop with the view of the same moment, and with how many acts had
// run: an answer from before the last one says nothing about what the person did since.
struct DocumentDoor {
  using Controller = urnet::FileEditorViewController;
  using View = urnet::FileEditorView;

  std::function<void(std::function<void(const Controller&)>)> act;
  std::function<int64_t()> acts;  // how many were asked for
  std::function<void(int64_t from, int64_t count,
                     std::function<void(const urnet::FilePageRowList&, const View&, int64_t acts)>)>
      rows;
  std::function<void(int64_t from, int64_t count, int64_t fromColumn, int64_t columnCount,
                     std::function<void(const urnet::FileGridRowList&, const View&, int64_t acts)>)>
      cells;
  // the file as it is with the person's changes, and a picture in it
  std::function<void(std::function<void(const FileBytes&)>)> file;
  std::function<void(const std::string& key, std::function<void(const FileBytes&)>)> picture;
  // a text for the clipboard
  std::function<void(std::function<std::string(const Controller&)>,
                     std::function<void(const std::string&)>)>
      copied;
};

// Where a widget stands in one that holds it. None while it isn't shown.
struct Bounds {
  double x = 0;
  double y = 0;
  double width = 0;
  double height = 0;
};
std::optional<Bounds> BoundsIn(Gtk::Widget& widget, const Gtk::Widget& holder);

// Null for what can't be read as a picture.
Glib::RefPtr<Gdk::Texture> TextureOf(const FileBytes& content);

// The actions as a menu at a place of `over`, until it is left.
void OpenMenuAt(Gtk::Widget& over, double x, double y, const std::vector<Action>& actions);

// A button that says one of several and opens them all.
class ChoiceButton : public Gtk::MenuButton {
 public:
  explicit ChoiceButton(const Glib::ustring& name);
  void Show(const Glib::ustring& label, const std::vector<Action>& actions);

 private:
  const Glib::ustring name_;
  std::string shown_;
};

// Asks before an address in a file is opened, with all of it to read.
void AskFileLink(Gtk::Widget& over, const std::string& target);

// One text to ask for. `run` hears it, also an empty one where `mayBeEmpty`.
struct TextAsk {
  Glib::ustring title;
  Glib::ustring name;
  std::string text;
  Glib::ustring act;
  bool mayBeEmpty = false;
  std::optional<Action> other;  // beside it: Remove
};
void AskText(Gtk::Widget& over, const TextAsk& ask, std::function<void(const std::string&)> run);

// ---- a text with marks -----------------------------------------------------------------

// One row's text, or one cell's. What is typed is told at once, in UTF-16.
class MarkedField : public Gtk::TextView {
 public:
  struct Acts {
    std::function<void(int64_t start, int64_t end, const std::string& text)> edit;
    // the cursor or the selection moved, by the person or as the text was entered
    std::function<void(int64_t start, int64_t end)> moved;
    std::function<void(const std::string& target)> link;
    // before the field takes it; true for one that is done with
    std::function<bool(guint key, Gdk::ModifierType state)> key;
    std::function<void(const std::string& key, std::function<void(const FileBytes&)>)> picture;
  };
  explicit MarkedField(Acts acts);
  ~MarkedField() override;

  // Only what differs from what stands here is put in its place.
  void Take(const std::string& text, const std::optional<urnet::FileMarkList>& marks);
  void GoTo(int64_t at);
  void Mark(int64_t start, int64_t end);  // a match, brought into view
  // The part of a selection over several rows that is in this one; both 0 for none.
  void SetChosen(int64_t start, int64_t end);

  int64_t cursor() const;
  int64_t length() const;
  bool hasSelection() const;
  std::string text() const;
  int64_t At(int x, int y);  // of a place in this widget
  // Whether the cursor stands in the first line as it is wrapped, or in the last.
  bool inFirstLine();
  bool inLastLine();

 private:
  Glib::RefPtr<Gtk::TextTag> TagOf(const std::string& kind);
  void DrawMarks(const std::optional<urnet::FileMarkList>& marks);
  void Moved();

  const Acts acts_;
  FileTyping typing_;
  bool taking_ = false;
  std::vector<urnet::FileMark> links_;
  std::string marksShown_;
  sigc::connection moving_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

// ---- words -----------------------------------------------------------------------------

std::string FileReadOnlyWords(const std::string& id);
std::string FileRefusedWords(const std::string& id);
std::string FileKeptWords(const std::string& id);
// "Also in this file, unchanged: charts, comments"
std::string FileKeptLine(const std::vector<std::string>& ids);
std::string FileRowWords(const std::string& kind, int64_t level);
std::string FileStyleWords(const std::string& kind);
// A color by its place in the sdk's list, and a width.
std::string FileColorWords(size_t at);
std::string FileWidthWords(size_t at);
std::string FileMarkWords(const std::string& kind);

}  // namespace urnw::sidecar::bot
