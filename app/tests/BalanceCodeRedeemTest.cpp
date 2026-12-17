// The redeem sheet's answer for a balance-code redeem (BalanceCodeRedeem.hpp)
// and its wiring to the SDK (UPGRADE.md D2). What the redeem did is the SDK's
// (owner 2026-12-08: "Fix now, through the SDK"):
// urnet::Api::redeemBalanceCodeAndClassify sends the code as typed, reads the
// network's redeemed-code list when the redeem did not credit, and
// classifies, so a retry after a lost-but-credited response reads "already
// redeemed", never "invalid" (its rules are the SDK's Go tests). The sheet ran
// that flow itself, with a port of Go's unicode tables to search the list and
// a read of the server's "already redeemed" words; both are gone. An empty
// answer is unknown, never success. A gift code's year of Pro confirms as "A
// year of Pro is yours." or the day a queued year starts, and reads "A year of
// Pro" in both redeemed-code lists, never "+0 B". The sheet needs GTK and the
// SDK, so its wiring is read as text.
//
// SPDX-License-Identifier: MPL-2.0
#include "BalanceCodeRedeem.hpp"
#include "TestHarness.hpp"

#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

using urnw::BalanceCodeRedeemNotice;
using urnw::BalanceCodeRedeemNoticeFor;
using urnw::IsProGiftCode;
using urnw::ShowsQueuedGiftLine;

std::string ReadSource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

size_t Count(const std::string& haystack, const std::string& needle) {
  size_t n = 0;
  for (size_t at = haystack.find(needle); at != std::string::npos;
       at = haystack.find(needle, at + needle.size())) {
    ++n;
  }
  return n;
}

UR_TEST(balanceCodeOutcomesMapToTheirNotices) {
  UR_EXPECT_TRUE(BalanceCodeRedeemNoticeFor("redeemed") == BalanceCodeRedeemNotice::Redeemed);
  UR_EXPECT_TRUE(BalanceCodeRedeemNoticeFor("already_redeemed") ==
                 BalanceCodeRedeemNotice::AlreadyRedeemed);
  // another network's code has its own notice, never the data line
  UR_EXPECT_TRUE(BalanceCodeRedeemNoticeFor("redeemed_elsewhere") ==
                 BalanceCodeRedeemNotice::RedeemedElsewhere);
  UR_EXPECT_TRUE(std::string(urnw::kBalanceCodeRedeemOutcomeRedeemedElsewhere) ==
                 "redeemed_elsewhere");
  UR_EXPECT_TRUE(BalanceCodeRedeemNoticeFor("invalid") == BalanceCodeRedeemNotice::Invalid);
  UR_EXPECT_TRUE(BalanceCodeRedeemNoticeFor("unknown") == BalanceCodeRedeemNotice::Unknown);
  // a discounted gift pack's refused year: the buyer's own account, or one
  // that got the welcome offer (owner 2026-11-30), never "invalid"
  UR_EXPECT_TRUE(BalanceCodeRedeemNoticeFor("own_gift") == BalanceCodeRedeemNotice::OwnGift);
  UR_EXPECT_TRUE(BalanceCodeRedeemNoticeFor("welcome_offer") ==
                 BalanceCodeRedeemNotice::WelcomeOffer);
  UR_EXPECT_TRUE(std::string(urnw::kBalanceCodeRedeemOutcomeOwnGift) == "own_gift");
  UR_EXPECT_TRUE(std::string(urnw::kBalanceCodeRedeemOutcomeWelcomeOffer) == "welcome_offer");
  // an outcome this build does not know is never success or "invalid"
  UR_EXPECT_TRUE(BalanceCodeRedeemNoticeFor("") == BalanceCodeRedeemNotice::Unknown);
  UR_EXPECT_TRUE(BalanceCodeRedeemNoticeFor("something_new") == BalanceCodeRedeemNotice::Unknown);
}

