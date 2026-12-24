// The Top 200 claim's words, ready to draw: the snapshot's ids looked up in the
// catalog (SnFleetClaimText.hpp has their English) with the snapshot's own values
// in them. "" for an id that says to draw nothing. Shared by the Top 200 screen,
// the Earnings tile and the notification. The SDK decides which text shows.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include <urnetwork_sdk.hpp>

namespace urnw {

// The title, body, detail or warning a snapshot names.
std::string FleetClaimText(const std::string& id, const urnet::SnFleetClaimSnapshot& snapshot);
// A text that takes nothing: a button's or a link's label, the notification's two.
std::string FleetClaimLabel(const std::string& id);
// This device's row, with its own date; "" for no row.
std::string FleetClaimDeviceText(const urnet::SnFleetClaimSnapshot& snapshot);
// The devices that need an update before they can be picked; "" for none.
std::string FleetClaimStillToUpdateText(const urnet::SnFleetClaimSnapshot& snapshot);
// The Leave dialog's body: when the device is back in the pool.
std::string FleetClaimLeaveBody(const urnet::SnFleetClaimSnapshot& snapshot);

}  // namespace urnw
