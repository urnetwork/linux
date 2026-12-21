// The Earnings history's share and SN25α for a paid epoch with a share under
// 0.01% (support inbox 10855). The server rounds a settlement v2 epoch's share
// down to whole basis points, so a network with under 0.01% of an epoch has
// share_bps 0 beside its amount_rao. The history read "0.00%" and "-" for its
// SN25α (a v2 epoch has no v1 claim, and the epoch read dropped amount_rao),
// so a paid epoch read as unpaid. The rules are the SDK's (FormatEpochShare,
// FormatAlphaAmount: a nonzero amount never reads as zero), with their tests
// there. The page needs GTK and the SDK, so this reads its source with the
// comments blanked.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <fstream>
#include <sstream>
#include <string>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

// A C++ source with every // comment blanked; string literals are kept.
std::string ReadEpochShareSource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  std::string text = buffer.str();
  bool inString = false;
  for (size_t at = 0; at < text.size(); ++at) {
    const char c = text[at];
    if (inString) {
      if (c == '\\') {
        ++at;
      } else if (c == '"' || c == '\n') {
        inString = false;
      }
      continue;
    }
    if (c == '"') {
      inString = true;
    } else if (c == '/' && at + 1 < text.size() && text[at + 1] == '/') {
      while (at < text.size() && text[at] != '\n') text[at++] = ' ';
    }
  }
  return text;
}

std::string EpochShareBetween(const std::string& text, const std::string& start,
                              const std::string& end) {
  const size_t from = text.find(start);
  if (from == std::string::npos) return std::string();
  const size_t to = text.find(end, from + start.size());
  return text.substr(from, to == std::string::npos ? std::string::npos : to - from);
}

}  // namespace

// The epoch read keeps each epoch's amount, and the share is the SDK's
// FormatEpochShare of the share and the amount.
UR_TEST(EpochShareHistoryFormatsTheShareWithTheEpochsAmount) {
  const std::string page = ReadEpochShareSource("EarningsPage.cpp");
  UR_EXPECT_TRUE(!page.empty());
  UR_EXPECT_TRUE(page.find("return urnet::formatEpochShare(shareBps, amountRao);") != std::string::npos);
  UR_EXPECT_TRUE(page.find("row.amountRao = epoch.amount_rao;") != std::string::npos);
  const std::string history = EpochShareBetween(page, "void EarningsPage::RebuildHistory()", "\n}\n");
  UR_EXPECT_TRUE(!history.empty());
  UR_EXPECT_TRUE(history.find("cells.cells[1]->set_text(FormatEpochShare(row.shareBps, row.amountRao));") !=
                 std::string::npos);
  UR_EXPECT_TRUE(history.find("FormatShareBps(row.shareBps)") == std::string::npos);
}

// An epoch without a v1 claim shows its settlement v2 amount, and "-" only
// when it has none.
UR_TEST(EpochShareHistoryShowsAV2EpochsAmountWithoutAClaim) {
  const std::string page = ReadEpochShareSource("EarningsPage.cpp");
  const std::string history = EpochShareBetween(page, "void EarningsPage::RebuildHistory()", "\n}\n");
  const std::string noClaim = EpochShareBetween(history, "if (claim == nullptr) {", "} else {\n          cells.cells[3]->set_text(FormatAlphaRao(claim->amountRao));");
  UR_EXPECT_TRUE(!noClaim.empty());
  const size_t amount = noClaim.find("if (0 < row.amountRao) {");
  const size_t dash = noClaim.find("cells.cells[3]->set_text(\"-\");");
  UR_EXPECT_TRUE(amount != std::string::npos);
  UR_EXPECT_TRUE(noClaim.find("cells.cells[3]->set_text(FormatAlphaRao(row.amountRao));") != std::string::npos);
  UR_EXPECT_TRUE(dash != std::string::npos && amount < dash);
}
