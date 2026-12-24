// Connect with no balance is blocked; a connection that runs out of balance
// stays up (urnetwork/android#483). The decision is the sdk's start gate
// (connect_start_gate.go, owner 2026-12-08: "Fix now, through the SDK"), with
// its rules tested in the sdk: the out-of-balance latch that outlives the
// user's Disconnect, a location change while held counting as a new connect,
// Disconnect always admitted, and the fresh balance a start decides on. What
// is left here is the wiring, read as text because the entry points need GTK
// and the SDK: every connect entry point (tray menu, Connect page, location
// picks, Retry, connect on launch, post-sign-in connect) asks the sdk, the
// window tells it what it reads, and no copy of the decision or the latch is
// left in the app.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadSource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

bool Has(const std::string& haystack, const char* needle) {
  return haystack.find(needle) != std::string::npos;
}

// The body of the function whose definition starts with `signature`, up to the
// first closing brace in column 0.
std::string Body(const std::string& source, const char* signature) {
  const size_t at = source.find(signature);
  if (at == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", at);
  return source.substr(at, end == std::string::npos ? std::string::npos : end - at);
}

}  // namespace

UR_TEST(connectEntryPointsAskTheStartConnectGate) {
  const std::string window = ReadSource("MainWindow.cpp");
  const std::string host = ReadSource("SdkHost.cpp");
  const std::string app = ReadSource("main.cpp");
  // the tray menu's Connect and the Connect page both land in ToggleConnect,
  // whose connect half starts through StartTunnelUi
  UR_EXPECT_TRUE(Has(app, "tray->on_toggle_connect = [&] { window->ToggleConnect(); };"));
  UR_EXPECT_TRUE(
      Has(window, "connectPage_->on_connect_action = [this](bool disconnect) { ToggleConnect(disconnect); };"));
  const std::string toggle = Body(window, "void MainWindow::ToggleConnect(bool disconnect) {");
  UR_EXPECT_TRUE(Has(toggle, "StartTunnelUi(\"connect press\", urnet::ConnectGestureConnectButton, selection);"));
  // StartTunnelUi asks the gate before it starts anything (connect on launch
  // and every post-sign-in connect pass through it too), and a press that
  // waited on the balance runs the whole start, connect included
  const std::string start = Body(
      window,
      "void MainWindow::StartTunnelUi(const char* reason, const char* gesture,\n"
      "                               const SdkHost::ConnectTarget& target) {");
  const size_t gateAt = start.find("if (ConnectBlockedByBalance(gesture, [this, reason, gesture, target] {");
  UR_EXPECT_TRUE(gateAt != std::string::npos);
  UR_EXPECT_TRUE(Has(start, "StartTunnelUi(reason, gesture, target);"));
  const size_t startAt = start.find("host_.StartAndConnect(reason, start,");
  UR_EXPECT_TRUE(startAt != std::string::npos && gateAt < startAt);
  // each kind of press names itself to the gate
  UR_EXPECT_TRUE(Has(Body(window, "void MainWindow::StartTunnelUi(const char* reason) {"),
                     "urnet::ConnectGestureConnectButton"));
  UR_EXPECT_TRUE(Has(Body(window, "void MainWindow::StartTunnelUi(const char* reason,\n"
                                  "                               const std::optional<urnet::ConnectLocation>& target) {"),
                     "urnet::ConnectGestureLocation"));
  UR_EXPECT_TRUE(Has(Body(window, "void MainWindow::RetryConnect() {"),
                     "StartTunnelUi(\"retry\", urnet::ConnectGestureRetry, selection);"));
  // the start and its connect are one queued command, past the gate
  const std::string queued = Body(host, "bool SdkHost::StartAndConnect(");
  const size_t queuedStartAt = queued.find("StartTunnel(reason, location, target.prompt)");
  const size_t connectAt = queued.find("ConnectBestAvailableNow();");
  UR_EXPECT_TRUE(connectAt != std::string::npos && queuedStartAt < connectAt);
  // the location picks connect through the host, which asks the same gate,
  // as a location pick, before it touches the device
  UR_EXPECT_TRUE(Has(window, "return ConnectBlockedByBalance(urnet::ConnectGestureLocation, std::move(retry));"));
  const std::pair<const char*, const char*> gated[] = {
      {"void SdkHost::ConnectBestAvailable() {",
       "if (connectGate_ && connectGate_([this] { ConnectBestAvailable(); })) return;"},
      {"void SdkHost::Connect(const std::optional",
       "if (connectGate_ && connectGate_([this, location] { Connect(location); })) return;"},
  };
  for (const auto& [signature, gate] : gated) {
    const std::string body = Body(host, signature);
    const size_t at = body.find(gate);
    UR_EXPECT_TRUE_MSG(signature, at != std::string::npos);
    UR_EXPECT_TRUE_MSG(signature, at < body.find("std::scoped_lock lock(mutex_);"));
  }
}

