// Where the connect status comes from: the sdk's display state
// (ConnectSnapshot.DisplayState; owner, 2026-12-08: "Extras for all apps").
// SdkHost reads it into every reading it hands out, latched for the session,
// so the Connect page, the status strip and the tray read one verdict, and the
// controller's snapshot listener brings a reading when its degrade hold runs
// out. This app keeps no hold, no Connected rule and no attempt of its own.
// The Connect page's main control is the sdk's rule
// (urnet::connectMainControlFor). The page shows the held line under the
// status and the SDK's reason for a stall, and offers Retry when the attempt
// failed; the tray's connected icon means proven while its item follows the
// session and its tooltip names the state.
// SdkHost, ConnectPage, MainWindow and the tray need glib, gtkmm and the SDK,
// so this reads their sources with the comments blanked.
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
std::string ReadHealthWiringSource(const std::string& relative) {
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

std::string HealthWiringBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool HealthWiringHas(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

// Each needle occurs after the one before it.
bool HealthWiringInOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

}  // namespace

// Every reading carries the controller's display state, the sdk's verdict
// with its degrade hold, latched for the session as the status is and cleared
// with it; the snapshot listener hands a reading on when the hold runs out,
// which no status or grid event does. Nothing here holds or folds a verdict of
// its own.
UR_TEST(ConnectionHealthWiring_EveryReadingCarriesTheSdksDisplayState) {
  const std::string host = ReadHealthWiringSource("SdkHost.cpp");
  const std::string reading =
      HealthWiringBody(host, "ConnectReading SdkHost::ReadConnectReading() {");
  UR_EXPECT_TRUE(HealthWiringHas(reading, "return ReadConnectFacts();"));
  UR_EXPECT_FALSE(HealthWiringHas(reading, "g_timeout_add("));
  const std::string facts = HealthWiringBody(host, "ConnectReading SdkHost::ReadConnectFacts() {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      facts, {"if (auto snapshot = connectVc_->getSnapshot()) display = "
              "health::ParseDisplay(snapshot->DisplayState);",
              "if (!sessionUp) {",
              "lastKnownDisplay_.store(static_cast<int>(health::Display::Unknown));",
              "r.display = health::Display::Unknown;", "return r;",
              "lastKnownDisplay_.store(static_cast<int>(display));", "r.display = display;",
              "r.display = static_cast<health::Display>(lastKnownDisplay_.load());"}));
  // the verdict is part of the reading: compared, and handed to the table
  const std::string header = ReadHealthWiringSource("SdkHost.hpp");
  UR_EXPECT_TRUE(HealthWiringHas(header, "display == o.display"));
  UR_EXPECT_TRUE(HealthWiringHas(header, "s.display = display;"));
  // the hold's end reaches the reading through the snapshot listener
  UR_EXPECT_TRUE(HealthWiringInOrder(HealthWiringBody(host, "void SdkHost::SubscribeStats() {"),
                                     {"presentationSubs_.push_back(connectVc_->addSnapshotListener(",
                                      "PublishConnectReading();"}));
  // and no copy of the hold, or of an attempt to start it over, is left
  for (const char* gone : {"degradeHold_", "degradeMutex_", "degradeReevalId_",
                           "NoteNewConnectAttempt", "ProofLoss", "proofLoss"}) {
    UR_EXPECT_TRUE_MSG(gone, !HealthWiringHas(host, gone));
    UR_EXPECT_TRUE_MSG(gone, !HealthWiringHas(header, gone));
  }
}

