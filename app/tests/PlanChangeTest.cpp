// The sheet that changes a monthly card plan to yearly (PlanChange.hpp; owner,
// 2026-12-22): which lines, button and message each of the sdk's states has,
// when the bank's page opens and when the sheet closes. The amounts, the
// payment and what happened to it are the sdk's (PlanChangeViewController),
// tested there. The sheet and the window need GTK and the SDK, so their wiring
// is read as source.
// SPDX-License-Identifier: MPL-2.0
#include <cctype>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "PlanChange.hpp"
#include "TestHarness.hpp"
#include "WiringSource.hpp"

using namespace urnw::plan_change;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

namespace {

PlanChangeView PlanAt(std::string_view phase) {
  PlanChangeView view;
  view.phase = std::string(phase);
  view.amountDue = Amount{36670000, "USD"};
  view.credit = Amount{3330000, "USD"};
  view.endTimeMillis = 1829434800000;
  view.renewPrice = Amount{40000000, "USD"};
  return view;
}

bool CopyIs(const Copy* copy, const char* key, const char* english) {
  return copy != nullptr && std::string(copy->key) == key && std::string(copy->english) == english;
}

std::string PlanCompact(const std::string& text) {
  std::string out;
  for (const char c : text) {
    if (std::isspace(static_cast<unsigned char>(c)) == 0) out += c;
  }
  return out;
}

// Each needle occurs in `text`, whitespace aside, in this order.
void PlanInOrder(const std::string& text, std::initializer_list<const char*> needles) {
  const std::string compact = PlanCompact(text);
  size_t at = 0;
  for (const char* needle : needles) {
    const size_t found = compact.find(PlanCompact(needle), at);
    UR_EXPECT_TRUE_MSG(needle, found != std::string::npos);
    if (found == std::string::npos) return;
    at = found + 1;
  }
}

}  // namespace

// The lines in their order, each only with what the server sent, in the owner's
// words.
UR_TEST(planChangeLines) {
  const PlanChangeView view = PlanAt(kPhaseReady);
  const std::vector<Line> lines = LinesFor(view);
  UR_EXPECT_EQ(size_t{3}, lines.size());
  if (lines.size() == 3) {
    UR_EXPECT_TRUE(CopyIs(&lines[0].copy, "plan_change_to_pay_today", "To pay today: {}"));
    UR_EXPECT_TRUE(lines[0].amount == *view.amountDue && !lines[0].endTimeMillis);
    UR_EXPECT_TRUE(CopyIs(&lines[1].copy, "plan_change_credit",
                          "We took off {} for the unused days of your month."));
    UR_EXPECT_TRUE(lines[1].amount == *view.credit && !lines[1].endTimeMillis);
    UR_EXPECT_TRUE(CopyIs(&lines[2].copy, "plan_change_year_ends",
                          "Your year ends on {0}, then renews at {1} a year."));
    UR_EXPECT_TRUE(lines[2].amount == *view.renewPrice && lines[2].endTimeMillis == view.endTimeMillis);
  }
  // nothing taken off: no line about it
  PlanChangeView noCredit = view;
  noCredit.credit.reset();
  UR_EXPECT_EQ(size_t{2}, LinesFor(noCredit).size());
  // no date: no line promises one
  PlanChangeView noEnd = view;
  noEnd.endTimeMillis = 0;
  UR_EXPECT_EQ(size_t{2}, LinesFor(noEnd).size());
  UR_EXPECT_TRUE(LinesFor(PlanChangeView{}).empty());
  UR_EXPECT_TRUE(CopyIs(&kTitle, "buy_pro_change_to_yearly", "Change to yearly"));
  UR_EXPECT_TRUE(CopyIs(&kPay, "plan_change_pay", "Pay {}"));
}

// One button: pays the amount shown, opens the bank's page again, or reads
// again. While a payment is on its way it waits, so one press pays once.
UR_TEST(planChangeCommands) {
  UR_EXPECT_TRUE(CommandFor(PlanAt(kPhaseReady)) == Command::Pay);
  UR_EXPECT_TRUE(CommandEnabled(PlanAt(kPhaseReady)) && !Busy(PlanAt(kPhaseReady)));
  UR_EXPECT_TRUE(CommandFor(PlanAt(kPhasePaying)) == Command::Pay);
  UR_EXPECT_TRUE(!CommandEnabled(PlanAt(kPhasePaying)) && Busy(PlanAt(kPhasePaying)));
  UR_EXPECT_TRUE(CommandFor(PlanAt(kPhaseConfirm)) == Command::Confirm);
  UR_EXPECT_TRUE(CommandEnabled(PlanAt(kPhaseConfirm)) && !Busy(PlanAt(kPhaseConfirm)));
  PlanChangeView loading;
  loading.phase = std::string(kPhaseLoading);
  UR_EXPECT_TRUE(CommandFor(loading) == Command::None && !CommandEnabled(loading) && Busy(loading));
  PlanChangeView failed;
  failed.phase = std::string(kPhaseLoadFailed);
  UR_EXPECT_TRUE(CommandFor(failed) == Command::TryAgain && CommandEnabled(failed) && !Busy(failed));
}

