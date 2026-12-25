// What a person types in a file, as the sdk hears it: the part that changed, counted in
// UTF-16, where GTK counts in characters. No keystroke reads the whole file. Free of GTK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace urnw::sidecar::bot {

// Where the characters are that UTF-16 writes as two units.
class FileOffsets {
 public:
  void Reset(const std::string& text) {
    wide_.clear();
    int at = 0;
    for (const char each : text) {
      const auto byte = static_cast<unsigned char>(each);
      if (Starts(byte)) {
        if (byte >= 0xf0) wide_.push_back(at);
        ++at;
      }
    }
  }
  // `text` stands at `at` now. Answers how many characters it has.
  int Insert(int at, const std::string& text) {
    std::vector<int> added;
    int count = 0;
    for (const char each : text) {
      const auto byte = static_cast<unsigned char>(each);
      if (!Starts(byte)) continue;
      if (byte >= 0xf0) added.push_back(at + count);
      ++count;
    }
    const auto from = std::lower_bound(wide_.begin(), wide_.end(), at);
    for (auto each = from; each != wide_.end(); ++each) *each += count;
    wide_.insert(from, added.begin(), added.end());
    return count;
  }
  void Erase(int from, int to) {
    const auto first = std::lower_bound(wide_.begin(), wide_.end(), from);
    const auto last = std::lower_bound(first, wide_.end(), to);
    for (auto each = last; each != wide_.end(); ++each) *each -= to - from;
    wide_.erase(first, last);
  }
  int64_t ToUnits(int at) const {
    return at + (std::lower_bound(wide_.begin(), wide_.end(), at) - wide_.begin());
  }
  // One between the two halves of a character is where that one starts.
  int FromUnits(int64_t units) const {
    size_t low = 0;
    size_t high = wide_.size();
    while (low < high) {
      const size_t middle = low + (high - low) / 2;
      if (wide_[middle] + static_cast<int64_t>(middle) < units) {
        low = middle + 1;
      } else {
        high = middle;
      }
    }
    return static_cast<int>(units - static_cast<int64_t>(low));
  }

 private:
  static bool Starts(unsigned char byte) { return (byte & 0xc0) != 0x80; }

  std::vector<int> wide_;  // in characters, in order
};

// Where in `line` the marked parts of `words` stand, each from its first byte to the one
// after its last. `marks` are the starts and ends in `words`, in UTF-16. A language puts the
// words where it likes, and a name before them can hold the same, so the last ones count.
inline std::vector<std::pair<size_t, size_t>> MarkedIn(const std::string& line,
                                                       const std::string& words,
                                                       const std::vector<int64_t>& marks) {
  std::vector<std::pair<size_t, size_t>> parts;
  const size_t start = words.empty() ? std::string::npos : line.rfind(words);
  if (start == std::string::npos) return parts;
  FileOffsets units;
  units.Reset(words);
  std::vector<size_t> bytes;  // where each character starts, and the end
  for (size_t at = 0; at < words.size(); ++at) {
    if ((static_cast<unsigned char>(words[at]) & 0xc0) != 0x80) bytes.push_back(at);
  }
  bytes.push_back(words.size());
  for (size_t each = 0; each + 1 < marks.size(); each += 2) {
    const int from = marks[each] < 0 ? -1 : units.FromUnits(marks[each]);
    const int to = units.FromUnits(marks[each + 1]);
    if (from < 0 || to <= from || static_cast<size_t>(to) >= bytes.size()) continue;
    parts.emplace_back(start + bytes[static_cast<size_t>(from)],
                       start + bytes[static_cast<size_t>(to)]);
  }
  return parts;
}

// The changes of one act of the person's, a paste over what was selected as well, as one.
class FileTyping {
 public:
  // `text` in place of what is from `start` to `end`, in UTF-16.
  using Send = std::function<void(int64_t start, int64_t end, const std::string& text)>;
  explicit FileTyping(Send send) : send_(std::move(send)) {}

  const FileOffsets& offsets() const { return offsets_; }
  // Another text, which the sdk has already.
  void Reset(const std::string& text) {
    change_.reset();
    offsets_.Reset(text);
  }

  void Begin() { ++acts_; }
  void End() {
    if (acts_ > 0) --acts_;
    if (acts_ == 0) Flush();
  }
  void Inserted(int at, const std::string& text) {
    if (change_ && at >= change_->at && at <= change_->at + change_->count) {
      change_->text.insert(ByteOf(change_->text, at - change_->at), text);
      change_->count += offsets_.Insert(at, text);
    } else {
      Flush();
      const int64_t units = offsets_.ToUnits(at);
      change_ = Change{units, units, at, 0, text};
      change_->count = offsets_.Insert(at, text);
    }
    if (acts_ == 0) Flush();
  }
  void Erased(int from, int to) {
    if (change_ && from >= change_->at && to <= change_->at + change_->count) {
      const size_t first = ByteOf(change_->text, from - change_->at);
      const size_t last = ByteOf(change_->text, to - change_->at);
      change_->text.erase(first, last - first);
      change_->count -= to - from;
    } else {
      Flush();
      change_ = Change{offsets_.ToUnits(from), offsets_.ToUnits(to), from, 0, {}};
    }
    offsets_.Erase(from, to);
    if (acts_ == 0) Flush();
  }
  void Flush() {
    if (!change_) return;
    const Change change = *std::exchange(change_, std::nullopt);
    if (change.start != change.end || !change.text.empty())
      send_(change.start, change.end, change.text);
  }

 private:
  struct Change {
    int64_t start = 0;  // in the text before it, in UTF-16
    int64_t end = 0;
    int at = 0;  // where its own text stands, in characters
    int count = 0;
    std::string text;
  };
  static size_t ByteOf(const std::string& text, int characters) {
    size_t at = 0;
    for (int seen = 0; at < text.size(); ++at) {
      if ((static_cast<unsigned char>(text[at]) & 0xc0) != 0x80 && seen++ == characters) break;
    }
    return at;
  }

  const Send send_;
  FileOffsets offsets_;
  std::optional<Change> change_;
  int acts_ = 0;
};

// The one part in which two texts differ, in bytes, never between those of one character.
struct TextPart {
  size_t start = 0;
  size_t endOfOld = 0;
  size_t endOfNew = 0;
};
inline TextPart DifferingPart(const std::string& old, const std::string& next) {
  const auto inside = [](const std::string& text, size_t at) {
    return at < text.size() && (static_cast<unsigned char>(text[at]) & 0xc0) == 0x80;
  };
  const size_t most = std::min(old.size(), next.size());
  size_t start = 0;
  while (start < most && old[start] == next[start]) ++start;
  while (start > 0 && (inside(old, start) || inside(next, start))) --start;
  size_t same = 0;
  while (same < most - start && old[old.size() - 1 - same] == next[next.size() - 1 - same]) ++same;
  while (same > 0 && inside(old, old.size() - same)) --same;
  return {start, old.size() - same, next.size() - same};
}

}  // namespace urnw::sidecar::bot
