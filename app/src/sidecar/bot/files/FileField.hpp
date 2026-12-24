// The text of a file as a person edits it, with the number of each line beside the first
// of its parts (T44). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <cstdint>
#include <functional>
#include <string>

#include "sidecar/AfterPaint.hpp"
#include "sidecar/bot/files/FileText.hpp"

namespace urnw::sidecar::bot {

class FileField : public Gtk::Box {
 public:
  // The part that changed, in UTF-16, and where the cursor is after it.
  using Typed =
      std::function<void(int64_t start, int64_t end, const std::string& text, int64_t cursor)>;
  explicit FileField(Typed typed);
  ~FileField() override;

  // The sdk's text, where it isn't what the person typed. Only what differs is put in
  // place, so the page stays where it is.
  void Take(const std::string& text, int64_t cursor);
  void SetEditable(bool editable);
  // Selects a match and brings it into sight.
  void Select(int64_t start, int64_t length);
  // The cursor at the start of a line, from 1, and the line in sight.
  void GoToLine(int64_t line);
  // Sends what was typed and not told yet.
  void Flush() { typing_.Flush(); }
  Gtk::TextView& text() { return text_; }

 private:
  void DrawNumbers(const Cairo::RefPtr<Cairo::Context>& cr, int width);
  void MeasureNumbers();
  void ShowCursor(double within);  // so far from the edges, as a part of the page

  const Typed typed_;
  FileTyping typing_;
  Gtk::ScrolledWindow scroller_;
  Gtk::TextView text_;
  Gtk::DrawingArea numbers_;
  size_t digits_ = 0;
  bool taking_ = false;
  // a character that no text field can hold: the file is shown and not changed
  bool unwritable_ = false;
  bool editable_ = false;
  double within_ = -1;  // what is still to be shown, once the text is laid out
  AfterPaint scrolling_;
  sigc::connection measured_;
};

}  // namespace urnw::sidecar::bot
