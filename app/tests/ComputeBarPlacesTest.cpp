// The compute balance bar stands under the transfer balance's bar wherever the app shows
// that one (the owner, 2026-12-26). This lists the places. A new bar of the transfer
// balance, or a new file that reads the balance's parts to draw them, fails here until it
// has a compute bar under it and is on the list. The pages need GTK and the SDK, so they
// are read as text; ComputeBarTest.cpp opens them on a display.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <set>
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace fs = std::filesystem;
namespace wiring = urnw::testing::wiring;

// Every source under src/, by its path there, less its comments.
std::map<std::string, std::string> Sources() {
  std::map<std::string, std::string> sources;
  const fs::path root = UR_SRC_DIR;
  for (const auto& entry : fs::recursive_directory_iterator(root)) {
    const std::string extension = entry.path().extension().string();
    if (extension != ".cpp" && extension != ".hpp") continue;
    const std::string name = entry.path().lexically_relative(root).generic_string();
    sources[name] = wiring::ReadCode(name);
  }
  return sources;
}

size_t CountOfAny(const std::string& code, const std::set<std::string>& needles) {
  size_t count = 0;
  for (const std::string& needle : needles) count += wiring::CountOf(code, needle);
  return count;
}

// Each way the app makes a transfer balance's bar. PaneKit's plan card has a place for
// one, and nobody uses it.
const std::set<std::string> kTransferBars = {"<UsageBar>(", "<AccountUsageBar>(",
                                             "MakePlanUsageCard("};
const char* const kComputeBar = "<sidecar::ComputeBar>(";

// The pages, and how many bars each has.
const std::map<std::string, size_t> kPlaces = {{"AccountPage.cpp", 1}, {"Onboarding.cpp", 1}};

UR_TEST(ComputeBarPlaces_a_compute_bar_stands_under_every_transfer_bar) {
  std::map<std::string, size_t> found;
  for (const auto& [name, code] : Sources()) {
    size_t bars = CountOfAny(code, kTransferBars);
    if (name == "PaneKit.cpp" || name == "PaneKit.hpp") --bars;  // the card itself
    if (name == "sidecar/Previews.cpp") continue;                // the bar's own preview
    if (bars > 0) found[name] = bars;
  }
  UR_EXPECT_TRUE_MSG("a transfer balance's bar without a compute bar: put one under it, and "
                     "list the place here",
                     found == kPlaces);
  for (const auto& [name, count] : kPlaces) {
    const std::string code = wiring::ReadCode(name);
    UR_EXPECT_EQ(count, wiring::CountOf(code, kComputeBar));
    for (const std::string& bar : kTransferBars) {
      if (wiring::Contains(code, bar)) UR_EXPECT_TRUE(wiring::Before(code, bar, kComputeBar));
    }
  }
}

// A bar drawn some other way still has to read the three parts. `pending` is the one that
// nothing but the balance has.
UR_TEST(ComputeBarPlaces_nobody_else_reads_the_parts_of_the_transfer_balance) {
  const std::set<std::string> readers = {
      "AccountPage.cpp",       "AccountPage.hpp",  // the bar
      "UsageBar.cpp",          "UsageBarData.hpp",  // the bar
      "MainWindow.cpp",                             // hands them to the account's page
      "SubscriptionBalance.cpp", "SubscriptionBalance.hpp",  // the store
      "DataInfo.hpp",          "DataInfoSheet.cpp",  // each part in words and a figure, no bar
      "UpgradeSheet.cpp",                            // whether data is held, in words
      "sidecar/Previews.cpp"};
  std::set<std::string> found;
  for (const auto& [name, code] : Sources()) {
    std::string low = code;
    std::transform(low.begin(), low.end(), low.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (wiring::Contains(low, "pendingbytecount")) found.insert(name);
  }
  UR_EXPECT_TRUE_MSG("another file reads the transfer balance's parts: if it draws them as a "
                     "bar, a compute bar goes under it",
                     found == readers);
}

// One controller and one view for all of them, so that no place shows another amount.
UR_TEST(ComputeBarPlaces_every_bar_draws_the_one_view_of_the_window) {
  size_t feeds = 0, controllers = 0;
  for (const auto& [name, code] : Sources()) {
    feeds += wiring::CountOf(code, "make_unique<sidecar::ComputeBarFeed>(");
    controllers += wiring::CountOf(code, "openSidecarComputeBarViewController(");
  }
  UR_EXPECT_EQ(size_t{1}, feeds);
  UR_EXPECT_EQ(size_t{1}, controllers);
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_EQ(wiring::CountOf(window, "make_unique<OnboardingWindow>("),
               wiring::CountOf(window,
                               "make_unique<OnboardingWindow>(*this, host_, balance_, computeBar_)"));
  UR_EXPECT_TRUE(wiring::Contains(window, "make_managed<AccountPage>(host_, computeBar_)"));
  // each sign-in and sign-out reaches it, so another person's amounts never stay
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(window, "sidecar_->SetSignIn("));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(window, "void MainWindow::TellSidecarSignIn("), "computeFeed_->Follow();"));
}

// The compute balance is a part of the beta (decision 1429), and the beta is on while the
// shell is open: one place reads that and hands it on, and nothing opens the page without it.
UR_TEST(ComputeBarPlaces_the_shell_alone_turns_it_on) {
  size_t turns = 0, fills = 0;
  for (const auto& [name, code] : Sources()) {
    // the switch of the direct links between the devices has a setter of the same name
    turns += wiring::CountOf(code, ".setOn(") -
             wiring::CountOf(code, "SidecarDirectLinksViewController& c) { c.setOn(on); }");
    if (name == "sidecar/ComputeBarSamples.hpp") continue;  // a developer's build alone
    fills += wiring::CountOf(code, "ComputeBarViewOf(");
  }
  UR_EXPECT_EQ(size_t{1}, turns);
  UR_EXPECT_EQ(size_t{2}, fills);  // where it is written, and the feed
  const std::string feed = wiring::ReadCode("sidecar/ComputeBarFeed.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(feed, "on_ = host_.state().open;"));
  UR_EXPECT_TRUE(wiring::Contains(feed, "bar.setOn(on);"));
  UR_EXPECT_TRUE(wiring::Contains(feed, "host_.signal_state().connect([this] { Follow(); })"));
  UR_EXPECT_TRUE(wiring::Contains(feed, "if (on_) view = ComputeBarViewOf("));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(
      wiring::Contains(wiring::FunctionBody(window, "void MainWindow::OpenComputeBalance("),
                       "if (!sections_) return;"));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(window, "void MainWindow::ApplySections("),
                                "computePage_.reset();", "sections_.reset();"));
}

}  // namespace