// The status table draws the sdk's display state: Connected, finding
// providers, degraded and failed are the sdk's words over a session, never
// this app's reading of the status or the provider window.
UR_TEST(ConnectionHealthWiring_TheTableDrawsTheSdksDisplayState) {
  const std::string health = ReadHealthWiringSource("Health.hpp");
  const std::string aggregate = HealthWiringBody(health, "inline State Aggregate(const Signals& s) {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      aggregate, {"if (s.disconnectRequested) return State::Disconnecting;",
                  "if (s.processing) return State::Processing;",
                  "if (s.insufficientBalance) return State::Blocked;",
                  "if (!SessionUp(s)) return State::Disconnected;", "switch (s.display) {",
                  "case Display::Connected:", "return State::Connected;",
                  "case Display::FindingProviders:", "return State::Evaluating;",
                  "case Display::Degraded:", "return State::Degraded;", "case Display::Failed:",
                  "return State::Failed;"}));
  UR_EXPECT_FALSE(HealthWiringHas(aggregate, "SdkStatus::Connected"));
  UR_EXPECT_FALSE(HealthWiringHas(aggregate, "providerCount"));
  UR_EXPECT_FALSE(HealthWiringHas(health, "class DegradeHold"));
  UR_EXPECT_FALSE(HealthWiringHas(health, "kDegradeHoldMillis"));
}

// The main control is the sdk's rule, asked with the reading that wrote the
// headline: its failed state, the daemon's session, a teardown in flight, the
// block and a purchase being confirmed. Its press is taken as the rule says,
// so a Disconnect is never held while a connection is still being made.
UR_TEST(ConnectionHealthWiring_TheMainControlIsTheSdksRule) {
  const std::string page = ReadHealthWiringSource("ConnectPage.cpp");
  const std::string status = HealthWiringBody(page, "void ConnectPage::ApplyConnectStatus() {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      status, {"health::WithPlan(",
               "balanceDataLimit_, statusNotice == urnet::ConnectStatusNoticeProcessing);",
               "const health::Reading rendered = health::Render(signals);",
               "urnet::connectMainControlFor(",
               "view.state == health::State::Failed, health::SessionUp(signals),",
               "signals.disconnectRequested, startGateUpgrade_, balanceConfirming_);",
               "const bool isDisconnect = action == \"DISCONNECT\";",
               "actionIsRetry_ = action == \"RETRY\";",
               "const bool enabled = control && control->Enabled;",
               "connectBtn_->set_sensitive(enabled);", "hero_->set_sensitive(enabled);"}));
  UR_EXPECT_FALSE(HealthWiringHas(status, "set_sensitive(!intent)"));
  UR_EXPECT_FALSE(HealthWiringHas(status, "view.action"));
  // the page hears the purchase confirmation poll, which the plan pushes
  const std::string window = ReadHealthWiringSource("MainWindow.cpp");
  UR_EXPECT_TRUE(HealthWiringHas(
      window, "connectPage_->SetBalancePlan(balance_.IsPro(), dataLimit_, balance_.IsPolling());"));
  UR_EXPECT_TRUE(HealthWiringHas(window, "urnet::connectStatusNoticeFor(balance_.IsPolling())"));
}

// The processing line is the sdk's notice and the dot of every state the sdk's
// vocabulary shares is the sdk's tone (owner, 2026-12-08: every app shows the
// same processing line, and degraded takes the failure colour as failed does);
// the processing line outranks the post-quantum notice on the row and the tray.
UR_TEST(ConnectionHealthWiring_TheProcessingLineAndTheDotAreTheSdks) {
  const std::string page = ReadHealthWiringSource("ConnectPage.cpp");
  const std::string status = HealthWiringBody(page, "void ConnectPage::ApplyConnectStatus() {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      status, {"const std::string statusNotice = urnet::connectStatusNoticeFor(balanceConfirming_);",
               "statusNotice == urnet::ConnectStatusNoticeProcessing);",
               "const health::Reading rendered = health::Render(signals);",
               "const char* sdkDisplayState = health::SdkDisplayState(rendered.state);",
               "const health::Reading view = health::WithTone(",
               "urnet::connectDotToneFor(sdkDisplayState, statusNotice)",
               "view.state != health::State::Processing;"}));
  const std::string window = ReadHealthWiringSource("MainWindow.cpp");
  const std::string reading = HealthWiringBody(
      window, "void MainWindow::ApplyConnectReading(const ConnectReading& reading) {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      reading, {"urnet::connectStatusNoticeFor(balance_.IsPolling()) == urnet::ConnectStatusNoticeProcessing",
                "tray.state != health::State::Processing"}));
  // the table sets no dot of its own for the sdk's states
  const std::string health = ReadHealthWiringSource("Health.hpp");
  const std::string render = HealthWiringBody(health, "inline Reading Render(const Signals& s) {");
  for (const char* gone : {"Dot::Green", "Dot::Connecting", "Dot::Idle"}) {
    UR_EXPECT_TRUE_MSG(gone, !HealthWiringHas(render, gone));
  }
}

