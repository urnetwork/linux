// The query as the SDK trims it, for the surfaces that read the search box
// themselves: whether the chooser is searching, and Settings' excluded-location
// search, which still asks the Api. The location list's notice and its retry
// rule are the SDK's (LocationsViewController's GetSnapshot and SetQuery);
// tests/LocationFeedTest.cpp runs this anywhere.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cctype>
#include <string>

namespace urnw {

// Trimmed as LocationsViewController::FilterLocations trims, so a box holding
// only spaces is the idle list and not a search for " ".
inline std::string TrimLocationQuery(std::string query) {
  const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
  query.erase(query.begin(), std::find_if(query.begin(), query.end(), notSpace));
  query.erase(std::find_if(query.rbegin(), query.rend(), notSpace).base(), query.end());
  return query;
}

}  // namespace urnw