// The window asks the sdk and acts on its answer, deciding nothing itself: no
// reading, latch, plan or balance age goes into the decision here, and a
// session that is up is not waved through (a location change while held is a
// new connect, owner 2026-12-08).
UR_TEST(connectGateIsTheSdksAdmission) {
  const std::string window = ReadSource("MainWindow.cpp");
  const std::string gate = Body(
      window, "bool MainWindow::ConnectBlockedByBalance(const char* gesture, std::function<void()> retry) {");
  UR_EXPECT_TRUE(Has(gate, "const std::shared_ptr<urnet::ConnectStartGate> gate = host_.StartGate();"));
  UR_EXPECT_TRUE(Has(gate, "gate->admitConnect(gesture, [this, check](std::string answer) {"));
  UR_EXPECT_TRUE(Has(gate, "PostToMain([this, check, answer] { OnStartGateAnswered(check, answer); });"));
  UR_EXPECT_TRUE(Has(gate, "admission == urnet::ConnectAdmissionAdmitted"));
  UR_EXPECT_TRUE(Has(gate, "admission == urnet::ConnectAdmissionWaiting"));
  UR_EXPECT_TRUE(Has(gate, "ShowStartBlocked(std::move(retry));"));
  for (const char* decided : {"insufficientBalance", "SessionUp", "IsPro", "IsPolling",
                              "FetchedAtMillis", "BalanceClockMillis", "AccountBalance"}) {
    UR_EXPECT_TRUE_MSG(decided, !Has(gate, decided));
  }
  // a press that waited runs past the gate on the sdk's answer, or opens the
  // upgrade path; a newer press, a disconnect or a sign-out ends it
  const std::string answered = Body(
      window, "void MainWindow::OnStartGateAnswered(uint64_t check, const std::string& admission) {");
  UR_EXPECT_TRUE(Has(answered, "if (!balanceCheckPending_ || check != balanceCheck_) return;"));
  const size_t pastAt = answered.find("retryingRefusedConnect_ = true;");
  UR_EXPECT_TRUE(pastAt != std::string::npos && pastAt < answered.find("if (retry) retry();"));
  UR_EXPECT_TRUE(Has(answered, "ShowStartBlocked(std::move(retry));"));
  // a Disconnect withdraws a press still waiting, in the sdk too
  const std::string toggle = Body(window, "void MainWindow::ToggleConnect(bool disconnect) {");
  UR_EXPECT_TRUE(toggle.find("CancelBalanceCheck();") < toggle.find("host_.Disconnect();"));
  UR_EXPECT_TRUE(Has(Body(window, "void MainWindow::CancelBalanceCheck() {"), "gate->cancelStartWait();"));
  // blocked: the out-of-data route (DataPlanAlerts.hpp), never a disconnect
  const std::string blocked = Body(window, "void MainWindow::ShowStartBlocked(std::function<void()> retry) {");
  UR_EXPECT_TRUE(Has(blocked, "OpenOutOfDataUpsell(UpsellOpening::BlockedPress,"));
  UR_EXPECT_FALSE(Has(blocked, "Disconnect"));
  UR_EXPECT_FALSE(Has(gate, "Disconnect"));
}

