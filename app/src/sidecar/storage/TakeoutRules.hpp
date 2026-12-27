// What the page of the readable copy (ST21) shows in each state. The ids are the sdk's
// (sidecar_takeout*.go). Free of GTK and of the sdk's header, so the unit tests reach it.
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

}  // namespace urnw::sidecar::storage
