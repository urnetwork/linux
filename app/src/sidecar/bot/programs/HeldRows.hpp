// The rows of one of the sdk's lists, for a page that draws them on cards of its own
// and not in a WindowedList: each snapshot's edits are made to those held. Free of GTK
// and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include "sidecar/ListWindow.hpp"

namespace urnw::sidecar::bot {

template <typename RowT>
class HeldRows {
 public:
  // A snapshot's list and rows, each snapshot once and in order. False for edits that
  // don't fit the rows held, of which none is made.
  template <typename List, typename Rows>
  bool Show(const std::optional<List>& list, const std::optional<Rows>& rows) {
    if (!list) return true;
    using Edits = std::decay_t<decltype(*list->edits)>;
    const size_t added = rows ? rows->size() : 0;
    const auto splices =
        RowSplices(rows_.size(), list->reset, list->edits ? *list->edits : Edits{}, added);
    if (!splices) return false;
    for (const RowSplice& splice : *splices) {
      const auto at = rows_.begin() + static_cast<std::ptrdiff_t>(splice.start);
      const auto next = rows_.erase(at, at + static_cast<std::ptrdiff_t>(splice.removed));
      if (splice.added == 0) continue;
      const auto from = rows->begin() + static_cast<std::ptrdiff_t>(splice.from);
      rows_.insert(next, from, from + static_cast<std::ptrdiff_t>(splice.added));
    }
    older_ = ListEndOf(list->has_older, list->older);
    return true;
  }
  void Clear() {
    rows_.clear();
    older_ = ListEnd::None;
  }

  const std::vector<RowT>& rows() const { return rows_; }
  // what lies past the last row
  ListEnd older() const { return older_; }
  const RowT* Find(const std::string& key) const {
    for (const RowT& row : rows_) {
      if (row.key == key) return &row;
    }
    return nullptr;
  }

 private:
  std::vector<RowT> rows_;
  ListEnd older_ = ListEnd::None;
};

}  // namespace urnw::sidecar::bot
