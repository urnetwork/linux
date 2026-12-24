// Where an exact text goes on in the next line: a command, a path or a request that a
// person decides on. The same rule and the same cases in every app (KitCodeText.kt on
// Android). Free of GTK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace urnw::sidecar {

struct CodeBreak {
  size_t at = 0;        // the first character of the next line
  bool inWord = false;  // the word before it goes on there

  bool operator==(const CodeBreak& other) const { return at == other.at && inWord == other.inWord; }
};

inline bool IsSpace(char32_t c) {
  return (c >= 0x09 && c <= 0x0D) || c == 0x20 || c == 0x85 || c == 0xA0 || c == 0x1680 ||
         (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F ||
         c == 0x3000;
}

// Whether a line that ends before `at` would end with "/", "~/", "./" or "../", and its
// path would stand on the next one. `start` is where the text's own line begins.
inline bool EndsAtFirstSlash(const std::u32string& text, size_t start, size_t at) {
  if (at <= start || text[at - 1] != U'/' || at == text.size() || IsSpace(text[at])) return false;
  size_t i = at;
  while (i > start && (text[i - 1] == U'/' || text[i - 1] == U'.' || text[i - 1] == U'~')) --i;
  constexpr std::u32string_view kWordBeginsAfter = U"\"'`=:,;(){}[]<>|&";
  return i == start || IsSpace(text[i - 1]) ||
         kWordBeginsAfter.find(text[i - 1]) != std::u32string_view::npos;
}

// It wraps between words, and inside one only where the word is longer than a line, there
// after a slash if it has one. No line ends after the slash that begins a path: "rm -rf /"
// above "srv/web" would read as another command. `widths` has a width for each character,
// 0 for one that belongs to the one before it; `between` says where a script without
// spaces may wrap, and is empty for none.
inline std::vector<CodeBreak> CodeBreaks(const std::u32string& text, const std::vector<int>& widths,
                                         int room, const std::vector<bool>& between = {}) {
  constexpr size_t kNone = std::u32string::npos;
  std::vector<CodeBreak> breaks;
  for (size_t start = 0; start < text.size();) {
    size_t end = text.find(U'\n', start);
    if (end == kNone) end = text.size();
    for (size_t from = start;;) {
      size_t at = from;
      size_t word = kNone;
      size_t part = kNone;
      size_t letter = kNone;
      int width = 0;
      bool begun = false;
      // spaces at the end of a line need no room of their own
      while (at < end && (IsSpace(text[at]) || width + widths[at] <= room)) {
        width += widths[at];
        if (!IsSpace(text[at])) begun = true;
        ++at;
        // a line of nothing but its indent says nothing
        if (at == end || !begun || widths[at] == 0 || IsSpace(text[at]) ||
            EndsAtFirstSlash(text, start, at)) {
          continue;
        }
        letter = at;
        if (IsSpace(text[at - 1]) || (at < between.size() && between[at])) {
          word = at;
        } else if (text[at - 1] == U'/') {
          part = at;
        }
      }
      if (at == end) break;
      size_t next = word != kNone ? word : part != kNone ? part : letter;
      if (next == kNone) {
        // where not even one character fits, one stands there all the same
        next = at + 1;
        while (next < end && (widths[next] == 0 || EndsAtFirstSlash(text, start, next))) ++next;
      }
      if (next >= end) break;
      breaks.push_back({next, next != word});
      from = next;
    }
    start = end + 1;
  }
  return breaks;
}

}  // namespace urnw::sidecar
