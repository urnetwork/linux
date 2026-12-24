// Where a command goes on in a next line, the same cases as in the other apps
// (KitCodeBreaksTest.kt on Android). A person reads a line as a command: the end of
// "rm -rf /srv/web/releases/2.9.4 /srv/web/releases/3.0.0" once stood on a line of its own
// after "/", which reads as "rm -rf /" (sidecar/CodeBreaks.hpp).
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "sidecar/CodeBreaks.hpp"

using namespace urnw::sidecar;

namespace {

using Lines = std::vector<std::u32string>;

const std::u32string kCommand = U"rm -rf /srv/web/releases/2.9.4 /srv/web/releases/3.0.0";

// each character one column wide
std::vector<CodeBreak> Breaks(const std::u32string& text, int columns) {
  return CodeBreaks(text, std::vector<int>(text.size(), 1), columns);
}

Lines LinesOf(const std::u32string& text, const std::vector<CodeBreak>& breaks) {
  Lines lines;
  size_t from = 0;
  for (const CodeBreak& next : breaks) {
    lines.push_back(text.substr(from, next.at - from));
    from = next.at;
  }
  lines.push_back(text.substr(from));
  return lines;
}

}  // namespace

UR_TEST(APathStandsWholeOnTheNextLine) {
  UR_EXPECT_TRUE(LinesOf(kCommand, Breaks(kCommand, 32)) ==
                 (Lines{U"rm -rf /srv/web/releases/2.9.4 ", U"/srv/web/releases/3.0.0"}));
  const auto breaks = Breaks(kCommand, 16);
  UR_EXPECT_TRUE(LinesOf(kCommand, breaks) == (Lines{U"rm -rf ", U"/srv/web/", U"releases/2.9.4 ",
                                                     U"/srv/web/", U"releases/3.0.0"}));
  UR_EXPECT_EQ(breaks.size(), size_t{4});
  UR_EXPECT_TRUE(!breaks[0].inWord && breaks[1].inWord && !breaks[2].inWord && breaks[3].inWord);
}

UR_TEST(NoLineEndsAtTheSlashThatBeginsAPath) {
  const std::u32string texts[] = {
      kCommand,
      U"rm -rf a /srv/b",
      U"/srv",
      U"rm ~/old ../x ./y",
      U"cp a host:/srv --to=/b \"/c d\"",
      U"https://a.example/b",
      U"a/b/c",
      U"ls / ",
      U"echo one\n  rm -rf /srv/b\n/srv/c",
  };
  // the ends that read as the root, or as a folder that is not the one meant
  const Lines roots = {U"/", U"~/", U"./", U"../", U"//"};
  for (const std::u32string& text : texts) {
    for (int columns = 4; columns <= 60; ++columns) {
      const auto breaks = Breaks(text, columns);
      std::u32string joined;
      for (const std::u32string& line : LinesOf(text, breaks)) {
        joined += line;
        // of the text's own lines in it, each fits without the spaces at its end
        size_t from = 0;
        while (from <= line.size()) {
          const size_t end = std::min(line.find(U'\n', from), line.size());
          std::u32string own = line.substr(from, end - from);
          while (!own.empty() && own.back() == U' ') own.pop_back();
          UR_EXPECT_TRUE(static_cast<int>(own.size()) <= columns);
          from = end + 1;
        }
      }
      UR_EXPECT_TRUE(joined == text);
      for (const CodeBreak& next : breaks) {
        const size_t line = text.rfind(U'\n', next.at - 1);
        const std::u32string before =
            text.substr(line == std::u32string::npos ? 0 : line + 1,
                        next.at - (line == std::u32string::npos ? 0 : line + 1));
        UR_EXPECT_TRUE(before.find_first_not_of(U' ') != std::u32string::npos);
        if (text[next.at] == U' ') continue;
        const size_t word = before.find_last_of(U" \"'`=:,;(){}[]<>|&");
        const std::u32string last =
            word == std::u32string::npos ? before : before.substr(word + 1);
        for (const std::u32string& root : roots) UR_EXPECT_FALSE(last == root);
      }
    }
  }
}

UR_TEST(ASlashThatIsAWordStaysWhereItIs) {
  UR_EXPECT_TRUE(LinesOf(U"ls / /srv", Breaks(U"ls / /srv", 6)) == (Lines{U"ls / ", U"/srv"}));
  UR_EXPECT_TRUE(Breaks(U"ls / ", 4).empty());
}

UR_TEST(ACharacterWithItsMarkStaysWhole) {
  const std::u32string text = U"e\u0301e\u0301";
  UR_EXPECT_TRUE(LinesOf(text, CodeBreaks(text, {1, 0, 1, 0}, 1)) ==
                 (Lines{U"e\u0301", U"e\u0301"}));
}

UR_TEST(AScriptWithoutSpacesWrapsWhereItMay) {
  const std::u32string text = U"\u53D1\u9001\u8FD9\u5C01\u90AE\u4EF6";
  std::vector<bool> between(text.size(), false);
  between[4] = true;
  const auto breaks = CodeBreaks(text, std::vector<int>(text.size(), 1), 5, between);
  UR_EXPECT_TRUE(breaks == (std::vector<CodeBreak>{{4, false}}));
}
