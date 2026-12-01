// Settings > Connections > Hotspot proxy (HotspotProxySheet.hpp), decided in
// pure steps the sheet only draws, as the android screen decides them
// (HotspotProxyScreen.kt). The sdk owns the proxy and every rule of its
// safety (sdk hotspot_proxy.go, sdk/hotspot): off until the owner turns it
// on, listening only on the private address of a hotspot or shared
// connection for that subnet, the generated credentials on every request,
// and dials only through the tunnel. The daemon runs it next to the tunnel
// session's device (daemon/TunnelHost.cpp), which this app reaches through
// the device rpc, so only while a device is bound.
//
//   * The switch shows the owner's choice, sensitive only while the device
//     answers for a proxy (available): a daemon older than the proxy drops
//     the choice, so it is not offered.
//   * With the proxy on, the line under it says what keeps it from
//     listening: no hotspot or shared connection to listen on, a listen that
//     failed (in the error tone), or the daemon out of reach. A proxy closed
//     with its device reads as out of reach, and so does no device at all,
//     whatever the choice: connecting is what brings the proxy back.
//   * With the proxy on, each address it listens on is offered to copy as
//     host:port, HTTP then SOCKS5, then the credentials once there are any.
//     Copy connection details shows while it listens; New password takes
//     only a running proxy, since the sdk does not queue it.
//   * The connection details are every address's proxy urls with the
//     credentials, one a line: the same text in every language, since tools
//     read them.
//
// Free of GTK, gettext and the SDK so tests/HotspotProxyPresentationTest.cpp
// runs anywhere; the sheet copies the sdk's status in and looks the words up.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

namespace urnw::hotspot_proxy {

// The status error ids (sdk hotspot_proxy.go); HotspotProxySheet.cpp holds
// them to the generated header's.
inline constexpr const char* kErrorNoHotspot = "hotspot_proxy_error_no_hotspot";
inline constexpr const char* kErrorListenFailed = "hotspot_proxy_error_listen_failed";
inline constexpr const char* kErrorClosed = "hotspot_proxy_error_closed";
inline constexpr const char* kErrorNotRunning = "hotspot_proxy_error_not_running";

// One hotspot address the proxy listens on (sdk HotspotProxyEndpoint).
struct Endpoint {
  std::string host;
  int64_t httpPort = 0;
  int64_t socksPort = 0;
  // the proxies with the credentials, http://user:password@host:port and
  // socks5h://user:password@host:port
  std::string httpProxyUrl;
  std::string socksProxyUrl;
};

// The device's proxy (sdk HotspotProxyStatus).
struct Status {
  bool available = false;
  bool enabled = false;
  bool listening = false;
  // one of the kError ids, empty for none
  std::string errorId;
  // kept while the proxy is off; empty until it was first turned on
  std::string username;
  std::string password;
  // empty while not listening
  std::vector<Endpoint> endpoints;
};

// The line under the switch.
enum class Line {
  None,
  WaitingForHotspot,  // hotspot_proxy_waiting_for_computer_hotspot
  ConnectToShare,     // hotspot_proxy_connect_to_share
  ListenFailed,       // hotspot_proxy_listen_failed, in the error tone
};

// What a value offered to copy is, which names its row.
enum class Field {
  Http,      // hotspot_proxy_http
  Socks,     // hotspot_proxy_socks
  Username,  // hotspot_proxy_username
  Password,  // password_label
};

struct CopyRow {
  Field field = Field::Http;
  std::string value;

  bool operator==(const CopyRow& other) const {
    return field == other.field && value == other.value;
  }
  bool operator!=(const CopyRow& other) const { return !(*this == other); }
};

// The sheet as drawn.
struct Screen {
  bool switchOn = false;
  bool switchSensitive = false;
  Line line = Line::None;
  // the values to copy and the buttons under the line, while the proxy is on
  bool detailsShown = false;
  std::vector<CopyRow> rows;
  bool copyDetailsShown = false;
  bool newPasswordSensitive = false;
};

// host:port, with an IPv6 host in brackets.
inline std::string HostPort(const std::string& host, int64_t port) {
  const std::string shown = host.find(':') == std::string::npos ? host : "[" + host + "]";
  return shown + ":" + std::to_string(port);
}

// Every address's HTTP then SOCKS5 proxy url, one a line.
inline std::string ConnectionDetails(const Status& status) {
  std::string details;
  bool first = true;
  for (const Endpoint& endpoint : status.endpoints) {
    for (const std::string* url : {&endpoint.httpProxyUrl, &endpoint.socksProxyUrl}) {
      if (!first) details += '\n';
      details += *url;
      first = false;
    }
  }
  return details;
}

// The line for a status; nullopt is no device.
inline Line LineFor(const std::optional<Status>& status) {
  // this app reaches the proxy only through a connected session's device
  if (!status) return Line::ConnectToShare;
  if (!status->enabled) return Line::None;
  const std::string& errorId = status->errorId;
  if (errorId == kErrorNoHotspot) return Line::WaitingForHotspot;
  if (errorId == kErrorListenFailed) return Line::ListenFailed;
  if (errorId == kErrorNotRunning || errorId == kErrorClosed) return Line::ConnectToShare;
  // no error, or one this build does not know: nothing to say
  return Line::None;
}

// The sheet for a status; nullopt is no device.
inline Screen ScreenFor(const std::optional<Status>& status) {
  Screen screen;
  screen.line = LineFor(status);
  if (!status) return screen;
  screen.switchOn = status->enabled;
  screen.switchSensitive = status->available;
  if (!status->enabled) return screen;
  screen.detailsShown = true;
  for (const Endpoint& endpoint : status->endpoints) {
    screen.rows.push_back(CopyRow{Field::Http, HostPort(endpoint.host, endpoint.httpPort)});
    screen.rows.push_back(CopyRow{Field::Socks, HostPort(endpoint.host, endpoint.socksPort)});
  }
  if (!status->username.empty()) {
    screen.rows.push_back(CopyRow{Field::Username, status->username});
    screen.rows.push_back(CopyRow{Field::Password, status->password});
  }
  screen.copyDetailsShown = status->listening;
  // new credentials are not queued: a proxy out of reach or closed drops them
  screen.newPasswordSensitive = status->available && status->errorId != kErrorNotRunning &&
                                status->errorId != kErrorClosed;
  return screen;
}

}  // namespace urnw::hotspot_proxy
