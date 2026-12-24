// The motion of Bot's and Burner's icons, by the approved page's numbers.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <cmath>

#include "sidecar/SectionMotion.hpp"

namespace {

using namespace urnw::sidecar::icons;

constexpr double kFrame = 1.0 / 60;

bool Near(double a, double b, double by = 0.001) { return std::abs(a - b) <= by; }

}  // namespace

UR_TEST(TheSpiralTurnsWhileItWorksAndRestsWhereItBegan) {
  SpiralTurn bot;
  UR_EXPECT_TRUE(!bot.Step(kFrame, true));
  UR_EXPECT_TRUE(bot.angle() == 0 && bot.busy() == 0 && bot.still() == 1);

  bot.SetWorking(true);
  for (int frame = 0; frame < 120; ++frame) {
    UR_EXPECT_TRUE(bot.Step(kFrame, true));
    UR_EXPECT_TRUE(bot.busy() == 1 || bot.still() == 1);  // no dip between the two
  }
  UR_EXPECT_TRUE(bot.busy() == 1 && bot.still() == 0);
  // up to speed, a quarter of a turn each second
  const double before = bot.angle();
  for (int frame = 0; frame < 60; ++frame) bot.Step(kFrame, true);
  UR_EXPECT_TRUE(Near(std::fmod(bot.angle() - before + 360, 360), 90, 1));

  bot.SetWorking(false);
  double last = bot.angle(), seconds = 0;
  while (bot.Step(kFrame, true)) {
    UR_EXPECT_TRUE(bot.angle() >= last);  // on, never back
    last = bot.angle();
    seconds += kFrame;
    if (seconds > 0.7) UR_EXPECT_TRUE(bot.still() == 1 && bot.busy() == 0);
    if (seconds > 6) break;
  }
  UR_EXPECT_TRUE(bot.angle() == 0 && seconds < 5);
}

UR_TEST(WithoutMotionTheSpiralStandsLevelAndItsFadeTells) {
  SpiralTurn bot;
  bot.SetWorking(true);
  for (int frame = 0; frame < 30; ++frame) bot.Step(kFrame, true);
  UR_EXPECT_TRUE(!bot.Step(kFrame, false));
  UR_EXPECT_TRUE(bot.angle() == 0 && bot.busy() == 1 && bot.still() == 0);
  bot.SetWorking(false);
  UR_EXPECT_TRUE(!bot.Step(kFrame, false));
  UR_EXPECT_TRUE(bot.busy() == 0 && bot.still() == 1);
}

UR_TEST(TheWheelBringsOneFaceAtATimeAndStopsOnAFace) {
  FaceTurn burner;
  UR_EXPECT_TRUE(!burner.Step(kFrame, true) && burner.turn() == 0);
  burner.SetWorking(true);
  for (int frame = 0; frame < 54; ++frame) burner.Step(kFrame, true);
  UR_EXPECT_TRUE(burner.turn() == 1);  // there after 0.9 seconds, and holds
  for (int frame = 0; frame < 30; ++frame) burner.Step(kFrame, true);
  UR_EXPECT_TRUE(burner.turn() == 1);
  for (int frame = 0; frame < 30; ++frame) burner.Step(kFrame, true);
  UR_EXPECT_TRUE(burner.turn() > 1 && burner.turn() < 2);
  burner.SetWorking(false);
  int frames = 0;
  while (burner.Step(kFrame, true) && frames < 200) ++frames;
  UR_EXPECT_TRUE(burner.turn() == 2 && frames < 90);
  // after the last comes the first
  burner.SetWorking(true);
  for (int frame = 0; frame < 60 * 7; ++frame) {
    burner.Step(kFrame, true);
    UR_EXPECT_TRUE(burner.turn() >= 0 && burner.turn() <= 6);
  }
  UR_EXPECT_TRUE(!burner.Step(kFrame, false) && burner.turn() == std::floor(burner.turn()));
}

// The design's still pictures are this wheel at rest.
UR_TEST(AtRestTheWheelIsTheStillPicture) {
  const auto small = WheelAt(0, false);
  UR_EXPECT_TRUE(Near(16 + small[0].x, 16) && Near(16 + small[0].y, 7.1));
  UR_EXPECT_TRUE(Near(small[0].head, 5.2) && small[0].lit == 1 && small[0].faded == 0);
  UR_EXPECT_TRUE(Near(16 + small[1].x, 24.3138) && Near(16 + small[1].y, 12.3));
  UR_EXPECT_TRUE(Near(small[1].head, 3.45) && small[1].lit == 0 && Near(small[1].faded, 0.8));
  const auto tiny = WheelAt(0, true);
  UR_EXPECT_TRUE(Near(16 + tiny[0].y, 7.3) && Near(tiny[0].head, 6.2));
  UR_EXPECT_TRUE(Near(16 + tiny[4].x, 7.6862) && Near(16 + tiny[4].y, 21.9));
  UR_EXPECT_TRUE(Near(tiny[4].head, 2.5));
  // the last person is on top once one face has gone by
  UR_EXPECT_TRUE(WheelAt(1, false)[5].lit == 1);
}
