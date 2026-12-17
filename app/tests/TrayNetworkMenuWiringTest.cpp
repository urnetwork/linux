// Where the tray's network menu (sidecar DESIGN-UI.md D1 to D3) meets the app.
// main.cpp hands the tray SdkHost's session and its rows for that session
// only, and takes its openings and copies; SdkHost retires the menu's
// controller at every change of session or server, never blocks GTK to open
// it, and reads a readout that does not read as a failed load.
// TrayNetworkMenuTest checks the rows, NetworkMenuWiringTest the presentation's
// wiring, and TrayMenuSniSmoke.py the tray over D-Bus with this side scripted.
// main.cpp and SdkHost need gtkmm and the SDK, so this reads their sources with
// the comments blanked.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

// A C++ source with every // comment blanked; string literals are kept.
std::string ReadNetworkMenuWiringSource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  std::string text = buffer.str();
  bool inString = false;
  for (size_t at = 0; at < text.size(); ++at) {
    const char c = text[at];
    if (inString) {
      if (c == '\\') {
        ++at;
      } else if (c == '"' || c == '\n') {
        inString = false;
      }
      continue;
    }
    if (c == '"') {
      inString = true;
    } else if (c == '/' && at + 1 < text.size() && text[at + 1] == '/') {
      while (at < text.size() && text[at] != '\n') text[at++] = ' ';
    }
  }
  return text;
}

// The function that starts at `signature`, to its closing brace at column 0.
std::string NetworkMenuWiringBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

// The text from `from` to the first `to` after it, or nothing.
std::string NetworkMenuWiringSpan(const std::string& text, const std::string& from,
                                  const std::string& to) {
  const size_t start = text.find(from);
  if (start == std::string::npos) return std::string();
  const size_t end = text.find(to, start + from.size());
  return end == std::string::npos ? std::string() : text.substr(start, end - start);
}

bool NetworkMenuWiringHas(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

size_t NetworkMenuWiringCount(const std::string& text, const std::string& needle) {
  size_t count = 0;
  for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1)) ++count;
  return count;
}

bool NetworkMenuWiringInOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

}  // namespace

// The tray asks SdkHost whether a session is current and tells it when the
// menu opens and closes; the rows it reads and a copy it makes are the
// session's it names, or none. SdkHost's session reaches the tray through a
// weak reference, and no session reaches it once a quit began. Every way the
// app ends takes the menu's session away, and the host outlives the tray,
// whose end closes an open menu through it.
UR_TEST(TrayNetworkMenuWiring_TheAppHandsTheTrayItsSessionAndRows) {
  const std::string main = ReadNetworkMenuWiringSource("main.cpp");
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      main, {"auto host = std::make_shared<urnw::SdkHost>();", "std::shared_ptr<urnw::Tray> tray;"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      main,
      {"tray = std::make_shared<urnw::Tray>();",
       "tray->network_menu = [&](uint64_t epoch) {",
       "if (!host->TrayNetworkMenuAuthCurrent(epoch)) return urnw::networkmenu::Menu{};",
       "return urnw::networkmenu::MenuOf(host->NetworkMenu(), NetworkMenuWords());",
       "tray->on_menu_opened = [&] { host->NetworkMenuOpened(); };",
       "tray->on_menu_closed = [&] { host->NetworkMenuClosed(); };",
       "tray->network_menu_auth_current = [&](uint64_t epoch) {",
       "return host->TrayNetworkMenuAuthCurrent(epoch);",
       "tray->on_copy = [&](uint64_t epoch, const std::string& text) {",
       "if (!host->TrayNetworkMenuAuthCurrent(epoch)) return;",
       "display->get_clipboard()->set_text(text);",
       "tray->on_navigate = [&](",
       "if (!host->TrayNetworkMenuAuthCurrent(epoch) || !window || quit.Begun()) return;",
       "pages.Show(GTK_WINDOW(window->gobj()), *host, epoch, link, NetworkMenuWords());",
       "const std::weak_ptr<urnw::Tray> trayMenu = tray;",
       "host->SetNetworkMenuSessionHandler(",
       "if (const auto activeTray = trayMenu.lock(); activeTray && !quit.Begun()) {",
       "pages.Close();",
       "activeTray->SetNetworkMenuSession(epoch);"}));
  UR_EXPECT_TRUE(NetworkMenuWiringHas(
      NetworkMenuWiringSpan(main, "const auto endApp = [&](bool teardown) {",
                            "urnw::instance::BeginExiting();"),
      "if (tray) tray->SetNetworkMenuSession(std::nullopt);"));
  UR_EXPECT_TRUE(NetworkMenuWiringHas(
      NetworkMenuWiringSpan(main, "app->signal_shutdown().connect([&] {", "}, false);"),
      "if (tray) tray->SetNetworkMenuSession(std::nullopt);"));
}