// The page writes the held line from the same reading as the status row, and
// claims the floor only on the daemon's word.
UR_TEST(ConnectionHealthWiring_ThePageShowsTheHeldLine) {
  const std::string page = ReadHealthWiringSource("ConnectPage.cpp");
  const std::string status = HealthWiringBody(page, "void ConnectPage::ApplyConnectStatus() {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      status, {"const health::Reading view = health::WithTone(",
               "if (health::TrafficHeld(view, signals, providerWait_)) {", "host_.CurrentKillSwitchStatus();",
               "killSwitch.installed_known &&",
               "killSwitch.installed == ctl::KillSwitchState::Connected",
               "held = T_(line.key, line.english);",
               "kit::SetTextOrCollapse(*trafficHeldText_, held);"}));
}

// The window pushes the tray the session, the proof and the state's words
// from the one reading, a session with no status observed keeping its own
// claim, and the tray shows each where it belongs.
UR_TEST(ConnectionHealthWiring_TheTrayIconMeansProven) {
  const std::string window = ReadHealthWiringSource("MainWindow.cpp");
  const std::string reading = HealthWiringBody(
      window, "void MainWindow::ApplyConnectReading(const ConnectReading& reading) {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      reading,
      {"const health::Reading view = health::Render(signals);",
       "connected_ = health::PressStops(signals);",
       "health::TrayReading(",
       "view, signals, connect_tap::StatusObserved(reading.statusObserved, pendingTap_));",
       "const bool proven = health::Proven(tray);",
       // the SDK's no-post-quantum-exits notice in place of the state's words,
       // never over a connection
       "const std::string status =",
       "reading.postQuantumUnavailable && tray.state != health::State::Connected",
       "T_(\"post_quantum_no_exits\",",
       "SanitizeExternalDisplayText(reading.postQuantumUnavailableLocation)",
       "std::string(T_(tray.textKey, tray.textEnglish));",
       "on_tray_state(connected_, proven, status, signedIn_);"}));
  // observed means the presentation is open, the session latched a status, or
  // the SDK says the no-post-quantum-exits notice, which it never says over a
  // connection
  const std::string host = ReadHealthWiringSource("SdkHost.cpp");
  const std::string facts = HealthWiringBody(host, "ConnectReading SdkHost::ReadConnectFacts() {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      facts, {"r.statusObserved = connectVc_.has_value();", "return r;",
              "r.statusObserved = connectVc_.has_value() || "
              "r.sdk != health::SdkStatus::Unknown ||",
              "r.postQuantumUnavailable;"}));
  // and the notice is the controller's while the window shows, and with none
  // (the window hidden) the device's own as its listener last said it, never
  // asked over the device's rpc; cleared with the session
  UR_EXPECT_TRUE(HealthWiringInOrder(
      facts, {"connectVc_->getPostQuantumUnavailable()", "} else if (haveDevice) {",
              "std::scoped_lock lock(postQuantumNoticeMutex_);",
              "r.postQuantumUnavailableLocation = *devicePostQuantumNotice_;", "if (!sessionUp) {",
              "r.postQuantumUnavailable = false;", "return r;"}));
  UR_EXPECT_FALSE(HealthWiringHas(facts, "device_->getPostQuantumUnavailable()"));
  UR_EXPECT_TRUE(HealthWiringHas(ReadHealthWiringSource("SdkHost.hpp"),
                                 "statusObserved == o.statusObserved"));
  UR_EXPECT_TRUE(HealthWiringHas(ReadHealthWiringSource("main.cpp"),
                                 "if (tray) tray->SetState(sessionUp, proven, status, hasStatus);"));
  const std::string tray = ReadHealthWiringSource("Tray.cpp");
  // the icon and the tooltip are tray_policy's (TrayPolicyTest checks that
  // connected means proven, and that the tooltip leads with the status words)
  UR_EXPECT_TRUE(HealthWiringHas(
      tray, "tray_policy::IconNameFor(self->provenForIcon(), self->slowLevelForIcon())"));
  UR_EXPECT_TRUE(HealthWiringHas(HealthWiringBody(tray, "Tray::MenuItem Tray::BuildMenu() const {"),
                                 "items.emplace_back(kIdConnect, Kind::Action, ConnectLabel(sessionUp()));"));
  UR_EXPECT_TRUE(HealthWiringHas(tray, "<property name=\"ToolTip\" type=\"(sa(iiay)ss)\""));
  UR_EXPECT_TRUE(HealthWiringHas(
      tray, "tray_policy::ToolTipFor(self->statusForToolTip(), self->slowForToolTip())"));
  UR_EXPECT_TRUE(HealthWiringInOrder(
      HealthWiringBody(tray, "void Tray::SetState(bool sessionUp, bool proven, "
                             "const std::string& status, bool hasStatus) {"),
      {"EmitIconAndToolTip();", "EmitMenuLayoutUpdated();"}));
  UR_EXPECT_TRUE(HealthWiringInOrder(HealthWiringBody(tray, "void Tray::EmitIconAndToolTip() {"),
                                     {"\"NewIcon\"", "\"NewToolTip\""}));
  UR_EXPECT_TRUE(HealthWiringHas(
      HealthWiringBody(tray, "void Tray::EmitMenuLayoutUpdated(tray_network_menu::LayoutChanges changes) {"),
      "\"LayoutUpdated\""));
}

