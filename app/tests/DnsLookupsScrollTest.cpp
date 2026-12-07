// The DNS sheet's recent lookups are away from their top only while their title
// is scrolled off above the visible part (DnsLookupsScroll.hpp).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <optional>

#include "DnsLookupsScroll.hpp"

using urnw::dns_lookups_scroll::AtTop;
using urnw::dns_lookups_scroll::Title;

namespace {

// a title 20 high that starts 1000 into the content
constexpr Title kTitle{1000, 1020};

}  // namespace

UR_TEST(DnsLookupsScroll_ATitleInViewIsAtTop) {
  // just come into view from below, in the middle, and at the visible top
  UR_EXPECT_TRUE(AtTop(kTitle, 400));
  UR_EXPECT_TRUE(AtTop(kTitle, 700));
  UR_EXPECT_TRUE(AtTop(kTitle, 1000));
  // half of it cut off still shows
  UR_EXPECT_TRUE(AtTop(kTitle, 1010));
  UR_EXPECT_TRUE(AtTop(kTitle, 1020));
}

UR_TEST(DnsLookupsScroll_ASectionBelowTheViewIsAtTop) {
  // the sheet just opened, and the settings above it being read
  UR_EXPECT_TRUE(AtTop(kTitle, 0));
  UR_EXPECT_TRUE(AtTop(kTitle, 120));
}

UR_TEST(DnsLookupsScroll_ATitleAboveTheViewIsAway) {
  UR_EXPECT_FALSE(AtTop(kTitle, 1020.5));
  UR_EXPECT_FALSE(AtTop(kTitle, 1021));
  UR_EXPECT_FALSE(AtTop(kTitle, 5000));
}

// The settings above the section grow (Custom's editor opens) with the scroll
// where it was: the title moves back into view, or below it.
UR_TEST(DnsLookupsScroll_TheTitleMovesWithTheLayout) {
  UR_EXPECT_FALSE(AtTop(Title{1000, 1020}, 1500));
  UR_EXPECT_TRUE(AtTop(Title{1600, 1620}, 1500));
  UR_EXPECT_TRUE(AtTop(Title{3000, 3020}, 1500));
}

// A title with no place yet is never guessed to be above the view.
UR_TEST(DnsLookupsScroll_NotLaidOutIsAtTop) {
  UR_EXPECT_TRUE(AtTop(std::nullopt, 0));
  UR_EXPECT_TRUE(AtTop(std::nullopt, 1500));
}
