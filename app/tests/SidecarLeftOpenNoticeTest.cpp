// The weekly notice of open work (T72): a locked screen may show it, so it has two counts and
// no title, it is told once a desktop took it, and a click opens the list.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

}  // namespace

UR_TEST(SidecarLeftOpenNotice_IsFollowedWhileTheShellIsOpen) {
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/BotArea.cpp"),
                                  "std::make_shared<bot::LeftOpenNotice>(host, notices)"));
}

UR_TEST(SidecarLeftOpenNotice_HasCountsAloneAndIsToldOnceItWasTaken) {
  const std::string code = wiring::ReadCode("sidecar/bot/LeftOpenNotice.cpp");
  const std::string tell = wiring::FunctionBody(code, "void LeftOpenNotice::Tell(");
  UR_EXPECT_TRUE(!tell.empty());
  // nothing else of the snapshot is there to be shown
  UR_EXPECT_EQ(size_t{3}, wiring::CountOf(tell, "notice."));
  UR_EXPECT_TRUE(wiring::Contains(tell, "Section::Bot, Route{\"T35\"}"));
  UR_EXPECT_TRUE(wiring::Before(tell, "notices_.Post(kNotice,", "c.told(key)"));
  UR_EXPECT_TRUE(wiring::Before(tell, "return;\n  following_.Act(", "c.told(key)"));
}

// Looking at the list settles the week's notice, and the page says that the person looks.
UR_TEST(SidecarLeftOpenNotice_TheListSettlesIt) {
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/LeftOpenScreen.cpp"),
                                  "c.setLooking(true)"));
}