// The window tells the sdk what it reads, from every reading and balance
// change; the gate is the network space's, renewed with the space.
UR_TEST(theWindowFeedsTheStartGate) {
  const std::string window = ReadSource("MainWindow.cpp");
  const std::string host = ReadSource("SdkHost.cpp");
  const std::string notice = Body(window, "void MainWindow::UpdateBalanceNotice() {");
  const size_t feedAt = notice.find("FeedStartGate();");
  UR_EXPECT_TRUE(feedAt != std::string::npos && feedAt < notice.find("ObserveBalanceRecovery();"));
  const std::string feed = Body(window, "void MainWindow::FeedStartGate() {");
  UR_EXPECT_TRUE(Has(feed, "gate->setContractInsufficientBalance(reading_.insufficientBalance);"));
  UR_EXPECT_TRUE(Has(feed, "gate->setAccountPro(balance_.IsPro());"));
  UR_EXPECT_TRUE(Has(feed, "gate->setConfirmingPurchase(balance_.IsPolling());"));
  UR_EXPECT_TRUE(Has(feed, "gate->setAccountBalance(balance_.AvailableByteCount(), balance_.PendingByteCount(),"));
  UR_EXPECT_TRUE(Has(feed, "BalanceClockMillis() - balance_.FetchedAtMillis()"));
  UR_EXPECT_TRUE(Has(Body(host, "void SdkHost::RenewStartGateLocked() {"),
                     "networkSpace_->getConnectStartGate()"));
  size_t renewals = 0;
  for (size_t at = host.find("RenewStartGateLocked();"); at != std::string::npos;
       at = host.find("RenewStartGateLocked();", at + 1)) {
    ++renewals;
  }
  // Initialize and ApplyNetworkServer, beside the space's other per-space
  // objects. The private extender saves in place on the same space, whose
  // gate is the same one, so it renews nothing.
  UR_EXPECT_EQ(size_t{2}, renewals);
}

// No copy of the gate is left in the app: the latch, the decision, its inputs,
// its freshness and its read timeout are the sdk's.
UR_TEST(noAppCopyOfTheStartGateRemains) {
  const std::string notice = ReadSource("InsufficientBalanceNotice.hpp");
  for (const char* gone : {"OutOfBalanceLatch", "DecideStartConnect", "StartConnectInputs",
                           "StartConnectStep", "ClassifyConnect", "BlockConnect", "ConnectAttempt",
                           "kBalanceFreshMillis", "kBalanceCheckTimeoutMillis",
                           "AccountBalanceExhausted", "BalanceFresh"}) {
    UR_EXPECT_TRUE_MSG(gone, !Has(notice, gone));
  }
  namespace fs = std::filesystem;
  const fs::path root(UR_SRC_DIR);
  int scanned = 0;
  for (const auto& entry : fs::directory_iterator(root)) {
    const std::string extension = entry.path().extension().string();
    if (!entry.is_regular_file() || (extension != ".cpp" && extension != ".hpp")) continue;
    ++scanned;
    const std::string name = entry.path().filename().string();
    const std::string source = ReadSource(name);
    for (const char* gone : {"DecideStartConnect(", "CheckBalanceThen(",
                             "balanceCheckFailedAtMillis_", "OutOfBalanceLatch"}) {
      UR_EXPECT_TRUE_MSG(name + ": " + gone, !Has(source, gone));
    }
  }
  UR_EXPECT_TRUE(scanned > 10);
  // the window's latch (the daemon's failsafe keeps a hold of its own,
  // TunnelWatchdog.hpp, which is not a start gate)
  for (const char* name : {"MainWindow.cpp", "MainWindow.hpp"}) {
    UR_EXPECT_TRUE_MSG(name, !Has(ReadSource(name), "outOfBalance_"));
  }
}

