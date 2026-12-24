// Text that grows while it is read: one label for each block of it (ThreadText.hpp),
// so a piece that arrives is laid out with the last block and with nothing else of
// the row. It is as high as its lines at the width it gets, which a list that holds
// its place has to know. It is never markup. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/bot/ThreadText.hpp"

namespace urnw::sidecar::bot {

class GrowingText : public Gtk::Box {
 public:
  // `styles` are the labels' classes, of the kit's type and colour.
  explicit GrowingText(std::vector<std::string> styles);

  // Hears of each label as it is made, before there is a text.
  std::function<void(Gtk::Label& label)> onLabel;

  // All of the text. What it shows already stays as it is.
  void Set(const std::string& text);
  void Append(const std::string& piece);
  // Still being written: the block that grows can't be selected, or each piece would
  // drop what the person selected.
  void SetWriting(bool writing);
  bool empty() const { return blocks_.byteCount() == 0; }

  // how many labels there are, and how many were set since this was made: the tests'
  size_t labelCount() const { return labels_.size(); }
  size_t setCount() const { return setCount_; }

 private:
  void Draw(size_t from);

  const std::vector<std::string> styles_;
  const bool isCode_;
  TextBlocks blocks_;
  std::vector<Gtk::Label*> labels_;
  bool writing_ = false;
  size_t setCount_ = 0;
};

}  // namespace urnw::sidecar::bot
