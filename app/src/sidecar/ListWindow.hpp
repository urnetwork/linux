// The part of a windowed list that is the view's own. The sdk's controller keeps
// the window: which rows, their order, how many, and what lies past them. Here:
// its edits made whole (RowSplices), when to ask for the rows past an end, and
// whether the list follows its newest row (ListWindow).
//
// A list follows its newest row only while the person is at it. Scrolled away it
// keeps its place whatever arrives, and at the newest end again it follows again.
//
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace urnw::sidecar {

// One change of the rows a list holds: `removed` rows at `start` give way to
// `added` of the snapshot's rows, from `from` on.
struct RowSplice {
  size_t start = 0;
  size_t removed = 0;
  size_t from = 0;
  size_t added = 0;

  bool operator==(const RowSplice& other) const {
    return start == other.start && removed == other.removed && from == other.from &&
           added == other.added;
  }
};

// The splices of a snapshot's list, in order, over `held` rows: `edits` of
// {start, removed, added} with `rowCount` rows between them, or every row held
// replaced on a reset. nullopt for edits that do not fit what is held: another
// snapshot's, and nothing may be drawn from them.
template <typename Edits>
std::optional<std::vector<RowSplice>> RowSplices(size_t held, bool reset, const Edits& edits,
                                                 size_t rowCount) {
  std::vector<RowSplice> splices;
  size_t count = held;
  if (reset && held > 0) {
    splices.push_back({0, held, 0, 0});
    count = 0;
  }
  size_t from = 0;
  for (const auto& edit : edits) {
    if (edit.start < 0 || edit.removed < 0 || edit.added < 0) return std::nullopt;
    const RowSplice splice{static_cast<size_t>(edit.start), static_cast<size_t>(edit.removed),
                           from, static_cast<size_t>(edit.added)};
    if (splice.start + splice.removed > count || splice.added > rowCount - from) {
      return std::nullopt;
    }
    count = count - splice.removed + splice.added;
    from += splice.added;
    splices.push_back(splice);
  }
  if (from != rowCount) return std::nullopt;
  return splices;
}

// What lies past an end of the window.
enum class ListEnd {
  None,     // the list ends here
  More,     // rows not yet asked for
  Loading,
  Failed,   // the last ask failed: the person asks again
};

// From the controller's pair for one end: has_older and older, has_newer and newer.
inline ListEnd ListEndOf(bool has, const std::string& state) {
  if (state == "loading") return ListEnd::Loading;
  if (state == "failed") return ListEnd::Failed;
  return has ? ListEnd::More : ListEnd::None;
}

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

  // The ends as the last snapshot has them.
  void SetEnds(ListEnd older, ListEnd newer) {
    older_ = older;
    newer_ = newer;
    olderAsked_ = newerAsked_ = false;
  }

  // The list was scrolled or laid out: every change of its scroll, as it comes.
  // An end is asked for once until the next snapshot says how it stands.
  Ask OnScroll(const Scroll& scroll) {
    // A change of the place alone is the person's. Rows that came, went or were
    // measured change the length with it, and end no following.
    const bool byPerson = !settling_ && scroll.value != last_.value &&
                          scroll.upper == last_.upper && scroll.page == last_.page;
    const Scroll before = std::exchange(last_, scroll);
    const double above = scroll.value;
    const double below = std::max(0.0, scroll.upper - scroll.page - scroll.value);
    const double toNewest = newest_ == Newest::Bottom ? below : above;
    const bool towards =
        newest_ == Newest::Bottom ? scroll.value > before.value : scroll.value < before.value;
    const double toOldest = newest_ == Newest::Bottom ? above : below;
    if (toNewest < 1) {
      following_ = true;
    } else if (byPerson) {
      // away from it by the smallest step is away: a slow scroll is many of them
      following_ = towards && toNewest <= kAtEndPx;
    }
    Ask ask;
    // a page ahead, so a steady scroll meets rows and not an end
    if (older_ == ListEnd::More && !olderAsked_ && toOldest < scroll.page) {
      ask.older = olderAsked_ = true;
    }
    if (newer_ == ListEnd::More && !newerAsked_ && toNewest < scroll.page) {
      ask.newer = newerAsked_ = true;
    }
    return ask;
  }

  // For what is decided by all of the rows, in a list that begins at its top: whether they
  // were gone through, with its foot in view or not. Hundreds of rows on, where it no longer
  // holds its first ones, the counts over them speak for the rest.
  bool isThrough(bool atFoot) const {
    const ListEnd above = newest_ == Newest::Top ? newer_ : older_;
    const ListEnd below = newest_ == Newest::Top ? older_ : newer_;
    return above != ListEnd::None || (atFoot && below == ListEnd::None);
  }

  // Whether to keep the newest row in view as rows arrive: at the newest end of
  // the whole list, not of a window with newer rows past it.
  bool follows() const { return following_ && newer_ == ListEnd::None; }

  // The person asked for the newest row.
  void Follow() { following_ = true; }
  // Whether the list is on its way to its newest row. The rows there are measured as they come
  // into view, and the place can change with them while the length stays the same.
  void Settle(bool settling) { settling_ = settling; }
  // The person asked for another row: the list stays there until they come back.
  void Leave() { following_ = settling_ = false; }

 private:
  // a row's own padding: within it the last row reads as reached
  static constexpr double kAtEndPx = 24;

  const Newest newest_;
  Scroll last_;
  ListEnd older_ = ListEnd::None;
  ListEnd newer_ = ListEnd::None;
  bool olderAsked_ = false;
  bool newerAsked_ = false;
  bool following_ = true;
  bool settling_ = false;
};

}  // namespace urnw::sidecar
