// What the move of a storage says, by the sdk's ids (sidecar_storage_move_view_controller.go):
// why it can't begin, what it waits for, and which device does it. No GTK, for the tests.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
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
  return step != "offer" && step != "ask" && step != "unpaid" && step != "failed" &&
         step != "done";
}

// Whether this page knows the step. One that a newer sdk has is drawn as paused, without a
// button.
inline bool IsMoveStep(std::string_view step) {
  for (const char* known : {"new", "review", "clash", "settings", "offer", "ask", "account",
                            "unpaid", "moving", "paused", "failed", "lost", "done"}) {
    if (step == known) return true;
  }
  return false;
}

// Whether the yes at a step is refused on a computer that no window can ask for its password:
// one that lets a device in, brings this device's storage in or goes on without one. Any other
// offer goes on without the password, as the set-up does.
inline bool NeedsPassword(std::string_view step, bool letsIn) {
  return step == "ask" || step == "lost" || (step == "offer" && letsIn);
}

// What a yes to a move for UR Pro says otherwise than one for a Team.
inline bool IsForPro(std::string_view plan) { return plan == "pro"; }

// Why the storage can't move now (SidecarStorageMoveBlocked*). In "device", "update",
// "let_in" and "repo_admin" the device's name stands, for Pro with the name of the button that
// begins it there, and in "room" the space that is missing, where it is known.
inline Words MoveBlockedWords(std::string_view blocked, bool pro, bool knowsSpace) {
  if (blocked.empty()) return {nullptr, nullptr};
  if (blocked == "device" && pro)
    return {"storage_move_blocked_device_pro",
            "Only {0} can move it. Open URnetwork there and choose “{1}” under Storage."};
  if (blocked == "device")
    return {"storage_move_blocked_device",
            "Only {} can move it. Open URnetwork there and choose Team again."};
  if (blocked == "owner")
    return {"storage_move_blocked_owner", "Only an Owner of this network can move its storage."};
  if (blocked == "update")
    return {"storage_move_blocked_update", "Update URnetwork on {} first."};
  if (blocked == "let_in")
    return {"storage_move_blocked_let_in", "Let {} into your network first, or remove it."};
  if (blocked == "repo_admin")
    return {"storage_move_blocked_repo_admin",
            "{} has to allow this device to move some of your files first."};
  if (blocked == "room" && knowsSpace)
    return {"storage_move_blocked_room",
            "Free up {} on this device first. The move needs the space for a short time."};
  if (blocked == "room")
    return {"storage_move_wait_room",
            "This device is almost full. Free up some space, and the move goes on."};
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
// (MoveDeviceWords) and one that is asked about, which has a card. None for "" and for an id
// that isn't known. What is said of `here`, this computer's connection and its disk, isn't
// said of another device. The other device's name stands in "room", the credit that is missing
// in "credit", and the first session in "session", with how many `more` there are.
inline Words MoveWaitWords(std::string_view waitsFor, bool here, bool more) {
  if (waitsFor == "server")
    return {"storage_move_wait_server",
            "URnetwork doesn’t answer right now. It tries again by itself."};
  if (waitsFor == "credit")
    return {"storage_move_wait_credit",
            "Your credit doesn’t cover the storage yet. Add {}, and the move goes on."};
  if (waitsFor == "payment")
    return {"storage_move_wait_payment",
            "Your plan isn’t paid. What hasn’t moved yet stays where it is and goes on working. "
            "The move goes on once you’ve paid."};
  if (waitsFor == "approval")
    return {"storage_move_wait_approval", "Waiting for another admin to approve it."};
  if (!here) {
    if (waitsFor == "room")
      return {"storage_move_wait_room_there",
              "{} is almost full. Free up some space there, and the move goes on."};
    return {nullptr, nullptr};
  }
  // a computer's Wi-Fi isn't what its mobile data waits for: it is offline for the move
  if (waitsFor == "connection" || waitsFor == "unmetered")
    return {"storage_move_wait_connection",
            "You’re offline. The move goes on when you’re connected again."};
  if (waitsFor == "room")
    return {"storage_move_wait_room",
            "This device is almost full. Free up some space, and the move goes on."};
  if (waitsFor == "session" && more)
    return {"storage_move_wait_session_more",
            "This device changes over once these sessions are paused or finished: {0} and {1} "
            "more"};
  if (waitsFor == "session")
    return {"storage_move_wait_session",
            "This device changes over once this session is paused or finished: {}"};
  return {nullptr, nullptr};
}

// What is done while nothing is waited for (SidecarStorageMovePhase*); none for the files,
// which have a line of their own.
inline Words MovePhaseWords(std::string_view phase) {
  if (phase == "wait")
    return {"storage_move_wait_first",
            "What’s on this device follows once your first device’s storage has moved."};
  if (phase == "switch")
    return {"storage_move_switch",
            "This device is changing over, which takes about a minute. You can read everything. "
            "What you write now is saved here and sent afterwards."};
  if (phase == "together")
    return {"storage_move_together", "Bringing your sessions, agents and mail together"};
  return {nullptr, nullptr};
}

// The other device that does the moving, whose name stands in it: a phone has to be kept
// open, and one that is `away` holds the move up. `mine` is a move that this device has a part
// in or may drive, which stands still here only by a pause that ends here.
inline Words MoveDeviceWords(std::string_view step, bool mine, bool phone, bool away) {
  if (step == "failed")
    return {"storage_move_stopped_there",
            "The move stopped on {}. Open URnetwork there to go on."};
  if ((away && phone) || (step == "paused" && !mine))
    return {"storage_move_open_there",
            "Open URnetwork on {} and keep it open until your storage has moved."};
  if (away)
    return {"storage_moving_waits",
            "Your storage is still moving. It continues when {} is online."};
  if (phone)
    return {"storage_move_done_by_phone", "{} does the moving. Keep URnetwork open there."};
  return {"storage_move_done_by", "{} does the moving. You can close this."};
}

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

// Why a move stopped, by its error.
inline Words MoveFailedWords(std::string_view error) {
  if (error == "STORAGE_NO_ROOM")
    return {"storage_move_no_room", "There isn’t enough room where it goes"};
  if (error == "STORAGE_REFUSED") return MoveBlockedWords("refused", false, false);
  return {"storage_move_stopped", "The move stopped. Nothing is lost."};
}

// What is missing, in whole cents and never too little: it is what the person adds.
inline int64_t UpToCent(int64_t nanoUsd) {
  constexpr int64_t kCent = 10'000'000;
  return nanoUsd <= 0 ? 0 : (nanoUsd + kCent - 1) / kCent * kCent;
}

}  // namespace urnw::sidecar::storage
