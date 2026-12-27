// What pay as you go shows for each field that the sdk sets
// (sidecar/bot/compute/PaygoView.hpp), with the field on and off, and that the page hands
// on what the person does and decides nothing. The page needs GTK and the SDK, so it is
// read as text here; ComputeBarTest.cpp draws it on a display with a fake controller.
// SPDX-License-Identifier: MPL-2.0
#include <optional>
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/bot/compute/PaygoView.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using urnw::sidecar::bot::PaygoAskView;
using urnw::sidecar::bot::PaygoAskViewOf;
using urnw::sidecar::bot::PaygoPageView;
using urnw::sidecar::bot::PaygoPageViewOf;
using urnw::sidecar::bot::PaygoRefused;
using urnw::sidecar::bot::PaygoRowOf;
using urnw::sidecar::bot::PaygoState;
using Said = PaygoAskView::Said;
using Limit = PaygoAskView::Limit;
using Why = PaygoPageView::Why;
using NotOpened = PaygoPageView::NotOpened;

struct FakeAsk {
  std::string kind = "on";
  std::string revision = "p1";
  std::string limit_id;
  std::string limit_reason_id;
  std::string state;
  std::string error_id;
};

// The fields of urnet::SidecarComputePaygo that the page's view reads. As it is made it is
// a store's: it shows the state, and nothing can be done.
struct FakePaygo {
  std::string state = "on";
  bool can_turn_on = false;
  bool can_turn_off = false;
  std::string web_id;
  std::string reason_id;
  bool can_open_billing = false;
  std::string page_state;
  std::string page_error_id;
  std::string setup_refused_id;
  bool account_sign_in_first = false;
  std::optional<FakeAsk> ask;
};

FakeAsk In(const char* kind, const char* state, const char* errorId = "") {
  FakeAsk ask;
  ask.kind = kind;
  ask.state = state;
  ask.error_id = errorId;
  return ask;
}

UR_TEST(ComputePaygo_the_row_is_there_where_there_is_something_to_say) {
  for (const bool showsOff : {false, true}) {
    UR_EXPECT_TRUE(PaygoRowOf("on", showsOff) == PaygoState::On);
    UR_EXPECT_TRUE(PaygoRowOf("suspended", showsOff) == PaygoState::Suspended);
    UR_EXPECT_TRUE(PaygoRowOf("", showsOff) == PaygoState::None);
    UR_EXPECT_TRUE(PaygoRowOf("another", showsOff) == PaygoState::None);
  }
  UR_EXPECT_TRUE(PaygoRowOf("off", true) == PaygoState::Off);
  UR_EXPECT_TRUE(PaygoRowOf("off", false) == PaygoState::None);
}

UR_TEST(ComputePaygo_a_store_shows_the_state_and_nothing_to_press) {
  for (const char* state : {"on", "off", "suspended"}) {
    FakePaygo paygo;
    paygo.state = state;
    const PaygoPageView view = PaygoPageViewOf(paygo);
    UR_EXPECT_TRUE(view.state != PaygoState::None);
    UR_EXPECT_FALSE(view.pay || view.setUp || view.stop || view.web || view.billing);
    UR_EXPECT_TRUE(view.why == Why::None && view.notOpened == NotOpened::None && !view.opening);
  }
}

UR_TEST(ComputePaygo_each_part_of_the_page_has_its_own_field) {
  FakePaygo on;
  on.can_turn_on = true;
  PaygoPageView view = PaygoPageViewOf(on);
  UR_EXPECT_TRUE(view.setUp && !view.stop && !view.web && !view.billing && !view.pay);
  FakePaygo off;
  off.can_turn_off = true;
  view = PaygoPageViewOf(off);
  UR_EXPECT_TRUE(view.stop && !view.setUp && !view.web && !view.billing && !view.pay);
  FakePaygo web;
  web.web_id = "compute";
  view = PaygoPageViewOf(web);
  UR_EXPECT_TRUE(view.web && !view.setUp && !view.stop && !view.billing);
  web.web_id = "another";
  UR_EXPECT_FALSE(PaygoPageViewOf(web).web);
  FakePaygo billing;
  billing.can_open_billing = true;
  view = PaygoPageViewOf(billing);
  UR_EXPECT_TRUE(view.billing && !view.pay && !view.setUp && !view.stop && !view.web);
  billing.state = "suspended";
  UR_EXPECT_TRUE(PaygoPageViewOf(billing).pay);
}

// Why the account's sign-in is asked for stands over what asks for it, and nowhere else.
UR_TEST(ComputePaygo_the_sign_in_is_said_before_the_press) {
  FakePaygo paygo;
  paygo.account_sign_in_first = true;
  UR_EXPECT_FALSE(PaygoPageViewOf(paygo).signInFirst);
  paygo.can_turn_off = true;
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).signInFirst && PaygoPageViewOf(paygo).stop);
  paygo.account_sign_in_first = false;
  UR_EXPECT_FALSE(PaygoPageViewOf(paygo).signInFirst);
}

