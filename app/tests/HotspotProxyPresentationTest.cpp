// Settings > Hotspot proxy (HotspotProxyPresentation.hpp): the line under the
// switch for each error id, and no device read as out of reach; the switch
// sensitive only while a proxy answers; the addresses to copy, HTTP then
// SOCKS5 for each, then the credentials once there are any; Copy connection
// details while listening, its text every proxy url one a line; and New
// password only for a proxy that can take it. The sheet, SdkHost and the
// daemon need GTK and the SDK, so the last cases read their sources: the
// daemon starts the proxy on each device that can carry a session before its
// rpc listener and on no other, the status listener rides the presentation
// and its event reaches the open sheet, and nothing is written with no
// device.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <optional>
#include <string>
#include <vector>

#include "HotspotProxyPresentation.hpp"
#include "WiringSource.hpp"

using urnw::hotspot_proxy::ConnectionDetails;
using urnw::hotspot_proxy::CopyRow;
using urnw::hotspot_proxy::Endpoint;
using urnw::hotspot_proxy::Field;
using urnw::hotspot_proxy::HostPort;
using urnw::hotspot_proxy::kErrorClosed;
using urnw::hotspot_proxy::kErrorListenFailed;
using urnw::hotspot_proxy::kErrorNoHotspot;
using urnw::hotspot_proxy::kErrorNotRunning;
using urnw::hotspot_proxy::Line;
using urnw::hotspot_proxy::LineFor;
using urnw::hotspot_proxy::Screen;
using urnw::hotspot_proxy::ScreenFor;
using urnw::hotspot_proxy::Status;
using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

namespace {

// An endpoint on a documentation address, with the sdk's url shapes.
Endpoint TestEndpoint(const std::string& host) {
  Endpoint endpoint;
  endpoint.host = host;
  endpoint.httpPort = 8080;
  endpoint.socksPort = 1080;
  endpoint.httpProxyUrl = "http://test-user:test-password@" + host + ":8080";
  endpoint.socksProxyUrl = "socks5h://test-user:test-password@" + host + ":1080";
  return endpoint;
}

// On and listening on one address, with credentials.
Status ListeningStatus() {
  Status status;
  status.available = true;
  status.enabled = true;
  status.listening = true;
  status.username = "test-user";
  status.password = "test-password";
  status.endpoints.push_back(TestEndpoint("192.0.2.1"));
  return status;
}

// On and not listening, for the error id.
Status OnWithError(const std::string& errorId) {
  Status status = ListeningStatus();
  status.listening = false;
  status.endpoints.clear();
  status.errorId = errorId;
  return status;
}

}  // namespace

UR_TEST(HotspotProxyLineFollowsTheErrorId) {
  UR_EXPECT_TRUE(LineFor(OnWithError(kErrorNoHotspot)) == Line::WaitingForHotspot);
  UR_EXPECT_TRUE(LineFor(OnWithError(kErrorListenFailed)) == Line::ListenFailed);
  UR_EXPECT_TRUE(LineFor(OnWithError(kErrorNotRunning)) == Line::ConnectToShare);
  // a proxy closed with its device comes back with the next one
  UR_EXPECT_TRUE(LineFor(OnWithError(kErrorClosed)) == Line::ConnectToShare);
  // listening, or an id this build does not know: nothing to say
  UR_EXPECT_TRUE(LineFor(ListeningStatus()) == Line::None);
  UR_EXPECT_TRUE(LineFor(OnWithError("hotspot_proxy_error_from_a_newer_sdk")) == Line::None);
  // off says nothing, whatever the id
  Status off = OnWithError(kErrorNotRunning);
  off.enabled = false;
  UR_EXPECT_TRUE(LineFor(off) == Line::None);
}

UR_TEST(HotspotProxyNoDeviceSaysToConnect) {
  // the app reaches the proxy only through a connected session's device
  const Screen screen = ScreenFor(std::nullopt);
  UR_EXPECT_TRUE(screen.line == Line::ConnectToShare);
  UR_EXPECT_FALSE(screen.switchOn);
  UR_EXPECT_FALSE(screen.switchSensitive);
  UR_EXPECT_FALSE(screen.detailsShown);
  UR_EXPECT_TRUE(screen.rows.empty());
  UR_EXPECT_FALSE(screen.copyDetailsShown);
  UR_EXPECT_FALSE(screen.newPasswordSensitive);
}