// The device's no-post-quantum-exits notice (Device::getPostQuantumUnavailable)
// comes off a listener bound with the device beside its other feeds, so the
// tray has it with the window hidden: kept for that device only, each change
// handed on as a reading, and the bind's one read loses to a push since.
UR_TEST(ConnectionHealthWiring_TheDeviceKeepsThePostQuantumNotice) {
  const std::string host = ReadHealthWiringSource("SdkHost.cpp");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      HealthWiringBody(host, "TunnelStartResult SdkHost::BindRemoteDeviceLocked("),
      {"BindClientLimitLocked();", "BindPostQuantumNoticeLocked();", "PublishConnectReading();"}));
  const std::string bind = HealthWiringBody(host, "void SdkHost::BindPostQuantumNoticeLocked() {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      bind, {"generation = ++postQuantumNoticeGeneration_;",
             "revision = postQuantumNoticeRevision_;", "devicePostQuantumNotice_.reset();",
             "subs_.push_back(device_->addPostQuantumUnavailableChangeListener(",
             "if (generation != postQuantumNoticeGeneration_) return;",
             "++postQuantumNoticeRevision_;", "devicePostQuantumNotice_ = location;",
             "PublishConnectReading();", "device_->getPostQuantumUnavailable();",
             "revision == postQuantumNoticeRevision_", "devicePostQuantumNotice_ = location;"}));
  // its listener takes the notice's lock, never mutex_
  UR_EXPECT_FALSE(HealthWiringHas(bind, "lock(mutex_)"));
  // and the notice outlives the subscriptions that call into it
  UR_EXPECT_TRUE(HealthWiringInOrder(ReadHealthWiringSource("SdkHost.hpp"),
                                     {"std::mutex postQuantumNoticeMutex_;",
                                      "std::vector<urnet::Sub> subs_;"}));
}

