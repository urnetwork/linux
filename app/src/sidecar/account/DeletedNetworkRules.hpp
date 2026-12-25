// What the page of a deleted account or Team shows in each state (S19). Free of GTK and of
// the sdk's header, so the unit tests reach it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

namespace urnw::sidecar::account {

// The page stands in the sign-in page's place while it has something to say.
inline bool ShowsDeletedNetwork(std::string_view state) { return !state.empty(); }

enum class DeletedErase { None, Erase, TryAgain };
struct DeletedFoot {
  bool notNow = false;
  DeletedErase erase = DeletedErase::None;
  bool done = false;
};
// The buttons there are. Whether the one that erases can be pressed is the snapshot's
// can_erase alone.
inline DeletedFoot DeletedFootOf(std::string_view state) {
  if (state.empty() || state == "erasing") return {};
  if (state == "erased") return {false, DeletedErase::None, true};
  if (state == "offer") return {true, DeletedErase::Erase, false};
  if (state == "failed") return {true, DeletedErase::TryAgain, false};
  // it goes on by itself, and one of a later core's leads on as well
  return {true, DeletedErase::None, false};
}

// What is said of the work that would go with it. Nobody could tell isn't that there is none.
enum class DeletedUnsaved { Nothing, Checking, Counted, Unchecked };
inline DeletedUnsaved DeletedUnsavedOf(std::string_view state, std::string_view unsaved) {
  if (state != "offer") return DeletedUnsaved::Nothing;
  if (unsaved == "reading") return DeletedUnsaved::Checking;
  if (unsaved == "known") return DeletedUnsaved::Counted;
  return DeletedUnsaved::Unchecked;
}

}  // namespace urnw::sidecar::account
