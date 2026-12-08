// Where the tray's network menu (sidecar DESIGN-UI.md D1, D2) meets the app.
// main.cpp hands the tray SdkHost's session and readouts and takes its
// openings and copies; SdkHost retires the menu's controller at every change of
// session or server, never blocks GTK to open it, and reads a readout that does
// not parse as Failed. TrayNetworkMenuTest checks the rows and
// TrayMenuSniSmoke.py the tray over D-Bus with this side scripted. main.cpp and
// SdkHost need gtkmm and the SDK, so this reads their sources with the
// comments blanked.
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
// menu opens and closes; a copy reaches the clipboard only while its session is
// still the signed-in one. SdkHost's session and readouts reach the tray
// through a weak reference, and no session reaches it once a quit began. Every
// way the app ends takes the menu's session away, and the host outlives the
// tray, whose end closes an open menu through it.
UR_TEST(TrayNetworkMenuWiring_TheAppHandsTheTrayItsSessionAndReadouts) {
  const std::string main = ReadNetworkMenuWiringSource("main.cpp");
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      main, {"auto host = std::make_shared<urnw::SdkHost>();", "std::shared_ptr<urnw::Tray> tray;"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      main,
      {"tray = std::make_shared<urnw::Tray>();",
       "tray->on_network_menu_open = [&](bool open, gint64 deadline) {",
       "host->SetTrayNetworkMenuOpen(open, deadline);",
       "tray->network_menu_auth_current = [&](uint64_t epoch) {",
       "return host->TrayNetworkMenuAuthCurrent(epoch);",
       "tray->on_copy_network_device = [&](uint64_t epoch, const std::string& address) {",
       "if (window && host->TrayNetworkMenuAuthCurrent(epoch)) {",
       "window->get_clipboard()->set_text(address);",
       "const std::weak_ptr<urnw::Tray> trayMenu = tray;",
       "host->SetTrayNetworkMenuHandlers(",
       "if (const auto activeTray = trayMenu.lock(); activeTray && !quit.Begun()) {",
       "activeTray->SetNetworkMenuSession(epoch);",
       "if (const auto activeTray = trayMenu.lock()) activeTray->SetNetworkMenuSnapshot(epoch, snapshot);"}));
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
// auth handler (signed in or out), the handlers' first call, a server switch, a
// registration (before its credential write) and a private extender (a new Api
// for the same session). The host's end drops the tray's handlers first, so its
// last reset reaches no tray.
UR_TEST(TrayNetworkMenuWiring_EverySessionOrServerChangeRetiresTheController) {
  const std::string host = ReadNetworkMenuWiringSource("SdkHost.cpp");
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::ResetTrayNetworkMenu(std::optional<uint64_t> epoch) {"),
      {"SetTrayNetworkMenuOpen(false);", "trayMenuController_->close();",
       "trayMenuController_.reset();", "trayMenuEpoch_ = epoch;",
       "if (trayMenuAuth_) trayMenuAuth_(epoch);"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::SetAuthStateHandler(AuthStateHandler h) {"),
      {"if (AuthEpochCurrent(epoch)) {",
       "ResetTrayNetworkMenu(signedIn ? std::optional<uint64_t>(epoch) : std::nullopt);"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::SetTrayNetworkMenuHandlers("),
      {"trayMenuAuth_ = std::move(auth);", "trayMenuSnapshot_ = std::move(snapshot);",
       "ResetTrayNetworkMenu(IsLoggedIn() ? std::optional<uint64_t>(signInEpoch_.load()) : "
       "std::nullopt);"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "bool SdkHost::ApplyNetworkServer("),
      {"ResetTrayNetworkMenu(std::nullopt);", "api_ = networkSpace_->getApi();"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::RegisterNetworkClient("),
      {"if (!AuthEpochCurrent(authEpoch)) {", "ResetTrayNetworkMenu(std::nullopt);",
       "api_->setByJwt(byJwt);"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "bool SdkHost::SetPrivateExtender("),
      {"ResetTrayNetworkMenu(trayMenuEpoch_);", "api_ = networkSpace_->getApi();"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "SdkHost::~SdkHost() {"),
      {"trayMenuAuth_ = {};", "trayMenuSnapshot_ = {};", "ResetTrayNetworkMenu(std::nullopt);"}));
}

// Opening never blocks GTK: the controller is made only when the Api's lock is
// free, else tried again after the settings' delay with Loading in place. The
// controller's change listener reaches the open menus on GTK through one queued
// refresh. A readout is published only while the opening lasts and its session
// is current, and one that does not parse reads as Failed rather than ending
// the app inside a D-Bus call.
UR_TEST(TrayNetworkMenuWiring_OpeningNeverBlocksAndABadReadoutReadsFailed) {
  const std::string host = ReadNetworkMenuWiringSource("SdkHost.cpp");
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::SetTrayNetworkMenuOpen(bool open, int64_t deadline) {"),
      {"if (trayMenuDeadline_ || deadline <= g_get_monotonic_time() || !trayMenuEpoch_ ||",
       "!TrayNetworkMenuAuthCurrent(*trayMenuEpoch_)) return;", "trayMenuDeadline_ = deadline;",
       "StartTrayNetworkMenu();", "trayMenuDeadline_ = 0;", "g_source_remove(trayMenuStartRetry_);",
       "TrayMenuRefreshers().erase(this);", "trayMenuSub_.reset();",
       "trayMenuController_->menuClosed();"}));
  const std::string start = NetworkMenuWiringBody(host, "void SdkHost::StartTrayNetworkMenu() {");
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      start, {"std::unique_lock apiLock(mutex_, std::try_to_lock);", "if (!apiLock.owns_lock()) {",
              "if (trayMenuSettings_.controllerRetryMs > 0) {", "trayMenuSettings_.controllerRetryMs,",
              "host.StartTrayNetworkMenu();", "return;", "api_->openNetworkMenuViewController();",
              "urnet_network_menu_view_controller_add_network_menu_change_listener(",
              "TrayMenuRefreshers().emplace(this, [this] { PublishTrayNetworkMenu(); });",
              "trayMenuController_->menuOpened();", "PublishTrayNetworkMenu();"}));
  UR_EXPECT_FALSE(NetworkMenuWiringHas(start, "std::lock_guard"));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void TrayMenuChanged(void*, const char*) noexcept {"),
      {"if (queued.exchange(true)) return;", "PostToMain([] {", "queued.store(false);",
       "if (TrayMenuRefreshers().count(host)) refresh();"}));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(host, "void SdkHost::PublishTrayNetworkMenu() {"),
      {"if (trayMenuDeadline_ <= g_get_monotonic_time() || !trayMenuEpoch_ ||",
       "!TrayNetworkMenuAuthCurrent(*trayMenuEpoch_) || !trayMenuSnapshot_) return;", "try {",
       "snapshot = trayMenuController_->getSnapshot();", "} catch (const std::exception& e) {",
       "trayMenuSnapshot_(*trayMenuEpoch_, TraySnapshot(snapshot));"}));
  // the guarded read is the only one
  UR_EXPECT_EQ(1u, NetworkMenuWiringCount(host, "trayMenuController_->getSnapshot()"));
  UR_EXPECT_TRUE(NetworkMenuWiringInOrder(
      NetworkMenuWiringBody(
          host, "tray_network_menu::Snapshot TraySnapshot(const std::optional<urnet::NetworkMenuSnapshot>& snapshot) {"),
      {"if (!snapshot || !snapshot->ErrorId.empty()) {",
       "snapshot && snapshot->ErrorId == URNET_NETWORK_MENU_ERROR_SIGN_IN_REQUIRED",
       "? State::SignInRequired : State::Failed;"}));
}
