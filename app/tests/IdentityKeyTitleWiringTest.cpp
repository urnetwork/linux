// The identity key section names its key plainly (owner, 2026-12-09: "Rename
// to "Identity key" now"). It shows a fingerprint of this device's identity
// key, a classical Ed25519 key, but its header read "Post Quantum Provider
// Identity", in every language. Read from SettingsPage.cpp with its comments
// blanked, and from the generated catalogs under po/.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <filesystem>
#include <string>
#include <vector>

#include "WiringSource.hpp"

using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;
using urnw::testing::wiring::ReadRaw;

namespace {

// "quantum" in the catalogs' languages, as their post-quantum strings spell it
const std::vector<std::string>& IdentityKeyTitleQuantumWords() {
  static const std::vector<std::string> words = {
      "Quant", "quant", "Kvant", "kvant", "Kwant", "kwant", "Kuant", "kuant",
      "cuánt", "quânt", "κβαντ", "Κβαντ", "квант", "Квант", "كموم", "کوانتوم",
      "קוונט", "क्वांटम", "量子", "양자", "ควอนตัม", "lượng tử"};
  return words;
}

// The translation of the entry with context `key` in a .po catalog, its
// continuation lines joined; "" when the catalog has no such entry.
std::string IdentityKeyTitlePoMessage(const std::string& catalog, const std::string& key) {
  const size_t context = catalog.find("msgctxt \"" + key + "\"\n");
  if (context == std::string::npos) return "";
  const std::string marker = "\nmsgstr \"";
  size_t at = catalog.find(marker, context);
  if (at == std::string::npos) return "";
  at += marker.size();
  std::string message;
  while (true) {
    const size_t end = catalog.find("\"\n", at);
    if (end == std::string::npos) return message;
    message += catalog.substr(at, end - at);
    at = end + 2;
    if (at >= catalog.size() || catalog[at] != '"') return message;
    ++at;
  }
}

}  // namespace

UR_TEST(IdentityKeyTitle_TheSectionHeaderIsIdentityKey) {
  const std::string section =
      FunctionBody(ReadCode("SettingsPage.cpp"), "void SettingsPage::BuildIdentitySection(Gtk::Box& host)");
  UR_EXPECT_TRUE(Contains(section, "T_(\"post_quantum_identity\", \"Identity key\")"));
}

UR_TEST(IdentityKeyTitle_NoCatalogCallsTheKeyPostQuantum) {
  UR_EXPECT_TRUE(IdentityKeyTitlePoMessage(ReadRaw("../po/en.po"), "post_quantum_identity") ==
                 "Identity key");
  int catalogs = 0;
  for (const auto& entry :
       std::filesystem::directory_iterator(std::filesystem::path(UR_SRC_DIR) / ".." / "po")) {
    if (entry.path().extension() != ".po") continue;
    ++catalogs;
    const std::string name = entry.path().filename().string();
    const std::string title =
        IdentityKeyTitlePoMessage(ReadRaw("../po/" + name), "post_quantum_identity");
    UR_EXPECT_TRUE_MSG(name + ": no post_quantum_identity", !title.empty());
    for (const std::string& word : IdentityKeyTitleQuantumWords()) {
      UR_EXPECT_TRUE_MSG(name + ": the identity key title says post-quantum: " + title,
                         !Contains(title, word));
    }
  }
  UR_EXPECT_TRUE(1 < catalogs);
}
