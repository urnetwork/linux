// A new account whose recovery phrase was never confirmed as saved (owner
// decision 10, 2026-12-15): its sign-in is saved as it is created, before the
// phrase is confirmed, and the phrase itself is never written. So a quit or a
// crash on the phrase sheet leaves an account the app can sign in to (Finish
// signing in) whose phrase nobody may hold. The Account page then says so and
// offers Show recovery phrase, which makes a new phrase through Regenerate,
// after a warning, and shows it once.
//
// The mark is the account's network id, kept in the app's prefs
// (kUnconfirmedNetworkKey) from the save until the phrase sheet is confirmed,
// so it only ever shows for that account. Its lines are the store's.
//
// Pure C++17 (no GTK, no SDK), so tests/RecoveryPhraseNoticeTest.cpp runs it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <string_view>

#include "ApiFailureText.hpp"

namespace urnw::recovery_phrase {

// The app pref holding the network id whose phrase was never confirmed, ""
// for none.
inline constexpr const char* kUnconfirmedNetworkKey = "seedphrase_unconfirmed_network";

inline constexpr ApiLine kUnconfirmedLine{
    "seedphrase_unconfirmed",
    "You haven't confirmed that you saved your recovery phrase. Without it, you can't recover this "
    "account."};
inline constexpr ApiLine kShowLine{"seedphrase_show", "Show recovery phrase"};
inline constexpr ApiLine kShowWarningLine{
    "seedphrase_show_warning",
    "Your recovery phrase can't be shown again, so a new one will be made and shown once. Any "
    "recovery phrase you saved before will stop working."};
inline constexpr ApiLine kRegenerateFailedLine{"seedphrase_regenerate_failed",
                                               "Couldn't make a new recovery phrase. Try again."};
inline constexpr ApiLine kRegenerateUnconfirmedLine{
    "seedphrase_regenerate_outcome_unknown",
    "We couldn't confirm whether a new recovery phrase was made. Your previous phrase may no "
    "longer work. Make a new one now."};

// The notice shows for the signed-in network the mark names.
inline bool ShowsNotice(const std::string& markedNetworkId, const std::string& networkId) {
  return !networkId.empty() && markedNetworkId == networkId;
}

// Where a new phrase is shown when it comes. The server ended the old phrase as
// it made this one, so nobody else has it, and a sign-out in between leaves it
// as the only way back in: it is shown on the sign-in page too. It isn't shown
// once another network has signed in, whose person would take it for their own
// and could read another account's: not while that one is signed in, nor on the
// sign-in page after its own sign-out or a sign-in of it that failed. So
// `lastNetworkId` is the network that signed in last (SdkHost::
// LastSignInNetworkId), "" for one whose token doesn't say. The mark stays then,
// and Show recovery phrase with it.
inline bool ShowsNewPhrase(const std::string& askedNetworkId, const std::string& lastNetworkId) {
  return lastNetworkId == askedNetworkId;
}

// The mark once the new phrase of `askedNetworkId` is saved: another network's
// stays.
inline std::string MarkAfterSaved(const std::string& markedNetworkId,
                                  const std::string& askedNetworkId) {
  return markedNetworkId == askedNetworkId ? std::string() : markedNetworkId;
}

// A Regenerate that failed, by the sdk's kind of its error: an unknown
// outcome may have made a phrase that was never shown, so the old one may no
// longer work and the notice stays to make another; busy; sign in again;
// else Couldn't make a new recovery phrase (the previous one still works).
inline ApiLine RegenerateFailureLine(std::string_view kind) {
  return ApiFailureLine(kind, kRegenerateFailedLine, kRegenerateUnconfirmedLine);
}

}  // namespace urnw::recovery_phrase
