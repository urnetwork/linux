// The location feed: what the list says when it is loading, failed or found
// nothing, and when it asks again, are the sdk's (LocationsViewController's
// GetSnapshot and SetQuery; owner 2026-12-08: "Fix now, through the SDK"), and
// the chooser and the Network page draw them; the filter, shared by both, is
// reapplied by each when it shows. LocationFeed.hpp keeps the query trim. The
// surfaces need GTK and the SDK, so the wiring cases read their source.
// SPDX-License-Identifier: MPL-2.0
#include <fstream>
#include <sstream>
#include <string>

#include "LocationFeed.hpp"
#include "TestHarness.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadFeedSource(const std::string& name) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + name, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

// From `signature` to the closing brace in column 0; empty when it is gone.
std::string FeedBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool FeedHas(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

bool FeedBefore(const std::string& text, const std::string& first, const std::string& second) {
  const size_t a = text.find(first);
  const size_t b = text.find(second);
  return a != std::string::npos && b != std::string::npos && a < b;
}

}  // namespace

UR_TEST(LocationFeed_TheQueryIsTrimmedAsTheSdkTrimsIt) {
  UR_EXPECT_TRUE(std::string() == urnw::TrimLocationQuery("   "));
  UR_EXPECT_TRUE(std::string("de") == urnw::TrimLocationQuery("  de\t"));
  UR_EXPECT_TRUE(std::string("new york") == urnw::TrimLocationQuery("new york "));
}

// Opening the chooser reapplies its own box before it renders: the filter is
// shared and a search left in it by the Network page would fill the sheet.
UR_TEST(LocationFeedWiring_TheChooserReappliesItsQueryAndSaysTheFeedState) {
  const std::string sheet = ReadFeedSource("LocationsSheet.cpp");
  UR_EXPECT_TRUE(!sheet.empty());
  const std::string open = FeedBody(sheet, "void LocationsSheet::Open() {");
  UR_EXPECT_TRUE(FeedBefore(open, "host_.FilterLocations(currentQuery_);", "Refresh();"));
  const std::string search = FeedBody(sheet, "void LocationsSheet::OnSearchChanged() {");
  UR_EXPECT_TRUE(FeedBefore(search, "host_.FilterLocations(currentQuery_);", "Refresh();"));
  const std::string rebuild = FeedBody(sheet, "void LocationsSheet::RebuildSections() {");
  UR_EXPECT_TRUE(FeedHas(rebuild, "!TrimLocationQuery(currentQuery_).empty()"));
  // the rows that show and the notice over them, the sdk's snapshot
  UR_EXPECT_TRUE(FeedBefore(rebuild, "if (auto snapshot = host_.GetLocationsSnapshot()) {",
                            "if (snapshot->ShowLocations) filtered = std::move(snapshot->Locations);"));
  UR_EXPECT_TRUE(FeedHas(rebuild, "feedNotice = std::move(snapshot->FeedNotice);"));
  UR_EXPECT_TRUE(FeedBefore(rebuild, "feedNotice == urnet::LocationsFeedNoticeLoading", "T_(\"loading\""));
  UR_EXPECT_TRUE(FeedBefore(rebuild, "feedNotice == urnet::LocationsFeedNoticeFailed",
                            "\"adv_providers_load_failed\""));
  UR_EXPECT_TRUE(FeedBefore(rebuild, "feedNotice == urnet::LocationsFeedNoticeNoResults",
                            "\"no_providers_found\""));
}

