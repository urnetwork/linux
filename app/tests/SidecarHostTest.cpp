// The sdk's one host of the sidecar, as the app tells it of the window, the server, the device and
// a sign-out, and draws what it says: every end of a sign-in comes from it alone. SdkHost, the
// host and the window need the sdk and GTK, so this reads their sources.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;
using wiring::Before;
using wiring::Contains;
using wiring::CountOf;
using wiring::FunctionBody;
using wiring::ReadCode;

}  // namespace

UR_TEST(SidecarHost_HearsTheServerTheDeviceAndTheWindow) {
  const std::string sdk = ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(sdk, "bool SdkHost::Initialize("), "StartDesktopLocked();"));
  UR_EXPECT_TRUE(Before(FunctionBody(sdk, "bool SdkHost::ApplyNetworkServer("),
                        "networkSpace_->restoreApiAuthorization();",
                        "desktop_->setNetworkSpace(*networkSpace_);"));
  UR_EXPECT_EQ(size_t{1}, CountOf(sdk, "desktop_->setDevice(*device_);"));
  UR_EXPECT_TRUE(Before(FunctionBody(sdk, "void SdkHost::TeardownDeviceLocked()"),
                        "desktop_->setDevice(urnet::Device());", "device_->close();"));
  UR_EXPECT_TRUE(Contains(ReadCode("MainWindow.cpp"), "sidecar_->SetForeground(windowVisible_);"));
  // closed before what runs in this process ends
  UR_EXPECT_TRUE(Before(FunctionBody(sdk, "void SdkHost::EndSidecar("), "desktop->close(",
                        "urnet::closeSidecarInApp("));
}

UR_TEST(SidecarHost_ASignOutClosesTheSidecarFirstAndIsToldOnceDone) {
  const std::string sdk = ReadCode("SdkHost.cpp");
  const std::string out = FunctionBody(sdk, "void SdkHost::Logout() {");
  UR_EXPECT_TRUE(Before(out, "desktop_->beginSignOut();", "LogoutNow();"));
  UR_EXPECT_TRUE(Before(FunctionBody(sdk, "void SdkHost::LogoutNow() {"), "api_->setByJwt(\"\")",
                        "desktop_->signedOut();"));
  // a second one that finds nobody signed in answers too, or it would be asked for again
  UR_EXPECT_TRUE(Contains(out, "if (desktop_ && !commands_.SigningOut()) desktop_->signedOut();"));
}

UR_TEST(SidecarHost_AnotherSessionClosesEveryPage) {
  const std::string host = ReadCode("sidecar/Host.cpp");
  UR_EXPECT_TRUE(Contains(host, "if (session_ == id) return;"));
  UR_EXPECT_TRUE(Contains(host, "if (another) sidecarChanged_.emit();"));
  UR_EXPECT_EQ(size_t{1}, CountOf(host, "getSidecar("));
  // one that began before this sign-in says nothing of it
  UR_EXPECT_TRUE(Contains(host, "if (signIn == signIn_) OnRead("));
}

UR_TEST(SidecarHost_AloneEndsASignIn) {
  const std::string window = ReadCode("MainWindow.cpp");
  const std::string said = FunctionBody(window, "void MainWindow::ApplySignInSaid() {");
  // once for each time it asks
  UR_EXPECT_TRUE(Before(said, "std::exchange(signOutAsked_, said.signOut) != said.signOut",
                        "host_.Logout();"));
  for (const char* page : {"AccountPage.cpp", "sidecar/account/TeamScreen.cpp"}) {
    const std::string code = ReadCode(page);
    UR_EXPECT_FALSE(Contains(code, "LogoutIfStill"));
  }
  const std::string sdk = ReadCode("SdkHost.cpp");
  UR_EXPECT_FALSE(Contains(sdk, "addAuthLogoutListener("));
  UR_EXPECT_FALSE(Contains(sdk, "addAccountSignInRequiredListener("));
}

UR_TEST(SidecarHost_EachNoticeHasItsWords) {
  const std::string window = ReadCode("MainWindow.cpp");
  const std::string shows = FunctionBody(window, "void MainWindow::ShowSignOutNotice() {");
  for (const char* id : {"SidecarSignOutNoticeRemote", "SidecarSignOutNoticeDeleted",
                         "SidecarSignOutNoticeEraseFailed", "SidecarSignOutNoticeEraseWaits",
                         "SidecarSignOutNoticeLeftTeam"})
    UR_EXPECT_TRUE_MSG(id, Contains(shows, std::string("id == urnet::") + id));
  // said once
  UR_EXPECT_EQ(size_t{1}, CountOf(shows, "sidecar_->SignOutNoticeSeen();"));
  const std::string said = FunctionBody(window, "void MainWindow::ApplySignInSaid() {");
  UR_EXPECT_TRUE(Contains(said, "urnet::SidecarAccountNoticeRemote"));
  UR_EXPECT_TRUE(Contains(said, "sidecar_->DismissAccountNotice();"));
}

// A readable sign-in beside the app: a line each over every page, with Check again, from the
// daemon's snapshot.
UR_TEST(SidecarHost_AReadableSignInStandsOverEveryPage) {
  const std::string host = wiring::ReadCode("sidecar/Host.cpp");
  UR_EXPECT_TRUE(wiring::Contains(host, "ValuesOf(daemon.readable_sign_ins)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "void Host::CheckReadableSignIns("),
                                  "daemon.retry();"));
  const std::string shell = wiring::ReadCode("sidecar/ShellFrame.cpp");
  UR_EXPECT_TRUE(wiring::Before(shell, "content_.append(*signIns_);",
                                "content_.append(*warning_);"));
  UR_EXPECT_TRUE(wiring::Contains(shell, "signIns_->Show(state.readableSignIns);"));
  for (const char* key :
       {"readable_sign_in_app", "readable_sign_in_extension_off", "readable_sign_in_extension",
        "readable_sign_in_extension_version", "readable_sign_in_browser",
        "readable_sign_in_check"})
    UR_EXPECT_TRUE(wiring::Contains(shell, std::string("\"") + key + "\""));
}
