// The device clock message (DeviceClock.hpp; owner 2026-12-18, "Server-clock
// offset + tell the user"): when it shows and how prominently over the
// window's readings, the duration it names, the sentence by the skew's sign,
// the UI language its duration is written in, and the desktop's date and time
// settings a tap opens.
//
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <cstring>
#include <limits>
#include <set>
#include <string>
#include <vector>

#include "DeviceClock.hpp"
#include "TestHarness.hpp"

// Two texts are equal, saying both when they are not.
#define EXPECT_TEXT(expected, actual)                                                \
  do {                                                                               \
    const std::string ur_text_e_ = (expected);                                       \
    const std::string ur_text_a_ = (actual);                                         \
    UR_EXPECT_TRUE_MSG(std::string(#actual) + ": expected \"" + ur_text_e_ + "\", got \"" + \
                           ur_text_a_ + "\"",                                       \
                       ur_text_e_ == ur_text_a_);                                    \
  } while (0)
#include "TrayPolicy.hpp"

namespace dc = urnw::device_clock;

namespace {

constexpr int64_t kMinute = 60 * 1000;
constexpr int64_t kHour = 60 * kMinute;

// A signed-in reading over a session that is up.
dc::Observation Up() {
  dc::Observation observation;
  observation.signedIn = true;
  observation.sessionUp = true;
  return observation;
}

// The connect stalled on the clock: the reading whose stall reason has just
// turned to device-clock-wrong, with the clock measured `skew` off.
dc::Observation Turn(int64_t skew) {
  dc::Observation observation = Up();
  observation.turnedWrongOnStall = true;
  observation.stallReason = dc::kStallReason;
  observation.deviceClockWrong = true;
  observation.skewMillis = skew;
  return observation;
}

// The same stall on a later reading: no turn.
dc::Observation Stays(int64_t skew) {
  dc::Observation observation = Turn(skew);
  observation.turnedWrongOnStall = false;
  return observation;
}

// Connected with the clock measured `skew` off (0: not wrong).
dc::Observation Connected(int64_t skew) {
  dc::Observation observation = Up();
  observation.deviceClockWrong = skew != 0;
  observation.skewMillis = skew;
  return observation;
}

dc::Notice NoticeOf(dc::Prominence prominence, int64_t skew) {
  dc::Notice notice;
  notice.prominence = prominence;
  notice.skewMillis = skew;
  return notice;
}

bool SameText(const dc::Text& a, const dc::Text& b) {
  return std::strcmp(a.key, b.key) == 0 && std::strcmp(a.english, b.english) == 0;
}

}  // namespace

// ---- the turn ------------------------------------------------------------------

// A turn to device-clock-wrong raises the message prominently, in place of the
// can't-reach prompt, and it stays while the diagnosis stays: the later
// readings of the same stall are no new turn and change nothing.
UR_TEST(DeviceClock_ATurnRaisesItProminentlyAndTheStallKeepsIt) {
  dc::Tracker tracker;
  UR_EXPECT_TRUE(tracker.Observe(Turn(2 * kHour)));
  UR_EXPECT_TRUE(tracker.notice() == NoticeOf(dc::Prominence::Prominent, 2 * kHour));
  UR_EXPECT_FALSE(tracker.Observe(Stays(2 * kHour)));
  UR_EXPECT_FALSE(tracker.Observe(Stays(2 * kHour)));
  UR_EXPECT_TRUE(tracker.notice() == NoticeOf(dc::Prominence::Prominent, 2 * kHour));
  // a new measure of the same stall says the new difference
  UR_EXPECT_TRUE(tracker.Observe(Stays(-3 * kHour)));
  UR_EXPECT_TRUE(tracker.notice() == NoticeOf(dc::Prominence::Prominent, -3 * kHour));
}

// The window connects (the sdk corrects for the clock): the diagnosis moves
// on, and while the clock is still wrong the message is the banner.
UR_TEST(DeviceClock_ConnectedOnAWrongClockIsTheBanner) {
  dc::Tracker tracker;
  tracker.Observe(Turn(90 * kMinute));
  UR_EXPECT_TRUE(tracker.Observe(Connected(90 * kMinute)));
  UR_EXPECT_TRUE(tracker.notice() == NoticeOf(dc::Prominence::Banner, 90 * kMinute));
  // with no stall at all, connected on a wrong clock is the banner too
  dc::Tracker fresh;
  UR_EXPECT_TRUE(fresh.Observe(Connected(-8 * kHour)));
  UR_EXPECT_TRUE(fresh.notice() == NoticeOf(dc::Prominence::Banner, -8 * kHour));
  // the clock set right: nothing
  UR_EXPECT_TRUE(fresh.Observe(Connected(0)));
  UR_EXPECT_FALSE(fresh.notice().Shows());
}

// Once per turn: the next turn after the diagnosis moved on raises it again,
// and a close lasts only until then.
UR_TEST(DeviceClock_EachTurnRaisesItAgain) {
  dc::Tracker tracker;
  tracker.Observe(Turn(2 * kHour));
  UR_EXPECT_TRUE(tracker.Close());
  UR_EXPECT_TRUE(tracker.notice() == NoticeOf(dc::Prominence::Banner, 2 * kHour));
  // the same stall, read again, stays closed
  UR_EXPECT_FALSE(tracker.Observe(Stays(2 * kHour)));
  UR_EXPECT_TRUE(tracker.notice().prominence == dc::Prominence::Banner);
  // the diagnosis moves on, then turns again
  dc::Observation evaluating = Connected(2 * kHour);
  evaluating.stallReason = "evaluating";
  tracker.Observe(evaluating);
  UR_EXPECT_TRUE(tracker.notice().prominence == dc::Prominence::Banner);
  UR_EXPECT_TRUE(tracker.Observe(Turn(2 * kHour)));
  UR_EXPECT_TRUE(tracker.notice() == NoticeOf(dc::Prominence::Prominent, 2 * kHour));
}

// The close steps the prominent message down to the banner while the clock is
// wrong; the banner has no close.
UR_TEST(DeviceClock_TheCloseStepsDownAndTheBannerHasNone) {
  dc::Tracker tracker;
  UR_EXPECT_FALSE(tracker.Close());  // nothing shows
  tracker.Observe(Connected(kHour));
  UR_EXPECT_FALSE(tracker.Close());
  UR_EXPECT_TRUE(tracker.notice() == NoticeOf(dc::Prominence::Banner, kHour));
  tracker.Observe(Turn(kHour));
  UR_EXPECT_TRUE(tracker.Close());
  UR_EXPECT_TRUE(tracker.notice() == NoticeOf(dc::Prominence::Banner, kHour));
  // a stall whose window status no longer says wrong: closed, it shows nothing
  dc::Tracker stale;
  stale.Observe(Turn(kHour));
  dc::Observation unflagged = Stays(kHour);
  unflagged.deviceClockWrong = false;
  unflagged.skewMillis = 0;
  stale.Observe(unflagged);
  UR_EXPECT_TRUE(stale.notice() == NoticeOf(dc::Prominence::Prominent, kHour));
  UR_EXPECT_TRUE(stale.Close());
  UR_EXPECT_FALSE(stale.notice().Shows());
}

// Signed out or with no session, nothing shows, and the turn is forgotten: a
// session that comes back on a clock set right shows nothing.
UR_TEST(DeviceClock_NoSessionOrSignedOutShowsNothing) {
  dc::Tracker tracker;
  tracker.Observe(Turn(2 * kHour));
  dc::Observation down = Turn(2 * kHour);
  down.sessionUp = false;
  UR_EXPECT_TRUE(tracker.Observe(down));
  UR_EXPECT_FALSE(tracker.notice().Shows());
  UR_EXPECT_FALSE(tracker.Observe(Connected(0)));
  UR_EXPECT_FALSE(tracker.notice().Shows());

  dc::Tracker signedOut;
  dc::Observation out = Turn(2 * kHour);
  out.signedIn = false;
  UR_EXPECT_FALSE(signedOut.Observe(out));
  UR_EXPECT_FALSE(signedOut.notice().Shows());
  signedOut.Observe(Turn(2 * kHour));
  out.turnedWrongOnStall = false;
  UR_EXPECT_TRUE(signedOut.Observe(out));
  UR_EXPECT_FALSE(signedOut.notice().Shows());
}

// A turn with no skew measured yet has nothing to say how far off: it waits
// for the measure, and shows prominently once it comes within the stall.
UR_TEST(DeviceClock_ATurnWithNoSkewWaitsForTheMeasure) {
  dc::Tracker tracker;
  dc::Observation turn = Turn(0);
  turn.deviceClockWrong = false;
  UR_EXPECT_FALSE(tracker.Observe(turn));
  UR_EXPECT_FALSE(tracker.notice().Shows());
  UR_EXPECT_TRUE(tracker.Observe(Stays(-25 * kMinute)));
  UR_EXPECT_TRUE(tracker.notice() == NoticeOf(dc::Prominence::Prominent, -25 * kMinute));
}

// ---- the words -------------------------------------------------------------------

// Ahead when the computer's clock is ahead of URnetwork's (a positive skew),
// behind otherwise; both are the store's keys and English, and the dual-boot
// line is its own.
UR_TEST(DeviceClock_TheSentenceFollowsTheSign) {
  UR_EXPECT_TRUE(SameText(dc::SentenceFor(5 * kMinute), dc::kAhead));
  UR_EXPECT_TRUE(SameText(dc::SentenceFor(-5 * kMinute), dc::kBehind));
  EXPECT_TEXT(std::string("device_clock_ahead"), std::string(dc::kAhead.key));
  EXPECT_TEXT(std::string("device_clock_behind"), std::string(dc::kBehind.key));
  EXPECT_TEXT(std::string("device_clock_fix_dual_boot"), std::string(dc::kDualBoot.key));
  EXPECT_TEXT(std::string("This device's clock is {} ahead. Turn on setting the date and time "
                           "automatically, then connect again."),
               std::string(dc::kAhead.english));
  EXPECT_TEXT(std::string("This device's clock is {} behind. Turn on setting the date and time "
                           "automatically, then connect again."),
               std::string(dc::kBehind.english));
  EXPECT_TEXT(std::string("If this computer also runs another operating system, or this is a "
                           "virtual machine, they may disagree about the time zone of the hardware "
                           "clock: set both to keep it in UTC."),
               std::string(dc::kDualBoot.english));
  // the stall reason is connect's WindowStallDeviceClockWrong
  EXPECT_TEXT(std::string("device-clock-wrong"), std::string(dc::kStallReason));
}

// |skew| to the nearest minute, in days, hours and minutes, whatever the sign.
UR_TEST(DeviceClock_TheDurationIsTheMagnitudeToTheMinute) {
  const auto duration = [](int64_t days, int64_t hours, int64_t minutes) {
    dc::Duration d;
    d.days = days;
    d.hours = hours;
    d.minutes = minutes;
    return d;
  };
  UR_EXPECT_TRUE(dc::DurationFor(5 * kMinute) == duration(0, 0, 5));
  UR_EXPECT_TRUE(dc::DurationFor(-5 * kMinute) == duration(0, 0, 5));
  UR_EXPECT_TRUE(dc::DurationFor(72 * kMinute) == duration(0, 1, 12));
  UR_EXPECT_TRUE(dc::DurationFor(-8 * kHour) == duration(0, 8, 0));
  UR_EXPECT_TRUE(dc::DurationFor(51 * kHour + 5 * kMinute) == duration(2, 3, 5));
  UR_EXPECT_TRUE(dc::DurationFor(24 * kHour) == duration(1, 0, 0));
  // to the nearest minute: half a minute rounds up, less rounds down
  UR_EXPECT_TRUE(dc::DurationFor(kHour + 30 * 1000) == duration(0, 1, 1));
  UR_EXPECT_TRUE(dc::DurationFor(-(kHour + 29 * 1000)) == duration(0, 1, 0));
  UR_EXPECT_TRUE(dc::DurationFor(59 * kMinute + 45 * 1000) == duration(0, 1, 0));
  UR_EXPECT_TRUE(dc::DurationFor(0).Empty());
  UR_EXPECT_TRUE(dc::DurationFor(29 * 1000).Empty());
  // the extremes neither overflow nor go negative
  const dc::Duration most = dc::DurationFor(std::numeric_limits<int64_t>::min());
  UR_EXPECT_TRUE(most.days > 0 && most.hours >= 0 && most.minutes >= 0);
  UR_EXPECT_TRUE(dc::DurationFor(std::numeric_limits<int64_t>::max()) == most);
}

// The duration is written in the language of the catalog the strings come
// from: its header's Language field, English with none loaded.
UR_TEST(DeviceClock_TheUiLanguageIsTheCatalogs) {
  EXPECT_TEXT(std::string("en"), dc::LanguageOfCatalogHeader(""));
  EXPECT_TEXT(std::string("de"),
               dc::LanguageOfCatalogHeader("Project-Id-Version: urnetwork\nMIME-Version: 1.0\n"
                                           "Language: de\nPlural-Forms: nplurals=2;\n"));
  EXPECT_TEXT(std::string("pt_BR"), dc::LanguageOfCatalogHeader("Language: pt_BR\n"));
  EXPECT_TEXT(std::string("es_419"), dc::LanguageOfCatalogHeader("X: y\nLanguage:  es_419 \n"));
  EXPECT_TEXT(std::string("zh_HK"), dc::LanguageOfCatalogHeader("Language: zh_HK"));
  // the template's empty field, or none, is English
  EXPECT_TEXT(std::string("en"), dc::LanguageOfCatalogHeader("Language: \nPlural-Forms: x\n"));
  EXPECT_TEXT(std::string("en"), dc::LanguageOfCatalogHeader("Content-Type: text/plain\n"));
}

// ---- the date and time settings ---------------------------------------------------

UR_TEST(DeviceClock_TheSettingsAreTheDesktops) {
  const auto with = [](std::set<std::string> programs) {
    return [programs](const std::string& program) { return programs.count(program) > 0; };
  };
  const auto all = with({"gnome-control-center", "kcmshell6", "kcmshell5", "cinnamon-settings"});
  using Command = std::vector<std::string>;
  UR_EXPECT_TRUE(dc::SettingsCommand("GNOME", all) == (Command{"gnome-control-center", "datetime"}));
  UR_EXPECT_TRUE(dc::SettingsCommand("ubuntu:GNOME", all) ==
                 (Command{"gnome-control-center", "datetime"}));
  UR_EXPECT_TRUE(dc::SettingsCommand("KDE", all) == (Command{"kcmshell6", "kcm_clock"}));
  UR_EXPECT_TRUE(dc::SettingsCommand("KDE", with({"kcmshell5"})) == (Command{"kcmshell5", "clock"}));
  UR_EXPECT_TRUE(dc::SettingsCommand("X-Cinnamon", all) ==
                 (Command{"cinnamon-settings", "calendar"}));
  // case does not matter; the first desktop with its program wins
  UR_EXPECT_TRUE(dc::SettingsCommand("pop:gnome", all) ==
                 (Command{"gnome-control-center", "datetime"}));
  UR_EXPECT_TRUE(dc::SettingsCommand("Unity:GNOME", with({"gnome-control-center"})) ==
                 (Command{"gnome-control-center", "datetime"}));
  // a known desktop without its program, or a desktop with none known: nothing
  UR_EXPECT_TRUE(dc::SettingsCommand("GNOME", with({"kcmshell6"})).empty());
  UR_EXPECT_TRUE(dc::SettingsCommand("KDE", with({})).empty());
  UR_EXPECT_TRUE(dc::SettingsCommand("XFCE", all).empty());
  UR_EXPECT_TRUE(dc::SettingsCommand("", all).empty());
  UR_EXPECT_TRUE(dc::SettingsCommand("GNOME", nullptr).empty());
}

// ---- the tray -----------------------------------------------------------------------

// The tray's tooltip carries the message on its own lines under the state's
// words while it shows.
UR_TEST(DeviceClock_TheTrayTooltipCarriesTheMessage) {
  using urnw::tray_policy::WithClockLine;
  EXPECT_TEXT(std::string("Connected"), WithClockLine("Connected", ""));
  EXPECT_TEXT(std::string("Connected\nThis device's clock is 2 hours ahead."),
               WithClockLine("Connected", "This device's clock is 2 hours ahead."));
  EXPECT_TEXT(std::string("clock"), WithClockLine("", "clock"));
}