// The app's sign-in opens for the handoff alone, which a press makes: never because a sheet
// opened or because it will be needed. What came of it is told once either way.
UR_TEST(ComputePaygo_the_sign_in_opens_for_the_handoff_alone) {
  const std::string plans = wiring::ReadCode("sidecar/bot/compute/Plans.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(plans, "SignInToAccount("));
  UR_EXPECT_TRUE(wiring::Before(plans, "urnet::SidecarComputeHandoffAccountSignIn",
                                "host.SignInToAccount(why,"));
  UR_EXPECT_TRUE(wiring::Contains(
      plans, "done(kept ? urnet::SidecarComputeOutcomeDone : "
             "urnet::SidecarComputeOutcomeCancelled);"));
  for (const char* page : {"sidecar/bot/compute/PlanSheet.cpp", "sidecar/bot/compute/PaygoPage.cpp",
                           "sidecar/bot/compute/ComputeScreen.cpp"})
    UR_EXPECT_FALSE(wiring::Contains(wiring::ReadCode(page), "SignInToAccount("));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string opens = wiring::FunctionBody(window, "void MainWindow::OpenAccountSignIn(");
  UR_EXPECT_TRUE(wiring::Before(opens, "if (then) then(false);", "accountSignInOpen_ = true;"));
  const std::string closes = wiring::FunctionBody(window, "void MainWindow::CloseAccountSignIn(");
  UR_EXPECT_TRUE(wiring::Before(closes, "sheetsAside_.Return();", "then(false)"));
  UR_EXPECT_TRUE(wiring::Before(closes, "then(false)", "then(true)"));
}

// No money moved while the sign-in is asked for, so the sheet says nothing of any.
UR_TEST(ComputePaygo_a_sign_in_is_no_payment_and_no_failure) {
  const std::string words = wiring::FunctionBody(
      wiring::ReadCode("sidecar/bot/compute/PlanWords.cpp"), "PlanSays PlanSaysOf(");
  UR_EXPECT_TRUE(wiring::Contains(words, "SidecarComputePurchaseAccountSignIn)\n    return {\"\","));
}

UR_TEST(ComputePaygo_why_nothing_can_be_changed) {
  FakePaygo paygo;
  paygo.reason_id = "may_not_buy";
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).why == Why::Role);
  paygo.reason_id = "sales_closed";
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).why == Why::Closed);
}

UR_TEST(ComputePaygo_a_setup_that_is_not_used_says_why_once) {
  FakePaygo paygo;
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).refused == PaygoRefused::None);
  paygo.setup_refused_id = "paygo_setup_changed";
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).refused == PaygoRefused::Changed);
  paygo.setup_refused_id = "paygo_setup_other";  // of a later sdk
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).refused == PaygoRefused::Changed);
  paygo.setup_refused_id = "paygo_setup_card";
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).refused == PaygoRefused::Card);
  // the form that waited for it says it, and another failure of the form doesn't hide it
  paygo.ask = In("on", "failed", "paygo_setup_card");
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).refused == PaygoRefused::None);
  paygo.ask = In("on", "failed", "offline");
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).refused == PaygoRefused::Card);
  paygo.ask = In("", "");
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).refused == PaygoRefused::Card);
}

UR_TEST(ComputePaygo_the_card_companys_page_opens_or_says_why_not) {
  FakePaygo paygo;
  paygo.can_open_billing = true;
  paygo.page_state = "sending";
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).opening);
  paygo.page_state = "failed";
  paygo.page_error_id = "no_customer";
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).notOpened == NotOpened::NoCustomer);
  paygo.page_error_id = "offline";
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).notOpened == NotOpened::Failed);
  UR_EXPECT_FALSE(PaygoPageViewOf(paygo).opening);
  // ur.io's page can fail to open too
  paygo.can_open_billing = false;
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).notOpened == NotOpened::None);
  paygo.web_id = "compute";
  UR_EXPECT_TRUE(PaygoPageViewOf(paygo).notOpened == NotOpened::Failed);
}

UR_TEST(ComputePaygo_nothing_is_sent_without_a_revision_or_twice) {
  for (const char* kind : {"on", "off"}) {
    PaygoAskView view = PaygoAskViewOf(In(kind, ""));
    UR_EXPECT_TRUE(view.sends && !view.sending && view.said == Said::Nothing);
    FakeAsk nothing = In(kind, "");
    nothing.revision.clear();
    UR_EXPECT_FALSE(PaygoAskViewOf(nothing).sends);
    view = PaygoAskViewOf(In(kind, "sending"));
    UR_EXPECT_TRUE(view.sending && !view.sends && !view.isOver);
    view = PaygoAskViewOf(In(kind, "done"));
    UR_EXPECT_TRUE(view.isOver && !view.sends && view.said == Said::Nothing);
  }
}

UR_TEST(ComputePaygo_a_page_that_opened_has_not_turned_it_on) {
  const PaygoAskView view = PaygoAskViewOf(In("on", "opened"));
  UR_EXPECT_TRUE(view.said == Said::PageOpened && !view.isOver);
  UR_EXPECT_TRUE(view.sends);  // which opens the page again
}

