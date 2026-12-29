// What the line about the network's storage in an enclave in the person's own cloud says, and
// the one button that it has (owner decision 1620): its cloud restarts such a computer by
// itself, and its disk stays locked until a device of the Owner's opens it. The sdk decides
// the state (sidecar_storage_enclave_view_controller.go). No GTK, for the tests.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

#include "sidecar/StateWords.hpp"

namespace urnw::sidecar::storage {

// What a sentence names: a cloud, and a day.
enum class EnclaveNames { Nothing, Cloud, CloudAndDay };

struct EnclaveLine {
  std::string_view id;
  Words words;
  EnclaveNames names = EnclaveNames::Cloud;
};

// Every state that says something.
inline constexpr EnclaveLine kEnclaveLines[] = {
    {"locked",
     {"enclave_reopen_locked",
      "The computer in {} that holds your storage has restarted and is locked. Your storage opens "
      "again once you unlock it on one of your devices."}},
    {"locked_elsewhere",
     {"enclave_reopen_locked_elsewhere",
      "The computer that holds your storage is locked or doesn't answer. A device of the "
      "network's owner can open it."},
     EnclaveNames::Nothing},
    {"opening",
     {"enclave_reopen_opening",
      "The computer in {} is starting and proving what runs on it. This takes a few minutes, then "
      "your storage can open."}},
    {"ready",
     {"enclave_reopen_ready",
      "The computer in {} has proved what runs on it. Unlock it to open your storage."}},
    {"silent",
     {"enclave_reopen_silent",
      "The computer in {} that holds your storage doesn't answer. If that goes on, unlock it here "
      "to start it again."}},
    {"ending",
     {"enclave_reopen_ending",
      "The computer in {0} that holds your storage needs a newer version by {1}. Your storage is "
      "closed for some minutes while it changes over."},
     EnclaveNames::CloudAndDay},
    {"move_out",
     {"enclave_reopen_move_out",
      "Move your storage off the computer in {0} by {1}. After that it can't be opened again, and "
      "everything on it is lost for good."},
     EnclaveNames::CloudAndDay},
    {"ended",
     {"enclave_reopen_ended",
      "The computer in {0} can't open your storage any more. It had to be moved out by {1}."},
     EnclaveNames::CloudAndDay},
};

// Null for a state that says nothing, or that this version doesn't know.
inline const EnclaveLine* EnclaveLineOf(std::string_view id) {
  for (const EnclaveLine& line : kEnclaveLines) {
    if (line.id == id) return &line;
  }
  return nullptr;
}

// Why the last try didn't open it; none for a reason that the cloud's pages have words for.
inline Words EnclaveErrorWords(std::string_view id) {
  if (id == "enclave_store_older")
    return {"enclave_reopen_error_older",
            "This disk holds an older state of your storage than your devices have seen, so it "
            "stays locked. Nothing was opened or deleted."};
  if (id == "enclave_store_other")
    return {"enclave_reopen_error_other",
            "This isn't the computer or the disk that held your storage, so it stays locked. "
            "Nothing was opened or deleted."};
  if (id == "enclave_store_signer")
    return {"enclave_reopen_error_signer",
            "Only a device of the network's owner can open the storage."};
  if (id == "enclave_store_moved")
    return {"enclave_reopen_error_moved", "The storage is on another computer now."};
  if (id == "enclave_store_done" || id == "enclave_store_late")
    return {"enclave_reopen_error_again",
            "That took too long or was used already. Unlock it once more."};
  if (id == "CLOUD_EVIDENCE")
    return {"enclave_reopen_error_evidence",
            "The computer couldn't prove what runs on it, so it was stopped. Your storage is still "
            "on its disk, and locked."};
  return {nullptr, nullptr};
}

enum class EnclaveAct { None, Unlock, Update, SignIn, CancelSignIn, Move };

struct EnclaveStanding {
  std::string_view state;
  bool canUnlock = false;
  bool isUnlocking = false;  // the press is on its way, or waits for the person here
  bool needsSignIn = false;
  bool isSigningIn = false;  // the person's own browser has the cloud's page
  bool alsoMoveOut = false;  // that it has to be moved out stands under the state's line too
};

// The one button of the line.
inline EnclaveAct EnclaveActOf(const EnclaveStanding& now) {
  if (now.state.empty()) return EnclaveAct::None;
  if (now.isSigningIn) return EnclaveAct::CancelSignIn;
  if (now.needsSignIn) return EnclaveAct::SignIn;
  if (now.canUnlock || now.isUnlocking)
    return now.state == "ending" ? EnclaveAct::Update : EnclaveAct::Unlock;
  return now.state == "move_out" || now.alsoMoveOut ? EnclaveAct::Move : EnclaveAct::None;
}

}  // namespace urnw::sidecar::storage
