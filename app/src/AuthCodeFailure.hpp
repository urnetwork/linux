// What the auth code sheet says when a create failed (AccountPage.cpp
// AccountAuthCodeSheet): the limit's line, the server's words for a refusal,
// or the sheet's own line.
//
// A call that failed is worded by the sdk's kind of its error, never its text
// (owner decision 5; linux audit LIN-9): an unknown outcome says it couldn't
// confirm a code was created, and to create another (a code nobody holds
// expires unused within 5 minutes); busy; sign in again; else the sheet's
// line. A refusal's words, a server's answer written for people, still show.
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
inline constexpr ApiLine kAuthCodeUnconfirmed{
    "auth_code_create_outcome_unknown",
    "We couldn't confirm the code was created. Create another: a code that isn't used expires on "
    "its own."};

// `limitExceeded`: the server's auth code limit refused it; `serverMessage`:
// a refusal's words; `callText`: the call's own error; `kind`: the sdk's kind
// of it (api_error).
inline FailureText FailureTextFor(bool limitExceeded, const std::string& serverMessage,
                                  const std::string& callText, const std::string& kind) {
  (void)callText;  // for the log only
  if (limitExceeded) return {kAuthCodeLimit, {}};
  if (!serverMessage.empty()) return {kAuthCodeError, serverMessage};
  return {ApiFailureLine(kind, kAuthCodeError, kAuthCodeUnconfirmed), {}};
}

}  // namespace urnw::auth_code
