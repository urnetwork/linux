// The Network page's best available detail (NetworkQuickPick.hpp and
// NetworkPage::RenderDetail): two notes say what Best available provider
// means and how to leave it, then the first five countries ride the pane as
// the list's own rows. The wiring cases also cover the shared Blocked locations
// sheet. They read source with the comments blanked so GTK and the SDK are
// only needed to build the app.
// SPDX-License-Identifier: MPL-2.0
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>

#include "NetworkQuickPick.hpp"
#include "TestHarness.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

// A C++ source with every // comment blanked; string literals are kept.
std::string ReadQuickPickSource(const std::string& relative) {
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

// From the definition that starts with signature to its closing brace.
std::string QuickPickBody(const std::string& source, const std::string& signature,
                          const char* closing = "\n}\n") {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find(closing, start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

// Every needle occurs, in this order.
bool QuickPickInOrder(const std::string& text, std::initializer_list<const char*> needles) {
  size_t at = 0;
  for (const char* needle : needles) {
    at = text.find(needle, at);
    if (at == std::string::npos) return false;
    at += 1;
  }
  return true;
}

}  // namespace

// No countries hide the group; fewer than five show them all; more show five.
UR_TEST(NetworkQuickPick_ShowsAtMostFiveCountries) {
  UR_EXPECT_EQ(size_t{0}, urnw::QuickPickCount(0));
  UR_EXPECT_EQ(size_t{1}, urnw::QuickPickCount(1));
  UR_EXPECT_EQ(size_t{3}, urnw::QuickPickCount(3));
  UR_EXPECT_EQ(size_t{5}, urnw::QuickPickCount(5));
  UR_EXPECT_EQ(size_t{5}, urnw::QuickPickCount(9));
  UR_EXPECT_EQ(size_t{5}, urnw::QuickPickCount(250));
}

// Under Best available provider the pane says what it means and how to leave
// it, then offers the first countries as the list's own rows, under a header
// with no count (Available providers counts them all); a concrete selection
// shows none of it.
UR_TEST(NetworkQuickPick_TheBestAvailableDetailExplainsAndOffers) {
  const std::string page = ReadQuickPickSource("NetworkPage.cpp");
  UR_EXPECT_TRUE(!page.empty());
  const std::string detail = QuickPickBody(page, "void NetworkPage::RenderDetail()");
  const size_t concrete = detail.find("} else {");
  UR_EXPECT_TRUE(concrete != std::string::npos);
  const std::string best = detail.substr(0, concrete);
  UR_EXPECT_TRUE(QuickPickInOrder(
      best, {"if (best) {", "MakeDetailNote(T_(", "\"adv_best_available_note\",",
             "\"URnetwork picks the fastest healthy providers for you, with no location constraint, \"",
             "\"and re-picks as the network changes.\"", "MakeDetailNote(",
             "T_(\"adv_pick_location_note\",",
             "\"Pick a country, region, city or device in the list to connect there instead.\"",
             "QuickPickCount(locations_->Countries->size())", "if (shown > 0) {",
             "kit::MakePaneGroupHeader(T_(\"countries\", \"Countries\")).root",
             "for (size_t i = 0; i < shown; ++i) {",
             "MakeLocationRow((*locations_->Countries)[i], /*selected=*/false)"}));
  UR_EXPECT_TRUE(best.find("std::to_string(shown)") == std::string::npos);
  const std::string other = detail.substr(concrete);
  UR_EXPECT_TRUE(other.find("adv_best_available_note") == std::string::npos);
  UR_EXPECT_TRUE(other.find("MakeLocationRow(") == std::string::npos);
}

// A quick-pick row is the list's row: one builder, whose click connects
// through the row coalescer as the list's does.
UR_TEST(NetworkQuickPick_TheListAndTheQuickPickShareOneRow) {
  const std::string page = ReadQuickPickSource("NetworkPage.cpp");
  UR_EXPECT_TRUE(QuickPickInOrder(QuickPickBody(page, "void NetworkPage::AppendLocationSection("),
                                  {"for (const auto& location : *items) {",
                                   "listHost_->append(*MakeLocationRow(location, "
                                   "IsLocationSelected(selected, location)));"}));
  UR_EXPECT_TRUE(QuickPickInOrder(
      QuickPickBody(page, "Gtk::Button* NetworkPage::MakeLocationRow("),
      {"TN_(\"provider_count\", \"{} provider\", \"{} providers\", providerCount)",
       // the row's name: a country in the app's language (LocationDisplayName)
       "MakeRow(SanitizeExternalDisplayText(LocationDisplayName(location)), meta,",
       "LocationRowColor(location), selected, !location.stable,",
       "row->signal_clicked().connect([this, copy] {", "host_.ConnectFromRow(copy);", "Render();",
       "return row;"}));
}

UR_TEST(NetworkQuickPick_BothBlockedLocationsRowsOpenTheSameGuardedSheet) {
  const std::string page = ReadQuickPickSource("NetworkPage.cpp");
  UR_EXPECT_TRUE(QuickPickInOrder(
      QuickPickBody(page, "void NetworkPage::RenderDetail()"),
      {"auto door = kit::MakePaneTwoLineRowButton(T_(\"blocked_locations_2\",",
       "door.root->signal_clicked().connect([this] {",
       "if (on_open_blocked_locations) on_open_blocked_locations();"}));

  const std::string window = ReadQuickPickSource("MainWindow.cpp");
  UR_EXPECT_TRUE(QuickPickInOrder(
      QuickPickBody(window, "void MainWindow::BuildHome()"),
      {"settingsPage_->sheet_open = [this] { return sheetOpen_; };",
       "settingsPage_->on_sheet_open_changed = [this](bool open) { sheetOpen_ = open; };",
       "shell_->SetPage(\"settings\", *settingsPage_);",
       "networkPage_->on_open_blocked_locations = [this] {",
       "if (settingsPage_) settingsPage_->ShowBlockedLocationsSheet();"}));

  const std::string settings = ReadQuickPickSource("SettingsPage.cpp");
  UR_EXPECT_TRUE(settings.find(
      "blockedRow.root->signal_clicked().connect([this] { ShowBlockedLocationsSheet(); });") !=
      std::string::npos);
  UR_EXPECT_TRUE(QuickPickInOrder(
      QuickPickBody(settings, "void SettingsPage::ShowBlockedLocationsSheet()"),
      {"with_account_sign_in([this] { OpenBlockedLocationsSheet(); });",
       "OpenBlockedLocationsSheet();"}));
  UR_EXPECT_TRUE(QuickPickInOrder(
      QuickPickBody(settings, "void SettingsPage::OpenBlockedLocationsSheet()"),
      {"!host_.AuthEpochCurrent(blockedLocationsAuthEpoch_)", "sheet_open && sheet_open()",
       "blockedSheet_ && blockedSheet_->get_visible()",
       "if (!blockedSheet_)", "std::make_unique<SettingsBlockedLocationsSheet>",
       "blockedSheet_->property_visible().signal_changed().connect(",
       "on_sheet_open_changed(blockedSheet_->get_visible());",
       "blockedSheet_->Open(blockedLocationsAuthEpoch_);"}));
}

UR_TEST(NetworkQuickPick_BlockedLocationRepliesAndClicksCheckTheirOpening) {
  const std::string settings = ReadQuickPickSource("SettingsPage.cpp");
  UR_EXPECT_TRUE(QuickPickInOrder(
      QuickPickBody(settings, "SettingsBlockedLocationsSheet(Gtk::Window& parent", "\n  }\n"),
      {"signal_hide().connect([epoch = epoch_] { ++*epoch; });"}));
  UR_EXPECT_TRUE(QuickPickInOrder(
      QuickPickBody(settings, "~SettingsBlockedLocationsSheet() override {", "\n  }\n"),
      {"++*epoch_;", "CloseController();"}));
  // the sheet draws the sdk's BlockedLocationsViewController (main 2026-12-08),
  // opened for the session the window names and heard only by this presentation
  UR_EXPECT_TRUE(QuickPickInOrder(
      QuickPickBody(settings, "void Open(uint64_t authEpoch)", "\n  }\n"),
      {"++*epoch_;", "authEpoch_ = authEpoch;", "present();", "CloseController();",
       "if (!SessionCurrent()) {", "noSession_ = true;",
       "controller_ = host_.api().openBlockedLocationsViewController();", "PostToMain(",
       "if (*epoch != seen || !CanUseSession()) return;", "Publish();", "controller_->start();"}));
  UR_EXPECT_TRUE(settings.find("bool SessionCurrent() const { return host_.AuthEpochCurrent(authEpoch_) && "
                               "host_.IsLoggedIn(); }") != std::string::npos);
  UR_EXPECT_TRUE(settings.find("bool CanUseSession() const { return get_visible() && SessionCurrent(); }") !=
                 std::string::npos);
  UR_EXPECT_TRUE(QuickPickInOrder(
      QuickPickBody(settings, "void RenderBlocked()", "\n  }\n"),
      {"const uint64_t seen = *epoch;", "remove->signal_clicked().connect([this, epoch, seen, location]",
       "if (*epoch != seen || !controller_ || !CanUseSession()) return;", "controller_->unblock(location);"}));
  UR_EXPECT_TRUE(QuickPickInOrder(
      QuickPickBody(settings, "void RenderCountries()", "\n  }\n"),
      {"const uint64_t seen = *epoch;", "button->signal_clicked().connect([this, epoch, seen, country]",
       "if (*epoch != seen || !controller_ || !CanUseSession()) return;", "controller_->block(country);"}));
}

UR_TEST(NetworkQuickPick_VerifiedAuthTurnoverHidesAndClearsBlockedLocations) {
  const std::string window = ReadQuickPickSource("MainWindow.cpp");
  UR_EXPECT_TRUE(QuickPickInOrder(
      window, {"host_.SetAuthStateHandler(", "if (!host_.AuthEpochCurrent(epoch)) return;",
               "settingsPage_->SetBlockedLocationsAuthEpoch(epoch);", "ApplyAuthState(loggedIn);"}));

  const std::string settings = ReadQuickPickSource("SettingsPage.cpp");
  UR_EXPECT_TRUE(QuickPickInOrder(
      QuickPickBody(settings, "void SettingsPage::SetBlockedLocationsAuthEpoch("),
      {"if (blockedLocationsAuthEpoch_ == epoch) return;", "blockedLocationsAuthEpoch_ = epoch;",
       "blockedSheet_->CloseForAuthChange();"}));
  UR_EXPECT_TRUE(QuickPickInOrder(
      QuickPickBody(settings, "void CloseForAuthChange()", "\n  }\n"),
      {"++*epoch_;", "set_visible(false);", "CloseController();", "noSession_ = true;",
       "snapshot_.reset();", "error_->set_visible(false);", "search_->set_text({});", "RenderBlocked();",
       "RenderCountries();"}));
}
