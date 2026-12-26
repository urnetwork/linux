// What the question whether to give a credit back to its card says in each of the sdk's
// states (sidecar/bot/compute/RefundView.hpp), and that the page hands on what the sdk
// says and decides nothing. The page needs GTK and the SDK, so it is read as text here;
// ComputeBarTest.cpp draws the sheets on a display.
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/bot/compute/RefundView.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using urnw::sidecar::bot::RefundView;
using urnw::sidecar::bot::RefundViewOf;
using Said = RefundView::Said;
using Send = RefundView::Send;

// The fields of urnet::SidecarComputeRefund that the sheet's view reads.
struct FakeRefund {
  std::string state;
  std::string error_id;
  std::string revision = "r1";
  int64_t stays_nano_usd = 0;
  bool after_known = true;
};

FakeRefund In(const char* state, const char* errorId = "", const char* revision = "r1") {
  FakeRefund refund;
  refund.state = state;
  refund.error_id = errorId;
  refund.revision = revision;
  return refund;
}

UR_TEST(ComputeRefund_the_question_says_what_goes_back) {
  const RefundView view = RefundViewOf(In(""));
  UR_EXPECT_TRUE(view.said == Said::Nothing && view.amounts && view.after && !view.stays);
  UR_EXPECT_TRUE(view.send == Send::Refund && !view.isOver);
  FakeRefund part = In("");
  part.stays_nano_usd = 1;
  part.after_known = false;
  UR_EXPECT_TRUE(RefundViewOf(part).stays && !RefundViewOf(part).after);
}

UR_TEST(ComputeRefund_nothing_is_sent_twice_while_it_sends) {
  const RefundView view = RefundViewOf(In("sending"));
  UR_EXPECT_TRUE(view.said == Said::Nothing && view.amounts && view.send == Send::Sending);
  UR_EXPECT_FALSE(view.isOver);
}

UR_TEST(ComputeRefund_done_says_that_alone) {
  // also where a revision came with it
  for (const char* revision : {"", "r1"}) {
    const RefundView view = RefundViewOf(In("done", "", revision));
    UR_EXPECT_TRUE(view.said == Said::Done && !view.amounts && !view.stays && !view.after);
    UR_EXPECT_TRUE(view.send == Send::None && view.isOver);
  }
}

UR_TEST(ComputeRefund_a_lost_answer_is_neither_a_failure_nor_a_refund) {
  const RefundView view = RefundViewOf(In("unknown", "unanswered"));
  UR_EXPECT_TRUE(view.said == Said::Unknown && view.amounts && view.send == Send::Again);
  UR_EXPECT_FALSE(view.isOver);
  const RefundView nothing = RefundViewOf(In("unknown", "unanswered", ""));
  UR_EXPECT_TRUE(nothing.said == Said::Unknown && !nothing.amounts && nothing.send == Send::None);
  UR_EXPECT_FALSE(nothing.isOver);
}

UR_TEST(ComputeRefund_each_failure_has_its_own_words) {
  UR_EXPECT_TRUE(RefundViewOf(In("failed", "offer_changed")).said == Said::Changed);
  UR_EXPECT_TRUE(RefundViewOf(In("failed", "not_refundable")).said == Said::Spent);
  UR_EXPECT_TRUE(RefundViewOf(In("failed", "may_not_refund")).said == Said::NotAllowed);
  UR_EXPECT_TRUE(RefundViewOf(In("failed", "rate_limited")).said == Said::Failed);
  UR_EXPECT_TRUE(RefundViewOf(In("failed")).said == Said::Failed);
  // with an amount of now it can be sent again, and without one there is only Done
  const RefundView changed = RefundViewOf(In("failed", "offer_changed"));
  UR_EXPECT_TRUE(changed.amounts && changed.send == Send::Refund && !changed.isOver);
  const RefundView spent = RefundViewOf(In("failed", "not_refundable", ""));
  UR_EXPECT_TRUE(!spent.amounts && spent.send == Send::None && spent.isOver);
}

UR_TEST(ComputeRefund_the_page_hands_on_what_the_sdk_says) {
  const std::string screen = wiring::ReadCode("sidecar/bot/compute/ComputeScreen.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(screen, "openRefund("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(screen, "sendRefund("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(screen, "closeRefund("));
  // the row asks for the question by the credit's key, and a store's never does
  const std::string way = wiring::FunctionBody(screen, "ComputeScreen::RefundOf(");
  UR_EXPECT_TRUE(wiring::Contains(way, "c.openRefund(key);"));
  UR_EXPECT_TRUE(wiring::Before(way, "openRefund(", "SidecarComputeRefundByAppStore"));
  const std::string draw = wiring::FunctionBody(screen, "void ComputeScreen::DrawRefund(");
  UR_EXPECT_TRUE(wiring::Contains(draw, "c.sendRefund(revision);"));
  UR_EXPECT_TRUE(wiring::Contains(draw, "snapshot->refund->open"));
  // the sdk reads again by itself, and the amounts are its own
  UR_EXPECT_FALSE(wiring::Contains(draw, "refresh("));
  UR_EXPECT_FALSE(wiring::Contains(screen, "refundable_nano_usd"));
}

}  // namespace
