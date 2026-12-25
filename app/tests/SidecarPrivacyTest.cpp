// Privacy (T40, T41): what is redacted, kept or erased is the row that the person opened, also
// while a search narrows the list.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

using namespace urnw;

namespace {
namespace wiring = urnw::testing::wiring;
}  // namespace

UR_TEST(SidecarPrivacy_ActsNameTheRowByItsOwnIndex) {
  const std::string page = wiring::ReadCode("sidecar/settings/PrivacyScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "c.setSearch(text)"));
  // its place in what is shown is another row's once something narrows the list
  UR_EXPECT_TRUE(wiring::Contains(page, "index = found.Index"));
  UR_EXPECT_TRUE(wiring::Contains(page, "index = secret.Index"));
  UR_EXPECT_FALSE(wiring::Contains(page, "static_cast<int64_t>(i)"));
}

// The sheet that asks for a disclosure is modal: it stands aside for the page that shows it,
// and is back with its own page.
UR_TEST(SidecarConnections_ADisclosureIsReadBeforeItsSheet) {
  const std::string page = wiring::ReadCode("sidecar/settings/ConnectionsScreen.cpp");
  const std::string opens = "open(Route{\"disclosures\", id})";
  const size_t at = page.find(opens);
  UR_EXPECT_TRUE(at != std::string::npos);
  const size_t aside = page.rfind("signIn_->Finish();", at);
  UR_EXPECT_TRUE(aside != std::string::npos && at - aside < 200);
  UR_EXPECT_TRUE(wiring::Contains(
      page, "if (std::exchange(isReading_, false) && signIn_) signIn_->present();"));
}

// A preference that can't be saved, one that is too long among them, stays open with the
// person's words. It closes once the list has what was saved.
UR_TEST(SidecarMemory_WordsThatAreRefusedStayInTheField) {
  const std::string page = wiring::ReadCode("sidecar/settings/MemoryScreen.cpp");
  const size_t save = page.find("saved_ = Trimmed(typed);");
  const size_t erase = page.find("c.erase(key, version);");
  UR_EXPECT_TRUE(save != std::string::npos && erase != std::string::npos && save < erase);
  UR_EXPECT_FALSE(wiring::Contains(page.substr(save, erase - save), "CloseEntry()"));
  UR_EXPECT_TRUE(wiring::Contains(
      page, "(saved_ && (entry->version != drawn_ || entry->text == *saved_))"));
}
