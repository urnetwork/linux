// How the size of what is stored is written (sidecar/KitRules.hpp).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <cstdint>
#include <string>

#include "sidecar/KitRules.hpp"

namespace {

using urnw::sidecar::FormatStoredSize;

constexpr int64_t kGigabyte = 1'000'000'000;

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