UR_TEST(ComputePaygo_a_lost_answer_is_neither_a_failure_nor_off) {
  const PaygoAskView view = PaygoAskViewOf(In("off", "unknown", "unanswered"));
  UR_EXPECT_TRUE(view.said == Said::Unknown && view.again && view.sends && !view.isOver);
}

UR_TEST(ComputePaygo_each_failure_has_its_own_words) {
  struct Case {
    const char* id;
    Said said;
  };
  for (const char* kind : {"on", "off"}) {
    for (const Case& at :
         {Case{"offer_changed", Said::Changed}, Case{"may_not_buy", Said::Role},
          Case{"sales_closed", Said::Closed}, Case{"invoice_unpaid", Said::Unpaid},
          Case{"guest_sign_in_required", Said::Guest}, Case{"sign_in_again", Said::SignInAgain},
          Case{"offline", Said::Offline}, Case{"rate_limited", Said::Busy},
          Case{"no_browser", Said::NoBrowser}, Case{"paygo_setup_changed", Said::SetupChanged},
          Case{"paygo_setup_card", Said::SetupCard}}) {
      UR_EXPECT_TRUE(PaygoAskViewOf(In(kind, "failed", at.id)).said == at.said);
    }
  }
  for (const char* other : {"", "failed", "balance_cap"}) {
    UR_EXPECT_TRUE(PaygoAskViewOf(In("on", "failed", other)).said == Said::PageFailed);
    UR_EXPECT_TRUE(PaygoAskViewOf(In("off", "failed", other)).said == Said::OffFailed);
  }
  // it may be sent again with what holds now, and not where nothing does
  UR_EXPECT_TRUE(PaygoAskViewOf(In("on", "failed", "offer_changed")).sends);
}

UR_TEST(ComputePaygo_the_limit_that_is_not_taken_says_why) {
  struct Case {
    const char* id;
    Limit limit;
  };
  for (const Case& at : {Case{"amount", Limit::Amount}, Case{"max", Limit::Max},
                         Case{"step", Limit::Step}, Case{"added", Limit::Added},
                         Case{"first_invoice", Limit::First}, Case{"another", Limit::Other}}) {
    FakeAsk ask;
    ask.limit_id = "cap";
    ask.limit_reason_id = at.id;
    UR_EXPECT_TRUE(PaygoAskViewOf(ask).limit == at.limit);
  }
  UR_EXPECT_TRUE(PaygoAskViewOf(FakeAsk{}).limit == Limit::None);
}

UR_TEST(ComputePaygo_the_page_hands_on_what_the_sdk_says) {
  const std::string page = wiring::ReadCode("sidecar/bot/compute/PaygoPage.cpp");
  const std::string screen = wiring::ReadCode("sidecar/bot/compute/ComputeScreen.cpp");
  for (const char* call : {"c.refresh()", "c.closePaygo()", "c.askPaygo(kind)",
                           "c.setPaygoLimit(limitId, text)", "c.sendPaygo(revision)",
                           "c.openPaygoWeb()", "c.openBilling()"}) {
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, call));
  }
  // the row opens it, and each way off the page is the one that closes it
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(screen, "c.openPaygo()"));
  const std::string leave = wiring::FunctionBody(screen, "void ComputeScreen::LeavePaygo(");
  UR_EXPECT_TRUE(wiring::Contains(leave, "paygo_->Leave()"));
  for (const char* way : {"ComputeScreen::~ComputeScreen(", "void ComputeScreen::OpenList(",
                          "void ComputeScreen::DrawPaygo("}) {
    UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(screen, way), "LeavePaygo()"));
  }
  // no amount that was typed is read here, and no build is asked for
  for (const char* never :
       {"stoll", "stod", "strtod", "UrDistribution", "SidecarComputeWebComputeUrl"}) {
    UR_EXPECT_FALSE(wiring::Contains(page, never));
  }
}

// The Compute plans can wait for enclaves while credit is on sale (decision 1533): the button and
// a payment that was refused for it say so, and never that credit isn't on sale.
UR_TEST(ComputePlans_closed_plans_say_that_they_are_not_available_yet) {
  const std::string words = wiring::ReadCode("sidecar/bot/compute/PlanWords.cpp");
  UR_EXPECT_TRUE(wiring::Before(words, "error == urnet::SidecarComputeErrorPlansClosed)",
                                "T_(\"compute_plans_closed\", \"Not available yet\")"));
  const std::string reason =
      wiring::FunctionBody(words, "std::string PlanReasonWords(const std::string& reason) {");
  UR_EXPECT_TRUE(wiring::Before(reason, "reason == urnet::SidecarComputeReasonPlansClosed)",
                                "T_(\"compute_plans_closed\""));
  // days that nobody could spend credit are a line with no amount and nothing to press
  const std::string credit = wiring::FunctionBody(
      wiring::ReadCode("sidecar/bot/compute/ComputeScreen.cpp"), "void DrawCredit(");
  UR_EXPECT_TRUE(wiring::Before(credit, "SidecarComputeCreditExtended", "row.SetValue(\"\");"));
  UR_EXPECT_TRUE(wiring::Before(credit, "row.OnPress({});", "CreditWords(credit.kind)"));
}

}  // namespace
