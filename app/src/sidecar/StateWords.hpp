// The words for where the sidecar stands: the state and reason ids the sdk
// answers, to the catalog line that says each. Android's sidecarStateWords,
// line for line, with a desktop's two of its own (no `ur` running here, and one
// that belongs to another sign-in).
//
// Ids to words, nothing more: which state holds, and what may be done in it, is
// the sdk's to decide. An id the app does not know reads as not available,
// never as working. Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <string_view>

namespace urnw::sidecar {

// One catalog entry: its key and its English, as T_ takes them.
struct Words {
  const char* key;
  const char* english;
};

namespace state_words {

struct Row {
  const char* state;
  const char* reason;  // "" the state's own line, for every reason without one
  Words words;
};

inline constexpr Row kRows[] = {
    {"off", "", {"sidecar_state_off", "Off"}},
    {"not_signed_in", "", {"sidecar_state_not_signed_in", "Sign in to use this"}},
    {"paused", "", {"sidecar_state_paused", "Paused while the app is in the background"}},
    {"starting", "", {"sidecar_state_starting", "Starting…"}},
    {"setting_up", "", {"sidecar_state_setting_up", "Setting up this device…"}},
    {"locked", "", {"sidecar_state_locked", "Unlock this device to use this"}},
    {"online", "", {"sidecar_state_online", "Online"}},
    {"revoked", "", {"sidecar_state_revoked", "This device was removed from this network"}},
    {"offline", "subprotocol_store_failed",
     {"sidecar_state_store_failed", "Some of what this device saved can't be read. Trying again…"}},
    {"offline", "", {"sidecar_state_offline", "Offline. Reconnecting…"}},
    {"unenrolled", "expired",
     {"sidecar_state_signing_in_again", "Signing this device in again…"}},
    {"unenrolled", "refused",
     {"sidecar_state_signing_in_again", "Signing this device in again…"}},
    {"unenrolled", "parent_lost",
     {"sidecar_state_signing_in_again", "Signing this device in again…"}},
    {"unenrolled", "session_ended",
     {"sidecar_state_session_ended", "Signed out from another device. Sign in again to use this."}},
    {"unenrolled", "keystore_lost",
     {"sidecar_state_keystore_lost", "This device lost its keys for this network"}},
    {"unenrolled", "", {"sidecar_state_unenrolled", "Not set up on this device"}},
    {"unavailable", "not_preview",
     {"sidecar_state_not_preview", "Not available for this network yet"}},
    {"unavailable", "enroll_refused",
     {"sidecar_state_enroll_refused", "Couldn't set this up on this device"}},
    {"unavailable", "keystore_failed",
     {"sidecar_state_keystore_failed", "This device's keys for this network can't be opened"}},
    {"unavailable", "open_failed",
     {"sidecar_state_open_failed", "Couldn't start on this device"}},
    {"unavailable", "no_daemon",
     {"sidecar_state_no_daemon", "ur isn't running on this computer"}},
    {"unavailable", "other_sign_in",
     {"sidecar_state_other_sign_in", "ur on this computer uses another sign-in"}},
    {"unavailable", "", {"sidecar_state_unavailable", "Not available right now"}},
};

}  // namespace state_words

inline Words WordsForState(std::string_view state, std::string_view reason) {
  const Words* stateLine = nullptr;
  for (const state_words::Row& row : state_words::kRows) {
    if (state != row.state) continue;
    if (reason == row.reason) return row.words;
    if (*row.reason == '\0') stateLine = &row.words;
  }
  if (stateLine) return *stateLine;
  return {"sidecar_state_unavailable", "Not available right now"};
}

}  // namespace urnw::sidecar
