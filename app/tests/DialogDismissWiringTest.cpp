// Every dialog closes on Escape and on a click outside it, through the one
// helper (Ui.cpp CloseOnDismiss; mmm/DESIGNSTYLE.md "Dialogs close with a
// click outside or Escape"). The sources are read, so a NEW window, message
// dialog or Escape handler that goes around the helper fails here. The rules
// of the click are tested in DialogDismissPolicyTest; what closing does while
// something is running or shown once is read here, as those windows need GTK.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <algorithm>
#include <filesystem>
#include <regex>
#include <string>
#include <vector>

#include "WiringSource.hpp"

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

namespace {

std::vector<std::string> SourceFiles() {
  std::vector<std::string> files;
  for (const auto& entry : std::filesystem::directory_iterator(UR_SRC_DIR)) {
    const std::string extension = entry.path().extension().string();
    if (extension != ".cpp" && extension != ".hpp") continue;
    files.push_back(entry.path().filename().string());
  }
  std::sort(files.begin(), files.end());
  return files;
}

// The text from the end of `match` to the next match of `again` or the end of
// the function or class around it (a closing brace in the first column).
std::string UntilNext(const std::string& code, const std::smatch& match, const std::regex& again) {
  std::string rest = code.substr(static_cast<size_t>(match.position() + match.length()));
  if (const size_t end = rest.find("\n}"); end != std::string::npos) rest.resize(end);
  std::smatch next;
  if (std::regex_search(rest, next, again)) rest.resize(static_cast<size_t>(next.position()));
  return rest;
}

}  // namespace

UR_TEST(DialogDismissWiring_EveryWindowClassUsesTheHelper) {
  // the Earnings sheets get it from the one function that opens them
  const std::string present =
      FunctionBody(ReadCode("EarningsPage.cpp"), "void EarningsPage::PresentSheet(");
  UR_EXPECT_TRUE(Before(present, "CloseOnDismiss(*sheet);", "sheet->present();"));
  const std::vector<std::string> presented = {
      "ClaimAlphaSheet",  "LedgerClaimSheet",   "WalletDisconnectSheet", "ClaimRelaySheet",
      "Top200SignSheet",  "SnFleetClaimScreen", "BittensorConvertScreen"};
  const std::regex declared(R"(class (\w+)(?: final)? : public Gtk::Window\b)");
  size_t windows = 0;
  for (const std::string& file : SourceFiles()) {
    const std::string code = ReadCode(file);
    for (std::sregex_iterator it(code.begin(), code.end(), declared), end; it != end; ++it) {
      const std::string name = (*it)[1];
      ++windows;
      if (std::find(presented.begin(), presented.end(), name) != presented.end()) continue;
      // a class of a page's own file, or a header's with its constructor beside it
      std::string body = FunctionBody(code, it->str());
      if (!Contains(body, "CloseOnDismiss(*this")) {
        const std::string source = std::filesystem::path(file).replace_extension(".cpp").string();
        body = FunctionBody(ReadCode(source), name + "::" + name + "(");
      }
      UR_EXPECT_TRUE_MSG(file + ": " + name + " doesn't call CloseOnDismiss(*this)",
                         Contains(body, "CloseOnDismiss(*this"));
    }
  }
  UR_EXPECT_TRUE(40 <= windows);
}

UR_TEST(DialogDismissWiring_EveryWindowMadeInPlaceUsesTheHelper) {
  const std::regex made(
      R"((\w+) = (?:std::make_(?:unique|shared)<Gtk::Window>|new Gtk::Window)\()");
  size_t windows = 0;
  for (const std::string& file : SourceFiles()) {
    const std::string code = ReadCode(file);
    for (std::sregex_iterator it(code.begin(), code.end(), made), end; it != end; ++it) {
      const std::string name = (*it)[1];
      const std::string body = UntilNext(code, *it, made);
      ++windows;
      UR_EXPECT_TRUE_MSG(file + ": " + name + " is shown without CloseOnDismiss",
                         Contains(body, "CloseOnDismiss(*" + name) ||
                             Contains(body, "PresentSheet(" + name + ")") ||
                             // the Protocol chart's row detail, which the Earnings page opens
                             Contains(code, "present_sheet(MakeDetailSheet("));
    }
  }
  UR_EXPECT_TRUE(9 <= windows);
}

UR_TEST(DialogDismissWiring_EveryMessageDialogUsesTheHelper) {
  const std::regex made(R"(adw_message_dialog_new\()");
  size_t dialogs = 0;
  for (const std::string& file : SourceFiles()) {
    // shown before the app has a window: nothing lies outside it
    if (file == "StartupFailure.cpp") continue;
    const std::string code = ReadCode(file);
    for (std::sregex_iterator it(code.begin(), code.end(), made), end; it != end; ++it) {
      ++dialogs;
      UR_EXPECT_TRUE_MSG(file + ": a message dialog without CloseOnDismiss(dialog)",
                         Contains(UntilNext(code, *it, made),
                                  "CloseOnDismiss(dialog);"));
    }
  }
  UR_EXPECT_TRUE(16 <= dialogs);
}

