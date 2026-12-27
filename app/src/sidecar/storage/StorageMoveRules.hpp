// What the page of a storage's move says by itself, by the sdk's ids
// (sidecar_storage_move_view_controller.go). No GTK, for the tests.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

#include "sidecar/StateWords.hpp"

namespace urnw::sidecar::storage {

// Which page a move is paid on.
inline bool IsForPro(std::string_view plan) { return plan == "pro"; }

// How far one of several devices is with its part (SidecarStorageMoveDevice*); none for one
// that moves, whose numbers stand there, and for an id that isn't known.
inline Words MovePartWords(std::string_view state, std::string_view waitsFor) {
  if (state == "waiting" && waitsFor == "device")
    return {"storage_move_device_waits", "Starts once you agree there"};
  if (state == "waiting")
    return {"storage_move_device_waits_payment", "Starts once you’ve paid"};
  if (state == "paused") return {"burner_paused", "Paused"};
  if (state == "failed")
    return {"storage_move_stopped", "The move stopped. Nothing is lost."};
  if (state == "moved") return {"storage_repo_moved", "Moved"};
  return {nullptr, nullptr};
}

}  // namespace urnw::sidecar::storage
