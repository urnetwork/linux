// A line of what a review does (T36), and under it what the line quotes, exactly as it
// stands: the change of a file, or the text of a command. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include <gtkmm.h>

#include "sidecar/CodeText.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::bot {

class EffectCard : public Group {
 public:
  EffectCard() : row_(Gtk::make_managed<Row>()), quote_(MakeExact({})) {
    row_->ShowWhole();
    row_->SetNoteLines(-1);
    Add(*row_);
    AddBlock(*quote_);
    // a block stands in a row of the list's own
    quoted_ = get_last_child();
    quoted_->set_visible(false);
  }
  Row& row() { return *row_; }
  // "" for none
  void Quote(const std::string& text) {
    quote_->SetText(text);
    quoted_->set_visible(!text.empty());
  }

 private:
  Row* row_;
  CodeText* quote_;
  Gtk::Widget* quoted_ = nullptr;
};

}  // namespace urnw::sidecar::bot
