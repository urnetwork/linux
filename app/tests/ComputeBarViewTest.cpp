// What a compute balance bar draws of each of the sdk's snapshots (sidecar/ComputeBarView.hpp):
// never "$0" before it was read, nothing at all where the bar isn't shown, and the sdk's
// own shares across the whole width.
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <optional>
#include <string>

#include "TestHarness.hpp"
#include "sidecar/ComputeBarView.hpp"

namespace {

using urnw::sidecar::ComputeBarPart;
using urnw::sidecar::ComputeBarParts;
using urnw::sidecar::ComputeBarView;
using urnw::sidecar::ComputeBarViewOf;
using urnw::sidecar::ComputeBarPoints;
using Amount = ComputeBarView::Amount;

// The fields of urnet::SidecarComputeBarSnapshot that a bar reads.
struct FakeRead {
  std::string state = "content";
  std::string stale = "none";
  bool can_retry = false;
};
struct FakeBar {
  bool shown = true;
  std::optional<FakeRead> read = FakeRead{};
  std::string period_start_day = "2026-12-14";
  int64_t used_nano_usd = 3'100'000'000;
  int64_t set_aside_nano_usd = 4'320'000'000;
  int64_t available_nano_usd = 12'400'000'000;
  int64_t used_points = 1564;
  int64_t set_aside_points = 2180;
  int64_t available_points = 6256;
  // as an older server's: what it leaves in the storage's fields is nobody's
  bool storage_shown = false;
  int64_t storage_used_byte_count = 3'200'000'000;
  int64_t storage_included_byte_count = 10'000'000'000;
  int64_t storage_used_points = 384;
  int64_t storage_left_points = 816;
};

bool HasNoAmounts(const ComputeBarView& view) {
  return view.usedNanoUsd == 0 && view.setAsideNanoUsd == 0 && view.availableNanoUsd == 0 &&
         view.points == ComputeBarPoints{} && !view.storageShown && view.usedSinceDay.empty();
}

UR_TEST(ComputeBar_nothing_is_drawn_where_it_is_not_shown) {
  UR_EXPECT_FALSE(ComputeBarViewOf<FakeBar>(nullptr).shown);
  FakeBar bar;
  bar.shown = false;
  UR_EXPECT_TRUE(ComputeBarViewOf(&bar) == ComputeBarView{});
}

UR_TEST(ComputeBar_an_amount_is_never_said_before_it_was_read) {
  FakeBar bar;
  bar.storage_shown = true;
  bar.read = FakeRead{"loading"};
  for (const bool named : {true, false}) {
    if (!named) bar.read.reset();
    const ComputeBarView view = ComputeBarViewOf(&bar);
    UR_EXPECT_TRUE(view.shown);
    UR_EXPECT_TRUE(view.amount == Amount::Loading);
    UR_EXPECT_TRUE(HasNoAmounts(view));
  }
}

UR_TEST(ComputeBar_what_was_read_is_drawn_as_the_sdk_gave_it) {
  FakeBar bar;
  ComputeBarView view = ComputeBarViewOf(&bar);
  UR_EXPECT_TRUE(view.amount == Amount::Money);
  UR_EXPECT_EQ(int64_t{3'100'000'000}, view.usedNanoUsd);
  UR_EXPECT_EQ(int64_t{4'320'000'000}, view.setAsideNanoUsd);
  UR_EXPECT_EQ(int64_t{12'400'000'000}, view.availableNanoUsd);
  UR_EXPECT_TRUE((view.points == ComputeBarPoints{0, 0, 1564, 2180, 6256}));
  UR_EXPECT_TRUE(view.usedSinceDay == "2026-12-14");

  // an older amount stays while a newer read fails, as the transfer balance's does
  bar.read->stale = "refresh_failed";
  UR_EXPECT_TRUE(ComputeBarViewOf(&bar) == view);

  // below zero stays below zero
  bar.available_nano_usd = -1'200'000'000;
  UR_EXPECT_EQ(int64_t{-1'200'000'000}, ComputeBarViewOf(&bar).availableNanoUsd);
}

UR_TEST(ComputeBar_it_begins_with_the_storage_that_the_plan_includes) {
  FakeBar bar;
  UR_EXPECT_FALSE(ComputeBarViewOf(&bar).storageShown);
  UR_EXPECT_EQ(int64_t{0}, ComputeBarViewOf(&bar).storageIncludedByteCount);

  bar.storage_shown = true;
  bar.used_points = 1376;
  bar.set_aside_points = 1919;
  bar.available_points = 5505;
  bar.storage_used_byte_count = 12'400'000'000;  // more than is included stays so
  const ComputeBarView view = ComputeBarViewOf(&bar);
  UR_EXPECT_TRUE(view.storageShown);
  UR_EXPECT_EQ(int64_t{12'400'000'000}, view.storageUsedByteCount);
  UR_EXPECT_EQ(int64_t{10'000'000'000}, view.storageIncludedByteCount);
  UR_EXPECT_TRUE((view.points == ComputeBarPoints{384, 816, 1376, 1919, 5505}));

  // its two parts read as one piece, a gap before the money's
  const auto parts = ComputeBarParts(view.points, 1000, 1);
  UR_EXPECT_EQ(size_t{5}, parts.size());
  UR_EXPECT_NEAR(38.4, parts[0].right, 1e-9);
  UR_EXPECT_NEAR(38.4, parts[1].left, 1e-9);
  UR_EXPECT_NEAR(120, parts[1].right, 1e-9);
  UR_EXPECT_NEAR(121, parts[2].left, 1e-9);
  UR_EXPECT_NEAR(1000, parts[4].right, 1e-9);
  UR_EXPECT_NEAR(40.4, ComputeBarParts(view.points, 1000, 2, 2)[1].left, 1e-9);

  // with no money at all it is the whole bar
  const auto alone = ComputeBarParts({3200, 6800, 0, 0, 0}, 1000, 1);
  UR_EXPECT_EQ(size_t{2}, alone.size());
  UR_EXPECT_NEAR(1000, alone[1].right, 1e-9);
}

UR_TEST(ComputeBar_somebody_who_bought_nothing_has_zero_and_an_empty_track) {
  FakeBar bar;
  bar.read = FakeRead{"empty"};
  bar.used_nano_usd = bar.set_aside_nano_usd = bar.available_nano_usd = 0;
  bar.used_points = bar.set_aside_points = bar.available_points = 0;
  const ComputeBarView view = ComputeBarViewOf(&bar);
  UR_EXPECT_TRUE(view.amount == Amount::Money);
  UR_EXPECT_TRUE(ComputeBarParts(view.points, 300, 1).empty());
}

UR_TEST(ComputeBar_an_unread_balance_has_its_name_and_no_amount) {
  FakeBar bar;
  bar.read = FakeRead{"failed", "none", true};
  const ComputeBarView view = ComputeBarViewOf(&bar);
  UR_EXPECT_TRUE(view.shown);
  UR_EXPECT_TRUE(view.canRetry);
  UR_EXPECT_TRUE(view.amount == Amount::None);
  UR_EXPECT_TRUE(HasNoAmounts(view));
}

UR_TEST(ComputeBar_the_parts_fill_the_whole_width_a_gap_apart) {
  const auto parts = ComputeBarParts({0, 0, 1564, 2180, 6256}, 1000, 1);
  UR_EXPECT_EQ(size_t{3}, parts.size());
  UR_EXPECT_NEAR(0, parts[0].left, 1e-9);
  UR_EXPECT_NEAR(156.4, parts[0].right, 1e-9);
  UR_EXPECT_NEAR(157.4, parts[1].left, 1e-9);
  UR_EXPECT_NEAR(374.4, parts[1].right, 1e-9);
  UR_EXPECT_NEAR(375.4, parts[2].left, 1e-9);
  UR_EXPECT_NEAR(1000, parts[2].right, 1e-9);

  // a part of nothing isn't drawn, and leaves no gap
  const auto two = ComputeBarParts({0, 0, 0, 5000, 5000}, 1000, 1);
  UR_EXPECT_EQ(size_t{2}, two.size());
  UR_EXPECT_EQ(size_t{urnw::sidecar::kComputeSetAside}, two[0].index);
  UR_EXPECT_NEAR(0, two[0].left, 1e-9);
  const auto used = ComputeBarParts({0, 0, 10'000, 0, 0}, 1000, 1);
  UR_EXPECT_EQ(size_t{1}, used.size());
  UR_EXPECT_NEAR(1000, used[0].right, 1e-9);
}

}  // namespace
