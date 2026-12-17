// The blocked locations sheet is the sdk's BlockedLocationsViewController (sdk
// blocked_locations_view_controller_test.go): the blocked list, the countries
// a block can add (every provider country not blocked yet, matched by the
// search, whatever the location list's search or post-quantum filter), and
// the blocks and unblocks with their errors. Each app kept its own copy, and
// they disagreed (owner 2026-12-08: "Fix now, through the SDK"). The sheet
// needs GTK and the SDK, so this reads its source.
// SPDX-License-Identifier: MPL-2.0
#include <fstream>
#include <sstream>
#include <string>

#include "TestHarness.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadBlockedSource(const std::string& name) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + name, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

// From `signature` to the next line that closes a member at two spaces.
std::string BlockedBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n  }\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool BlockedHas(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

bool BlockedBefore(const std::string& text, const std::string& first, const std::string& second) {
  const size_t a = text.find(first);
  const size_t b = text.find(second);
  return a != std::string::npos && b != std::string::npos && a < b;
}

}  // namespace

UR_TEST(BlockedLocationsWiring_TheSheetDrawsTheSdkController) {
  const std::string page = ReadBlockedSource("SettingsPage.cpp");
  UR_EXPECT_TRUE(!page.empty());
  const std::string open =
      BlockedBody(page, "  void Open(uint64_t authEpoch) {\n    ++*epoch_;  // every push from a previous");
  UR_EXPECT_TRUE(BlockedBefore(open, "authEpoch_ = authEpoch;", "if (!SessionCurrent()) {"));
  UR_EXPECT_TRUE(BlockedBefore(open, "if (!SessionCurrent()) {",
                               "controller_ = host_.api().openBlockedLocationsViewController();"));
  UR_EXPECT_TRUE(BlockedBefore(open, "controller_->addBlockedLocationsListener(", "controller_->start();"));
  // a push reaches only this presentation, in the session it opened for
  UR_EXPECT_TRUE(BlockedHas(open, "if (*epoch != seen || !CanUseSession()) return;"));
  UR_EXPECT_TRUE(BlockedHas(
      page, "bool SessionCurrent() const { return host_.AuthEpochCurrent(authEpoch_) && host_.IsLoggedIn(); }"));
  const std::string publish = BlockedBody(page, "  void Publish() {");
  UR_EXPECT_TRUE(BlockedBefore(publish, "snapshot_ = controller_->getSnapshot();",
                               "urnet::BlockedLocationsErrorBlockFailed"));
  UR_EXPECT_TRUE(BlockedHas(publish, "urnet::BlockedLocationsErrorUnblockFailed"));
  UR_EXPECT_TRUE(BlockedHas(publish, "controller_->clearError();"));
  const std::string countries = BlockedBody(page, "  void RenderCountries() {");
  UR_EXPECT_TRUE(BlockedBefore(countries, "for (const auto& country : *snapshot_->Candidates) {",
                               "controller_->block(country);"));
  UR_EXPECT_TRUE(BlockedHas(countries, "snapshot_->CandidatesNotice == urnet::LocationsFeedNoticeLoading"));
  UR_EXPECT_TRUE(BlockedHas(countries, "snapshot_->CandidatesNotice == urnet::LocationsFeedNoticeFailed"));
  UR_EXPECT_TRUE(BlockedHas(countries, "snapshot_->CandidatesNotice == urnet::LocationsFeedNoticeNoResults"));
  const std::string blocked = BlockedBody(page, "  void RenderBlocked() {");
  UR_EXPECT_TRUE(BlockedHas(blocked, "blocked = *snapshot_->BlockedLocations;"));
  UR_EXPECT_TRUE(BlockedHas(blocked, "controller_->unblock(location);"));
  UR_EXPECT_TRUE(BlockedHas(page, "controller_->setCandidateQuery(search_->get_text().raw());"));
}

// The sheet asks the Api nothing itself.
UR_TEST(BlockedLocationsWiring_NoAppCopyOfTheScreen) {
  const std::string page = ReadBlockedSource("SettingsPage.cpp");
  UR_EXPECT_TRUE(!page.empty());
  UR_EXPECT_FALSE(BlockedHas(page, "getNetworkBlockedLocations("));
  UR_EXPECT_FALSE(BlockedHas(page, "networkBlockLocation("));
  UR_EXPECT_FALSE(BlockedHas(page, "networkUnblockLocation("));
  UR_EXPECT_FALSE(BlockedHas(page, "getProviderLocations("));
}
