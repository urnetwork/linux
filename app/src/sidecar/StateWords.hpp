// The words for where the sidecar stands: the state and reason ids the sdk
// answers, to the catalog line that says each. Android's sidecarStateWords,
// line for line, and a desktop's own: why the daemon can't be reached, and what
// helps (sidecar plan/DESKTOP-DAEMON.md). The app runs that daemon itself, or uses
// the person's own `ur` where that runs: only then do the words speak of ur
// (`inApp`, the snapshot's in_app).
//
// Ids to words, nothing more: which state holds, and what may be done in it, is
// the sdk's to decide. An id the app does not know reads as not available,
// never as working. Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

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
  const char* action = "";  // where the line is another for what helps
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
     {"sidecar_state_store_failed", "Some of what this device saved can’t be read. Trying again…"}},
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
    // attached, and not in the person's network yet (StandingOf)
    {"set_up", "asked", {"sidecar_state_setting_up", "Setting up this device…"}},
    {"set_up", "", {"set_up_title", "Set up Burner and Bot"}},
    {"waiting", "device", {"waiting_line_device", "Another of your devices must let this one in."}},
    {"waiting", "admin", {"waiting_line_admin", "An admin must let this device in."}},
    {"waiting", "code", {"waiting_code_now", "Your recovery code lets this device in."}},
    {"waiting", "nobody",
     {"waiting_nobody",
      "Nobody can let this device in: no other device is signed in, and there is no recovery "
      "code. The rest of the app works as before."}},
    {"waiting", "removed",
     {"waiting_code_removed",
      "This device was removed from your network. Sign in on it again, then enter your 12 "
      "words."}},
    {"waiting", "restore",
     {"storage_restore_under_way", "A restore from an export is under way."}},
    {"waiting", "restore_words",
     {"storage_restore_needs_you", "The restore from an export is waiting for you."}},
    {"waiting", "", {"waiting_for_approval", "Waiting for approval"}},
    {"unavailable", "not_preview",
     {"sidecar_state_not_preview", "Not available for this network yet"}},
    {"unavailable", "enroll_refused",
     {"sidecar_state_enroll_refused", "Couldn’t set this up on this device"}},
    {"unavailable", "keystore_failed",
     {"sidecar_state_keystore_failed", "This device’s keys for this network can’t be opened"}},
    {"unavailable", "open_failed",
     {"sidecar_state_open_failed", "Couldn’t start on this device"}},
    // no sidecar to ask: the daemon hold's own reasons
    {"unavailable", "signed_out", {"sidecar_state_not_signed_in", "Sign in to use this"}},
    {"unavailable", "no_device", {"sidecar_state_setting_up", "Setting up this device…"}},
    {"unavailable", "unsupported", {"ur_unsupported", "Not available on this computer"}},
    {"unavailable", "not_installed",
     {"ur_not_installed", "ur isn't on this computer. Install it to use this."}},
    {"unavailable", "no_daemon", {"ur_not_running", "ur isn't running on this computer"}},
    {"unavailable", "start_failed", {"ur_start_failed", "ur didn't start on this computer"}},
    {"unavailable", "other_version",
     {"ur_restart_needed", "ur needs a restart to work with this app"}, "restart"},
    {"unavailable", "other_version",
     {"ur_older_than_app", "ur on this computer is older than this app. Update ur to use this."},
     "update_ur"},
    {"unavailable", "other_version",
     {"ur_newer_than_app",
      "This app is older than ur on this computer. Update the app to use this."},
     "update_app"},
    {"unavailable", "refused", {"ur_refused", "This app can't open ur on this computer"}},
    {"unavailable", "no_sidecar",
     {"ur_not_ready", "ur is running, but it couldn't finish starting"}},
    {"unavailable", "locked",
     {"ur_unlock_line", "Burner and Bot are locked on this computer."}, "unlock"},
    {"unavailable", "locked",
     {"ur_locked", "ur is locked. To unlock it, run ur unlock in a terminal."}},
    {"unavailable", "keystore_lost",
     {"sidecar_state_keystore_lost", "This device lost its keys for this network"}},
    {"unavailable", "not_paired",
     {"ur_not_set_up", "This computer isn't set up for this network"}},
    {"unavailable", "other_sign_in",
     {"ur_other_sign_in",
      "ur on this computer belongs to another person in your network. Sign in to the computer "
      "with your own account to use yours."}},
    {"unavailable", "revoked",
     {"sidecar_state_revoked", "This device was removed from this network"}},
    {"unavailable", "failed", {"ur_no_answer", "ur didn't answer"}},
    {"unavailable", "", {"sidecar_state_unavailable", "Not available right now"}},
};