// The sheet redeems through the SDK's flow and maps its classification; its
// own flow, list search and server-words read are gone, from the sheet and
// from BalanceCodeRedeem.hpp.
UR_TEST(redeemSheetRedeemsThroughTheSdk) {
  const std::string sheet = ReadSource("RedeemCodeSheet.cpp");
  UR_EXPECT_EQ(1, Count(sheet, "host_.api().redeemBalanceCodeAndClassify("));
  UR_EXPECT_EQ(1, Count(sheet, "ShowRedeemOutcome(classification);"));
  UR_EXPECT_EQ(1, Count(sheet, "BalanceCodeRedeemNoticeFor(classification ? classification->outcome : std::string());"));
  UR_EXPECT_TRUE(Count(sheet, "\"balance_code_already_redeemed_message\"") > 0);
  // the history list still reads the network's codes
  UR_EXPECT_EQ(1, Count(sheet, "getNetworkRedeemedBalanceCodes("));
  // the SDK's format gate, not a hardcoded 26
  UR_EXPECT_TRUE(Count(sheet, "urnet::isBalanceCodeFormatValid(") >= 2);
  UR_EXPECT_EQ(0, Count(sheet, "kBalanceCodeLength"));
  const std::string header = ReadSource("BalanceCodeRedeem.hpp");
  for (const char* gone : {"urnet::classifyBalanceCodeRedeem(", "host_.api().redeemBalanceCode(",
                           "RedeemedCodeKind(", "RefusalSaysAlreadyRedeemed(",
                           "BalanceCodeRedeemNoticeAfterList(", "BalanceCodeRedeemNeedsCodeList(",
                           "NormalizeBalanceCode(", "NextCodePoint("}) {
    UR_EXPECT_TRUE_MSG(gone, Count(sheet, gone) == 0 && Count(header, gone) == 0);
  }
}

// A redeem is committed when the server answers: a data code's data is on the
// balance, and a gift code's year of Pro is granted before the answer. A
// credited redeem must confirm what the code added and read the balance once,
// which shows either, and never start the Pro confirmation poll (there is no
// payment to wait for, and it spins the plan ring for 2 minutes) or say a
// subscription is processing.
UR_TEST(redeemSheetConfirmsTheDataAddedAndReadsTheBalanceOnce) {
  const std::string sheet = ReadSource("RedeemCodeSheet.cpp");
  const size_t start = sheet.find("case BalanceCodeRedeemNotice::Redeemed:");
  UR_EXPECT_TRUE(start != std::string::npos);
  if (start == std::string::npos) return;
  const size_t end = sheet.find("case BalanceCodeRedeemNotice::", start + 1);
  const std::string redeemed = sheet.substr(start, end - start);
  UR_EXPECT_EQ(0, Count(redeemed, "StartConfirmationPolling("));
  UR_EXPECT_EQ(1, Count(redeemed, "balance_.FetchNow();"));
  UR_EXPECT_TRUE(Count(redeemed, "classification->added_byte_count") > 0);
  UR_EXPECT_EQ(0, Count(sheet, "\"processing_subscription_balance\""));
}

// The SDK's BalanceCodeKind* values: only a gift code's kind is its year of Pro;
// a data code, a kind this build does not know and a code from a server that
// predates gift codes (no kind) show their data.
UR_TEST(balanceCodeOnlyAGiftCodesKindIsAYearOfPro) {
  UR_EXPECT_TRUE(IsProGiftCode("pro_gift"));
  UR_EXPECT_FALSE(IsProGiftCode("data"));
  UR_EXPECT_FALSE(IsProGiftCode(""));
  UR_EXPECT_FALSE(IsProGiftCode("something_new"));
}

