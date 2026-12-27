// What an approval says (T6) stands in the person's language: each label, sentence and named
// choice that the catalog has for approvals is in the table that the pages read. Without it
// the core's own English would show, and nobody would notice.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>
#include <vector>

namespace {

namespace wiring = urnw::testing::wiring;

constexpr const char* kTable = "sidecar/settings/ApprovalWords.cpp";

// The ids for which the catalog has a word of this kind.
std::vector<std::string> InCatalog(const std::string& kind) {
  const std::string catalog = wiring::ReadRaw("../po/en.po");
  const std::string mark = "msgctxt \"" + kind;
  std::vector<std::string> ids;
  for (size_t at = catalog.find(mark); at != std::string::npos; at = catalog.find(mark, at + 1)) {
    const size_t from = at + mark.size();
    ids.push_back(catalog.substr(from, catalog.find('"', from) - from));
  }
  return ids;
}

// Labels that the pages write themselves, on lines that are no part of the request.
bool IsNoLine(const std::string& id) {
  return id == "act" || id == "confirm" || id == "details" || id == "device_id" || id == "raised";
}

}  // namespace

UR_TEST(SidecarApprovalWords_TheTableHasEveryWordOfTheCatalog) {
  const std::string table = wiring::ReadCode(kTable);
  struct Kind {
    const char* key;
    const char* asked;
    size_t atLeast;
  };
  for (const Kind& kind : {Kind{"approval_field_", "label", 150}, Kind{"approval_note_", "id", 100},
                           Kind{"approval_word_", "id", 100}, Kind{"approval_act_", "action", 25}}) {
    const std::vector<std::string> ids = InCatalog(kind.key);
    UR_EXPECT_TRUE_MSG(kind.key, ids.size() >= kind.atLeast);
    for (const std::string& id : ids) {
      if (kind.key == std::string("approval_field_") && IsNoLine(id)) continue;
      UR_EXPECT_TRUE_MSG(id,
                         wiring::Contains(table, std::string(kind.asked) + " == \"" + id + "\""));
    }
  }
}

UR_TEST(SidecarApprovalWords_AnUnknownIdKeepsTheCoresText) {
  const std::string lines = wiring::ReadCode("sidecar/settings/ApprovalLines.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      lines, "if (sentence.words.empty()) sentence = ApprovalSentence{note.text, {}};"));
  UR_EXPECT_TRUE(wiring::Contains(lines, "if (!name.empty()) return name;"));
}

// When a recovery's device can get in is said in the person's own language and time, and the
// core's sentence stands where no time came with it.
UR_TEST(SidecarApprovalWords_ARecoverySaysFromWhenItsDeviceCanGetIn) {
  const std::string table = wiring::ReadCode(kTable);
  const size_t from = table.find("id == \"does_recover_from\"");
  UR_EXPECT_TRUE(from != std::string::npos);
  const std::string entry = table.substr(from, table.find("if (id ==", from) - from);
  UR_EXPECT_TRUE(wiring::Contains(entry, "time.empty() ? std::string()"));
  UR_EXPECT_TRUE(wiring::Contains(entry, "InSentence(time)"));
}

// A request whose run ended stays with both its buttons, which are the core's to give, and an
// approval that did nothing isn't told as one that was recorded.
UR_TEST(SidecarApprovalWords_ARequestThatNobodyWaitsForSaysSo) {
  const std::string page = wiring::ReadCode("sidecar/settings/ApprovalsScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "item.retired ? ApprovalRetiredWords()"));
  UR_EXPECT_TRUE(wiring::Contains(page, "if (detail.retired) reasons.insert("));
  UR_EXPECT_TRUE(wiring::Contains(page, "detail.can_approve && idle,"));
  UR_EXPECT_TRUE(!wiring::Contains(page, "!detail.retired"));
  const std::string cards = wiring::ReadCode("sidecar/bot/RunCards.cpp");
  UR_EXPECT_TRUE(wiring::Contains(cards, "detail.retired ? settings::ApprovalRetiredWords()"));
  UR_EXPECT_TRUE(!wiring::Contains(cards, "!detail.retired"));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(cards, "std::string ApprovalLine("),
                                "SidecarApprovalsOutcomeEnded", "\"settings_approvals_recorded\""));
}

UR_TEST(SidecarApprovalWords_WhichBrowsersASignInSignsOut) {
  const std::string words = wiring::FunctionBody(
      wiring::ReadCode(kTable),
      "std::string SignsOutWords(const std::string& id, const std::string& device, const "
      "std::string& day, int64_t count, int64_t days)");
  for (const char* id : {"signs_out_browser", "signs_out_browsers", "signs_out_their_browser",
                         "signs_out_their_browsers"})
    UR_EXPECT_TRUE(wiring::Contains(words, "id == \"" + std::string(id) + "\""));
  // the same sentence in a team's request, and only then is the core told that it was shown
  const std::string team = wiring::ReadCode("sidecar/account/TeamWaitingScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(team, "settings::SignsOutWords("));
  UR_EXPECT_TRUE(wiring::Before(team, "Set(*browser_, browser);", "bool saysBrowser() const"));
}

// A file counts as seen only from the frame that shows it, and one that can't be drawn never:
// nothing else lets the message be approved here.
UR_TEST(SidecarApprovalFiles_AFileIsSeenOnlyOnceItWasDrawn) {
  const std::string files = wiring::ReadCode("sidecar/settings/ApprovalFiles.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(files, "sayFileShown("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(files, "SayShown(approval, index);"));
  const std::string opens = wiring::FunctionBody(files, "void ApprovalFiles::OpenRead(");
  UR_EXPECT_TRUE(wiring::Before(opens, "if (!drawn) {", "add_tick_callback("));
  UR_EXPECT_TRUE(wiring::Before(opens, "!drawn->get_mapped()", "SayShown(approval, index);"));
}
