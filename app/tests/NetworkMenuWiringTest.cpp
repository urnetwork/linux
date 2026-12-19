// The tray menu's network rows (NetworkMenuPresentation.hpp; owner,
// 2026-12-01): the wiring the presentation test can't run, read with comments
// blanked. The tray says the menu opened at the host's AboutToShow of its root
// or its "opened" event and closed at its "closed" event or a click, serves
// the rows in its layout and copies a row's text on its click; the host keeps
// the sdk's controller under its own lock and never waits on mutex_, which a
// command holds through its rpcs, and closes it at the sign-out; main wires
// the two and marshals the controller's changes to the main loop.
// TrayNetworkMenuWiringTest checks the session each row belongs to.
//
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

// Each needle occurs after the one before it.
bool InOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

}  // namespace

UR_TEST(NetworkMenuWiring_TheTrayOpensServesAndCopies) {
  const std::string tray = wiring::ReadCode("Tray.cpp");
  const std::string menu = wiring::FunctionBody(tray, "void Tray::MenuMethod(");
  UR_EXPECT_TRUE(InOrder(menu, {"if (g_strcmp0(method, \"GetLayout\") == 0) {",
                                "const auto menu = self->BuildMenu();", "menu.Find(id)",
                                "subtree->Layout(depth, filter, displayed)"}));
  UR_EXPECT_TRUE(InOrder(menu, {"if (g_strcmp0(method, \"AboutToShow\") == 0) {",
                                "self->OpenNetworkMenu(id, sender);"}));
  UR_EXPECT_TRUE(InOrder(menu, {"if (g_strcmp0(method, \"Event\") == 0) {",
                                "self->HandleMenuEvent(id, event, sender);"}));
  const std::string events = wiring::FunctionBody(tray, "void Tray::HandleMenuEvent(");
  UR_EXPECT_TRUE(InOrder(events, {"g_str_equal(event, \"opened\")", "OpenNetworkMenu(id, sender);",
                                  "g_str_equal(event, \"closed\")", "StopNetworkMenu(true);"}));
  UR_EXPECT_TRUE(InOrder(events, {"network_rows_.OpensApp(id)", "on_show();",
                                  "network_rows_.CopyText(id)", "on_copy(epoch, *text);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(tray, "void Tray::OpenNetworkMenu("),
                         {"on_menu_opened();", "ReadNetworkMenu();"}));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(tray, "void Tray::StopNetworkMenu("),
                                  "on_menu_closed();"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(tray, "void Tray::ReadNetworkMenu() {"),
                                  "network_rows_.Set(network_menu(*network_menu_epoch_))"));
  const std::string build = wiring::FunctionBody(tray, "Tray::MenuItem Tray::BuildMenu() const {");
  UR_EXPECT_TRUE(InOrder(build, {"network_rows_.top()", "kIdDevices", "network_rows_.devices()",
                                 "if (network_rows_.showsListeners()) {", "kIdListeners",
                                 "network_rows_.listeners()", "if (network_rows_.showsPrograms()) {",
                                 "kIdPrograms", "network_rows_.programs()", "network_rows_.leftOpen()"}));
}

UR_TEST(NetworkMenuWiring_TheHostTakesItsOwnLock) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  for (const char* signature : {"void SdkHost::OpenNetworkMenuController() {",
                                "void SdkHost::NetworkMenuClosed() {", "void SdkHost::CloseNetworkMenu() {",
                                "networkmenu::Snapshot SdkHost::NetworkMenu() {"}) {
    const std::string body = wiring::FunctionBody(host, signature);
    UR_EXPECT_TRUE(wiring::Contains(body, "std::scoped_lock lock(networkMenuMutex_);"));
    UR_EXPECT_FALSE(wiring::Contains(body, "lock(mutex_)"));
  }
  const std::string opened = wiring::FunctionBody(host, "void SdkHost::NetworkMenuOpened() {");
  UR_EXPECT_TRUE(InOrder(opened, {"if (!IsLoggedIn() ||", "CloseNetworkMenu();",
                                  "OpenNetworkMenuController();"}));
  UR_EXPECT_FALSE(wiring::Contains(opened, "lock(mutex_)"));
  // mutex_ only when it is free: the main loop never waits on a command
  const std::string open = wiring::FunctionBody(host, "void SdkHost::OpenNetworkMenuController() {");
  UR_EXPECT_TRUE(InOrder(open, {"std::unique_lock apiLock(mutex_, std::try_to_lock);",
                                "if (!apiLock.owns_lock()) {", "return;",
                                "api_->openNetworkMenuViewControllerWithDaemon(*localState_)",
                                "urnet_network_menu_view_controller_add_network_menu_change_listener(",
                                "networkMenuVc_->menuOpened();"}));
  const std::string logout = wiring::FunctionBody(host, "void SdkHost::Logout() {");
  UR_EXPECT_TRUE(InOrder(logout, {"signedOut_.store(true);", "CloseNetworkMenu();"}));
}

UR_TEST(NetworkMenuWiring_MainWiresTheTrayAndTheHost) {
  const std::string app = wiring::ReadCode("main.cpp");
  UR_EXPECT_TRUE(wiring::Contains(app, "urnw::networkmenu::MenuOf(host->NetworkMenu(), NetworkMenuWords())"));
  UR_EXPECT_TRUE(wiring::Contains(app, "tray->on_menu_opened = [&] { host->NetworkMenuOpened(); };"));
  UR_EXPECT_TRUE(wiring::Contains(app, "tray->on_menu_closed = [&] { host->NetworkMenuClosed(); };"));
  UR_EXPECT_TRUE(wiring::Contains(app, "display->get_clipboard()->set_text(text);"));
  UR_EXPECT_TRUE(InOrder(app, {"host->SetNetworkMenuChangedHandler(", "urnw::PostToMain(",
                               "tray->NetworkMenuChanged();"}));
}
