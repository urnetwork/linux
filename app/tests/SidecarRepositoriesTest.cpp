// A new git repository on Storage: only the person's press makes one, and an address is copied as
// git takes it, not as it stands on the screen.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string Part() { return wiring::ReadCode("sidecar/storage/Repositories.cpp"); }

}  // namespace

UR_TEST(SidecarRepositories_OnlyAPressMakesOne) {
  const std::string part = Part();
  // the sheet's button (or Enter in its field), and Finish in a row
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(part, "acts_.make("));
  UR_EXPECT_TRUE(wiring::Contains(part, "name_.onEnter = [this] { Make(); };"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(wiring::ReadCode("sidecar/storage/StorageScreen.cpp"),
                                          "c.makeRepository("));
}

UR_TEST(SidecarRepositories_TheTeamSeesItOnlyWhenChosen) {
  const std::string part = Part();
  UR_EXPECT_TRUE(wiring::Contains(part, "bool forTeam_ = false;"));
  UR_EXPECT_TRUE(
      wiring::Contains(part, "team->SetSwitch(false, [this](bool on) { forTeam_ = on; });"));
}

UR_TEST(SidecarRepositories_CopyTakesTheAddressItself) {
  const std::string part = Part();
  UR_EXPECT_TRUE(wiring::Contains(
      part, "[&row, address = repository.address] { CopyText(row, address); }"));
  UR_EXPECT_TRUE(!wiring::Contains(part, "CopyText(row, Said("));
}