UR_TEST(HotspotProxySwitchIsOfferedOnlyWhileAProxyAnswers) {
  // a daemon older than the proxy answers unavailable and drops the choice
  const Screen older = ScreenFor(Status());
  UR_EXPECT_FALSE(older.switchSensitive);
  UR_EXPECT_FALSE(older.switchOn);
  UR_EXPECT_TRUE(older.line == Line::None);
  Status off;
  off.available = true;
  off.username = "test-user";
  off.password = "test-password";
  const Screen offScreen = ScreenFor(off);
  UR_EXPECT_TRUE(offScreen.switchSensitive);
  UR_EXPECT_FALSE(offScreen.switchOn);
  // off shows the switch alone: the kept credentials stay out of sight
  UR_EXPECT_FALSE(offScreen.detailsShown);
  UR_EXPECT_TRUE(offScreen.rows.empty());
  const Screen on = ScreenFor(ListeningStatus());
  UR_EXPECT_TRUE(on.switchSensitive);
  UR_EXPECT_TRUE(on.switchOn);
  UR_EXPECT_TRUE(on.detailsShown);
}

UR_TEST(HotspotProxyRowsListEachAddressThenTheCredentials) {
  Status status = ListeningStatus();
  status.endpoints.push_back(TestEndpoint("198.51.100.1"));
  const Screen screen = ScreenFor(status);
  const std::vector<CopyRow> expected = {
      CopyRow{Field::Http, "192.0.2.1:8080"},    CopyRow{Field::Socks, "192.0.2.1:1080"},
      CopyRow{Field::Http, "198.51.100.1:8080"}, CopyRow{Field::Socks, "198.51.100.1:1080"},
      CopyRow{Field::Username, "test-user"},     CopyRow{Field::Password, "test-password"},
  };
  UR_EXPECT_TRUE(screen.rows == expected);
  UR_EXPECT_TRUE(screen.copyDetailsShown);
  UR_EXPECT_TRUE(screen.newPasswordSensitive);
}

UR_TEST(HotspotProxyCredentialsShowOnceThereAreAny) {
  // waiting for a hotspot: the credentials, no address, nothing to copy whole
  const Screen waiting = ScreenFor(OnWithError(kErrorNoHotspot));
  const std::vector<CopyRow> credentials = {CopyRow{Field::Username, "test-user"},
                                            CopyRow{Field::Password, "test-password"}};
  UR_EXPECT_TRUE(waiting.rows == credentials);
  UR_EXPECT_FALSE(waiting.copyDetailsShown);
  // before the sdk generated any, no credential rows
  Status fresh = OnWithError(kErrorNoHotspot);
  fresh.username.clear();
  fresh.password.clear();
  const Screen freshScreen = ScreenFor(fresh);
  UR_EXPECT_TRUE(freshScreen.detailsShown);
  UR_EXPECT_TRUE(freshScreen.rows.empty());
}

UR_TEST(HotspotProxyNewPasswordNeedsAProxyThatCanTakeIt) {
  // not queued by the sdk: a daemon out of reach or a closed proxy drops it
  UR_EXPECT_FALSE(ScreenFor(OnWithError(kErrorNotRunning)).newPasswordSensitive);
  UR_EXPECT_FALSE(ScreenFor(OnWithError(kErrorClosed)).newPasswordSensitive);
  Status unavailable = ListeningStatus();
  unavailable.available = false;
  UR_EXPECT_FALSE(ScreenFor(unavailable).newPasswordSensitive);
  // a running proxy takes it, listening or not
  UR_EXPECT_TRUE(ScreenFor(OnWithError(kErrorNoHotspot)).newPasswordSensitive);
  UR_EXPECT_TRUE(ScreenFor(OnWithError(kErrorListenFailed)).newPasswordSensitive);
}

UR_TEST(HotspotProxyConnectionDetailsAreTheUrlsOneALine) {
  Status status = ListeningStatus();
  status.endpoints.push_back(TestEndpoint("198.51.100.1"));
  UR_EXPECT_TRUE(ConnectionDetails(status) ==
                 "http://test-user:test-password@192.0.2.1:8080\n"
                 "socks5h://test-user:test-password@192.0.2.1:1080\n"
                 "http://test-user:test-password@198.51.100.1:8080\n"
                 "socks5h://test-user:test-password@198.51.100.1:1080");
  UR_EXPECT_TRUE(ConnectionDetails(OnWithError(kErrorNoHotspot)).empty());
}

UR_TEST(HotspotProxyHostPortBracketsAnIpv6Host) {
  UR_EXPECT_TRUE(HostPort("192.0.2.1", 8080) == "192.0.2.1:8080");
  UR_EXPECT_TRUE(HostPort("2001:db8::1", 1080) == "[2001:db8::1]:1080");
}

// ---- the wiring -------------------------------------------------------------------

