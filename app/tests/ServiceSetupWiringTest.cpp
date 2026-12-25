// Which acts bring the service's dialog, and that no password window comes without a press
// (owner decision 1233). These are call sites, read from the sources as the other wiring
// tests read them.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "ControlProtocol.hpp"

namespace {

namespace ctl = urnw::ctl;
using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

// A request that no press made says so on the wire, and the daemon reads it there.
UR_TEST(ServicePrompts_ARequestWithoutAPressSaysSo) {
  const nlohmann::json own = ctl::WithPrompt({{"hold", true}}, ctl::Prompt::Never);
  UR_EXPECT_FALSE(ctl::RequestAllowsInteraction(own));
  UR_EXPECT_TRUE(own.at("hold") == true);
  const nlohmann::json press = ctl::WithPrompt({{"hold", true}}, ctl::Prompt::Press);
  UR_EXPECT_TRUE(ctl::RequestAllowsInteraction(press));
  UR_EXPECT_FALSE(press.contains("interactive"));  // as every app before it sends a press
}

// Connect at launch, after a sign-in and after a lost link start without a window. Three
// starts are presses: Connect, Retry and a location.
UR_TEST(ServicePrompts_OnlyAPressStartsWithAWindow) {
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_EQ(3u, CountOf(window, ".prompt = ctl::Prompt::Press;"));
  for (const char* press :
       {"void MainWindow::ToggleConnect(bool disconnect) {", "void MainWindow::RetryConnect() {",
        "void MainWindow::StartTunnelUi(const char* reason,\n"
        "                               const std::optional<urnet::ConnectLocation>& target) {"}) {
    UR_EXPECT_TRUE_MSG(press,
                       Contains(FunctionBody(window, press), ".prompt = ctl::Prompt::Press;"));
  }
  UR_EXPECT_TRUE(Contains(FunctionBody(window, "void MainWindow::StartTunnelUi(const char* reason) {"),
                          "SdkHost::ConnectTarget{}"));
  // a press that waited for its balance is none any more
  const std::string start =
      FunctionBody(window,
                   "void MainWindow::StartTunnelUi(const char* reason, const char* gesture,\n"
                   "                               const SdkHost::ConnectTarget& target) {");
  UR_EXPECT_TRUE(Before(start, "if (retryingRefusedConnect_) start.prompt = ctl::Prompt::Never;",
                        "host_.StartAndConnect(reason, start,"));
  // "Get Pro" comes before the service's dialog, and the dialog before the start
  UR_EXPECT_TRUE(Before(start, "ConnectBlockedByBalance(", "service_->Require("));
  UR_EXPECT_TRUE(Before(start, "service_->Require(", "host_.StartAndConnect("));
  // and a press that showed connecting while its balance was read shows it no more
  const std::string unfit =
      start.substr(start.find("!service_->Require("), start.find("ForgetDaemonStatus();") -
                                                          start.find("!service_->Require("));
  UR_EXPECT_TRUE(Before(unfit, "NoteTap(connect_tap::Pending::None);", "return;"));

  // the rest say it by leaving the argument out
  const std::string header = ReadCode("SdkHost.hpp");
  UR_EXPECT_TRUE(Contains(header, "ctl::Prompt prompt = ctl::Prompt::Never;"));
  const std::string client = ReadCode("ControlClient.hpp");
  UR_EXPECT_TRUE(Contains(client, "ctl::Prompt prompt = ctl::Prompt::Never"));
  UR_EXPECT_FALSE(Contains(client, "prompt = ctl::Prompt::Press"));
  UR_EXPECT_EQ(0u, CountOf(ReadCode("SdkHost.cpp"), "ctl::Prompt::Press"));
}

// The desktop's keyring opens for the app's own connect without asking, or not at all.
UR_TEST(ServicePrompts_TheRememberedSessionNeverUnlocksAKeyring) {
  const std::string store = ReadCode("SecretServiceRpcSessionStore.cpp");
  UR_EXPECT_FALSE(Contains(store, "secret_password_lookup"));
  UR_EXPECT_FALSE(Contains(store, "SECRET_SEARCH_UNLOCK"));
  UR_EXPECT_TRUE(Before(FunctionBody(store, "bool SecretServiceRpcSessionStore::Save("),
                        "if (KeyringWouldAsk()) {", "secret_password_store_sync("));
  // nor a sandbox's portal, which asks at the first call of any kind
  for (const char* call : {"Load(", "Save(", "Remove("}) {
    const std::string body =
        FunctionBody(store, "bool SecretServiceRpcSessionStore::" + std::string(call));
    UR_EXPECT_TRUE(Contains(body, "if (LeftAlone(diagnostic)) return false;"));
    UR_EXPECT_TRUE(body.find("LeftAlone(") < body.find("KeyringWouldAsk("));
    UR_EXPECT_TRUE(body.find("LeftAlone(") < body.find("secret_password_"));
  }
}

// The wizard is the sdk's. Only its button brings the system's window, and a page's acts
// that need the password ask it first.
UR_TEST(ServiceSetupWiring_ActsAskBeforeTheyNeedThePassword) {
  const std::string setup = ReadCode("ServiceSetup.cpp");
  UR_EXPECT_EQ(1u, CountOf(setup, "service_.act();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(setup, "void ServiceSetup::Act() {"), "service_.act();"));
  UR_EXPECT_EQ(2u, CountOf(setup, "setup_.Act();") + CountOf(setup, "    Act();"));
  UR_EXPECT_TRUE(Before(FunctionBody(ReadCode("SettingsPage.cpp"),
                                     "void SettingsPage::OnKillSwitchToggled() {"),
                        "if (wanted && on_require_service && !on_require_service()) {",
                        "host_.SetKillSwitch(wanted,"));
  const std::string category = ReadCode("sidecar/burner/CategoryScreen.cpp");
  UR_EXPECT_TRUE(Contains(category, "if (!hides && !CanAskPassword()) return;"));
  UR_EXPECT_TRUE(Contains(category, "AsksPassword(vault && !loginRows_.rows().empty());"));
}

}  // namespace
