// The settings that wait since a device was removed: nothing is chosen for the person, what is
// confirmed is what was read, and nothing leads there while nothing waits. The page needs GTK
// and the SDK, so it is read as text here; SidecarThreadWidgetTest.cpp presses a run's
// question.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/settings/ToConfirmScreen.cpp"); }

}  // namespace

UR_TEST(SidecarToConfirm_WhatIsConfirmedIsWhatWasRead) {
  const std::string page = Page();
  // the one confirmation, of the revision that was drawn, once its end was on screen
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.confirm("));
  UR_EXPECT_TRUE(wiring::Contains(page, "[this, revision = now.revision]"));
  UR_EXPECT_TRUE(wiring::Contains(page, "c.confirm(revision)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "confirm.approves = true;"));
  UR_EXPECT_TRUE(wiring::Contains(page, "false, now.can_confirm}"));
  // both values of a setting are among what has to be read
  UR_EXPECT_TRUE(wiring::Contains(page, "ToConfirmLines(*row.setting)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "SetFootRequest(shown);"));
}

UR_TEST(SidecarToConfirm_NothingIsChosenForThePerson) {
  const std::string page = Page();
  // a choice is made by a press alone, and shown as the snapshot has it
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.choose("));
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(page, "{ Choose(key, choice); }") +
                              wiring::CountOf(page, "[this, key = setting.key](bool on)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "row.SetChoice(shown.choice == choice);"));
  UR_EXPECT_TRUE(
      wiring::Contains(page, "shown.choice == urnet::SidecarSettingChoiceKeep"));
  // two values are a choice only where the sdk lets the person take the other one
  UR_EXPECT_TRUE(wiring::Contains(page, "if (rows[i].can_choose_theirs)"));
}

UR_TEST(SidecarToConfirm_NothingLeadsThereWhileNothingWaits) {
  const std::string words = wiring::ReadCode("sidecar/settings/ToConfirm.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      words, "0 < waits.count && (!forModels_ || waits.models || waits.remoteModels)"));
  UR_EXPECT_TRUE(wiring::Contains(
      words, "host_.signal_sidecar().connect([this] { host_.SetToConfirm({}); })"));
  const std::string rows = wiring::ReadCode("sidecar/settings/SettingsRows.cpp");
  UR_EXPECT_TRUE(wiring::Contains(rows, "if (toConfirm) {"));
  // the pages that have the row: what needs you, the Bot's own and a run
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/settings/ApprovalsScreen.cpp"),
                                  "head().AddCard(toConfirm_);"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/FeedScreen.cpp"),
                                  "head_.AddCard(toConfirm_);"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/RunScreen.cpp"),
                                  "make_managed<settings::ToConfirmRow>(context(), true)"));
}

// The run's question answers through the one place that answers any, and its way to the page
// answers nothing.
UR_TEST(SidecarToConfirm_ARunsQuestionAnswersOnce) {
  const std::string cards = wiring::ReadCode("sidecar/bot/RunCards.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(cards, "actions_.choose("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(cards, "actions_.openToConfirm(); }"));
  UR_EXPECT_TRUE(wiring::Contains(cards, "ValuesOf(request.settings)"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::ReadCode("sidecar/bot/RunScreen.cpp"),
      "act.openToConfirm = [this] { context().open({settings::kToConfirm}); };"));
}
