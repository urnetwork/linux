// The destination a tunnel session starts with, set by the daemon BEFORE the
// first captured packet (owner rule, 2026-12-16; connect/CODESTYLE.md
// "Connected apps hold traffic until a provider is available").
//
// WHY THE DAEMON SETS IT. The daemon builds the session's DeviceLocal, installs
// the tun and its capture routes and starts the IoLoop; the GUI used to choose
// the destination over the device rpc only after all of that was up
// (SdkHost::StartAndConnect: start_tunnel, then ConnectNow). In that window the
// device had no destination, and the SDK's send path routes a packet with no
// destination through its LocalUserNat whenever routeLocal is true
// (sdk/device_local.go sendPacket), which is the kill switch off and also the
// daemon device's default until the GUI's restore reaches it. Those packets
// left this machine on the ordinary route, outside the tunnel, while the user
// was connected. So the GUI sends the destination it is about to connect to on
// start_tunnel (StartTunnelRequest::connect_location_json) and the daemon sets
// it on the device before step 5's tun and routes exist (TunnelHost::RunStart
// step 4b). With a destination set, every packet goes to the multi client, which
// holds it while no provider answers.
//
// The GUI's own connect then runs as before (the connect view controller's
// connect: its gesture, the saved selection, the provide mode), and over the
// device rpc that is a Reconnect to the same location, which rebuilds the
// connection once. That costs the few contracts the first build made and no
// time the user waits on: the old path started building at that same moment.
//
// The json is the SDK's ConnectLocation, as the generated binding writes it
// (urnetwork_sdk.hpp to_json). This header is free of the SDK, GTK and glib so
// the unit tests can run it: the validator reads the json with nlohmann only,
// and the GUI's builder is a template over the binding's shapes, as
// LocationSelection.hpp is.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "LocationSelection.hpp"

namespace urnw::session_destination {

// The best available destination, the one ConnectViewController.
// ConnectBestAvailable connects to (sdk/connect_view_controller.go).
inline constexpr const char* kBestAvailableJson =
    "{\"connect_location_id\":{\"best_available\":true}}";

// A destination is a small object; anything near this is not one. The control
// socket's frame limit is far above it, so this is the bound that matters for
// what root hands the SDK.
inline constexpr std::size_t kMaxJsonBytes = 64 * 1024;

// nullopt when `json` names a destination the SDK can connect to: an object
// whose connect_location_id is an object naming a client, a location or a
// location group by a non-empty string, or best available. The reason
// otherwise. An empty `json` is not judged here (ForStart reads it).
inline std::optional<std::string> Invalid(const std::string& json) {
  if (json.size() > kMaxJsonBytes) return std::string("the destination is too large");
  const nlohmann::json parsed = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
  if (parsed.is_discarded() || !parsed.is_object()) {
    return std::string("the destination is not a json object");
  }
  const auto id = parsed.find("connect_location_id");
  if (id == parsed.end() || !id->is_object()) {
    return std::string("the destination names no connect location");
  }
  for (const char* key : {"client_id", "location_id", "location_group_id"}) {
    const auto field = id->find(key);
    if (field != id->end() && field->is_string() && !field->get<std::string>().empty()) {
      return std::nullopt;
    }
  }
  const auto best = id->find("best_available");
  if (best != id->end() && best->is_boolean() && best->get<bool>()) return std::nullopt;
  return std::string("the destination names no client, location or best available");
}

// The destination json the daemon sets for a start that asked for `requested`:
// the request's own, or best available for a request that named none. A
// session never starts its capture without one. (Both halves ship from one
// pipeline, so the GUI always names one; the fallback is for any other caller
// of the verb, and it is the SDK's own default destination.)
inline std::string ForStart(const std::string& requested) {
  return requested.empty() ? std::string(kBestAvailableJson) : requested;
}

// The GUI's half: the destination for a start whose connect will go to
// `selected` (no selection and a best available one alike go to best
// available, LocationSelection.hpp), stamped with the user's excluded exit
// locations as the connect view controller stamps its own connect
// (withExcludedExitLocations: each excluded location's location id), so the
// daemon's first build already leaves them out. Location and LocationList are
// urnet::ConnectLocation and urnet::ConnectLocationList.
template <class Location, class LocationList>
Location ForSelection(const std::optional<Location>& selected,
                      const std::optional<LocationList>& excluded) {
  Location destination;
  if (IsBestAvailableSelected(selected)) {
    typename decltype(destination.connect_location_id)::value_type id{};
    id.best_available = true;
    destination.connect_location_id = id;
  } else {
    destination = *selected;
  }
  std::vector<std::string> excludedIds;
  if (excluded) {
    for (const auto& location : *excluded) {
      if (location.connect_location_id && location.connect_location_id->location_id &&
          !location.connect_location_id->location_id->empty()) {
        excludedIds.push_back(*location.connect_location_id->location_id);
      }
    }
  }
  destination.exclude_location_ids = excludedIds;
  return destination;
}

}  // namespace urnw::session_destination