// The Network page reapplies its box when it arms the device feed, and takes
// the locations pushes at all (they used to go nowhere).
UR_TEST(LocationFeedWiring_TheNetworkPageReappliesItsQueryAndHearsTheFeed) {
  const std::string page = ReadFeedSource("NetworkPage.cpp");
  const std::string reconcile = FeedBody(page, "void NetworkPage::ReconcileFeeds() {");
  UR_EXPECT_TRUE(FeedBefore(reconcile, "host_.FilterLocations(query_);",
                            "ReadSnapshot(host_.GetLocationsSnapshot());"));
  // the rows and the notice from one snapshot, and the notice drawn whenever
  // it says something
  const std::string read = FeedBody(page, "void NetworkPage::ReadSnapshot(");
  UR_EXPECT_TRUE(FeedBefore(read, "if (snapshot->ShowLocations) locations_ = std::move(snapshot->Locations);",
                            "feedNotice_ = std::move(snapshot->FeedNotice);"));
  const std::string render = FeedBody(page, "void NetworkPage::Render() {");
  UR_EXPECT_TRUE(FeedBefore(render, "feedNotice_ != urnet::LocationsFeedNoticeNone",
                            "kit::MakePaneEmptyLine(line)"));
  const std::string event = FeedBody(page, "void NetworkPage::OnLocationsEvent() {");
  UR_EXPECT_TRUE(FeedHas(event, "if (!navSelected_) return;"));
  const std::string window = ReadFeedSource("MainWindow.cpp");
  UR_EXPECT_TRUE(FeedHas(window, "event == DrawerEvent::Locations) {\n        "
                                 "networkPage_->OnLocationsEvent();"));
}

// The host keeps the wanted query across view controllers, runs it on a new
// one instead of start(), retries a failed load, and never takes mutex_ on
// the main loop while a command holds it.
UR_TEST(LocationFeedWiring_TheHostHoldsTheQueryAndRetries) {
  const std::string host = ReadFeedSource("SdkHost.cpp");
  const std::string filter = FeedBody(host, "void SdkHost::FilterLocations(");
  const std::string run = FeedBody(host, "void SdkHost::RunWantedLocationFilterLocked() {");
  // queued behind the commands, once: a run queued and not run yet runs the
  // query wanted when it runs; mutex_ is taken on the worker only
  UR_EXPECT_TRUE(FeedBefore(filter, "if (locationsFilterOwed_.exchange(true)) return;",
                            "RunCommand(ConnectCommandQueue::Kind::Device, [this] {"));
  UR_EXPECT_TRUE(FeedBefore(filter, "RunCommand(ConnectCommandQueue::Kind::Device, [this] {",
                            "std::scoped_lock lock(mutex_);"));
  UR_EXPECT_TRUE(FeedHas(run, "locationsFilterOwed_.store(false);"));
  // the controller asks when the query moved or the last answer failed
  UR_EXPECT_TRUE(FeedHas(run, "locationsVc_->setQuery(query);"));
  const std::string subscribe = FeedBody(host, "void SdkHost::SubscribeDrawer() {");
  UR_EXPECT_TRUE(FeedBefore(subscribe, "locationsVc_ = device_->openLocationsViewController();",
                            "locationsVc_->setQuery(wanted);"));
  // the settled queue no longer runs it on the main loop under mutex_
  UR_EXPECT_FALSE(FeedHas(host, "if (locationsFilterOwed_.load()) {"));
}

// No surface keeps a rule of its own for the notice or the retry.
UR_TEST(LocationFeedWiring_NoAppCopyOfTheNoticeRule) {
  for (const char* name : {"LocationsSheet.cpp", "NetworkPage.cpp", "NetworkPage.hpp", "SdkHost.cpp",
                           "SdkHost.hpp", "LocationFeed.hpp"}) {
    const std::string source = ReadFeedSource(name);
    UR_EXPECT_TRUE(!source.empty());
    UR_EXPECT_FALSE(FeedHas(source, "ChooserFeedNotice"));
    UR_EXPECT_FALSE(FeedHas(source, "LocationFilterRunNeeded"));
    UR_EXPECT_FALSE(FeedHas(source, "CurrentFeedState"));
    UR_EXPECT_FALSE(FeedHas(source, "GetFilteredLocationState"));
  }
}
