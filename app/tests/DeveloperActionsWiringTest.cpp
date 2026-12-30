// The Developer page's action buttons are one role, a flat button wearing the
// accent as its text: Refresh no longer wears the lime fill kept for
// earnings and brand accents. And the page changes nothing about how the
// connection picks or drops providers: a switch for that, left changed,
// weakens a person's connection with nothing on screen to say so. The page
// needs GTK and the SDK, so this reads the sources.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadDeveloperSource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

}  // namespace

UR_TEST(DeveloperActionsWiring_EveryActionWearsOneRole) {
  const std::string page = ReadDeveloperSource("DeveloperPage.cpp");
  UR_EXPECT_TRUE(!page.empty());
  UR_EXPECT_TRUE(page.find("Gtk::Button* MakeActionButton(const Glib::ustring& text) {") !=
                 std::string::npos);
  UR_EXPECT_TRUE(page.find("suggested-action") == std::string::npos);
  UR_EXPECT_TRUE(page.find("auto* refresh = MakeActionButton(T_(\"dev_refresh\", \"Refresh\"));") !=
                 std::string::npos);
}

// Neither the app nor the daemon calls the sdk's functions that override the
// connection or act on one exit. The daemon's probe of all exits on wake is no
// override.
UR_TEST(DeveloperActionsWiring_NoSourceOverridesTheConnection) {
  const std::regex overrideCall(
      "(->|\\.)(setReliabilitySettings|resetReliabilitySettings|migrateExit|dropExit|stallExit|"
      "shuffleExits|simulateNetworkChange|startProbeSuite)\\(");
  UR_EXPECT_TRUE(std::regex_search(std::string("device.migrateExit(id);"), overrideCall));
  int sources = 0;
  for (const auto& entry : std::filesystem::recursive_directory_iterator(UR_SRC_DIR)) {
    if (!entry.is_regular_file()) continue;
    const std::string extension = entry.path().extension().string();
    if (extension != ".cpp" && extension != ".hpp") continue;
    ++sources;
    const std::string relative =
        std::filesystem::relative(entry.path(), UR_SRC_DIR).generic_string();
    UR_EXPECT_TRUE_MSG(relative + " overrides the connection",
                       !std::regex_search(ReadDeveloperSource(relative), overrideCall));
  }
  UR_EXPECT_TRUE_MSG("the sources were found", 50 < sources);
}

UR_TEST(DeveloperActionsWiring_ThePageKeepsItsLogAndReadout) {
  const std::string page = ReadDeveloperSource("DeveloperPage.cpp");
  for (const std::string part :
       {"BuildMeasurementsCard();", "BuildExitsCard();", "BuildDestinationsCard();",
        "BuildSessionLogCard();", "\"dev_check_updates\"", "lockedDevice->resetReliabilityMetrics();"}) {
    UR_EXPECT_TRUE_MSG("the developer page lost " + part, page.find(part) != std::string::npos);
  }
  // the one switch of the page is the session log's own "Follow"; none changes the connection
  const size_t made = page.find("make_managed<Gtk::Switch>");
  UR_EXPECT_TRUE(made != std::string::npos && page.find("logFollow_ = Gtk::make_managed<Gtk::Switch>") != std::string::npos);
  UR_EXPECT_TRUE(page.find("make_managed<Gtk::Switch>", made + 1) == std::string::npos);
  UR_EXPECT_TRUE(page.find("Gtk::SpinButton") == std::string::npos);
}
