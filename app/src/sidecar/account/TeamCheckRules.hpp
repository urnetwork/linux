// What the check of a Team's access rules takes for a port. Free of GTK and the SDK:
// tests/SidecarTeamRulesTest.cpp.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

namespace urnw::sidecar::account {

// 1 to 65535, and 0 for anything else. The field that it is typed in gives digits alone, in
// every language those of ASCII.
inline int64_t PortOf(const std::string& typed) {
  constexpr int64_t kLastPort = 65535;
  int64_t port = 0;
  for (const char digit : typed) {
    if (digit < '0' || '9' < digit) return 0;
    port = port * 10 + (digit - '0');
    if (kLastPort < port) return 0;
  }
  return port;
}

}  // namespace urnw::sidecar::account
