// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/GrowingText.hpp"

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::bot {

GrowingText::GrowingText(std::vector<std::string> styles)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0),
      styles_(std::move(styles)),
      isCode_(std::find(styles_.begin(), styles_.end(), "ur-sc-code") != styles_.end()) {}

void GrowingText::Set(const std::string& text) {
  if (blocks_.Begins(text)) {
    if (text.size() > blocks_.byteCount()) Append(text.substr(blocks_.byteCount()));
    return;
  }
  blocks_.Clear();
  if (!text.empty()) blocks_.Append(text);
  Draw(0);
}

void GrowingText::Append(const std::string& piece) {
  if (!piece.empty()) Draw(blocks_.Append(piece));
}

void GrowingText::SetWriting(bool writing) {
  if (writing_ == writing) return;
  writing_ = writing;
  if (!labels_.empty()) labels_.back()->set_selectable(!writing_);
}

// The labels from the block `from` on.
void GrowingText::Draw(size_t from) {
  while (labels_.size() > blocks_.count()) {
    remove(*labels_.back());
    labels_.pop_back();
  }
  while (labels_.size() < blocks_.count()) {
    auto* label = Gtk::make_managed<Gtk::Label>();
    for (const std::string& style : styles_) label->add_css_class(style);
    label->set_xalign(0);
    label->set_wrap(true);
    label->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
    // a word that breaks shows no hyphen, which would read as part of it
    PangoAttrList* attributes = pango_attr_list_new();
    pango_attr_list_insert(attributes, pango_attr_insert_hyphens_new(FALSE));
    gtk_label_set_attributes(label->gobj(), attributes);
    pango_attr_list_unref(attributes);
    append(*label);
    labels_.push_back(label);
    if (onLabel) onLabel(*label);
  }
  for (size_t i = from; i < labels_.size(); ++i) {
    // to be selected with the pointer, and no stop on the way to the controls
    labels_[i]->set_selectable(!writing_ || i + 1 < labels_.size());
    labels_[i]->set_focusable(false);
    const Glib::ustring shown = SanitizeExternalDisplayText(blocks_.Shown(i));
    if (labels_[i]->get_text() == shown) continue;
    labels_[i]->set_text(shown);
    if (isCode_) SetCodeTabs(*labels_[i], shown);
    ++setCount_;
  }
}

}  // namespace urnw::sidecar::bot