// The window's diagnosis is read only while it can matter, the page renders it
// under the status from the same reading, and a Retry press stops the failed
// session and connects to the selection it had, read before the stop.
UR_TEST(ConnectionHealthWiring_TheStallReasonAndRetry) {
  const std::string host = ReadHealthWiringSource("SdkHost.cpp");
  const std::string facts = HealthWiringBody(host, "ConnectReading SdkHost::ReadConnectFacts() {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      facts, {"if (!sessionUp) {", "return r;",
              "if (connectVc_ && r.sdk != health::SdkStatus::Connected) {",
              "device_->getWindowStatus()", "r.stallReason = windowStatus->StallReason;"}));
  // compared with the no-post-quantum-exits notice and the device clock that
  // follow it (DeviceClock.hpp)
  UR_EXPECT_TRUE(HealthWiringInOrder(ReadHealthWiringSource("SdkHost.hpp"),
                                     {"stallReason == o.stallReason &&",
                                      "postQuantumUnavailable == o.postQuantumUnavailable &&",
                                      "postQuantumUnavailableLocation == "
                                      "o.postQuantumUnavailableLocation &&",
                                      "deviceClockWrong == o.deviceClockWrong &&",
                                      "deviceClockSkewMillis == o.deviceClockSkewMillis;"}));
  const std::string page = ReadHealthWiringSource("ConnectPage.cpp");
  const std::string status = HealthWiringBody(page, "void ConnectPage::ApplyConnectStatus() {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      status, {"health::ReasonLineFor(view.state, reading_.stallReason);",
               "kit::SetTextOrCollapse(*statusReasonText_,",
               "actionIsRetry_ = action == \"RETRY\";",
               "connectBtn_->set_label(actionIsRetry_ ? T_(\"retry\", \"Retry\")"}));
  const std::string relay = HealthWiringBody(page, "void ConnectPage::RelayConnectPress() {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      relay, {"if (actionIsRetry_) {", "disconnectRequestedAtUs_ = 0;", "on_retry_connect();",
              "return;", "const bool disconnect = actionIsDisconnect_;"}));
  const std::string window = ReadHealthWiringSource("MainWindow.cpp");
  UR_EXPECT_TRUE(
      HealthWiringHas(window, "connectPage_->on_retry_connect = [this] { RetryConnect(); };"));
  // Retry is a restart that holds the user's traffic, not a Disconnect, since
  // 2026-12-16 (owner rule; SdkHost::RestartHeld).
  UR_EXPECT_TRUE(HealthWiringInOrder(
      HealthWiringBody(window, "void MainWindow::RetryConnect() {"),
      {"host_.RestartHeld();",
       "StartTunnelUi(\"retry\", urnet::ConnectGestureRetry, SdkHost::ConnectTarget{});"}));
}

// The failed state offers Disconnect beside Retry (the sdk's main control,
// DisconnectBeside): Retry holds the traffic again while the held line says to
// disconnect, so with Retry alone the tray was the only way out. The page
// builds it hidden after the connect button, shows it from the reading that
// labels Retry, and its press relays a disconnect, never a retry.
UR_TEST(ConnectionHealthWiring_FailedOffersDisconnectBesideRetry) {
  const std::string page = ReadHealthWiringSource("ConnectPage.cpp");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      page, {"paneAContent_->append(*connectBtn_);",
             "failedDisconnectBtn_ = Gtk::make_managed<Gtk::Button>(T_(\"disconnect\", "
             "\"Disconnect\"));",
             "failedDisconnectBtn_->set_visible(false);",
             "failedDisconnectBtn_->signal_clicked().connect([this] { "
             "RelayFailedDisconnectPress(); });",
             "paneAContent_->append(*failedDisconnectBtn_);"}));
  const std::string status = HealthWiringBody(page, "void ConnectPage::ApplyConnectStatus() {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      status, {"const health::Reading view = health::WithTone(",
               "actionIsRetry_ = action == \"RETRY\";",
               "failedDisconnectBtn_->set_visible(control && control->DisconnectBeside);"}));
  const std::string relay = HealthWiringBody(page, "void ConnectPage::RelayFailedDisconnectPress() {");
  UR_EXPECT_TRUE(HealthWiringInOrder(
      relay, {"disconnectRequestedAtUs_ = g_get_monotonic_time();", "ApplyConnectStatus();",
              "on_connect_action(true);"}));
  UR_EXPECT_TRUE(!HealthWiringHas(relay, "on_retry_connect"));
  UR_EXPECT_TRUE(!HealthWiringHas(relay, "on_toggle_connect"));
  const std::string window = ReadHealthWiringSource("MainWindow.cpp");
  UR_EXPECT_TRUE(HealthWiringHas(
      window, "connectPage_->on_connect_action = [this](bool disconnect) { ToggleConnect(disconnect); };"));
}