// Every change of who is signed in, or of the server the Api talks to, closes
// the menu's controller and tells the tray the session it may show next: the
// auth handler (signed in or out), the handler's first call, a server switch
// (on the command queue's worker, with the Api it was opened on) and a
// registration (before its credential write). A private extender saves in
// place and keeps the Api, so its controller stays. The host's end drops the
// tray's handler first, so its last reset reaches no tray.
UR_TEST(TrayNetworkMenuWiring_EverySessionOrServerChangeRetiresTheController) {
  const std::string host = ReadNetworkMenuWiringSource("SdkHost.cpp");
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::ResetTrayNetworkMenu(std::optional<uint64_t> epoch) {"),
      {"networkMenuOpen_ = false;", "g_source_remove(trayMenuStartRetry_);", "CloseNetworkMenu();",
       "trayMenuEpoch_ = epoch;", "if (networkMenuSession_) networkMenuSession_(epoch);"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::CloseNetworkMenu() {"),
      {"std::scoped_lock lock(networkMenuMutex_);", "SetTrayMenuRefresher(this, {});",
       "networkMenuSub_.reset();", "networkMenuVc_->close();", "networkMenuVc_.reset();"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::SetAuthStateHandler(AuthStateHandler h) {"),
      {"if (AuthEpochCurrent(epoch)) {",
       "ResetTrayNetworkMenu(signedIn ? std::optional<uint64_t>(epoch) : std::nullopt);"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::SetNetworkMenuSessionHandler("),
      {"networkMenuSession_ = std::move(session);",
       "ResetTrayNetworkMenu(IsLoggedIn() ? std::optional<uint64_t>(signInEpoch_.load()) : "
       "std::nullopt);"}));
  const std::string server = NetworkMenuWiringBody(host, "bool SdkHost::ApplyNetworkServer(");
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      server, {"CloseAccountPreferences();", "CloseNetworkMenu();", "api_ = networkSpace_->getApi();"}));
  // the worker never touches the tray's session or a main-loop source
  UR_EXPECT_FALSE(NetworkMenuWiringHas(server, "ResetTrayNetworkMenu("));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::RegisterNetworkClient("),
      {"if (!AuthEpochCurrent(authEpoch)) {", "ResetTrayNetworkMenu(std::nullopt);",
       "api_->setByJwt(byJwt);"}));
  const std::string extender =
      NetworkMenuWiringBody(host, "bool SdkHost::SetPrivateExtenderLocked(");
  UR_EXPECT_TRUE(NetworkMenuWiringHas(extender, "networkSpace_->setPrivateExtender(ip, secret);"));
  UR_EXPECT_FALSE(NetworkMenuWiringHas(extender, "api_ = "));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "SdkHost::~SdkHost() {"),
      {"networkMenuSession_ = {};", "ResetTrayNetworkMenu(std::nullopt);"}));
}

// Opening never blocks GTK: the controller is made only when the Api's lock is
// free, else tried again after the settings' delay with Loading in place. The
// controller's change listener carries no host pointer and reaches the open
// menus on GTK through one queued refresh. Rows show only for the tray's
// current session, and a readout that does not read is a failed load rather
// than an exception ending the app inside a D-Bus call.
UR_TEST(TrayNetworkMenuWiring_OpeningNeverBlocksAndABadReadoutReadsFailed) {
  const std::string host = ReadNetworkMenuWiringSource("SdkHost.cpp");
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::NetworkMenuOpened() {"),
      {"networkMenuOpen_ = true;",
       "if (!IsLoggedIn() || !trayMenuEpoch_ || !TrayNetworkMenuAuthCurrent(*trayMenuEpoch_)) {",
       "CloseNetworkMenu();", "return;", "OpenNetworkMenuController();"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::NetworkMenuClosed() {"),
      {"networkMenuOpen_ = false;", "g_source_remove(trayMenuStartRetry_);",
       "networkMenuVc_->menuClosed();"}));
  const std::string start = NetworkMenuWiringBody(host, "void SdkHost::OpenNetworkMenuController() {");
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      start, {"if (!networkMenuOpen_ || !trayMenuEpoch_ || !TrayNetworkMenuAuthCurrent(*trayMenuEpoch_)) return;",
              "std::unique_lock apiLock(mutex_, std::try_to_lock);", "if (!apiLock.owns_lock()) {",
              "if (trayMenuSettings_.controllerRetryMs > 0) {", "trayMenuSettings_.controllerRetryMs,",
              "host.OpenNetworkMenuController();", "return;", "api_->openNetworkMenuViewControllerWithDaemon(*localState_)",
              "urnet_network_menu_view_controller_add_network_menu_change_listener(",
              "networkMenuVc_->handle(), &TrayMenuChanged, nullptr)",
              "SetTrayMenuRefresher(this, [this] {", "networkMenuVc_->menuOpened();",
              "if (opened && onNetworkMenuChanged_) onNetworkMenuChanged_();"}));
  UR_EXPECT_FALSE(NetworkMenuWiringHas(start, "std::lock_guard"));
  UR_EXPECT_FALSE(NetworkMenuWiringHas(start, "lock(mutex_)"));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void TrayMenuChanged(void*, const char*) noexcept {"),
      {"if (queued.exchange(true)) return;", "PostToMain([] {", "queued.store(false);",
       "current = TrayMenuRefreshers().count(host) != 0;", "if (current) refresh();"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "networkmenu::Snapshot SdkHost::NetworkMenu() {"),
      {"if (!IsLoggedIn()) return plain;", "plain.active = true;", "try {",
       "snapshot = networkMenuVc_->getSnapshot();", "} catch (const std::exception& e) {",
       "if (!snapshot) {", "plain.errorId = URNET_NETWORK_MENU_ERROR_LOAD_FAILED;"}));
  // the guarded read is the only one
  UR_EXPECT_EQ(1u, NetworkMenuWiringCount(host, "networkMenuVc_->getSnapshot()"));
}