// A gift code grants a year of Pro and a 0-byte transfer balance: the sheet
// confirms it, before it would print the bytes, as "A year of Pro is yours." or,
// for a year queued after a paid Pro period, the day it starts in this
// machine's locale; a gift found in the redeemed list shares the confirmation
// (with the plain line). The sheet's history and the Account page's codes pane
// show a gift as "A year of Pro", never "+0 B".
UR_TEST(redeemSheetAndCodesPaneShowAGiftsYearOfPro) {
  const std::string sheet = ReadSource("RedeemCodeSheet.cpp");
  const size_t start = sheet.find("case BalanceCodeRedeemNotice::Redeemed:");
  UR_EXPECT_TRUE(start != std::string::npos);
  if (start == std::string::npos) return;
  const std::string redeemed =
      sheet.substr(start, sheet.find("case BalanceCodeRedeemNotice::", start + 1) - start);
  const size_t gift = redeemed.find("if (classification->pro) {");
  const size_t line = redeemed.find("GiftRedeemedText(*classification->pro)");
  const size_t bytes = redeemed.find("classification->added_byte_count");
  UR_EXPECT_TRUE(gift != std::string::npos && line != std::string::npos && gift < line &&
                 line < bytes);
  UR_EXPECT_EQ(0, Count(sheet, "BalanceCodeRedeemNotice::GiftRedeemed"));
  const size_t text = sheet.find("std::string GiftRedeemedText(");
  UR_EXPECT_TRUE(text != std::string::npos);
  if (text == std::string::npos) return;
  const std::string confirm = sheet.substr(text, sheet.find("\n}\n", text) - text);
  for (const char* want : {"const bool queued = pro.queued;",
                           "LocalDateText(*pro.start_time)",
                           "ShowsQueuedGiftLine(queued, !date.empty())",
                           "T_(\"gift_pro_redeemed_queued\",",
                           "T_(\"gift_pro_redeemed\", \"A year of Pro is yours.\")"}) {
    UR_EXPECT_TRUE_MSG(want, Count(confirm, want) == 1);
  }
  // the locale's date in this machine's zone, as the crypto renewal notice's
  UR_EXPECT_EQ(1, Count(sheet, "return LocalDate(when.to_unix());"));
  UR_EXPECT_TRUE(Count(sheet, "IsProGiftCode(code.kind)") == 1);  // the history
  UR_EXPECT_TRUE(
      Count(sheet, "static_assert(std::string_view(urnet::BalanceCodeKindProGift) == "
                   "kBalanceCodeKindProGift);") == 1);
  const std::string page = ReadSource("AccountPage.cpp");
  const size_t render = page.find("void AccountPage::RenderBalanceCodes() {");
  UR_EXPECT_TRUE(render != std::string::npos);
  if (render == std::string::npos) return;
  const std::string pane = page.substr(render, page.find("\n}\n", render) - render);
  UR_EXPECT_TRUE(Count(pane, "if (IsProGiftCode(code.kind)) {") == 1);
  UR_EXPECT_TRUE(Count(pane, "T_(\"balance_code_pro_year\", \"A year of Pro\")") == 1);
}

// The network has the code (redeemed now, or already): the window refreshes
// the Account page's codes pane, which otherwise kept the list it loaded with
// the page (AccountPage.hpp LoadBalanceCodes).
UR_TEST(redeemSheetRefreshesTheAccountCodesPane) {
  const std::string sheet = ReadSource("RedeemCodeSheet.cpp");
  UR_EXPECT_EQ(2, Count(sheet, "RefreshCodes();\n      if (on_redeemed) on_redeemed();"));
  const std::string window = ReadSource("MainWindow.cpp");
  UR_EXPECT_TRUE(
      Count(window, "redeemSheet_->on_redeemed = [this] {\n"
                    "        if (accountPage_) accountPage_->LoadBalanceCodes();") == 1);
}

// The entry has room for a code in groups of four, as a card prints it.
UR_TEST(redeemSheetTakesACodeAsACardPrintsIt) {
  const std::string sheet = ReadSource("RedeemCodeSheet.cpp");
  UR_EXPECT_EQ(1, Count(sheet, "codeEntry_->set_max_length(static_cast<int>(2 * urnet::BalanceCodeLength));"));
}

// The sheet says why a discounted gift pack's year was refused, by the store's
// keys (tests/CatalogLookupTest.cpp checks their English against the
// catalog), and does not mark the entry wrong or read the balance: nothing was
// used up, and the code is good for someone else. The outcomes' text is the
// SDK's.
UR_TEST(redeemSheetWordsTheGiftRefusals) {
  const std::string sheet = ReadSource("RedeemCodeSheet.cpp");
  const size_t own = sheet.find("case BalanceCodeRedeemNotice::OwnGift:");
  const size_t welcome = sheet.find("case BalanceCodeRedeemNotice::WelcomeOffer:");
  const size_t unknown = sheet.find("case BalanceCodeRedeemNotice::Unknown:");
  UR_EXPECT_TRUE(own != std::string::npos && welcome != std::string::npos &&
                 unknown != std::string::npos && own < welcome && welcome < unknown);
  if (own == std::string::npos || welcome == std::string::npos || unknown == std::string::npos ||
      welcome < own || unknown < welcome) {
    return;
  }
  const std::string ownCase = sheet.substr(own, welcome - own);
  const std::string welcomeCase = sheet.substr(welcome, unknown - welcome);
  UR_EXPECT_EQ(1, Count(ownCase, "T_(\"gift_redeem_error_own_gift\","));
  UR_EXPECT_EQ(1, Count(welcomeCase, "T_(\"gift_redeem_error_welcome_offer\","));
  for (const std::string& refusal : {ownCase, welcomeCase}) {
    UR_EXPECT_EQ(1, Count(refusal, "errorLabel_->set_visible(true);"));
    UR_EXPECT_EQ(0, Count(refusal, "add_css_class(\"error\")"));
    UR_EXPECT_EQ(0, Count(refusal, "balance_.FetchNow();"));
    UR_EXPECT_EQ(0, Count(refusal, "invalid_balance_code"));
  }
  UR_EXPECT_EQ(1, Count(sheet, "std::string_view(urnet::BalanceCodeRedeemOutcomeOwnGift) =="));
  UR_EXPECT_EQ(1, Count(sheet, "std::string_view(urnet::BalanceCodeRedeemOutcomeWelcomeOffer) =="));
}

