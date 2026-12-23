// The text of a transcript's row (T1), which can grow while the person reads it: how
// it is held in blocks so that a piece that arrives lays out the last block alone,
// how it folds, and the space over a row. Free of GTK and the sdk.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace urnw::sidecar::bot {

// A block takes no more lines once it holds this much. The time to lay out what
// grows is a block's, whatever the length of the row.
inline constexpr size_t kBlockBytes = 2048;

// A text in blocks that end where a line does, so that blocks standing under each
// other read as the text itself. The same text has the same blocks however it came.
class TextBlocks {
 public:
  // Adds a piece and answers the first block it changed. What follows that one is new.
  size_t Append(std::string_view piece) {
    if (blocks_.empty()) blocks_.emplace_back();
    const size_t changed = blocks_.size() - 1;
    byteCount_ += piece.size();
    blocks_.back().append(piece);
    while (true) {
      std::string& last = blocks_.back();
      const size_t end = last.find('\n', kBlockBytes);
      // a line's end with nothing after it yet: whatever comes next begins a block
      if (end == std::string::npos || end + 1 == last.size()) break;
      std::string rest = last.substr(end + 1);
      last.resize(end + 1);
      blocks_.push_back(std::move(rest));
    }
    return changed;
  }

  void Clear() {
    blocks_.clear();
    byteCount_ = 0;
  }

  size_t count() const { return blocks_.size(); }
  size_t byteCount() const { return byteCount_; }

  // What a block shows: its lines without the end of the last, which the next block
  // stands for. Empty lines at the text's own end wait for what comes after them.
  std::string_view Shown(size_t index) const {
    std::string_view block = blocks_[index];
    if (index + 1 < blocks_.size()) {
      block.remove_suffix(1);
      return block;
    }
    while (!block.empty() && (block.back() == '\n' || block.back() == ' ')) block.remove_suffix(1);
    return block;
  }

  // Whether `text` is this one and more, or this one.
  bool Begins(std::string_view text) const {
    if (text.size() < byteCount_) return false;
    for (const std::string& block : blocks_) {
      if (text.substr(0, block.size()) != block) return false;
      text.remove_prefix(block.size());
    }
    return true;
  }

 private:
  std::vector<std::string> blocks_;
  size_t byteCount_ = 0;
};

inline std::string_view WithoutEnd(std::string_view text) {
  const size_t last = text.find_last_not_of(" \t\r\n");
  return last == std::string_view::npos ? std::string_view() : text.substr(0, last + 1);
}

// The first or the last `count` lines of a text, or nothing where that is all of it.
inline std::optional<std::string> FoldLines(std::string_view text, int count, bool fromEnd) {
  const std::string_view whole = WithoutEnd(text);
  size_t at = fromEnd ? whole.size() : 0;
  for (int i = 0; i < count; ++i) {
    if (fromEnd) {
      if (at == 0) return std::nullopt;
      at = whole.rfind('\n', at - 1);
    } else {
      at = whole.find('\n', i == 0 ? 0 : at + 1);
    }
    if (at == std::string_view::npos) return std::nullopt;
  }
  return std::string(fromEnd ? whole.substr(at + 1) : whole.substr(0, at));
}

// Where a command's path begins at its root: "/srv/b", "~/old", "../x", and the "/" after
// "host:" or "=". Each answer is a slash after which no line may end: "rm -rf a /" with
// "srv/b" on the next line reads as another command, and a person decides by it.
inline std::vector<size_t> RootSlashes(std::string_view text) {
  std::vector<size_t> found;
  bool root = true;  // nothing but the root of a path stands before this in its word
  for (size_t i = 0; i < text.size(); ++i) {
    const char at = text[i];
    if (at == '/') {
      const bool goesOn = i + 1 < text.size() && text[i + 1] != ' ' && text[i + 1] != '\t' &&
                          text[i + 1] != '\r' && text[i + 1] != '\n';
      if (root && goesOn) found.push_back(i);
    } else if (std::string_view(" \t\r\n\"'`=:,;(){}[]<>|&").find(at) != std::string_view::npos) {
      root = true;
    } else if (at != '.' && at != '~') {
      root = false;
    }
  }
  return found;
}

// The space over a row. Text that goes on stands at the row it goes on from, and a
// line about what is over it stands nearer to that than the next thing does.
inline int GapOver(std::string_view kind, bool continues) {
  if (continues) return 0;
  return kind == "status" || kind == "line" ? 8 : 12;
}

}  // namespace urnw::sidecar::bot
