// A network's name: X's return for a claim is no sign-in and stands in no log, what moves a
// name is read before its button works, nothing is sent before the person knows who reads
// it, and the page is there without a sidecar.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/account/NameScreen.cpp"); }
std::string Parts() { return wiring::ReadCode("sidecar/account/NameParts.cpp"); }

}  // namespace

UR_TEST(SidecarNames_ReturnOfAClaimIsNoSignIn) {
  const std::string returns = wiring::FunctionBody(
      wiring::ReadCode("WalletConnect.cpp"),
      "void WalletConnect::HandleOAuthReturn(const std::string& url)");
  UR_EXPECT_TRUE(wiring::Before(returns, "urnet::isSidecarNameReturnUrl(url)",
                                "urnet::isXSignInReturnUrl(url)"));
  UR_EXPECT_TRUE(wiring::Contains(returns, "if (on_name_return) on_name_return(url);"));
  // it goes to the page that asked, once, and into no log
  const std::string page = Page();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.handleReturn("));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(page, "g_warning("));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(Parts(), "g_warning("));
  const std::string take =
      wiring::FunctionBody(Parts(), "std::string NameReturn::Take()");
  UR_EXPECT_TRUE(wiring::Contains(take, "url_.clear();"));
}

UR_TEST(SidecarNames_WhatMovesANameIsReadFirst) {
  const std::string claim = wiring::FunctionBody(
      Page(), "void ShowClaim(const Snapshot& now, const std::string& error)");
  UR_EXPECT_TRUE(wiring::Contains(claim, "c.claim(digest)"));
  UR_EXPECT_TRUE(wiring::Contains(claim, "now.offer->digest);"));
  UR_EXPECT_TRUE(wiring::Contains(claim, "now.offer->can_claim"));
  const std::string handOver = wiring::FunctionBody(
      Page(), "void ShowHandOver(const Snapshot& now, const std::string& error)");
  UR_EXPECT_TRUE(wiring::Contains(handOver, "\"name_hand_over_now\""));
  UR_EXPECT_TRUE(wiring::Contains(handOver, "handOver_.ShowAct(asked.can_send"));
  UR_EXPECT_TRUE(wiring::Contains(handOver, "\"hand over \" + asked.name"));
  // X opens in the browser, never in a view of this app, once for each address
  UR_EXPECT_TRUE(wiring::Contains(Page(), "if (opened_ < now.browser_url_version)"));
}

UR_TEST(SidecarNames_NobodyReadsItUnasked) {
  const std::string parts = Parts();
  for (const char* part : {"summary", "kept", "agent", "person", "other_side", "private", "law"})
    UR_EXPECT_TRUE(
        wiring::Contains(parts, "\"name_disclosure_" + std::string(part) + "\""));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/account/NameParts.hpp"),
                                  "bool accepted_ = false;"));
  // only a web address that somebody wrote is opened
  const std::string link =
      wiring::FunctionBody(parts, "void OpenWebLink(const std::string& url)");
  UR_EXPECT_TRUE(wiring::Contains(link, "\"https://\""));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(link, "OpenUri("));
}

UR_TEST(SidecarNames_IsThereWithoutASidecar) {
  const std::string open = wiring::FunctionBody(
      wiring::ReadCode("MainWindow.cpp"), "void MainWindow::OpenName(const sidecar::Route& route)");
  UR_EXPECT_TRUE(wiring::Before(open, "if (sections_)", "sidecar::account::AddNames(areas);"));
  for (const char* file : {"NameScreen", "NameCaseScreen", "NameFormScreens"})
    UR_EXPECT_TRUE(wiring::Contains(
        wiring::ReadCode("sidecar/account/" + std::string(file) + ".cpp"), "OpenByApi("));
  // a new name is shown everywhere, and the sign-in has it
  UR_EXPECT_TRUE(wiring::Contains(Page(), "c.setNameChangedListener("));
}

// A name that came with a claim says so where the sdk doesn't know the X handle too, and
// then with no end after its colon.
UR_TEST(SidecarNames_AClaimWithoutAHandleHasItsOwnWords) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Before(page, "binding_id == urnet::SidecarNameBindingX",
                                "T_(\"name_claimed_with_x\", \"Claimed with X\")"));
  UR_EXPECT_TRUE(wiring::Before(page, "now.handle.empty()",
                                "T_(\"name_claimed_with_x\", \"Claimed with X\")"));
}
