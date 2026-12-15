// What the auth code sheet says when a create failed (AccountPage.cpp
// AccountAuthCodeSheet): the limit's line, the server's words for a refusal,
// or the sheet's own line.
//
// Today a call that failed shows its own text.
//
// Pure C++17 (no GTK, no SDK), so tests/AuthCodeFailureTest.cpp runs it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "ApiFailureText.hpp"

namespace urnw::auth_code {

// What the sheet shows: `words` when there are any, else `line`.
struct FailureText {
  ApiLine line{"", ""};
  std::string words;
};

inline constexpr ApiLine kAuthCodeError{
    "auth_code_error", "Error authenticating code. Please try again or generate a new code."};
inline constexpr ApiLine kAuthCodeLimit{"site_app_auth_code_limit",
                                        "Auth code limit reached. Try again later."};

// `limitExceeded`: the server's auth code limit refused it; `serverMessage`:
// a refusal's words; `callText`: the call's own error; `kind`: the sdk's kind
// of it (api_error).
inline FailureText FailureTextFor(bool limitExceeded, const std::string& serverMessage,
                                  const std::string& callText, const std::string& kind) {
  (void)kind;
  if (limitExceeded) return {kAuthCodeLimit, {}};
  if (!serverMessage.empty()) return {kAuthCodeError, serverMessage};
  if (!callText.empty()) return {kAuthCodeError, callText};
  return {kAuthCodeError, {}};
}

}  // namespace urnw::auth_code