UR_TEST(DialogDismissWiring_NoOtherKindOfDialogAndNoEscapeOfItsOwn) {
  for (const std::string& file : SourceFiles()) {
    const std::string code = ReadCode(file);
    for (const char* other : {"gtk_window_new(", "adw_dialog_new(", "adw_alert_dialog_new(",
                              "gtk_alert_dialog_new(", "Gtk::Dialog", "Gtk::MessageDialog",
                              "Gtk::AlertDialog"}) {
      UR_EXPECT_TRUE_MSG(file + ": " + other + " isn't known to CloseOnDismiss",
                         !Contains(code, other));
    }
    // the Protocol chart clears its selection with Escape: not a dialog
    if (file == "Ui.cpp" || file == "ProtocolBoard.cpp") continue;
    UR_EXPECT_TRUE_MSG(file + ": an Escape handler of its own", !Contains(code, "GDK_KEY_Escape"));
    // a search field takes Escape before the dialog does
    if (Contains(code, "signal_search_changed()")) {
      UR_EXPECT_TRUE_MSG(file + ": a search field that keeps Escape",
                         CountOf(code, "signal_search_changed()") ==
                             CountOf(code, "DismissOnStopSearch("));
    }
  }
}

// What closes a dialog closes that one alone, and presses nothing under it: the
// second half of a double click and the repeats of a held Escape are taken in
// every dialog and in the main window.
UR_TEST(DialogDismissWiring_WhatClosesADialogDoesNothingUnderIt) {
  const std::string ui = ReadCode("Ui.cpp");
  const std::string pointer = FunctionBody(ui, "gboolean OnDialogPointer(");
  UR_EXPECT_TRUE(Before(pointer, "LastClosingClick().Takes(now)", "state.click.Press("));
  UR_EXPECT_TRUE(Before(pointer, "LastClosingClick().Closed(", "RunDismissal(state);"));
  // the buttons down come from the event, not from a press remembered
  UR_EXPECT_TRUE(Contains(pointer, "gdk_event_get_modifier_state(event)"));
  UR_EXPECT_TRUE(Contains(FunctionBody(ui, "DismissState& ListenForDismissal("),
                          "TakeEscapeRepeats(window);"));
  const std::string repeats = FunctionBody(ui, "void TakeEscapeRepeats(");
  UR_EXPECT_TRUE(
      Contains(repeats, "gtk_event_controller_set_propagation_phase(key, GTK_PHASE_CAPTURE);"));
  UR_EXPECT_TRUE(Contains(repeats, "!Escape().Press(MonotonicMs())"));
  UR_EXPECT_TRUE(Contains(repeats, "Escape().Release();"));
  const std::string echo = FunctionBody(ui, "void IgnoreDismissalEcho(");
  UR_EXPECT_TRUE(Contains(echo, "LastClosingClick().Takes(MonotonicMs())"));
  UR_EXPECT_TRUE(Contains(echo, "TakeEscapeRepeats(window.gobj());"));
  UR_EXPECT_TRUE(Contains(FunctionBody(ReadCode("MainWindow.cpp"), "MainWindow::MainWindow("),
                          "IgnoreDismissalEcho(*this);"));
}

// What is shown once stays until its button closes it, and so does the card page.
UR_TEST(DialogDismissWiring_WhatWouldBeLostStays) {
  UR_EXPECT_TRUE(
      Contains(ReadCode("SeedphraseSheet.cpp"), "dismissal.allowed = [] { return false; };"));
  UR_EXPECT_TRUE(Contains(ReadCode("ApiKeysPage.cpp"),
                          "dismissal.allowed = [this] { return createFlow_.CanDismiss(); };"));
  UR_EXPECT_TRUE(Contains(ReadCode("BittensorKeyScreen.cpp"),
                          "dismissal.allowed = [this] { return !host_.Screen().save_now; };"));
  UR_EXPECT_TRUE(Contains(ReadCode("UpgradeSheet.cpp"),
                          "return state_ != State::Checkout &&\n"
                          "           !(state_ == State::Success && successRefund_->Unsaved());"));
}

// The window a signing holds says after a while that it is still working, on both
// pages that can wait for one, and no timer outlives the signing or the window.
UR_TEST(DialogDismissWiring_ASigningThatHoldsItsWindowSaysItIsStillWorking) {
  const std::string screen = ReadCode("BittensorKeyScreen.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(screen, "void BittensorKeyScreen::BuildMain("),
                          "busy.content->append(*stillWorking_[0]);"));
  UR_EXPECT_TRUE(Contains(FunctionBody(screen, "void BittensorKeyScreen::BuildConfirm("),
                          "page.append(*stillWorking_[1]);"));
  UR_EXPECT_TRUE(Contains(FunctionBody(screen, "void BittensorKeyScreen::Apply()"),
                          "ApplySigning(screen.busy);"));
  const std::string signing = FunctionBody(screen, "void BittensorKeyScreen::ApplySigning(");
  UR_EXPECT_TRUE(Before(signing, "slowTimer_.disconnect();", "if (!signing) return;"));
  UR_EXPECT_TRUE(Contains(signing, "keyed::DefaultSettings().slowNoticeMs"));
  UR_EXPECT_TRUE(Contains(FunctionBody(screen, "BittensorKeyScreen::~BittensorKeyScreen()"),
                          "slowTimer_.disconnect();"));
}