UR_TEST(HotspotProxyDaemonStartsItBeforeTheRpcListener) {
  const std::string host = ReadCode("daemon/TunnelHost.cpp");
  // a session's new device, at step 3, before step 4 pins its rpc listener
  const std::string start =
      FunctionBody(host, "void TunnelHost::RunStart(ctl::StartTunnelRequest config)");
  UR_EXPECT_TRUE(Before(start, "device_ = NewDeviceLocked(", "device_->startHotspotProxy();"));
  UR_EXPECT_TRUE(Before(start, "device_->startHotspotProxy();", "device_->setRpcServer("));
  // the provider-only device a Connect may promote to the session's, which
  // then builds no other
  const std::string provider =
      FunctionBody(host, "TunnelHost::ProviderStartResult TunnelHost::StartProvider(");
  UR_EXPECT_TRUE(Before(provider, "providerDevice_ = NewDeviceLocked(",
                        "providerDevice_->startHotspotProxy();"));
  // never the log upload's device, nor every device NewDeviceLocked builds
  UR_EXPECT_FALSE(Contains(
      FunctionBody(host, "TunnelHost::LogUploadResult TunnelHost::StartLogUploadLocked("),
      "startHotspotProxy"));
  UR_EXPECT_FALSE(Contains(FunctionBody(host, "urnet::DeviceLocal TunnelHost::NewDeviceLocked("),
                           "startHotspotProxy"));
  UR_EXPECT_EQ(2u, CountOf(host, "startHotspotProxy()"));
}

UR_TEST(HotspotProxyStatusListenerRidesThePresentation) {
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string drawer = FunctionBody(host, "void SdkHost::SubscribeDrawer()");
  UR_EXPECT_TRUE(Contains(
      drawer, "presentationSubs_.push_back(device_->addHotspotProxyStatusChangeListener("));
  UR_EXPECT_TRUE(Before(drawer, "addHotspotProxyStatusChangeListener(",
                        "EmitDrawerEvent(DrawerEvent::HotspotProxyStatus);"));
  // with no device the host reads none
  const std::string get =
      FunctionBody(host, "SdkHost::HotspotProxyReading SdkHost::ReadHotspotProxy()");
  UR_EXPECT_TRUE(Contains(get, "ReadOnMain<HotspotProxyReading>("));
  UR_EXPECT_TRUE(Contains(get, "if (!device_) return reading;"));
  // the switch and New password write through the sheet's controller, on the
  // command queue, and with none they are dropped (RunHotspotProxyDevicesAction)
  const std::string set = FunctionBody(host, "void SdkHost::SetHotspotProxyEnabled(bool enabled)");
  UR_EXPECT_TRUE(Before(set, "RunHotspotProxyDevicesAction(", "vc.setEnabled(enabled);"));
  const std::string renew = FunctionBody(host, "void SdkHost::RegenerateHotspotProxyCredentials()");
  UR_EXPECT_TRUE(Before(renew, "RunHotspotProxyDevicesAction(", "vc.regenerateCredentials();"));
  UR_EXPECT_FALSE(Contains(host, "device_->setHotspotProxyEnabled("));
  UR_EXPECT_FALSE(Contains(host, "device_->regenerateHotspotProxyCredentials("));
}

UR_TEST(HotspotProxyEventsReachTheOpenSheet) {
  // the event, and a device coming or going, which the listener does not tell
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(Before(window, "event == DrawerEvent::HotspotProxyStatus ||",
                        "settingsPage_->OnHotspotProxyEvent();"));
  UR_EXPECT_TRUE(Before(window, "event == DrawerEvent::DeviceLifecycle)) {",
                        "settingsPage_->OnHotspotProxyEvent();"));
  // ...and the read the sheet skipped while commands were outstanding
  UR_EXPECT_TRUE(Contains(
      FunctionBody(window, "void MainWindow::OnCommandsSettled(const ConnectReading& reading)"),
      "settingsPage_->OnHotspotProxyEvent();"));
  const std::string page = ReadCode("SettingsPage.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "void SettingsPage::OnHotspotProxyEvent()"),
                          "hotspotProxySheet_->get_visible()) hotspotProxySheet_->Refresh();"));
  // the Connections row opens the sheet
  const std::string connections = FunctionBody(page, "void SettingsPage::BuildConnectionsSection(");
  UR_EXPECT_TRUE(Before(connections, "T_(\"hotspot_proxy\", \"Hotspot proxy\")",
                        "[this] { ShowHotspotProxySheet(); }"));
  const std::string sheet = ReadCode("HotspotProxySheet.cpp");
  UR_EXPECT_TRUE(Before(FunctionBody(sheet, "void HotspotProxySheet::Refresh()"),
                        "if (host_.CommandsBusy()) return;", "host_.ReadHotspotProxy()"));
  // the switch writes the owner's choice only, never the status drawn on it,
  // and holds it until the controller reads it back
  UR_EXPECT_TRUE(Before(sheet, "if (applyingShare_) return;",
                        "host_.SetHotspotProxyEnabled(share_->get_active());"));
  UR_EXPECT_EQ(1u, CountOf(sheet, "host_.SetHotspotProxyEnabled("));
  const std::string apply = FunctionBody(sheet, "void HotspotProxySheet::Apply(");
  UR_EXPECT_TRUE(Before(apply, "shareHold_.Read(screen.switchOn);",
                        "share_->set_active(shareHold_.Shown(screen.switchOn));"));
  UR_EXPECT_EQ(1u, CountOf(sheet, "host_.RegenerateHotspotProxyCredentials();"));
}