// In place of the ones above where the app itself runs the daemon: there is no ur to
// speak of.
inline constexpr Row kInAppRows[] = {
    {"unavailable", "no_daemon", {"sidecar_state_unavailable", "Not available right now"}},
    {"unavailable", "start_failed", {"sidecar_state_open_failed", "Couldn’t start on this device"}},
    {"unavailable", "no_sidecar", {"sidecar_state_open_failed", "Couldn’t start on this device"}},
    {"unavailable", "refused", {"sidecar_state_unavailable", "Not available right now"}},
    {"unavailable", "failed", {"sidecar_state_unavailable", "Not available right now"}},
    {"unavailable", "other_sign_in",
     {"sidecar_state_other_sign_in", "This device is set up for another person in your network"}},
};

}  // namespace state_words

inline Words WordsForState(std::string_view state, std::string_view reason,
                           std::string_view action = {}, bool inApp = false) {
  if (inApp) {
    for (const state_words::Row& row : state_words::kInAppRows) {
      if (state == row.state && reason == row.reason) return row.words;
    }
  }
  const Words* stateLine = nullptr;
  for (const state_words::Row& row : state_words::kRows) {
    if (state != row.state) continue;
    if (reason == row.reason && (*row.action == '\0' || action == row.action)) return row.words;
    if (*row.reason == '\0') stateLine = &row.words;
  }
  if (stateLine) return *stateLine;
  return {"sidecar_state_unavailable", "Not available right now"};
}

// Whether an attached sidecar's `ur` went away and is not back. The sdk looks for it
// and starts it by itself, and gives a reason only once that did not help: a short
// gap has none, and says nothing. The screens stay, with why over them.
inline bool IsUrLost(std::string_view daemonState, std::string_view reason, std::string_view busy) {
  return daemonState == "reconnecting" && !reason.empty() && busy.empty();
}

// Where an attached sidecar stands: as it says itself, but on a computer that isn't in the
// person's network yet. Then Burner, Bot and Storage have nothing to show, though it may be
// online: nobody started the network (`networkStart`, the daemon's), or this computer
// `waits` to be let in, and `waitsFor` says who can do that, or that a restore from an
// export brings the network back.
struct Standing {
  std::string state;
  std::string reason;
};
inline bool IsRestore(std::string_view reason) {
  return reason == "restore" || reason == "restore_words";
}
inline Standing StandingOf(std::string state, std::string reason, std::string_view networkStart,
                           bool waits, const std::string& waitsFor) {
  // what stands in the way of the sidecar itself comes first
  if (state != "online" && state != "offline" && state != "starting")
    return {std::move(state), std::move(reason)};
  // in the set-up's place, so also while there is no network
  if (waits && IsRestore(waitsFor)) return {"waiting", waitsFor};
  if (networkStart == "absent") return {"set_up", ""};
  if (networkStart == "asked" || networkStart == "return") return {"set_up", "asked"};
  if (waits) return {"waiting", waitsFor};
  return {std::move(state), std::move(reason)};
}
inline bool IsOutsideNetwork(std::string_view state) {
  return state == "set_up" || state == "waiting";
}