// A failed payment keeps the button and says whether money moved, in the words
// every payment uses; the bank's request has its own.
UR_TEST(planChangeMessages) {
  UR_EXPECT_TRUE(MessageFor(PlanAt(kPhaseReady)) == nullptr);
  UR_EXPECT_TRUE(CopyIs(MessageFor(PlanAt(kPhaseConfirm)), "plan_change_bank_confirm",
                        "Your bank wants to confirm this payment. Finish it in the browser, then "
                        "come back here."));
  struct Case {
    const char* key;
    const char* english;
  };
  for (const Case& c : {
           Case{"payment_failed_not_charged",
                "Your payment didn't go through, and nothing was charged. Try again, or pay another way."},
           Case{"payment_outcome_unknown",
                "We couldn't tell whether your payment went through. Check your plan in a few "
                "minutes before you pay again."},
           Case{"site_payment_error_outcome_unknown",
                "We couldn't confirm checkout started. Nothing was charged, so you can try again."},
       }) {
    PlanChangeView view = PlanAt(kPhaseReady);
    view.messageKey = c.key;
    UR_EXPECT_TRUE_MSG(c.key, CopyIs(MessageFor(view), c.key, c.english));
    UR_EXPECT_TRUE_MSG(c.key, CommandEnabled(view));
  }
  // a message from a newer sdk never reads as "nothing was charged"
  PlanChangeView newer = PlanAt(kPhaseReady);
  newer.messageKey = "a_message_from_a_newer_sdk";
  UR_EXPECT_TRUE(MessageFor(newer) != nullptr &&
                 std::string(MessageFor(newer)->key) == "payment_outcome_unknown");
}

// The sheet closes by itself exactly when there is nothing left to do in it.
UR_TEST(planChangeLeaving) {
  UR_EXPECT_TRUE(LeaveFor(PlanAt(kPhaseChanged)) == Leave::Changed);
  UR_EXPECT_TRUE(LeaveFor(PlanAt(kPhasePastDue)) == Leave::PastDue);
  UR_EXPECT_TRUE(LeaveFor(PlanAt(kPhaseUnavailable)) == Leave::OpenPlans);
  for (const std::string_view phase :
       {kPhaseNone, kPhaseLoading, kPhaseLoadFailed, kPhaseReady, kPhasePaying, kPhaseConfirm}) {
    UR_EXPECT_TRUE_MSG(std::string(phase), LeaveFor(PlanAt(phase)) == Leave::Stay);
  }
}

// The bank's page opens once by itself, not at every state the sdk reports.
UR_TEST(planChangeTheBanksPageOpensOnce) {
  PlanChangeView confirm = PlanAt(kPhaseConfirm);
  confirm.confirmUrl = "https://bank.example/confirm";
  UR_EXPECT_TRUE(OpensConfirmation(PlanAt(kPhasePaying), confirm));
  UR_EXPECT_FALSE(OpensConfirmation(confirm, confirm));
  PlanChangeView next = confirm;
  next.confirmUrl = "https://bank.example/again";
  UR_EXPECT_TRUE(OpensConfirmation(confirm, next));
  UR_EXPECT_FALSE(OpensConfirmation(PlanAt(kPhasePaying), PlanAt(kPhaseConfirm)));
}

// The sheet has one controller per opening and closes it as it hides, only
// marshals the listener, pays through the controller alone, and the window
// reads the balance again once it closed, whatever became of the payment.
UR_TEST(planChangeSheetWiring) {
  const std::string sheet = ReadCode("PlanChangeSheet.cpp");
  PlanInOrder(FunctionBody(sheet, "PlanChangeSheet::PlanChangeSheet(Gtk::Window& parent, SdkHost& host) : host_(host) {"),
              {"signal_hide().connect([this] {", "StopController();", "if (on_closed) on_closed(left_);"});
  PlanInOrder(FunctionBody(sheet, "void PlanChangeSheet::StartController() {"),
              {"StopController();", "if (host_.IsLoggedIn()) {",
               "urnet::newPlanChangeViewController(host_.api())", "plan_change::kPhaseLoadFailed",
               "plan_change::kMessageNotStarted", "controller_->addPlanChangeListener(",
               "PostToMain(", "if (*epoch != issued || !controller_) return;",
               "Apply(ViewFromSdk(controller_->getState()));", "controller_->open();"});
  PlanInOrder(FunctionBody(sheet, "void PlanChangeSheet::StopController() {"),
              {"++*epoch_;", "controllerSub_.reset();", "controller_->close();", "controller_.reset();"});
  PlanInOrder(FunctionBody(sheet, "void PlanChangeSheet::RunCommand() {"),
              {"if (!plan_change::CommandEnabled(view_)) return;", "case Command::Pay:",
               "controller_->pay();", "case Command::Confirm:", "OpenConfirmation();"});
  PlanInOrder(FunctionBody(sheet, "void PlanChangeSheet::Apply(PlanChangeView view) {"),
              {"plan_change::OpensConfirmation(view_, view);", "left_ = plan_change::LeaveFor(view_);",
               "set_visible(false);", "if (confirm) OpenConfirmation();"});
  PlanInOrder(FunctionBody(ReadCode("MainWindow.cpp"), "void MainWindow::OpenPlanChange() {"),
              {"planChangeSheet_->on_closed = [this](plan_change::Leave left) {",
               "if (!host_.IsLoggedIn()) return;", "balance_.FetchNow();",
               "balance_.RefreshSubscriptionState();", "if (left == plan_change::Leave::OpenPlans)",
               "OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_GET_PRO", "planChangeSheet_->Open();"});
}
