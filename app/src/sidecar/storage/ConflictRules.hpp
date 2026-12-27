// What a choice about a change that isn't in the storage asks before it is taken (ST20). Free
// of GTK and of the sdk's header, so the unit tests reach it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

namespace urnw::sidecar::storage {

// Asked is what can't be taken back, or puts one version in the place of the other.
enum class ConflictAsk { Nothing, Keep, KeepDeletes, Take, Delete };
// `take` is one of the sdk's SidecarStorageConflictTake*, and `removed` that the version
// deletes the file: there is nothing in it to lose.
inline ConflictAsk ConflictAskOf(std::string_view take, bool mineRemoved, bool theirsRemoved) {
  if (take == "mine") {
    if (mineRemoved) return ConflictAsk::KeepDeletes;
    return theirsRemoved ? ConflictAsk::Nothing : ConflictAsk::Keep;
  }
  if (take == "theirs") return mineRemoved ? ConflictAsk::Nothing : ConflictAsk::Take;
  if (take == "delete") return mineRemoved ? ConflictAsk::Nothing : ConflictAsk::Delete;
  return ConflictAsk::Nothing;
}

}  // namespace urnw::sidecar::storage
