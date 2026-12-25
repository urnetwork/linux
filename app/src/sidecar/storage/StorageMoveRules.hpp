// What the move of a storage says, by the sdk's ids (sidecar_storage_move_view_controller.go):
// why it can't begin, what it waits for, and which device does it. No GTK, for the tests.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

#include "sidecar/StateWords.hpp"

namespace urnw::sidecar::storage {

// The steps at which the move goes on, or would if nothing were in its way.
inline bool IsMoveUnderWay(std::string_view step) {
  return step == "account" || step == "moving" || step == "paused" || step == "lost";
}

// The steps at which a device that does the moving is named: one that has nothing to move now
// isn't said to be moving it.
inline bool HasMover(std::string_view step) {
  return step != "offer" && step != "unpaid" && step != "failed" && step != "done";
}

// Whether this page knows the step. One that a newer sdk has is drawn as paused, without a
// button.
inline bool IsMoveStep(std::string_view step) {
  for (const char* known : {"new", "review", "clash", "settings", "offer", "account", "unpaid",
                            "moving", "paused", "failed", "lost", "done"}) {
    if (step == known) return true;
  }
  return false;
}

// Why the storage can't move now (SidecarStorageMoveBlocked*). The device's name stands in
// the first and the third.
inline Words MoveBlockedWords(std::string_view blocked) {
  if (blocked.empty()) return {nullptr, nullptr};
  if (blocked == "device")
    return {"storage_move_blocked_device",
            "Only {} can move it. Open URnetwork there and choose Team again."};
  if (blocked == "owner")
    return {"storage_move_blocked_owner", "Only an Owner of this network can move its storage."};
  if (blocked == "update")
    return {"storage_move_blocked_update", "Update URnetwork on {} first."};
  if (blocked == "busy")
    return {"storage_move_blocked_busy", "Another move isn’t finished yet. Finish it first."};
  if (blocked == "connection")
    return {"storage_move_wait_connection",
            "You’re offline. The move goes on when you’re connected again."};
  if (blocked == "server")
    return {"storage_move_wait_server",
            "URnetwork doesn’t answer right now. It tries again by itself."};
  return {"storage_move_blocked_refused",
          "URnetwork can’t take this storage over. Nothing is lost, and it stays where it is."};
}

// What a running move waits for (SidecarStorageMoveWaitsFor*), but for a device that is away
// (MoveDeviceWords); none for "" and for an id that isn't known. What is said of `here`, this
// computer's connection and its disk, isn't said of another device. What is left to send stands
// in "unmetered", and the credit that is missing in "credit".
inline Words MoveWaitWords(std::string_view waitsFor, bool here) {
  if (waitsFor == "server")
    return {"storage_move_wait_server",
            "URnetwork doesn’t answer right now. It tries again by itself."};
  if (waitsFor == "credit")
    return {"storage_move_wait_credit",
            "Your credit doesn’t cover the storage yet. Add {}, and the move goes on."};
  if (!here) return {nullptr, nullptr};
  if (waitsFor == "connection")
    return {"storage_move_wait_connection",
            "You’re offline. The move goes on when you’re connected again."};
  if (waitsFor == "unmetered")
    return {"storage_move_wait_unmetered",
            "Waiting for Wi-Fi, so that your mobile data isn’t used. Still to send: {}."};
  if (waitsFor == "room")
    return {"storage_move_wait_room",
            "This device is almost full. Free up some space, and the move goes on."};
  return {nullptr, nullptr};
}

// The other device that does the moving, whose name stands in it: a phone has to be kept
// open, and one that is `away` holds the move up.
inline Words MoveDeviceWords(bool phone, bool away) {
  if (away && phone)
    return {"storage_move_open_there",
            "Open URnetwork on {} and keep it open until your storage has moved."};
  if (away)
    return {"storage_moving_waits",
            "Your storage is still moving. It continues when {} is online."};
  if (phone)
    return {"storage_move_done_by_phone", "{} does the moving. Keep URnetwork open there."};
  return {"storage_move_done_by", "{} does the moving. You can close this."};
}

// Why a move stopped, by its error.
inline Words MoveFailedWords(std::string_view error) {
  if (error == "STORAGE_NO_ROOM")
    return {"storage_move_no_room", "There isn’t enough room where it goes"};
  if (error == "STORAGE_REFUSED") return MoveBlockedWords("refused");
  return {"storage_move_stopped", "The move stopped. Nothing is lost."};
}

}  // namespace urnw::sidecar::storage
