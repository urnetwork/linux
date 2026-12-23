// The text of a transcript's row, in blocks: what a piece of a streamed answer lays
// out again, however long the answer is (sidecar/bot/ThreadText.hpp).
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "sidecar/bot/ThreadText.hpp"

using namespace urnw::sidecar::bot;

namespace {

std::string Joined(const TextBlocks& blocks) {
  std::string text;
  for (size_t i = 0; i < blocks.count(); ++i) {
    text += blocks.Shown(i);
    if (i + 1 < blocks.count()) text += '\n';
  }
  return text;
}

}  // namespace

UR_TEST(APieceOfAnAnswerChangesItsLastBlockAlone) {
  TextBlocks blocks;
  std::string whole;
  for (int line = 0; line < 4000; ++line) {
    const std::string piece = "line " + std::to_string(line) + " of a long answer\n";
    const size_t before = blocks.count();
    const size_t changed = blocks.Append(piece);
    whole += piece;
    // the last one, or the one it began
    UR_EXPECT_TRUE(before == 0 ? changed == 0 : changed + 1 >= before);
    UR_EXPECT_TRUE(blocks.count() - changed <= 2);
  }
  UR_EXPECT_TRUE(blocks.count() > 20);
  UR_EXPECT_TRUE(blocks.byteCount() == whole.size());
}

UR_TEST(ABlockIsNoLongerThanItsSizeAndEndsAtALine) {
  TextBlocks blocks;
  for (int line = 0; line < 500; ++line)
    blocks.Append("a line of forty bytes, more or less, here\n");
  for (size_t i = 0; i + 1 < blocks.count(); ++i) {
    UR_EXPECT_TRUE(blocks.Shown(i).size() <= 2 * kBlockBytes);
    UR_EXPECT_FALSE(blocks.Shown(i).empty());
    // the line break between two blocks is the space between their labels
    UR_EXPECT_TRUE(blocks.Shown(i).back() != '\n');
  }
}

UR_TEST(APieceMayEndAnywhereInsideALine) {
  std::string text;
  for (int i = 0; i < 100; ++i) {
    text += "first line\nsecond line, with “quotes” and an é\n\n\tindented\n";
  }
  text += "the end without a break";
  TextBlocks whole;
  whole.Append(text);
  TextBlocks bytes;
  for (const char c : text) bytes.Append(std::string(1, c));
  UR_EXPECT_TRUE(whole.count() > 1);
  UR_EXPECT_TRUE(bytes.count() == whole.count());
  UR_EXPECT_TRUE(Joined(bytes) == text);
  UR_EXPECT_TRUE(Joined(whole) == text);
  UR_EXPECT_TRUE(bytes.byteCount() == text.size());
}

UR_TEST(ATextThatGoesOnIsToldFromAnotherOne) {
  TextBlocks blocks;
  blocks.Append("The counter starts at zero");
  UR_EXPECT_TRUE(blocks.Begins("The counter starts at zero after a restart"));
  UR_EXPECT_TRUE(blocks.Begins("The counter starts at zero"));
  UR_EXPECT_FALSE(blocks.Begins("The counter starts"));
  UR_EXPECT_FALSE(blocks.Begins("A counter starts at zero after a restart"));
  blocks.Clear();
  UR_EXPECT_TRUE(blocks.count() == 0);
  UR_EXPECT_TRUE(blocks.Begins("anything"));
}

UR_TEST(AFoldedTextShowsItsEndWhileItIsWritten) {
  const std::string text = "one\ntwo\nthree\nfour\nfive\n";
  UR_EXPECT_TRUE(FoldLines(text, 2, true).value_or("") == std::string("four\nfive"));
  UR_EXPECT_TRUE(FoldLines(text, 2, false).value_or("") == std::string("one\ntwo"));
  // nothing to unfold where all of it fits
  UR_EXPECT_FALSE(FoldLines(text, 5, true).has_value());
  UR_EXPECT_FALSE(FoldLines("", 2, true).has_value());
}
