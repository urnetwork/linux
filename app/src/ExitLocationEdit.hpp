// The favorites' and the excluded exit locations' list as the sdk will write
// it (sdk exit_location_preferences.go addToLocationList and
// removeFromLocationList), which the main loop answers while the write waits
// on the command queue (SdkHost::SetFavoriteLocation,
// SdkHost::SetExcludedExitLocation). Once the write applied, the list it read
// back replaces this one, so a refusal shows then.
//
// A location matches a kept one by its connect location id, as the sdk's
// ConnectLocationId.Cmp does: each of the client, location group and location
// ids absent from both or equal in both, and the same best-available flag. A
// location kept again moves to the front; a new one goes to the front unless
// the sdk refuses it (`admitted`, the sdk's canFavoriteLocation or
// canExcludeExitLocation) or the list is at its bound, which leave the list
// as it is; removing one that is not kept changes nothing.
//
// Header-only and free of GTK and the SDK (tests/SetterRegression.py): a
// template over the shape of urnet::ConnectLocation.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <vector>

namespace urnw::exit_location_edit {

// The sdk's bounds (defaultExitLocationPreferencesSettings).
constexpr size_t kFavoriteMaxCount = 64;
constexpr size_t kExcludedMaxCount = 64;

template <class Location>
bool SameConnectLocationId(const Location& a, const Location& b) {
  if (!a.connect_location_id || !b.connect_location_id) return false;
  const auto& x = *a.connect_location_id;
  const auto& y = *b.connect_location_id;
  return x.client_id == y.client_id && x.location_group_id == y.location_group_id &&
         x.location_id == y.location_id &&
         x.best_available.value_or(false) == y.best_available.value_or(false);
}

template <class Location>
std::vector<Location> Edited(std::vector<Location> list, const Location& location, bool keep,
                             bool admitted, size_t maxCount) {
  for (auto it = list.begin(); it != list.end(); ++it) {
    if (!SameConnectLocationId(*it, location)) continue;
    list.erase(it);
    if (keep) list.insert(list.begin(), location);
    return list;
  }
  if (keep && admitted && list.size() < maxCount) list.insert(list.begin(), location);
  return list;
}

}  // namespace urnw::exit_location_edit