namespace state_words {

struct IdRow {
  const char* id;
  Words words;
};

template <size_t kCount>
std::optional<Words> Find(const IdRow (&rows)[kCount], std::string_view id) {
  for (const IdRow& row : rows) {
    if (id == row.id) return row.words;
  }
  return std::nullopt;
}

inline constexpr IdRow kActions[] = {
    {"retry", {"retry", "Retry"}},
    {"restart", {"ur_restart", "Restart ur"}},
    {"pair", {"ur_set_up_computer", "Set up this computer"}},
    {"unlock", {"ur_unlock", "Unlock"}},
};
inline constexpr IdRow kBusy[] = {
    {"start", {"ur_starting", "Starting ur…"}},
    {"restart", {"ur_restarting", "Restarting ur…"}},
    {"pair", {"sidecar_state_setting_up", "Setting up this device…"}},
    // the system's own window asks, or is about to
    {"unlock_dialog",
     {"ur_unlock_dialog", "Your computer asks you to unlock in a window of its own."}},
    // another person pressed something that still runs: neither what nor whose
    {"other", {"ur_busy_other", "This computer is busy for a moment"}},
};
inline constexpr IdRow kErrors[] = {
    {"pair_refused", {"sidecar_state_enroll_refused", "Couldn’t set this up on this device"}},
    {"failed", {"sidecar_state_enroll_refused", "Couldn’t set this up on this device"}},
    {"pair_limit", {"ur_set_up_limit", "This network has as many devices as its plan allows"}},
    // a team that nobody has bought the Team plan for yet
    {"team_unpaid",
     {"sidecar_state_team_unpaid",
      "This team isn’t paid for yet. Once it has a Team plan, you can set up this device."}},
    {"pair_unready",
     {"ur_set_up_unready", "This computer is set up. ur is still starting."}},
    {"restart_failed", {"ur_restart_failed", "Couldn't restart ur"}},
    {"daemon_lost", {"ur_ended", "ur stopped before this was done"}},
    // too_many_tries is said with its hour (Unlock.cpp)
    {"wrong_pass", {"ur_unlock_wrong_pass", "That isn’t your passphrase for ur."}},
    {"still_locked", {"ur_unlock_still_locked", "It’s still locked. Try again."}},
    {"unlock_refused",
     {"ur_unlock_refused",
      "An agent started this app, so it can’t unlock here. Close the app and open it yourself, "
      "then try again."}},
};
// what keeps the key away (SidecarDaemonKeyStoreWait*)
inline constexpr IdRow kKeyStoreWaits[] = {
    {"unreached",
     {"ur_keyring_unreached",
      "The key is in your desktop’s keyring, which can’t be reached from here. Open the app in "
      "your own desktop session."}},
    {"closed",
     {"ur_keyring_closed", "The key is in your desktop’s keyring, which is closed."}},
    {"failed",
     {"ur_keyring_no_answer",
      "The key is in your desktop’s keyring, which didn’t answer. Try again."}},
    {"unknown",
     {"ur_key_unknown",
      "Neither your desktop’s keyring nor the key file has the key. If you set this up in "
      "another desktop session, unlock it there."}},
};
// the same where a file of the person's holds it, and no keyring does
inline constexpr IdRow kKeyFileWaits[] = {
    {"failed",
     {"ur_key_file_unread",
      "The key file can’t be read. The file and its folder must be yours and closed to other "
      "users (modes 0600 and 0700)."}},
};
inline constexpr IdRow kInAppBusy[] = {
    {"start", {"sidecar_state_starting", "Starting…"}},
};
inline constexpr IdRow kInAppErrors[] = {
    {"pair_unready", {"sidecar_state_starting", "Starting…"}},
    {"daemon_lost", {"sidecar_state_unavailable", "Not available right now"}},
};
// why the person's storage can't be used now (SidecarVault*, SidecarStorageSwitching*)
inline constexpr IdRow kStorage[] = {
    {"vault_not_ready",
     {"storage_being_set_up",
      "Your private storage is still being set up. Try again in a moment."}},
    {"vault_other_device",
     {"storage_finish_first_device",
      "Open URnetwork on the device you set up first. It finishes setting up your private "
      "storage."}},
    {"vault_key_waiting",
     {"storage_key_other_device",
      "Open URnetwork on another of your devices. It gives this one the key to your private "
      "storage."}},
    {"vault_key_no_device",
     {"storage_key_no_device",
      "No other device of yours is known to hold the key to your private storage. Open your "
      "other devices: one of them may still have it."}},
    {"storage_switching", {"storage_moving", "Your storage is moving. Try again in a moment."}},
    // where the device's name isn't known; with it StorageLine (Page.hpp) says it
    {"storage_switching_waits",
     {"storage_moving_waits_unnamed",
      "Your storage is still moving. It continues when the device that holds it is online."}},
};

}  // namespace state_words

// The button for what helps. None where the line says it all: only what the app can
// do has one.
inline std::optional<Words> WordsForAction(std::string_view action) {
  return state_words::Find(state_words::kActions, action);
}

// What is being done about it now, or none.
inline std::optional<Words> WordsForBusy(std::string_view busy, bool inApp = false) {
  if (inApp) {
    if (const auto words = state_words::Find(state_words::kInAppBusy, busy)) return words;
  }
  return state_words::Find(state_words::kBusy, busy);
}

// Whether this computer's keys are locked and Unlock is what helps: before the sidecar is
// there, and also with one, where the idle lock stayed shut for what the person asked for.
inline bool IsKeysLocked(std::string_view reason, std::string_view action) {
  return reason == "locked" && action == "unlock";
}

// What keeps the key away, by the store that holds it, or none.
inline std::optional<Words> WordsForKeyStoreWait(std::string_view store, std::string_view wait) {
  if (store == "key_file") {
    if (const auto words = state_words::Find(state_words::kKeyFileWaits, wait)) return words;
  }
  return state_words::Find(state_words::kKeyStoreWaits, wait);
}

// Whether to ask the person in a dialog, once for each time the keys are locked: where they
// are at work on something that needs them (`inUse`), so never at the start and never while
// another app is in front.
class UnlockOnce {
 public:
  bool Asks(bool locked, bool inUse) {
    if (!locked) {
      told_ = false;
      return false;
    }
    return !std::exchange(told_, true) && inUse;
  }

 private:
  bool told_ = false;
};

// Why the person's storage can't be used now, or none for any other id.
inline std::optional<Words> WordsForStorage(std::string_view id) {
  return state_words::Find(state_words::kStorage, id);
}

// Why the last action failed, or none.
inline std::optional<Words> WordsForActionError(std::string_view error, bool inApp = false) {
  if (error.empty()) return std::nullopt;
  if (inApp) {
    if (const auto words = state_words::Find(state_words::kInAppErrors, error)) return words;
  }
  if (const auto words = state_words::Find(state_words::kErrors, error)) return words;
  return Words{"sidecar_state_unavailable", "Not available right now"};
}

// Puts a text on the clipboard with `put`, which answers whether the clipboard took it,
// and has `say` tell the person so: only of a text that is there.
template <typename Put, typename Say>
bool CopyAndSay(const Put& put, const Say& say) {
  if (!put()) return false;
  say(Words{"copied", "Copied!"});
  return true;
}

}  // namespace urnw::sidecar
