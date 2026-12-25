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
