// The tray menu's network rows (NetworkMenuPresentation.hpp; owner,
// 2026-12-01): the wiring the presentation test can't run, read with comments
// blanked. The tray says the menu opened at the host's AboutToShow of its root
// or its "opened" event and closed at its "closed" event or a click, serves
// the rows in its layout and copies a row's text on its click; the host keeps
// the sdk's controller under its own lock, never mutex_, which a command holds
// through its rpcs while the main loop waits, and closes it at the sign-out;
// main wires the two and marshals the controller's changes to the main loop.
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
  const std::string menu = wiring::FunctionBody(tray, "static void MenuMethod(");
  UR_EXPECT_TRUE(InOrder(menu, {"if (g_strcmp0(method, \"GetLayout\") == 0) {",
                                "AppendNetworkItems(root, *self);", "FindItem(root, parentId)",
                                "SerializeItem(*item, recursionDepth)"}));
  UR_EXPECT_TRUE(InOrder(menu, {"NetworkRowOf(self->servedNetworkMenu(), id)",
                                "self->on_copy(row->copyText);", "self->on_show();"}));
  UR_EXPECT_TRUE(InOrder(menu, {"g_strcmp0(eventId, \"opened\") == 0 && self->on_menu_opened",
                                "self->on_menu_opened();", "g_strcmp0(eventId, \"closed\") == 0",
                                "self->on_menu_closed();"}));
  UR_EXPECT_TRUE(InOrder(menu, {"if (g_strcmp0(method, \"AboutToShow\") == 0) {",
                                "if (id == 0 && self->on_menu_opened) self->on_menu_opened();"}));
  const std::string append = wiring::FunctionBody(tray, "void AppendNetworkItems(");
  UR_EXPECT_TRUE(InOrder(append, {"tray.network_menu()", "kIdTopFirst", "kIdDevicesFirst",
                                  "if (network.showsListeners) {", "kIdListenersFirst",
                                  "tray.ServeNetworkMenu(std::move(network));"}));
}

UR_TEST(NetworkMenuWiring_TheHostTakesItsOwnLock) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  for (const char* signature : {"void SdkHost::NetworkMenuOpened() {", "void SdkHost::NetworkMenuClosed() {",
                                "void SdkHost::CloseNetworkMenu() {",
                                "networkmenu::Snapshot SdkHost::NetworkMenu() {"}) {
    const std::string body = wiring::FunctionBody(host, signature);
    UR_EXPECT_TRUE(wiring::Contains(body, "std::scoped_lock lock(networkMenuMutex_);"));
    UR_EXPECT_FALSE(wiring::Contains(body, "lock(mutex_)"));
  }
  const std::string opened = wiring::FunctionBody(host, "void SdkHost::NetworkMenuOpened() {");
  UR_EXPECT_TRUE(InOrder(opened, {"if (!IsLoggedIn() || !api_) {", "CloseNetworkMenu();",
                                  "api_->openNetworkMenuViewController()",
                                  "addNetworkMenuChangeListener(", "networkMenuVc_->menuOpened();"}));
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
