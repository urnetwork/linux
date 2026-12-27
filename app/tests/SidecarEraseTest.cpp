// What this computer keeps of an account goes when the person deletes it here (D-UI-141),
// before the sign-out, which would end `ur`'s way to ask the server whether it is gone.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "sidecar/EraseRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar;

}  // namespace

UR_TEST(SidecarErase_AsksWhereSomethingMayBeHere) {
  UR_EXPECT_TRUE(EraseOf(true, true, "") == Erase::Ask);
  // `ur` isn't running, or can't be reached: something may be here, and it says so
  for (const char* reason : {"no_daemon", "start_failed", "refused", "other_version",
                             "keystore_lost", "locked", ""}) {
    UR_EXPECT_TRUE_MSG(reason, EraseOf(false, true, reason) == Erase::Unreachable);
  }
  // never set up here, or another person's
  for (const char* reason : {"not_installed", "unsupported", "not_paired", "other_sign_in"}) {
    UR_EXPECT_TRUE_MSG(reason, EraseOf(false, true, reason) == Erase::Nothing);
  }
  UR_EXPECT_TRUE(EraseOf(false, false, "no_daemon") == Erase::Nothing);
}

UR_TEST(SidecarErase_SaysOnlyWhatStayed) {
  UR_EXPECT_FALSE(SaysSomethingStayed(""));
  UR_EXPECT_FALSE(SaysSomethingStayed("other_member"));
  for (const char* code : {"failed", "account_stands", "deletion_no_sign_in", "deletion_unheard",
                           kEraseUnreachable, kEraseNoAnswer}) {
    UR_EXPECT_TRUE_MSG(code, SaysSomethingStayed(code));
  }
}

UR_TEST(SidecarErase_ComesBeforeTheSignOut) {
  const std::string page = wiring::ReadCode("AccountPage.cpp");
  UR_EXPECT_TRUE(wiring::Before(page, "if (!outcome.deleted) {", "Erase(signIn);"));
  const std::string erase =
      wiring::FunctionBody(page, "void Erase(const auth_logout::Report& signIn) {");
  UR_EXPECT_TRUE(wiring::Before(erase, "if (on_deleted) on_deleted(signIn);",
                                "on_erase(signIn, deletedNetworkId_, then);"));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string logout = wiring::FunctionBody(window, "void MainWindow::OnAuthLogout(");
  UR_EXPECT_TRUE(wiring::Before(logout, "if (deletingHere_) {", "host_.Logout();"));
  UR_EXPECT_TRUE(wiring::Before(logout, "heldSignOut_ = report;", "signInNotice_.Arm("));
  // a deletion that failed lets the waiting sign-out go on
  UR_EXPECT_TRUE(wiring::Contains(
      window, "std::exchange(heldSignOut_, std::nullopt)) OnAuthLogout(*held);"));
  // unless it says that the network is gone: then the answer was lost, and the erase comes
  UR_EXPECT_TRUE(wiring::Before(
      window, "heldSignOut_->cause == auth_logout::kNetworkDeleted) return true;",
      "std::exchange(heldSignOut_, std::nullopt)) OnAuthLogout(*held);"));
  const std::string failed = wiring::FunctionBody(page, "void Failed(const Glib::ustring& words) {");
  UR_EXPECT_TRUE(wiring::Before(failed, "if (!on_failed || !on_failed()) return;",
                                "Erase(signIn_);"));
  // and an erase nobody answers ends
  UR_EXPECT_TRUE(wiring::Contains(window, "eraseFlow_.Begin(kEraseTimeoutMs,"));
}

// The erase may be answered after another person signed in: the deleted network keeps its own
// name, and nothing is armed or ended for them.
UR_TEST(SidecarErase_ItsAnswerIsForTheSignInThatAsked) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const size_t at = window.find("accountPage_->on_erase_deleted = [this](");
  const size_t end = at == std::string::npos ? at : window.find("eraseFlow_.Settle(", at);
  UR_EXPECT_TRUE(end != std::string::npos);
  if (end == std::string::npos) return;
  const std::string erase = window.substr(at, end - at);
  UR_EXPECT_FALSE(wiring::Contains(erase, "SignInNow"));
  const std::string finish = erase.substr(erase.find("const auto finish ="));
  for (const char* act : {"heldSignOut_.reset();", "signInNotice_.ArmEraseFailed(code);",
                          "sidecar::account::KeepDeletedNetwork(deleted);"}) {
    UR_EXPECT_TRUE(wiring::Before(finish, "if (host_.SignsOut(signIn)) {", act));
  }
  UR_EXPECT_FALSE(wiring::Contains(finish, "ParseByJwt"));
  // nor does somebody else's sign-in ask for it
  UR_EXPECT_TRUE(wiring::Before(erase, "if (!host_.SignsOut(signIn)) {", "const auto finish ="));
}

// Somebody signed in to a Team deletes their account: the server names their personal network.
// It is erased all the same, and isn't kept under the Team's name.
UR_TEST(SidecarErase_TheDeletedNetworkMayBeAnotherOne) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const size_t at = window.find("accountPage_->on_erase_deleted = [this](");
  const size_t end = at == std::string::npos ? at : window.find("eraseFlow_.Settle(", at);
  UR_EXPECT_TRUE(end != std::string::npos);
  if (end == std::string::npos) return;
  const std::string erase = window.substr(at, end - at);
  // only the sign-in stops the erase, and the name is the one thing the network decides
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(erase, "return;"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(erase, "== networkId"));
  UR_EXPECT_FALSE(wiring::Contains(erase, "!= networkId"));
  UR_EXPECT_TRUE(wiring::Contains(erase, "its ? claims->NetworkName : std::string()"));
  UR_EXPECT_TRUE(wiring::Before(erase, "if (!host_.SignsOut(signIn)) {",
                                "sidecar_->EraseDeletedNetwork(networkId,"));
}
