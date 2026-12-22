// The part of a windowed list that is the view's own: when to ask for the rows
// past either end of the window the sdk holds, and whether the list follows its
// newest row. Which rows there are, their order and how many are kept is the
// controller's (HasOlder, HasNewer, LoadOlder, LoadNewer).
//
// A list follows its newest row only while the person is at it: scrolled away,
// it keeps its place whatever arrives, and at the newest end again, it follows
// again. An end is asked for once until the window it bounds has changed.
//
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <string>

namespace urnw::sidecar {

class ListWindow {
 public:
  // Which end the newest row is at: a thread's foot, a mailbox's head.
  enum class Newest { Bottom, Top };

  struct Ask {
    bool older = false;
    bool newer = false;
  };

  // The scroll's place, in pixels: Gtk::Adjustment's value, upper and page size.
  struct Scroll {
    double value = 0;
    double upper = 0;
    double page = 0;
  };

  explicit ListWindow(Newest newest = Newest::Bottom) : newest_(newest) {}

  // The rows now shown, by their first and last key, and what lies past them.
  void SetRows(const std::string& firstKey, const std::string& lastKey, bool hasOlder,
               bool hasNewer) {
    if (firstKey != firstKey_) (newest_ == Newest::Bottom ? olderAsked_ : newerAsked_) = false;
    if (lastKey != lastKey_) (newest_ == Newest::Bottom ? newerAsked_ : olderAsked_) = false;
    // an end that closed and opened again is another end
    if (!hasOlder) olderAsked_ = false;
    if (!hasNewer) newerAsked_ = false;
    firstKey_ = firstKey;
    lastKey_ = lastKey;
    hasOlder_ = hasOlder;
    hasNewer_ = hasNewer;
  }

  // The list was scrolled or laid out. `byPerson` is false for a scroll the list
  // made itself, or rows that arrived: neither ends following.
  Ask OnScrolled(const Scroll& scroll, bool byPerson) {
    const double above = scroll.value;
    const double below = std::max(0.0, scroll.upper - scroll.page - scroll.value);
    const double toNewest = newest_ == Newest::Bottom ? below : above;
    const double toOldest = newest_ == Newest::Bottom ? above : below;
    if (byPerson) following_ = toNewest <= kAtEndPx;
    Ask ask;
    // a page ahead, so a steady scroll meets rows and not an end
    if (hasOlder_ && !olderAsked_ && toOldest < scroll.page) ask.older = olderAsked_ = true;
    if (hasNewer_ && !newerAsked_ && toNewest < scroll.page) ask.newer = newerAsked_ = true;
    return ask;
  }

  // A load failed, or was not taken: the end may be asked for again.
  void AskAgain() { olderAsked_ = newerAsked_ = false; }

  // Whether to bring the newest row into view as rows arrive: at the newest end
  // of the whole list, not of a window with newer rows past it.
  bool follows() const { return following_ && !hasNewer_; }

  // The person asked for the newest row.
  void Follow() { following_ = true; }

 private:
  // a row's own padding: within it the last row reads as reached
  static constexpr double kAtEndPx = 24;

  const Newest newest_;
  std::string firstKey_;
  std::string lastKey_;
  bool hasOlder_ = false;
  bool hasNewer_ = false;
  bool olderAsked_ = false;
  bool newerAsked_ = false;
  bool following_ = true;
};

}  // namespace urnw::sidecar
