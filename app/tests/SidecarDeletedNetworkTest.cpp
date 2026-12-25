// The page of an account or Team that was deleted elsewhere (S19): what each state shows,
// and that nothing but the person's press erases.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "sidecar/account/DeletedNetworkRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar::account;

constexpr const char* kPage = "sidecar/account/DeletedNetwork.cpp";

}  // namespace

UR_TEST(SidecarDeletedNetwork_EachStateHasItsButtons) {
  UR_EXPECT_FALSE(ShowsDeletedNetwork(""));
  const DeletedFoot offer = DeletedFootOf("offer");
  UR_EXPECT_TRUE(offer.notNow && offer.erase == DeletedErase::Erase && !offer.done);
  const DeletedFoot failed = DeletedFootOf("failed");
  UR_EXPECT_TRUE(failed.notNow && failed.erase == DeletedErase::TryAgain && !failed.done);
  const DeletedFoot erasing = DeletedFootOf("erasing");
  UR_EXPECT_TRUE(!erasing.notNow && erasing.erase == DeletedErase::None && !erasing.done);
  const DeletedFoot erased = DeletedFootOf("erased");
  UR_EXPECT_TRUE(!erased.notNow && erased.erase == DeletedErase::None && erased.done);
  // nobody is kept from the sign-in page by one that goes on by itself, or by a later core's
  for (const char* state : {"waits", "of_a_later_core"}) {
    const DeletedFoot foot = DeletedFootOf(state);
    UR_EXPECT_TRUE(foot.notNow && foot.erase == DeletedErase::None && !foot.done);
  }
}

UR_TEST(SidecarDeletedNetwork_NobodyCouldTellIsNotNothing) {
  UR_EXPECT_TRUE(DeletedUnsavedOf("offer", "reading") == DeletedUnsaved::Checking);
  UR_EXPECT_TRUE(DeletedUnsavedOf("offer", "known") == DeletedUnsaved::Counted);
  for (const char* unsaved : {"unknown", "", "of_a_later_core"})
    UR_EXPECT_TRUE(DeletedUnsavedOf("offer", unsaved) == DeletedUnsaved::Unchecked);
  UR_EXPECT_TRUE(DeletedUnsavedOf("failed", "known") == DeletedUnsaved::Nothing);
}

UR_TEST(SidecarDeletedNetwork_OnlyThePressErases) {
  const std::string page = wiring::ReadCode(kPage);
  // the sdk's word alone decides whether the button works
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "now.can_erase"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "network.erase(key)"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "onErase(key)"));
  // one place opens it while nobody is signed in
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "openDeletedNetworkViewController("));
}

// "Not now" and a restart leave it as it is: the page comes back until the data is gone.
UR_TEST(SidecarDeletedNetwork_IsKeptUntilItIsErased) {
  const std::string page = wiring::ReadCode(kPage);
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "KeepDeletedNetwork({});"));
  UR_EXPECT_TRUE(wiring::Contains(page, "now->state_id == urnet::SidecarDeletedNetworkErased"));
  UR_EXPECT_TRUE(wiring::Contains(page, "KeptDeletedNetwork().id == networkId_"));
  // kept by the sign-in that the server ended, and where an erase here left something
  UR_EXPECT_EQ(size_t{2},
               wiring::CountOf(wiring::ReadCode("MainWindow.cpp"), "KeepDeletedNetwork("));
}

UR_TEST(SidecarDeletedNetwork_StandsInTheSignInPagesPlace) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(wiring::Contains(window, "deletedNetwork_->SetSignedOut(!loggedIn);"));
  UR_EXPECT_TRUE(wiring::Contains(window, "deletedNetwork_->SetShown(windowVisible_);"));
}
