// Privacy (T40, T41): what is redacted, kept or erased is the row that the person opened, also
// while a search narrows the list.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

using namespace urnw;

namespace {
namespace wiring = urnw::testing::wiring;
}  // namespace

UR_TEST(SidecarPrivacy_ActsNameTheRowByItsOwnIndex) {
  const std::string page = wiring::ReadCode("sidecar/settings/PrivacyScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "c.setSearch(text)"));
  // its place in what is shown is another row's once something narrows the list
  UR_EXPECT_TRUE(wiring::Contains(page, "index = found.Index"));
  UR_EXPECT_TRUE(wiring::Contains(page, "index = secret.Index"));
  UR_EXPECT_FALSE(wiring::Contains(page, "static_cast<int64_t>(i)"));
}
