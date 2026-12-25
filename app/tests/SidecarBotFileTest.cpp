// What is typed in a file, as the sdk hears it (T44).
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "sidecar/bot/files/FileText.hpp"

using namespace urnw::sidecar::bot;

namespace {

// The text as the sdk has it, in UTF-16, changed by what is sent alone.
struct Sdk {
  std::u16string text;
  int sent = 0;
  size_t units = 0;

  static std::u16string Units(const std::string& utf8) {
    std::u16string out;
    for (size_t i = 0; i < utf8.size();) {
      const auto lead = static_cast<unsigned char>(utf8[i]);
      const int bytes = lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
      char32_t each = bytes == 1 ? lead : lead & (0xff >> (bytes + 1));
      for (int next = 1; next < bytes; ++next) {
        each = (each << 6) | (static_cast<unsigned char>(utf8[i + next]) & 0x3f);
      }
      i += bytes;
      if (each < 0x10000) {
        out += static_cast<char16_t>(each);
      } else {
        out += static_cast<char16_t>(0xd800 + ((each - 0x10000) >> 10));
        out += static_cast<char16_t>(0xdc00 + ((each - 0x10000) & 0x3ff));
      }
    }
    return out;
  }
  void Hear(int64_t start, int64_t end, const std::string& with) {
    const std::u16string part = Units(with);
    text.replace(static_cast<size_t>(start), static_cast<size_t>(end - start), part);
    units += part.size();
    ++sent;
  }
};

}  // namespace

UR_TEST(bot_file_counts_characters_of_two_units) {
  FileOffsets offsets;
  offsets.Reset("a\U0001F600b\u00e9\U0001F680c");  // a, two units, b, one, two units, c
  UR_EXPECT_EQ(offsets.ToUnits(0), 0);
  UR_EXPECT_EQ(offsets.ToUnits(1), 1);
  UR_EXPECT_EQ(offsets.ToUnits(2), 3);
  UR_EXPECT_EQ(offsets.ToUnits(4), 5);
  UR_EXPECT_EQ(offsets.ToUnits(6), 8);
  for (int at = 0; at <= 6; ++at) UR_EXPECT_EQ(offsets.FromUnits(offsets.ToUnits(at)), at);
  // between the halves: the character's start
  UR_EXPECT_EQ(offsets.FromUnits(2), 1);
  UR_EXPECT_EQ(offsets.FromUnits(6), 4);
}

UR_TEST(bot_file_sends_the_part_that_changed) {
  Sdk sdk;
  sdk.text = Sdk::Units("one \U0001F600 two\nthree");
  FileTyping typing(
      [&](int64_t start, int64_t end, const std::string& text) { sdk.Hear(start, end, text); });
  typing.Reset("one \U0001F600 two\nthree");
  // a letter after the wide character
  typing.Inserted(6, "x");
  UR_EXPECT_TRUE(sdk.text == Sdk::Units("one \U0001F600 xtwo\nthree"));
  // the wide character itself goes
  typing.Erased(4, 5);
  UR_EXPECT_TRUE(sdk.text == Sdk::Units("one  xtwo\nthree"));
  UR_EXPECT_EQ(sdk.sent, 2);
  UR_EXPECT_EQ(sdk.units, 1u);
}

UR_TEST(bot_file_sends_a_paste_over_a_selection_once) {
  Sdk sdk;
  sdk.text = Sdk::Units("alpha beta gamma");
  FileTyping typing(
      [&](int64_t start, int64_t end, const std::string& text) { sdk.Hear(start, end, text); });
  typing.Reset("alpha beta gamma");
  typing.Begin();
  typing.Erased(6, 10);
  typing.Inserted(6, "\U0001F680\U0001F680");
  UR_EXPECT_EQ(sdk.sent, 0);
  typing.End();
  UR_EXPECT_EQ(sdk.sent, 1);
  UR_EXPECT_TRUE(sdk.text == Sdk::Units("alpha \U0001F680\U0001F680 gamma"));
  // two places in one act are two changes, in order
  typing.Begin();
  typing.Inserted(0, "> ");
  typing.Inserted(14, "!");
  typing.End();
  UR_EXPECT_EQ(sdk.sent, 3);
  UR_EXPECT_TRUE(sdk.text == Sdk::Units("> alpha \U0001F680\U0001F680 gam!ma"));
  // what was put in and taken out again is no change
  typing.Begin();
  typing.Inserted(3, "zz");
  typing.Erased(3, 5);
  typing.End();
  UR_EXPECT_EQ(sdk.sent, 3);
}

