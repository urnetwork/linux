// What Find a login (QuickLogin.hpp) and its shortcut (QuickShortcut.hpp) work out for
// themselves: the paths and the answers of the desktop's portal, which row is chosen, and
// what Enter copies.
// Free of GTK and the SDK (tests/SidecarQuickLoginTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <string>

namespace urnw::sidecar::burner::quick {

// Where a portal answers a request: the caller's name on the bus, ":1.42", without its
// colon and with every dot as an underscore, and the token that the caller made up
// (org.freedesktop.portal.Request).
inline std::string RequestPath(const std::string& uniqueName, const std::string& token) {
  std::string sender = uniqueName.empty() || uniqueName[0] != ':' ? uniqueName : uniqueName.substr(1);
  for (char& c : sender) {
    if (c == '.') c = '_';
  }
  return "/org/freedesktop/portal/desktop/request/" + sender + "/" + token;
}

// The row chosen after a press of Up or Down among `count` rows: it goes round.
inline size_t Step(size_t chosen, int step, size_t count) {
  if (count == 0) return 0;
  if (chosen >= count) return step > 0 ? 0 : count - 1;
  if (step > 0) return chosen + 1 == count ? 0 : chosen + 1;
  return chosen == 0 ? count - 1 : chosen - 1;
}

// What Enter copies of a login: its password, else its code, else its user name.
enum class Copies { Password, Code, UserName };
inline Copies EnterCopies(bool hasPassword, bool hasCode) {
  return hasPassword ? Copies::Password : hasCode ? Copies::Code : Copies::UserName;
}

}  // namespace urnw::sidecar::burner::quick
