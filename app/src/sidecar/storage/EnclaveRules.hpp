// What stands over the pages while the network's storage is in a secure cloud computer that
// needs the person, by the sdk's ids (sidecar_storage_enclave_view_controller.go): the line,
// its button, and whether the storage has to be moved out too. No GTK, for the tests.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

#include "sidecar/StateWords.hpp"

namespace urnw::sidecar::storage {

// Whether one of the texts below takes the cloud's name alone, or the day after it.
enum class EnclavePlaces { None, Cloud, CloudAndDay };

struct EnclaveSentence {
  Words words = {nullptr, nullptr};
  EnclavePlaces places = EnclavePlaces::None;
};

inline constexpr EnclaveSentence kEnclaveMoveOut = {
    {"enclave_reopen_move_out",
     "Move your storage off the computer in {0} by {1}. After that it can't be opened again, and "
     "everything on it is lost for good."},
    EnclavePlaces::CloudAndDay};

// The line of a state, none for one without a line and for one that isn't known.
inline EnclaveSentence EnclaveSentenceOf(std::string_view state) {
  if (state == "locked")
    return {{"enclave_reopen_locked",
             "The computer in {} that holds your storage has restarted and is locked. Your storage "
             "opens again once you unlock it on one of your devices."},
            EnclavePlaces::Cloud};
  if (state == "locked_elsewhere")
    return {{"enclave_reopen_locked_elsewhere",
             "The computer that holds your storage is locked or doesn't answer. A device of the "
             "network's owner can open it."},
            EnclavePlaces::None};
  if (state == "opening")
    return {{"enclave_reopen_opening",
             "The computer in {} is starting and proving what runs on it. This takes a few "
             "minutes, then your storage can open."},
            EnclavePlaces::Cloud};
  if (state == "ready")
    return {{"enclave_reopen_ready",
             "The computer in {} has proved what runs on it. Unlock it to open your storage."},
            EnclavePlaces::Cloud};
  if (state == "silent")
    return {{"enclave_reopen_silent",
             "The computer in {} that holds your storage doesn't answer. If that goes on, unlock "
             "it here to start it again."},
            EnclavePlaces::Cloud};
  if (state == "ending")
    return {{"enclave_reopen_ending",
             "The computer in {0} that holds your storage needs a newer version by {1}. Your "
             "storage is closed for some minutes while it changes over."},
            EnclavePlaces::CloudAndDay};
  if (state == "move_out") return kEnclaveMoveOut;
  if (state == "ended")
    return {{"enclave_reopen_ended",
             "The computer in {0} can't open your storage any more. It had to be moved out by "
             "{1}."},
            EnclavePlaces::CloudAndDay};
  return {};
}

// Whether the storage has to leave that computer by its day: what `state` says itself, or
// what stands under the line of another one. Nothing here counts the days.
inline bool EnclaveMovesOut(std::string_view state, bool alsoMoveOut) {
  return state == "move_out" || (alsoMoveOut && EnclaveSentenceOf(state).words.key);
}

enum class EnclaveButton { None, Unlock, Update, SignIn };

// The one button of the line. While Unlock works it stays where it was pressed.
inline EnclaveButton EnclaveButtonOf(std::string_view state, bool canUnlock, bool unlocking,
                                     bool needsSignIn) {
  if (!EnclaveSentenceOf(state).words.key) return EnclaveButton::None;
  if (needsSignIn) return EnclaveButton::SignIn;
  if (!canUnlock && !unlocking) return EnclaveButton::None;
  return state == "ending" ? EnclaveButton::Update : EnclaveButton::Unlock;
}

// Why the storage stayed closed; none for an error that the page of the machines says.
inline Words EnclaveErrorWords(std::string_view error) {
  if (error == "enclave_store_older")
    return {"enclave_reopen_error_older",
            "This disk holds an older state of your storage than your devices have seen, so it "
            "stays locked. Nothing was opened or deleted."};
  if (error == "enclave_store_other")
    return {"enclave_reopen_error_other",
            "This isn't the computer or the disk that held your storage, so it stays locked. "
            "Nothing was opened or deleted."};
  if (error == "enclave_store_signer")
    return {"enclave_reopen_error_signer",
            "Only a device of the network's owner can open the storage."};
  if (error == "enclave_store_moved")
    return {"enclave_reopen_error_moved", "The storage is on another computer now."};
  if (error == "enclave_store_done" || error == "enclave_store_late")
    return {"enclave_reopen_error_again",
            "That took too long or was used already. Unlock it once more."};
  if (error == "CLOUD_EVIDENCE")
    return {"enclave_reopen_error_evidence",
            "The computer couldn't prove what runs on it, so it was stopped. Your storage is "
            "still on its disk, and locked."};
  return {nullptr, nullptr};
}

}  // namespace urnw::sidecar::storage
