// A cloud machine that only a removed device wrote down: nothing here can act on it, and it goes
// off the list once the person confirmed that. The page needs GTK and the SDK, so it is read
// as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace wiring = urnw::testing::wiring;

UR_TEST(SidecarCloudUnchecked_HasNoStartAndNoDelete) {
  const std::string page = wiring::ReadCode("sidecar/bot/compute/CloudMachinesScreen.cpp");
  // it is said to have failed, which would open the setup of a new one
  UR_EXPECT_TRUE(wiring::Contains(page, "return !machine.is_unchecked && (machine.state_id =="));
  const std::string foot = wiring::FunctionBody(page, "void CloudMachinesScreen::DrawFoot(");
  UR_EXPECT_TRUE(wiring::Before(foot, "snapshot->machine->is_unchecked) {", "} else if (snapshot->needs_sign_in) {"));
  UR_EXPECT_TRUE(wiring::Before(foot, "} else if (snapshot->needs_sign_in) {", "c.startMachine(key)"));
  // nor the menu with Delete, nor another size
  UR_EXPECT_TRUE(wiring::Contains(page, "!snapshot->machine->is_unchecked;"));
  UR_EXPECT_TRUE(wiring::Contains(page, "machine && !machine->is_unchecked && !snapshot.needs_sign_in"));
  // its console is another device's word: nothing but a page of the web opens
  UR_EXPECT_TRUE(wiring::Before(foot, "console.rfind(\"https://\", 0) == 0", "ext_launch::OpenUri(console)"));
}

UR_TEST(SidecarCloudUnchecked_ForgettingIsAskedFirst) {
  const std::string page = wiring::ReadCode("sidecar/bot/compute/CloudMachinesScreen.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.forget("));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(page, "void CloudMachinesScreen::AskForget("),
                                "Confirm(*this,", "c.forget(key)"));
}