UR_TEST(bot_file_follows_a_long_run_of_edits) {
  std::string start;
  for (int i = 0; i < 2000; ++i) start += i % 7 ? "word " : "\U0001F9EA\n";
  Sdk sdk;
  sdk.text = Sdk::Units(start);
  FileOffsets count;
  int length = count.Insert(0, start);
  FileTyping typing(
      [&](int64_t from, int64_t end, const std::string& text) { sdk.Hear(from, end, text); });
  typing.Reset(start);
  const size_t before = sdk.text.size();
  unsigned seed = 7;
  int wide = 0;
  for (int i = 0; i < 1000; ++i) {
    seed = seed * 1103515245u + 12345u;
    const int at = static_cast<int>((seed >> 8) % static_cast<unsigned>(length));
    typing.Inserted(at, i % 5 ? "k" : "\U0001F511");
    ++length;
    wide += i % 5 ? 0 : 1;
  }
  UR_EXPECT_EQ(sdk.text.size(), before + 1000u + static_cast<size_t>(wide));
  // a keystroke sends itself and no more, however long the file is
  UR_EXPECT_EQ(sdk.units, 1000u + static_cast<size_t>(wide));
  // no change fell between the halves of a character
  for (size_t i = 0; i < sdk.text.size(); ++i) {
    const bool high = sdk.text[i] >= 0xd800 && sdk.text[i] < 0xdc00;
    if (!high) continue;
    UR_EXPECT_TRUE(i + 1 < sdk.text.size() && sdk.text[i + 1] >= 0xdc00 &&
                   sdk.text[i + 1] < 0xe000);
    ++i;
  }
}

UR_TEST(bot_file_puts_only_what_differs_in_place) {
  const auto part = DifferingPart("caf\u00e9 one", "caf\u00e8 one");
  UR_EXPECT_EQ(part.start, 3u);
  UR_EXPECT_EQ(part.endOfOld, 5u);
  UR_EXPECT_EQ(part.endOfNew, 5u);
  const auto grown = DifferingPart("aaa", "aaaa");
  UR_EXPECT_EQ(grown.endOfOld - grown.start, 0u);
  UR_EXPECT_EQ(grown.endOfNew - grown.start, 1u);
  const auto none = DifferingPart("same", "same");
  UR_EXPECT_EQ(none.start, none.endOfOld);
  UR_EXPECT_EQ(none.start, none.endOfNew);
}

UR_TEST(bot_file_marks_the_words_of_a_mail_in_its_line) {
  // the name before them holds the same word, and the marks count in UTF-16
  const std::string words = "the \U0001F3E8 h\u00f4tel by the river";
  const std::string line = "h\u00f4tel wrote \u201c" + words + "\u201d on Dec 14";
  const auto parts = MarkedIn(line, words, {4, 6, 7, 12});
  UR_EXPECT_EQ(parts.size(), 2u);
  UR_EXPECT_TRUE(line.substr(parts[0].first, parts[0].second - parts[0].first) ==
                 "\U0001F3E8");
  UR_EXPECT_TRUE(line.substr(parts[1].first, parts[1].second - parts[1].first) ==
                 "h\u00f4tel");
  // to the end of the words, and nothing past it or before it
  const auto last = MarkedIn("a b", "a b", {2, 3, -1, 1, 2, 9, 1});
  UR_EXPECT_EQ(last.size(), 1u);
  UR_EXPECT_EQ(last[0].first, 2u);
  UR_EXPECT_EQ(last[0].second, 3u);
  UR_EXPECT_TRUE(MarkedIn("another line", words, {4, 6}).empty());
  UR_EXPECT_TRUE(MarkedIn(line, "", {0, 1}).empty());
}
