// The points leaderboard's own flags, "Show my network name" and the emoji
// tag, are the sdk's PointsLeaderboardViewController's (owner 2026-12-08: "Fix
// now, through the SDK"), read from the sources with their comments blanked:
//   - the switch and the emoji save go through the controller (SetPublic,
//     SetEmojiTag), which holds the new value in `me` until a page asked after
//     the change lands and puts the server's value back on failure. The page
//     called the api itself and guarded the snap-back of the refresh that
//     followed with its own edit clocks (ownFlagsClock_ and the like).
//   - the controller is the one source of the switch on both boards: the
//     Protocol card's switch was seeded from the Protocol board's own place
//     (ApplyProtocolPublic, ProtocolBoard::PublicName) while the controller
//     was not open. The controller opens on the Api (no device needed) whenever
//     a board with the switch shows, and closes at sign-out.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(LeaderboardSdkFlags_TheSwitchAndTheEmojiGoThroughTheController) {
  const std::string page = ReadCode("EarningsPage.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void EarningsPage::RequestPointsPublic(bool requested)"),
                          "pointsVc_->setPublic("));
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void EarningsPage::SaveEmojiTag("),
                          "pointsVc_->setEmojiTag(tag,"));
  UR_EXPECT_FALSE(Contains(page, "api().setPointsLeaderboardPublic("));
  UR_EXPECT_FALSE(Contains(page, "api().setEmojiTag("));
  // the page's own watchdog and result handling of the set
  UR_EXPECT_FALSE(Contains(page, "ApplyPointsPublicResult"));
  UR_EXPECT_FALSE(Contains(page + ReadCode("EarningsPage.hpp"), "pointsPublicFlow_"));
}

UR_TEST(LeaderboardSdkFlags_NoEditClocks) {
  const std::string both = ReadCode("EarningsPage.cpp") + ReadCode("EarningsPage.hpp");
  UR_EXPECT_FALSE(Contains(both, "ownFlags"));
  // the flags are read from the controller on every change, unguarded
  const std::string read =
      FunctionBody(ReadCode("EarningsPage.cpp"), "void EarningsPage::ReadPointsBoard()");
  UR_EXPECT_TRUE(Contains(read, "settingPointsPublic_ = pointsVc_->isSettingPublic();"));
  UR_EXPECT_TRUE(Before(read, "if (auto me = pointsVc_->getMe()) {",
                        "pointsPublic_ = me->PointsLeaderboardPublic;"));
  UR_EXPECT_TRUE(Contains(read, "emojiTag_ = pointsMe_ ? pointsMe_->emojiTag : std::string();"));
}

UR_TEST(LeaderboardSdkFlags_TheControllerIsTheSwitchsOneSource) {
  const std::string page = ReadCode("EarningsPage.cpp");
  UR_EXPECT_FALSE(Contains(page + ReadCode("EarningsPage.hpp"), "ApplyProtocolPublic"));
  UR_EXPECT_FALSE(Contains(ReadCode("ProtocolBoard.hpp") + ReadCode("ProtocolBoard.cpp"),
                           "PublicName("));
  // both switches take a change only once `me` has said what it is
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "bool EarningsPage::PointsSwitchSensitive() const"),
                          "return pointsVc_.has_value() && pointsMeKnown_;"));
  // a change on its way holds the switch, undimmed, and takes no second press
  UR_EXPECT_TRUE(Contains(page, "kit::SetSwitchWaiting(*pointsPublicToggle_, settingPointsPublic_);"));
  UR_EXPECT_TRUE(Contains(page, "protocol_->SetPublicWaiting(settingPointsPublic_);"));
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void EarningsPage::SetPointsToggle(bool on)"),
                          "protocol_->SetPublic(on, PointsSwitchSensitive());"));
  // open whenever a board with the switch shows
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void EarningsPage::OnBoardTabChanged()"),
                          "if (points || protocol) EnsurePointsBoard();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void EarningsPage::Load()"),
                          "if (pointsBoardShowing_ || protocolBoardShowing_) EnsurePointsBoard();"));
}

UR_TEST(LeaderboardSdkFlags_TheControllerOpensOnTheApiPerSignIn) {
  const std::string page = ReadCode("EarningsPage.cpp");
  const std::string ensure = FunctionBody(page, "void EarningsPage::EnsurePointsBoard()");
  UR_EXPECT_TRUE(Contains(ensure, "host_.api().openPointsLeaderboardViewController()"));
  UR_EXPECT_FALSE(Contains(ensure, "hasDevice()"));
  UR_EXPECT_FALSE(Contains(page, "device().openPointsLeaderboardViewController("));
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void EarningsPage::ReleasePointsBoard()"),
                          "pointsVc_->close();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void EarningsPage::ResetForSignOut()"),
                          "ClosePointsBoard();"));
}
