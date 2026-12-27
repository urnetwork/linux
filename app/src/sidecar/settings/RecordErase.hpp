// Erasing from the record: the ways to its page, and its words. What a yes there takes is
// gone for good, so each way only opens the page, which says what goes and what stays and
// asks (RecordEraseScreen.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

#include "sidecar/Navigation.hpp"

namespace urnw::sidecar::settings {

// Finding what to erase.
Route RecordEraseRoute();
// A session, by any of its runs.
Route RecordEraseSessionRoute(const std::string& run);
// One message of a run, by its row's RunId and EntryIds.
Route RecordEraseMessageRoute(const std::string& run, const std::string& entries);
// An entry of the Team's record, as Privacy flags it.
Route RecordEraseTeamRoute(const std::string& log, const std::string& entry);

// What a way there named. One that this page can't read names nothing, and finds.
struct RecordEraseAsked {
  enum class What { Nothing, Session, Message, TeamEntry };
  What what = What::Nothing;
  std::string of;       // the run, or the Team's log
  std::string entries;  // of a message or of the Team's record
};
RecordEraseAsked RecordEraseAskedOf(const Route& route);

// Why nothing can be erased or an erasure stopped, by a SidecarRecordEraseError* value or
// the id of a storage that can't be used now.
std::string RecordEraseErrorWords(const std::string& id);
// One line of what goes, or of what stays, by a SidecarRecordEraseGoes* or
// SidecarRecordEraseStays* value. "" for one that this app has no words for.
std::string RecordEraseGoesWords(const std::string& id, int64_t count);
std::string RecordEraseStaysWords(const std::string& id, int64_t count);

}  // namespace urnw::sidecar::settings
