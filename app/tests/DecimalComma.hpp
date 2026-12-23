// A path read as the app reads it in a language that writes "2,8": GTK takes the
// person's locale for the whole process, numbers included.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <clocale>
#include <string>
#include <vector>

#include "GlyphPath.hpp"

namespace urnw::test {

// The numbers of such a language, for as long as this lives.
class DecimalComma {
 public:
  DecimalComma() : before_(std::setlocale(LC_NUMERIC, nullptr)) {
    here_ = std::setlocale(LC_NUMERIC, "de_DE.UTF-8") != nullptr ||
            std::setlocale(LC_NUMERIC, "fr_FR.UTF-8") != nullptr;
  }
  ~DecimalComma() { std::setlocale(LC_NUMERIC, before_.c_str()); }
  DecimalComma(const DecimalComma&) = delete;
  DecimalComma& operator=(const DecimalComma&) = delete;

  // This machine has such a language.
  bool here() const { return here_; }

 private:
  std::string before_;
  bool here_ = false;
};

inline constexpr const char* kNoDecimalComma =
    "no de_DE.UTF-8 and no fr_FR.UTF-8 on this machine (localedef -i de_DE -f UTF-8 de_DE.UTF-8)";

// Why `path` would not be the same picture there, "" where it is.
inline std::string ProblemWithAComma(const char* path) {
  const auto plain = glyph::ParsePath(path);
  if (!plain || plain->empty()) return "does not read";
  const DecimalComma comma;
  const auto read = glyph::ParsePath(path);
  if (!read) return "does not read with a decimal comma";
  bool same = read->size() == plain->size();
  for (size_t i = 0; same && i < plain->size(); ++i) {
    const glyph::Segment& a = (*plain)[i];
    const glyph::Segment& b = (*read)[i];
    same = a.kind == b.kind && a.x1 == b.x1 && a.y1 == b.y1 && a.x2 == b.x2 && a.y2 == b.y2 &&
           a.x == b.x && a.y == b.y;
  }
  return same ? "" : "is another path with a decimal comma";
}

}  // namespace urnw::test
