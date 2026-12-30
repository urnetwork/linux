// What the page of skills (T87) decides by itself. Free of GTK and of the sdk's header, so
// the unit tests reach it: a snapshot is anything with the names of the sdk's.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <vector>

#include "sidecar/ReadState.hpp"

namespace urnw::sidecar::settings {

// What the library's row offers at its end.
enum class LibraryAct { None, Delete, Download, DownloadNow };

// `Snapshot` is the sdk's SidecarSkillLibrarySnapshot. A state this version doesn't know offers
// nothing.
template <typename Snapshot>
LibraryAct LibraryActOf(const Snapshot& now) {
  if (now.library_state_id == "here") return LibraryAct::Delete;
  if (now.library_state_id == "deleted") return LibraryAct::Download;
  return now.can_update ? LibraryAct::DownloadNow : LibraryAct::None;
}

// Whether Delete, which ends a download too, is in the row's menu: on the way its end is
// for Download now.
template <typename Snapshot>
bool LibraryDeletesFromMenu(const Snapshot& now) {
  return now.can_delete && LibraryActOf(now) != LibraryAct::Delete;
}

// Whether it is on its way now: also one that waited, once the person asked for it.
template <typename Snapshot>
bool LibraryIsDownloading(const Snapshot& now) {
  return now.library_state_id == "coming" || (now.library_state_id == "waiting" && now.updating);
}

// Whether its last download failed, and no other is under way.
template <typename Snapshot>
bool LibraryDownloadFailed(const Snapshot& now) {
  return now.library_state_id == "coming" && !now.problem_text.empty() && !now.updating;
}

// A device that keeps no library has no card for it.
template <typename Snapshot>
bool HasLibraryCard(const Snapshot& now) {
  return now.library_state_id != "none";
}

// What the page shows over its cards: them, or one sentence in their place where each would
// say the same one, such as that ur is too old for all of them.
inline ReadView ViewOfCards(const std::vector<ReadView>& cards) {
  ReadView page;
  page.body = ReadBody::Content;
  const bool isOne = std::all_of(cards.begin(), cards.end(), [&](const ReadView& card) {
    return card.body == ReadBody::Message && card.message == cards.front().message;
  });
  return isOne && !cards.empty() ? cards.front() : page;
}

}  // namespace urnw::sidecar::settings
