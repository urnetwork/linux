// The page Spam: which model reads the mail and what is reported are the controller's, a
// model that is paid for or not on this device is asked about first, and what a report
// sends is said beside its switch.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/burner/BurnerRules.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/burner/SpamScreen.cpp"); }

}  // namespace

UR_TEST(SidecarMailSpam_AsksBeforeAModelReadsTheMail) {
  const std::string model = wiring::FunctionBody(
      Page(), "void DrawModel(Row& row, const Choice& choice, const std::string& refused)");
  UR_EXPECT_TRUE(wiring::Contains(model, "if (!choice.can_choose)"));
  UR_EXPECT_TRUE(wiring::Before(model, "urnet::SidecarMailSpamKindFilter", "Confirm(*this,"));
  UR_EXPECT_TRUE(wiring::Contains(model, "\"burner_spam_model_ask_line\""));
}

UR_TEST(SidecarMailSpam_SaysWhatAReportSendsAndWaits) {
  const std::string reports =
      wiring::FunctionBody(Page(), "void DrawReports(const SpamSnapshot& snapshot)");
  UR_EXPECT_TRUE(wiring::Before(reports, "\"burner_spam_report_notice\"",
                                "if (snapshot.reports_wait)"));
  UR_EXPECT_TRUE(wiring::Contains(reports, "\"burner_spam_report_agree\""));
  // the answer goes with the number of the mail it is about
  for (const char* file : {"MailListScreen", "MessageScreen"})
    UR_EXPECT_EQ(
        size_t{1},
        wiring::CountOf(wiring::ReadCode("sidecar/burner/" + std::string(file) + ".cpp"),
                        "mail.answerSpamReport(number, report)"));
}

// Marking as spam reports nothing: a report goes out by the person's own press, and never
// before the notice of it could be read to its end.
UR_TEST(SidecarMailSpam_AReportIsThePersonsPress) {
  const std::string parts = wiring::ReadCode("sidecar/burner/BurnerParts.cpp");
  const std::string ask = wiring::FunctionBody(parts, "void NoticeBar::AskReport()");
  UR_EXPECT_TRUE(wiring::Contains(ask, "report_->SetAccept(*yes, notice, true);"));
  UR_EXPECT_TRUE(wiring::Contains(ask, "if (number == number_) Report(yes);"));
  UR_EXPECT_TRUE(wiring::CountOf(parts, "Report(true);") == 1);
  UR_EXPECT_TRUE(wiring::Before(parts, "now_->report_notice_seen) {", "Report(true);"));
}

UR_TEST(SidecarMailSpam_EachStateOfAReportHasWords) {
  using urnw::sidecar::burner::ReportWords;
  for (const char* state : {"sending", "sent", "waiting", "failed", "refused", "nobody"})
    UR_EXPECT_TRUE_MSG(state, ReportWords(state).english != nullptr);
  UR_EXPECT_TRUE(ReportWords("").english == nullptr);
  UR_EXPECT_TRUE(std::string(urnw::sidecar::burner::ActWords("report").english) == "Report spam");
}
