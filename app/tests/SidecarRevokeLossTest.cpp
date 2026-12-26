// A removal after which files open on no device any more, for good: what is lost stands before
// the button, the button says it, and only the plan the person read is signed. The pages need
// GTK and the SDK, so they are read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/settings/OtherDevicesScreen.cpp"); }

}  // namespace

UR_TEST(SidecarRevokeLoss_IsShownAndAskedBeforeItIsSigned) {
  const std::string page = Page();
  const std::string plan = wiring::FunctionBody(page, "void ShowPlan(");
  UR_EXPECT_TRUE(wiring::Before(plan, "ShowLoss(revocation);", "ShowFoot("));
  UR_EXPECT_TRUE(wiring::Contains(plan, "RevokeAct(revocation.loss_id)"));
  UR_EXPECT_TRUE(wiring::Contains(plan, "revocation.can_revoke}"));
  // the loss that was shown is the one that is signed, after the question and nowhere else
  const std::string ask = wiring::FunctionBody(page, "void AskRevoke(");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.revokeLosing("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.revoke("));
  UR_EXPECT_TRUE(wiring::Before(ask, "Confirm(", "c.revokeLosing(version, loss)"));
  UR_EXPECT_TRUE(wiring::Before(ask, "c.revokeLosing(version, loss)", "c.revoke(version)"));
}

UR_TEST(SidecarRevokeLoss_CountsWhatIsLost) {
  const std::string loss = wiring::FunctionBody(Page(), "void ShowLoss(");
  for (const char* count : {"lost_project_count", "lost_vault_count", "lost_other_count"})
    UR_EXPECT_TRUE_MSG(count, wiring::Contains(loss, std::string("revocation.") + count));
  // of an alarm's device no later time is offered: it may be somebody else's
  UR_EXPECT_TRUE(wiring::Contains(loss, "loss_hint_id == urnet::SidecarRevokeLossHintLater"));
  UR_EXPECT_TRUE(wiring::Contains(loss, "lossWay_.Show(later ?"));
}

UR_TEST(SidecarRevokeLoss_AnAlarmsAnswerLeadsToThePageThatAsksAgain) {
  const std::string open = wiring::FunctionBody(
      wiring::ReadCode("sidecar/settings/ApprovalsScreen.cpp"), "void OpenLoss(");
  UR_EXPECT_TRUE(wiring::Before(open, "c.dismissOutcome()", "context().open("));
  UR_EXPECT_TRUE(wiring::Before(open, "outcome_alarm_id", "outcome_device_key"));
  UR_EXPECT_TRUE(wiring::Contains(Page(), "c.chooseAlarm(alarm, device);"));
}