// Closed while a card checkout starts, the attempt ends: the answer that comes
// later opens no browser and no card page.
UR_TEST(DialogDismissWiring_ClosingEndsACheckoutThatIsStarting) {
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  const size_t at = sheet.find("if (state_ == State::Launching && !cryptoStarting_) {");
  UR_EXPECT_TRUE(at != std::string::npos);
  if (at == std::string::npos) return;
  const std::string closing = FunctionBody(sheet.substr(at), "if (");
  UR_EXPECT_TRUE(Before(closing, "++*epoch_;", "SetState(State::Options);"));
  UR_EXPECT_TRUE(Contains(closing, "EmitPurchase(\"cancelled\");"));
  // it runs however the window closes, and both answers check the epoch
  UR_EXPECT_TRUE(sheet.rfind("signal_hide().connect([this] {", at) != std::string::npos);
  UR_EXPECT_EQ(2u, CountOf(sheet, "if (*epoch != issued) return;"));
}

// Every way of closing "no confirmation yet" clears its marker, not Got it alone.
UR_TEST(DialogDismissWiring_ClosingTheTimedOutPageClearsItsMarker) {
  const std::string sheet = ReadCode("UpgradeSheet.cpp");
  UR_EXPECT_TRUE(Contains(
      sheet, "if (state_ == State::TimedOut) balance_.ClearPurchaseConfirmationTimeout();"));
  UR_EXPECT_EQ(1u, CountOf(sheet, "ClearPurchaseConfirmationTimeout()"));
}

// Closed early, the introduction isn't finished, and it doesn't come back
// before the next start; its offer page's way out is Continue with the free plan,
// and for who has paid there, or has an invoice open, no answer to the offer.
UR_TEST(DialogDismissWiring_TheIntroductionComesBackOnce) {
  const std::string flow = ReadCode("Onboarding.cpp");
  UR_EXPECT_TRUE(Contains(flow, "dismissal.close = [this] { CloseEarly(); };"));
  UR_EXPECT_TRUE(Contains(flow, "if (finished_ && !standalone_ && on_finished) on_finished();"));
  const std::string early = FunctionBody(flow, "void OnboardingWindow::CloseEarly()");
  UR_EXPECT_TRUE(Before(early, "KeepFreePlan();", "on_closed();"));
  UR_EXPECT_TRUE(Before(early, "balance_.IsPro() || balance_.IsPolling()", "Finish();"));
  UR_EXPECT_TRUE(Before(early, "crypto_pay::InvoiceStage::Paid", "Finish();"));
  UR_EXPECT_TRUE(Before(early, "Finish();", "KeepFreePlan();"));
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(window, "void MainWindow::EnsureOnboarding()"),
                          "keep(OnboardingAfterClose("));
  UR_EXPECT_TRUE(Contains(FunctionBody(window, "void MainWindow::OpenOnboardingIfPending()"),
                          "if (onboardingClosed_ ||"));
  // the email's offer, the out-of-data offer and the introduction share one window
  UR_EXPECT_EQ(3u, CountOf(window, "  EnsureOnboarding();"));
}

// A draft is what the user typed, never a password, a code, a key or a card,
// and it goes with the account.
UR_TEST(DialogDismissWiring_DraftsHoldNoSecretAndGoWithTheAccount) {
  std::vector<std::string> names;
  const std::regex kept(R"re(KeepDraft\([^,]+, "([a-z0-9-]+)")re");
  for (const std::string& file : SourceFiles()) {
    const std::string code = ReadCode(file);
    for (std::sregex_iterator it(code.begin(), code.end(), kept), end; it != end; ++it) {
      names.push_back((*it)[1]);
    }
  }
  std::sort(names.begin(), names.end());
  const std::vector<std::string> expected = {
      "add-sign-in",      "api-key-name",        "control-doh",
      "email-change",     "extender-import",     "guest-conversion",
      "network-server-api", "network-server-connect", "network-server-host",
      "referral-network", "split-rule",          "top200-binding"};
  UR_EXPECT_TRUE(names == expected);
  UR_EXPECT_TRUE(Before(ReadCode("MainWindow.cpp"), "prefs::Set(kOnboardingPendingKey, false);",
                        "ForgetDrafts();"));
  // the DNS editor holds its own edits
  const std::string dns = ReadCode("DnsSheet.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(dns, "DnsSheet::DnsSheet("), "dismissed_ = true;"));
  UR_EXPECT_TRUE(Contains(FunctionBody(dns, "bool DnsSheet::Open("),
                          "Seed(*settings, keep ? Edits::Keep : Edits::Drop);"));
  UR_EXPECT_TRUE(Contains(FunctionBody(ReadCode("ConnectPage.cpp"),
                                       "void ConnectPage::ResetForSignOut("),
                          "dnsSheet_->ForgetEdits();"));
}
