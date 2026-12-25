// The one way a sidecar screen shows a read: from the sdk's read state (every
// controller's read field: its state, whether what is held is old, and whether a
// retry helps) to which of the kit's bodies takes the content's place and in
// which words. The state is the controller's decision. Here it only finds its
// words, and an unknown one reads as unavailable, never as empty.
//
// A screen gives the words that name its own content (ReadWords); the rest have
// a common line.
//
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

#include "sidecar/StateWords.hpp"

namespace urnw::sidecar {

// A screen's own words, translated. Empty for one takes the common line, except
// `empty` and `failed`, which only the screen can say.
struct ReadWords {
  std::string empty;   // "No sessions yet. Start a new one on this device."
  std::string failed;  // "Sessions couldn't be read."
  std::string unavailable{};
  std::string notAllowed{};  // who can: "Only an admin can see this"
  std::string locked{};
  // Whether "empty" would be wrong as soon as something came, so that an earlier
  // empty answer which can't be refreshed reads as `failed`.
  bool emptyMustBeNew = false;
};

enum class ReadBody { Loading, Content, Message };

// The quiet line over content kept from an earlier read.
enum class Staleness { None, Offline, RefreshFailed };

struct ReadView {
  ReadBody body = ReadBody::Loading;
  std::string message;  // of ReadBody::Message
  bool retry = false;
  Staleness stale = Staleness::None;
  int64_t updatedAtMillis = 0;  // what the content is from; 0 unknown
};

// Whether it was read, also where there is nothing in it: a page's settings go by this.
template <typename Read>
bool WasRead(const Read& read) {
  return read.state == "content" || read.state == "empty";
}

// `Read` is the sdk's SidecarReadState. `unavailableLine` and `lockedLine` are the
// common words, translated. `storageLine` is why the person's storage can't be used now,
// where that is the reason: it says more than the page's own words.
template <typename Read>
ReadView ReadViewOf(const Read& read, const ReadWords& words, const std::string& unavailableLine,
                    const std::string& lockedLine, const std::string& storageLine = {}) {
  const auto orElse = [](const std::string& own, const std::string& common) {
    return own.empty() ? common : own;
  };
  ReadView view;
  view.retry = read.can_retry;
  view.updatedAtMillis = read.updated_at_millis;
  if (read.stale == "offline") view.stale = Staleness::Offline;
  if (read.stale == "refresh_failed") view.stale = Staleness::RefreshFailed;
  if (read.state == "loading") return view;
  if (read.state == "content") {
    view.body = ReadBody::Content;
    return view;
  }
  view.body = ReadBody::Message;
  const std::string& failed = storageLine.empty() ? words.failed : storageLine;
  if (read.state == "empty" && words.emptyMustBeNew && view.stale != Staleness::None) {
    view.message = failed;
    view.retry = true;
  } else if (read.state == "empty") {
    view.message = words.empty;
  } else if (read.state == "failed") {
    view.message = failed;
  } else if (read.state == "locked") {
    view.message = orElse(words.locked, lockedLine);
  } else if (read.state == "not_allowed") {
    view.message = orElse(words.notAllowed, unavailableLine);
  } else if (!storageLine.empty()) {
    view.message = storageLine;
  } else {
    view.message = orElse(words.unavailable, unavailableLine);
  }
  return view;
}

}  // namespace urnw::sidecar
