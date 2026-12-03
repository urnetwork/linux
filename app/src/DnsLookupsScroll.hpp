// Whether the DNS sheet's recent lookups are at their top or scrolled away from
// it (DnsSheet.cpp), which decides their "N new" chip. The section is the end
// of a longer sheet, so away means one thing: its title is scrolled off above
// the visible part. With the title visible, or the section still below the
// visible part, the list is at its top: the chip is the way back up to a list
// the reader went past, and never points at one the reader has not reached.
// Pure (tests/DnsLookupsScrollTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>

namespace urnw::dns_lookups_scroll {

// The top and bottom edges of the section's title, counted from the start of
// the scrolled content, as the scroll position is.
struct Title {
  double top = 0;
  double bottom = 0;
};

// `title`: nullopt while the sheet is not laid out. `scrolled`: how much of
// the content is scrolled off above the visible part.
constexpr bool AtTop(const std::optional<Title>& title, double scrolled) {
  return !title || scrolled <= title->bottom;
}

}  // namespace urnw::dns_lookups_scroll