// Every outcome is worded from the SDK's kind, in the reader's language: a
// code another network redeemed (redeemed_elsewhere, in practice a gift
// someone else used) has its own line, not the already-redeemed line, which
// says the data is on the balance; and an invalid code is
// invalid_balance_code, never the server's English words (the
// classification's refusal_message), which the sheet showed before.
UR_TEST(redeemSheetWordsEveryOutcomeItself) {
  const std::string sheet = ReadSource("RedeemCodeSheet.cpp");
  UR_EXPECT_EQ(1, Count(sheet, "std::string_view(urnet::BalanceCodeRedeemOutcomeRedeemedElsewhere) =="));
  const size_t elsewhere = sheet.find("case BalanceCodeRedeemNotice::RedeemedElsewhere:");
  const size_t invalid = sheet.find("case BalanceCodeRedeemNotice::Invalid:");
  const size_t own = sheet.find("case BalanceCodeRedeemNotice::OwnGift:");
  UR_EXPECT_TRUE(elsewhere != std::string::npos && invalid != std::string::npos &&
                 own != std::string::npos && elsewhere < invalid && invalid < own);
  if (elsewhere == std::string::npos || invalid == std::string::npos || own == std::string::npos ||
      invalid < elsewhere || own < invalid) {
    return;
  }
  const std::string elsewhereCase = sheet.substr(elsewhere, invalid - elsewhere);
  const std::string invalidCase = sheet.substr(invalid, own - invalid);
  UR_EXPECT_EQ(1, Count(elsewhereCase, "T_(\"balance_code_redeemed_elsewhere_message\","));
  UR_EXPECT_EQ(0, Count(elsewhereCase, "balance_code_already_redeemed_message"));
  UR_EXPECT_EQ(0, Count(elsewhereCase, "add_css_class(\"error\")"));
  UR_EXPECT_EQ(1, Count(invalidCase, "T_(\"invalid_balance_code\", \"Invalid balance code\")"));
  UR_EXPECT_EQ(0, Count(sheet, "refusal_message"));
}

// the queued line needs a queued year and a start date that reads
UR_TEST(balanceCodeGiftLine) {
  UR_EXPECT_TRUE(ShowsQueuedGiftLine(true, true));
  UR_EXPECT_FALSE(ShowsQueuedGiftLine(true, false));
  UR_EXPECT_FALSE(ShowsQueuedGiftLine(false, true));
}

}  // namespace

// An unknown redeem is worded by the redeem call's own kind (the
// classification's error_kind, sdk B-6, linux Q5): a busy server and a call
// refused before sending ran nothing, so they say busy and sign in again;
// the others keep "check your balance before trying again". Every unknown
// redeem used to ask the person to check a balance, though a 503 changed
// nothing.
UR_TEST(balanceCodeAnUnknownRedeemIsWordedByItsCallsKind) {
  UR_EXPECT_TRUE(std::string(urnw::BalanceCodeUnknownLine("retry_shortly").key) == "api_error_busy");
  UR_EXPECT_TRUE(std::string(urnw::BalanceCodeUnknownLine("not_sent").key) == "api_error_sign_in_again");
  for (const char* kind : {"outcome_unknown", "in_progress", "failed", ""}) {
    UR_EXPECT_TRUE_MSG(kind, std::string(urnw::BalanceCodeUnknownLine(kind).key) ==
                                 "balance_code_transport_error");
  }
  // the sheet reads the classification's kind
  const std::string sheet = ReadSource("RedeemCodeSheet.cpp");
  UR_EXPECT_TRUE(sheet.find("BalanceCodeUnknownLine(") != std::string::npos &&
                 sheet.find("SdkText(classification->error_kind)") != std::string::npos);
}
