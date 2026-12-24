// The rules of a message's field: when it is there, and when what was sent leaves it.
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <utility>

namespace urnw::sidecar::bot {

// What a page shows of its field. Where its own read found nobody to take a message there
// is none, and what was typed before stays to be read, and to be sent once it reads again.
enum class Field { Open, Kept, None };

// `readState` is the page's own, by the sdk's name for it. While it loads the field is open.
inline Field FieldOf(const std::string& readState, bool typed) {
  if (readState == "loading" || readState == "content" || readState == "empty") return Field::Open;
  return typed ? Field::Kept : Field::None;
}

// What was sent from a field that the person may go on typing in while it is on its way:
// the field is emptied once that arrived, and only while it still holds exactly it.
class SentDraft {
 public:
  // Another conversation, of which `arrived` were sent before: nothing is on its way.
  void Begin(int64_t arrived) {
    arrived_ = arrived;
    text_.clear();
  }
  void Send(std::string text) { text_ = std::move(text); }
  // Whether the field, which holds `text`, is emptied now that `arrived` arrived.
  bool Empties(int64_t arrived, const std::string& text) {
    if (arrived <= arrived_) return false;
    arrived_ = arrived;
    return !text.empty() && std::exchange(text_, {}) == text;
  }

 private:
  int64_t arrived_ = 0;
  std::string text_;
};

}  // namespace urnw::sidecar::bot
