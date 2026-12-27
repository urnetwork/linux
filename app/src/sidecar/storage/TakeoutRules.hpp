// What the page of the readable copy (ST21) shows in each state, and when a copy that the
// person asked for begins. The ids are the sdk's (sidecar_takeout*.go). Free of GTK and of the
// sdk's header, so the unit tests reach it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

namespace urnw::sidecar::storage {

enum class TakeoutFace { Unknown, Ask, Running, Stopped, Done };
inline TakeoutFace TakeoutFaceOf(std::string_view state) {
  if (state == "idle" || state == "counting" || state == "ready") return TakeoutFace::Ask;
  // one that waits for the connection goes on by itself
  if (state == "running" || state == "waiting") return TakeoutFace::Running;
  if (state == "stopped") return TakeoutFace::Stopped;
  if (state == "done") return TakeoutFace::Done;
  return TakeoutFace::Unknown;
}

// The person picked a folder for the copy. It begins once the snapshot has looked at that
// folder and says that it can, and not at all where something stands in the way.
enum class TakeoutStart { Wait, Begin, Stop };
struct TakeoutPicked {
  bool isPlace = false;    // the snapshot is of the folder that was picked
  bool isReading = false;  // which is still looked at
  bool canBegin = false;
  bool hasError = false;  // of this folder, not of what was tried before it
};
inline TakeoutStart TakeoutStartOf(const TakeoutPicked& now) {
  if (now.hasError) return TakeoutStart::Stop;
  if (!now.isPlace || now.isReading) return TakeoutStart::Wait;
  return now.canBegin ? TakeoutStart::Begin : TakeoutStart::Stop;
}

}  // namespace urnw::sidecar::storage
