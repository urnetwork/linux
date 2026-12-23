// The sizes a storage cap can have (sidecar/storage/CapChoices.hpp; ST4), and how the
// size of what is stored is written (sidecar/KitRules.hpp).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <vector>

#include "sidecar/KitRules.hpp"
#include "sidecar/storage/CapChoices.hpp"

namespace {

using urnw::sidecar::FormatStoredSize;
using urnw::sidecar::storage::CapChoices;

constexpr int64_t kGigabyte = 1'000'000'000;
using Sizes = std::vector<int64_t>;

UR_TEST(CapChoicesStartWithNoCapAndEndAtTheDisk) {
  const Sizes choices = CapChoices(0, 12 * kGigabyte);
  UR_EXPECT_TRUE((choices == Sizes{0, kGigabyte, 2 * kGigabyte, 5 * kGigabyte, 10 * kGigabyte}));
}

UR_TEST(CapChoicesHoldTheCapThatIsSetInItsPlace) {
  const Sizes choices = CapChoices(3 * kGigabyte, 5 * kGigabyte);
  UR_EXPECT_TRUE((choices == Sizes{0, kGigabyte, 2 * kGigabyte, 3 * kGigabyte, 5 * kGigabyte}));
  // one of the sizes already is there once
  UR_EXPECT_EQ(size_t{4}, CapChoices(kGigabyte, 5 * kGigabyte).size());
  // a cap past the disk is still the one that is set
  UR_EXPECT_EQ(9 * kGigabyte, CapChoices(9 * kGigabyte, 5 * kGigabyte).back());
}

UR_TEST(CapChoicesOfAnUnknownDiskAreAllOfThem) {
  UR_EXPECT_EQ(size_t{11}, CapChoices(0, 0).size());
  UR_EXPECT_EQ(1000 * kGigabyte, CapChoices(0, 0).back());
}

// "12.4 GB" with the space that does not break
std::string Written(const std::string& number, const char* unit) {
  return number + "\u00a0" + unit;
}

UR_TEST(StoredSizesAreWrittenInTheUnitsCapsAreSetIn) {
  UR_EXPECT_TRUE(Written("0", "B") == FormatStoredSize(0));
  UR_EXPECT_TRUE(Written("999", "B") == FormatStoredSize(999));
  UR_EXPECT_TRUE(Written("1", "kB") == FormatStoredSize(1000));
  UR_EXPECT_TRUE(Written("1", "GB") == FormatStoredSize(kGigabyte));
  UR_EXPECT_TRUE(Written("50", "GB") == FormatStoredSize(50 * kGigabyte));
  UR_EXPECT_TRUE(Written("1", "TB") == FormatStoredSize(1000 * kGigabyte));
  UR_EXPECT_TRUE(Written("12.4", "GB") == FormatStoredSize(12'400'000'000));
  UR_EXPECT_TRUE(Written("12,4", "GB") == FormatStoredSize(12'400'000'000, ","));
  UR_EXPECT_TRUE(Written("134", "MB") == FormatStoredSize(134'217'728));
}

UR_TEST(StoredSizesRoundUpToTheNextUnitAndNotPastIt) {
  UR_EXPECT_TRUE(Written("1", "GB") == FormatStoredSize(999'999'999));
  UR_EXPECT_TRUE(Written("999", "MB") == FormatStoredSize(999'499'999));
  UR_EXPECT_TRUE(Written("100", "MB") == FormatStoredSize(99'960'000));
  UR_EXPECT_TRUE(Written("99.9", "MB") == FormatStoredSize(99'940'000));
  UR_EXPECT_TRUE(Written("5000", "TB") == FormatStoredSize(5'000'000 * kGigabyte));
}

}  // namespace
