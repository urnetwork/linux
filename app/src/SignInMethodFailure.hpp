// What Account > sign-in methods says when adding or removing a sign-in method
// failed (AccountPage.cpp: the add sheet's AddSignIn, RemoveAuth), never the
// call's own text (owner decision 5):
//
//   - a refusal the server worded shows its words; one with none says the
//     add or the remove failed (sign_in_method_add_failed,
//     sign_in_method_remove_failed);
//   - a call that failed before any answer ran nothing when it is busy
//     (retry_shortly) or needs a sign-in (not_sent). Any other may have lost
//     its answer after the change went through: add-auth and remove-auth are
//     not keyed in the sdk, so a lost answer reads `failed`. The network
//     user's sign-in methods are read again: a list that shows the change is
//     done, else "We couldn't confirm the change to your sign-in methods.
//     Check the list before trying again." (sign_in_method_outcome_unknown),
//     since a repeat of a change that went through is refused.
//
// Pure C++17 (no GTK, no SDK), so tests/SignInMethodFailureTest.cpp runs it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include "ApiFailureText.hpp"

namespace urnw::sign_in_method {

inline constexpr ApiLine kAddFailed{"sign_in_method_add_failed",
                                    "We couldn't add the sign-in method. Try again."};
inline constexpr ApiLine kRemoveFailed{"sign_in_method_remove_failed",
                                       "We couldn't remove the sign-in method. Try again."};
inline constexpr ApiLine kUnconfirmed{
    "sign_in_method_outcome_unknown",
    "We couldn't confirm the change to your sign-in methods. Check the list before trying "
    "again."};

enum class Next {
  Words,   // the refusal's own words
  Line,    // `line`
  Reread,  // read the sign-in methods again; `line` when they don't show the change
};

struct Verdict {
  Next next = Next::Line;
  ApiLine line{"", ""};
};

// `callError`: the call failed before any answer, with the sdk's `kind`;
// else `refusalWords` are the server's (empty for none). `failed` is the
// action's own line.
inline Verdict AfterFailure(bool callError, const std::string& kind,
                            const std::string& refusalWords, const ApiLine& failed) {
  if (!callError) return refusalWords.empty() ? Verdict{Next::Line, failed} : Verdict{Next::Words, failed};
  if (kind == api_error::kRetryShortly) return {Next::Line, kApiBusy};
  if (kind == api_error::kNotSent) return {Next::Line, kApiSignInAgain};
  return {Next::Reread, kUnconfirmed};
}

namespace detail {
inline bool Listed(const std::vector<std::string>& methods, const std::string& method) {
  const auto lower = [](std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
  };
  return std::any_of(methods.begin(), methods.end(),
                     [&](const std::string& listed) { return lower(listed) == lower(method); });
}
}  // namespace detail

// The methods read again show an add of `method` (its auth type).
inline bool AddShows(const std::vector<std::string>& methods, const std::string& method) {
  return !method.empty() && detail::Listed(methods, method);
}

// ...and a remove of `method`.
inline bool RemoveShows(const std::vector<std::string>& methods, const std::string& method) {
  return !detail::Listed(methods, method);
}

}  // namespace urnw::sign_in_method
