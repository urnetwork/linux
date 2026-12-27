// What the check of a Team's access rules takes for a port. Free of GTK and the SDK:
// tests/SidecarTeamRulesTest.cpp.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

namespace urnw::sidecar::account {

// `first` to `last`, and 0 for anything else. The field that it is typed in gives digits alone, in
// every language those of ASCII.
inline int64_t PortOf(const std::string& typed, int64_t first, int64_t last) {
  int64_t port = 0;
  for (const char digit : typed) {
    if (digit < '0' || '9' < digit) return 0;
    port = port * 10 + (digit - '0');
    if (last < port) return 0;
  }
  return port < first ? 0 : port;
}

}  // namespace urnw::sidecar::account