// With nothing connected, out of balance the main control is the upgrade,
// "Get Pro" (parity P17), where this page drew an enabled Connect (owner,
// 2026-12-08: every app follows android's upgrade action, never a disabled or
// enabled Connect). The rule is the sdk's main control, asked with the start
// gate's out of balance and its last balance read with nothing left, which the
// window hands the page each time it tells the gate; the press opens the
// upgrade path and starts nothing.
UR_TEST(outOfBalanceUpgradeReplacesConnect) {
  const std::string page = ReadSource("ConnectPage.cpp");
  const std::string status = Body(page, "void ConnectPage::ApplyConnectStatus() {");
  UR_EXPECT_TRUE(Has(status, "signals.disconnectRequested, startGateUpgrade_, balanceConfirming_);"));
  UR_EXPECT_FALSE(Has(status, "signals.disconnectRequested, signals.insufficientBalance,"));
  UR_EXPECT_TRUE(Has(status, "actionIsUpgrade_ = action == \"UPGRADE\";"));
  // its words are the free plan's out-of-data action, never "Insufficient
  // balance" (parity P17): the gate holds only a network that is not a supporter
  UR_EXPECT_TRUE(Has(status, ": actionIsUpgrade_ ? T_(\"get_pro\", \"Get Pro\")"));
  UR_EXPECT_FALSE(Has(page, "T_(\"insufficient_balance\","));
  UR_EXPECT_TRUE(Has(status, "hero_->set_sensitive(enabled);"));
  const std::string relay = Body(page, "void ConnectPage::RelayConnectPress() {");
  const size_t upgrade = relay.find("if (actionIsUpgrade_) {");
  const size_t open = relay.find("if (on_open_upgrade) on_open_upgrade();");
  const size_t retry = relay.find("if (actionIsRetry_) {");
  UR_EXPECT_TRUE(upgrade != std::string::npos && open != std::string::npos && upgrade < open &&
                 retry != std::string::npos && open < retry);
  const std::string set = Body(page, "void ConnectPage::SetStartGateUpgrade(bool upgrade) {");
  UR_EXPECT_TRUE(Has(set, "startGateUpgrade_ = upgrade;"));
  UR_EXPECT_TRUE(Has(set, "ApplyConnectStatus();"));
  const std::string window = ReadSource("MainWindow.cpp");
  const std::string feed = Body(window, "void MainWindow::FeedStartGate() {");
  UR_EXPECT_TRUE(Has(feed, "connectPage_->SetStartGateUpgrade(gate->getOutOfBalance() || gate->getBalanceExhausted());"));
  UR_EXPECT_TRUE(Has(window, "connectPage_->on_open_upgrade = [this] { OpenOutOfDataUpsell(UpsellOpening::Tap); };"));
}

UR_TEST(noConnectPathBypassesTheHost) {
  // the gate holds only if every connect goes through SdkHost::Connect,
  // SdkHost::ConnectBestAvailable or MainWindow::StartTunnelUi
  namespace fs = std::filesystem;
  const fs::path root(UR_SRC_DIR);
  int scanned = 0;
  for (const auto& entry : fs::directory_iterator(root)) {
    if (!entry.is_regular_file() || entry.path().extension() != ".cpp") continue;
    const std::string name = entry.path().filename().string();
    // the host itself, and the control client it starts the tunnel through
    if (name == "SdkHost.cpp" || name == "ControlClient.cpp") continue;
    ++scanned;
    const std::string source = ReadSource(name);
    UR_EXPECT_TRUE_MSG(name, !Has(source, "connectBestAvailable("));
    UR_EXPECT_TRUE_MSG(name, !Has(source, "->connect(") && !Has(source, ".connect(location"));
    UR_EXPECT_TRUE_MSG(name, !Has(source, "StartTunnelEx("));
    if (name != "MainWindow.cpp") UR_EXPECT_TRUE_MSG(name, !Has(source, "host_.StartTunnel("));
  }
  UR_EXPECT_TRUE(scanned > 10);
}
