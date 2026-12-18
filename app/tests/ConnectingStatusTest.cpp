// While a connect is in flight, the status and the tray show the user's kill
// switch setting, never "armed", and the block only as Connecting (owner
// decision 2026-12-18). Every connect holds the user's traffic with a floor
// since 2026-12-18 (FloorForTransition), the app's start gate's connect hold
// included, and the daemon reported that floor as the kill switch armed: the
// Advanced status strip said "off, kill switch armed", the tray offered "Turn
// off the kill switch (unblock this machine)", and a kill switch line read
// during the connect said "armed" with the switch on and "still installed" with
// it off. The daemon now says whose the floor is (StatusReply::connecting);
// kill_switch still says what is installed, so "is the traffic blocked" stays
// right everywhere else (the balance notice, the held line).
//
// Written against the status as JSON, TrayRecoveryFor, the redaction and the
// sources, so it builds against main's headers too, where it fails.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ControlProtocol.hpp"
#include "FailsafeNotice.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace ctl = urnw::ctl;
namespace notice = urnw::failsafe_notice;

namespace {

ctl::StatusReply StatusFrom(const char* json) {
  return nlohmann::json::parse(json).get<ctl::StatusReply>();
}

// The source with every // comment blanked; string literals and /* */ kept.
std::string ReadStatusSource(const std::string& relative) {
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

std::string StatusBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool StatusHas(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

bool StatusInOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

}  // namespace

// The tray offers no kill switch way out while a connect is in flight, the
// bring-up's (starting) or the start gate's hold (stopped), kill switch on or
// off: that floor is the connect's, and the window's Disconnect ends it. The
// kill switch's own floor (lockdown, a failed arm) keeps its way out.
UR_TEST(ConnectingStatus_TheTrayOffersNoKillSwitchWayOutDuringAConnect) {
  for (const char* json :
       {R"({"tunnel_state":"starting","kill_switch":"armed","connecting":true})",
        R"({"tunnel_state":"stopped","kill_switch":"armed","connecting":true})",
        R"({"tunnel_state":"error","kill_switch":"armed","connecting":true})"}) {
    const notice::TrayRecovery recovery = notice::TrayRecoveryFor(false, StatusFrom(json));
    UR_EXPECT_TRUE_MSG(json, !recovery.liftKillSwitch);
  }
  for (const char* json :
       {R"({"tunnel_state":"stopped","kill_switch":"armed"})",
        R"({"tunnel_state":"error","kill_switch":"failed"})",
        R"({"tunnel_state":"stopped","kill_switch":"armed","connecting":false})"}) {
    UR_EXPECT_TRUE_MSG(json, notice::TrayRecoveryFor(false, StatusFrom(json)).liftKillSwitch);
  }
}

// The fact rides the status both ways, absent is no connect in flight (an
// older daemon), and another user's redacted status keeps it beside the
// kill_switch it explains.
UR_TEST(ConnectingStatus_TheStatusSaysWhenTheFloorIsTheConnects) {
  const ctl::StatusReply connecting =
      StatusFrom(R"({"tunnel_state":"starting","kill_switch":"armed","connecting":true})");
  const nlohmann::json echoed = nlohmann::json(connecting);
  UR_EXPECT_TRUE(echoed.contains("connecting") && echoed["connecting"].is_boolean() &&
                 echoed["connecting"].get<bool>());
  const nlohmann::json absent =
      nlohmann::json(StatusFrom(R"({"tunnel_state":"stopped","kill_switch":"armed"})"));
  UR_EXPECT_TRUE(!absent.contains("connecting") || !absent["connecting"].get<bool>());
  const nlohmann::json redacted = nlohmann::json(ctl::RedactStatusForForeignUid(connecting));
  UR_EXPECT_TRUE(redacted.contains("connecting") && redacted["connecting"].get<bool>());
  // kill_switch is unchanged: it says what is installed
  UR_EXPECT_TRUE(echoed["kill_switch"] == "armed");
}

// The daemon says it from the transaction that installs Connecting, and only
// from one that took; kill_switch is published as before.
UR_TEST(ConnectingStatusWiring_TheDaemonPublishesWhoseTheFloorIs) {
  const std::string host = ReadStatusSource("daemon/TunnelHost.cpp");
  const std::string install = StatusBody(host, "bool TunnelHost::InstallFilterLocked(");
  UR_EXPECT_TRUE(StatusInOrder(install, {"if (state != FilterState::Off || ok) {",
                                         "status_.kill_switch = published;",
                                         "if (ok) status_.connecting = state == "
                                         "FilterState::Connecting;"}));
  UR_EXPECT_TRUE(StatusHas(install, ": ctl::KillSwitchState::Armed;"));
}

// The app: the status strip's Routes field reads Connecting for it, in the
// Connect page's words; the kill switch line shows the switch's setting: off
// says nothing, on says what it does for the connection coming up, never
// "armed" or "still installed".
UR_TEST(ConnectingStatusWiring_TheAppShowsTheBlockAsConnecting) {
  const std::string window = ReadStatusSource("MainWindow.cpp");
  const std::string strip = StatusBody(window, "void MainWindow::ApplyStatusStripDetails() {");
  UR_EXPECT_TRUE(StatusInOrder(strip, {"daemonStatus_->kill_switch == "
                                       "ctl::KillSwitchState::Armed,",
                                       "daemonStatus_->connecting};",
                                       "case status_strip::RoutesWord::Connecting:",
                                       "T_(\"connecting_status_indicator\", \"Connecting to "
                                       "providers\")"}));
  const std::string presentation = ReadStatusSource("StatusStripPresentation.hpp");
  UR_EXPECT_TRUE(StatusInOrder(presentation,
                               {"if (!facts->routesInstalled) {",
                                "if (facts->connecting) return RoutesWord::Connecting;",
                                "return facts->killSwitchArmed ? RoutesWord::KillSwitchArmed"}));

  const std::string sdk = ReadStatusSource("SdkHost.cpp");
  UR_EXPECT_TRUE(StatusInOrder(sdk, {"out.installed = fresh->kill_switch;",
                                     "out.connecting = fresh->connecting;"}));
  const std::string header = ReadStatusSource("SdkHost.hpp");
  const std::string classify = StatusBody(header, "inline KillSwitchDisplay ClassifyKillSwitch(");
  UR_EXPECT_TRUE(StatusInOrder(classify, {"if (!s.requested) {",
                                          "if (s.installed_known && s.in_force && "
                                          "!s.connecting) {",
                                          "return KillSwitchDisplay::InForceUnrequested;",
                                          "return KillSwitchDisplay::Off;"}));
  const std::string copy = ReadStatusSource("KillSwitchCopy.hpp");
  UR_EXPECT_TRUE(StatusInOrder(copy, {"case KillSwitchDisplay::InForce:",
                                      "if (status.installed == ctl::KillSwitchState::Armed && "
                                      "!status.connecting) {",
                                      "adv_kill_switch_state_armed", "} else {",
                                      "adv_kill_switch_state_connected"}));
}
