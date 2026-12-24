// The device clock message (owner 2026-12-18, "Server-clock offset + tell the
// user"; sdk device_clock.go).
//
// connect judges URnetwork's signed deadlines on the platform's clock as the
// device measures it, so a computer whose clock is hours off still connects.
// Its clock is still wrong, and other checks fail for it, so the app says so
// and how to set it right:
//
//   * a signed-in connect whose window cannot reach the platform on such a
//     computer says device-clock-wrong (WindowStatus.StallReason), never
//     platform-unreachable: the window shows the message prominently where it
//     would have raised "Can't reach URnetwork", once each time the diagnosis
//     turns to it (urnet::deviceClockWrongOnStall), and never opens the
//     connection region picker, which no region helps
//     (urnet::cantReachOnStall stays false for it);
//   * while connected, WindowStatus.DeviceClockWrong: the same message, less
//     prominently;
//   * WindowStatus.DeviceClockSkewMillis says by how much, to the minute,
//     positive when the computer's clock is ahead. The message names the
//     difference in full words in the UI language, in at most its two largest
//     units ("8 hours", "1 hour, 12 minutes", "55 years, 11 months";
//     MessageDuration, DurationWords.hpp), and under it says what puts a
//     dual-booted computer or a virtual machine whole hours off.
//
// A tap opens the desktop's date and time settings where they are known
// (SettingsCommand), through ext_launch::RunCommand like every program the GUI
// starts (ExternalLaunch.hpp).
//
// Pure and dependency-free (the sdk's values arrive as plain fields, read by
// SdkHost and MainWindow, which have the sdk), so tests/DeviceClockTest.cpp
// runs it without GTK or the SDK. Not thread safe: the window drives it from
// the GTK main loop.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cctype>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace urnw {
namespace device_clock {

// A line the GUI shows: a store key and its English (the gettext msgid). The
// duration is the one `{}`.
struct Text {
  const char* key;
  const char* english;
};

inline constexpr Text kAhead{
    "device_clock_ahead",
    "This device's clock is {} ahead. Turn on setting the date and time automatically, then "
    "connect again."};
inline constexpr Text kBehind{
    "device_clock_behind",
    "This device's clock is {} behind. Turn on setting the date and time automatically, then "
    "connect again."};
// Windows and Linux only, shown with either of them.
inline constexpr Text kDualBoot{
    "device_clock_fix_dual_boot",
    "If this computer also runs another operating system, or this is a virtual machine, they may "
    "disagree about the time zone of the hardware clock: set both to keep it in UTC."};

// The window's diagnosis on such a computer (connect WindowStallDeviceClockWrong).
inline constexpr const char* kStallReason = "device-clock-wrong";

// Ahead or behind, by the skew's sign: positive is a clock ahead of URnetwork's.
inline constexpr const Text& SentenceFor(int64_t skewMillis) {
  return skewMillis > 0 ? kAhead : kBehind;
}

// How far off, to the minute, in calendar units, largest first: the whole
// years and months between the two clocks' readings, then the days, hours and
// minutes left over.
struct Duration {
  int64_t years = 0;
  int64_t months = 0;
  int64_t days = 0;
  int64_t hours = 0;
  int64_t minutes = 0;

  bool Empty() const {
    return years == 0 && months == 0 && days == 0 && hours == 0 && minutes == 0;
  }
  bool operator==(const Duration& other) const {
    return years == other.years && months == other.months && days == other.days &&
           hours == other.hours && minutes == other.minutes;
  }
  bool operator!=(const Duration& other) const { return !(*this == other); }
};

inline constexpr int64_t kMinuteMillis = 60 * 1000;
inline constexpr int64_t kHourMinutes = 60;
inline constexpr int64_t kDayMinutes = 24 * kHourMinutes;

// The message names at most this many units: the largest ones that are not
// zero, "8 hours", "1 hour, 12 minutes", "55 years, 11 months" (owner
// 2026-12-19, "Two largest units"). What is below them is left out.
inline constexpr int kNamedUnits = 2;

// |skewMillis| to the nearest minute (the sdk sends it to the minute already).
inline int64_t MagnitudeMinutes(int64_t skewMillis) {
  // the magnitude in unsigned arithmetic, which INT64_MIN cannot overflow
  const uint64_t magnitude = skewMillis < 0 ? uint64_t{0} - static_cast<uint64_t>(skewMillis)
                                            : static_cast<uint64_t>(skewMillis);
  const uint64_t minuteMillis = static_cast<uint64_t>(kMinuteMillis);
  return static_cast<int64_t>(magnitude / minuteMillis +
                              (magnitude % minuteMillis >= minuteMillis / 2 ? 1 : 0));
}

// ---- the proleptic Gregorian calendar, in UTC ----------------------------------
// (H. Hinnant's days_from_civil and civil_from_days, over int64.)

namespace calendar {

inline int64_t FloorDiv(int64_t a, int64_t b) { return a / b - (a % b != 0 && (a < 0) != (b < 0)); }

// Days since 1970-01-01 of year `y`, month `m` (1..12), day `d` (1..31).
inline int64_t DaysFromCivil(int64_t y, int64_t m, int64_t d) {
  y -= m <= 2 ? 1 : 0;
  const int64_t era = FloorDiv(y, 400);
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

struct Civil {
  int64_t year = 1970;
  int64_t month = 1;  // 1..12
  int64_t day = 1;    // 1..31
};

inline Civil CivilFromDays(int64_t z) {
  z += 719468;
  const int64_t era = FloorDiv(z, 146097);
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  Civil civil;
  civil.day = doy - (153 * mp + 2) / 5 + 1;
  civil.month = mp < 10 ? mp + 3 : mp - 9;
  civil.year = yoe + era * 400 + (civil.month <= 2 ? 1 : 0);
  return civil;
}

inline int64_t DaysInMonth(int64_t y, int64_t m) {
  static constexpr int64_t kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
  return m == 2 && leap ? 29 : kDays[m - 1];
}

// The minute `months` calendar months after `fromMinutes` (minutes since the
// epoch, UTC), the day of the month kept, or the month's last day when it is
// shorter (January 31 and a month is February's last day), the time of day
// kept.
inline int64_t AddMonths(int64_t fromMinutes, int64_t months) {
  const int64_t days = FloorDiv(fromMinutes, kDayMinutes);
  const int64_t minuteOfDay = fromMinutes - days * kDayMinutes;
  const Civil from = CivilFromDays(days);
  const int64_t total = from.year * 12 + (from.month - 1) + months;
  const int64_t year = FloorDiv(total, 12);
  const int64_t month = total - year * 12 + 1;
  const int64_t day = from.day < DaysInMonth(year, month) ? from.day : DaysInMonth(year, month);
  return DaysFromCivil(year, month, day) * kDayMinutes + minuteOfDay;
}

}  // namespace calendar

// How far off, as the calendar counts it between the two clocks' readings now:
// this computer's (`nowMillis`, its own clock) and URnetwork's (`nowMillis`
// less the skew), in UTC. The whole years and months from the earlier reading,
// then the days, hours and minutes left, all to the nearest minute. The sign
// is the sentence's (SentenceFor).
inline Duration DurationFor(int64_t skewMillis, int64_t nowMillis) {
  const int64_t span = MagnitudeMinutes(skewMillis);
  const int64_t nowMinutes = calendar::FloorDiv(nowMillis, kMinuteMillis);
  // ahead: URnetwork's reading is the earlier one; behind, this computer's
  const int64_t earlier = skewMillis > 0 ? nowMinutes - span : nowMinutes;
  const int64_t later = earlier + span;
  const calendar::Civil from = calendar::CivilFromDays(calendar::FloorDiv(earlier, kDayMinutes));
  const calendar::Civil to = calendar::CivilFromDays(calendar::FloorDiv(later, kDayMinutes));
  // the calendar months between the two months, one fewer when the earlier
  // reading's day and time of day are not reached in the later one's month
  int64_t months = (to.year * 12 + to.month) - (from.year * 12 + from.month);
  if (months > 0 && later < calendar::AddMonths(earlier, months)) --months;
  const int64_t rest = later - calendar::AddMonths(earlier, months);
  Duration duration;
  duration.years = months / 12;
  duration.months = months % 12;
  duration.days = rest / kDayMinutes;
  duration.hours = rest % kDayMinutes / kHourMinutes;
  duration.minutes = rest % kHourMinutes;
  return duration;
}

// The units the message names: at most kNamedUnits of `duration`'s units that
// are not zero, the largest first; the rest are left out.
inline Duration NamedUnits(const Duration& duration) {
  Duration named;
  int kept = 0;
  const auto keep = [&kept](int64_t value, int64_t& into) {
    if (value == 0 || kept == kNamedUnits) return;
    into = value;
    ++kept;
  };
  keep(duration.years, named.years);
  keep(duration.months, named.months);
  keep(duration.days, named.days);
  keep(duration.hours, named.hours);
  keep(duration.minutes, named.minutes);
  return named;
}

// What the message says: how far off (DurationFor), in its largest units
// (NamedUnits).
inline Duration MessageDuration(int64_t skewMillis, int64_t nowMillis) {
  return NamedUnits(DurationFor(skewMillis, nowMillis));
}

// ---- when the message shows --------------------------------------------------

enum class Prominence {
  None,
  // while connected: under the status, in the supporting lines' voice
  Banner,
  // the connect stalled on the clock: where "Can't reach URnetwork" would have
  // been raised, in the alerts' voice, with a close
  Prominent,
};

struct Notice {
  Prominence prominence = Prominence::None;
  // what the message says, nonzero whenever it shows
  int64_t skewMillis = 0;

  bool Shows() const { return prominence != Prominence::None; }
  bool operator==(const Notice& other) const {
    return prominence == other.prominence && skewMillis == other.skewMillis;
  }
  bool operator!=(const Notice& other) const { return !(*this == other); }
};

// One connect reading, as the window sees it.
struct Observation {
  bool signedIn = false;
  // a session to show it over (the reading's destination selected, with its
  // tunnel bound): the window status is the session's
  bool sessionUp = false;
  // urnet::deviceClockWrongOnStall(the previous reading's stall reason, this
  // one's): the diagnosis has just turned to device-clock-wrong
  bool turnedWrongOnStall = false;
  std::string stallReason;
  // WindowStatus.DeviceClockWrong and DeviceClockSkewMillis
  bool deviceClockWrong = false;
  int64_t skewMillis = 0;
};

// The message's state over the window's readings. Raised prominently on a turn
// to device-clock-wrong, signed in, and kept prominent while the diagnosis
// stays, until the user closes it; then, and once the diagnosis moves on, the
// banner shows while the clock is still wrong. A later turn raises it again.
// No session, or signed out, shows nothing and forgets the turn.
class Tracker {
 public:
  // Takes one reading; true when the notice changed.
  bool Observe(const Observation& observation) {
    const Notice before = notice_;
    if (!observation.signedIn || !observation.sessionUp) {
      raised_ = false;
      closed_ = false;
      skewMillis_ = 0;
      notice_ = Notice{};
      return notice_ != before;
    }
    if (observation.deviceClockWrong && observation.skewMillis != 0) {
      skewMillis_ = observation.skewMillis;
    }
    if (observation.turnedWrongOnStall) {
      raised_ = true;
      closed_ = false;
    } else if (observation.stallReason != kStallReason) {
      // the diagnosis moved on: the next turn raises it again
      raised_ = false;
      closed_ = false;
    }
    deviceClockWrong_ = observation.deviceClockWrong && observation.skewMillis != 0;
    if (!deviceClockWrong_ && !raised_) skewMillis_ = 0;
    notice_ = Decide();
    return notice_ != before;
  }

  // The prominent message's close: it steps down to the banner while the
  // clock is still wrong, until the next turn. True when the notice changed.
  bool Close() {
    if (notice_.prominence != Prominence::Prominent) return false;
    closed_ = true;
    const Notice before = notice_;
    notice_ = Decide();
    return notice_ != before;
  }

  const Notice& notice() const { return notice_; }

 private:
  Notice Decide() const {
    Notice notice;
    // the stall said the clock is wrong, so the skew it was measured with
    // stands; with none ever measured there is nothing to say how far off
    if (raised_ && !closed_ && skewMillis_ != 0) {
      notice.prominence = Prominence::Prominent;
      notice.skewMillis = skewMillis_;
    } else if (deviceClockWrong_) {
      notice.prominence = Prominence::Banner;
      notice.skewMillis = skewMillis_;
    }
    return notice;
  }

  bool raised_ = false;
  bool closed_ = false;
  bool deviceClockWrong_ = false;
  int64_t skewMillis_ = 0;
  Notice notice_;
};

// ---- the UI language -----------------------------------------------------------

// The language of a gettext catalog from its header (the translation of ""):
// its "Language:" field, as the localization store writes it ("de", "pt_BR",
// "es_419"). English with no catalog loaded (an empty header) or no field: the
// app's strings are then the English msgids.
inline std::string LanguageOfCatalogHeader(const std::string& header) {
  const std::string field = "Language:";
  size_t at = 0;
  while (at < header.size()) {
    const size_t end = header.find('\n', at);
    const std::string line = header.substr(at, end == std::string::npos ? std::string::npos : end - at);
    if (line.compare(0, field.size(), field) == 0) {
      std::string value = line.substr(field.size());
      const auto space = [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; };
      while (!value.empty() && space(value.front())) value.erase(value.begin());
      while (!value.empty() && space(value.back())) value.pop_back();
      return value.empty() ? std::string("en") : value;
    }
    if (end == std::string::npos) break;
    at = end + 1;
  }
  return "en";
}

// ---- the date and time settings ------------------------------------------------

// The desktop's date and time settings, where they are known, as the command
// that opens them: GNOME Settings' Date & Time ("gnome-control-center
// datetime"; GNOME 46 and later open it as System > Date & Time), KDE Plasma's
// (Plasma 6's "kcmshell6 kcm_clock", else Plasma 5's "kcmshell5 clock") and
// Cinnamon's ("cinnamon-settings calendar"). The first desktop that
// XDG_CURRENT_DESKTOP (a colon-separated list, "ubuntu:GNOME") names, whose
// program `found` on the PATH, wins. Empty anywhere else: the message shows
// and a tap opens nothing.
inline std::vector<std::string> SettingsCommand(const std::string& currentDesktop,
                                                const std::function<bool(const std::string&)>& found) {
  const auto upper = [](std::string name) {
    for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return name;
  };
  const auto has = [&found](const char* program) { return found && found(program); };
  size_t at = 0;
  while (at <= currentDesktop.size()) {
    size_t end = currentDesktop.find(':', at);
    if (end == std::string::npos) end = currentDesktop.size();
    const std::string name = upper(currentDesktop.substr(at, end - at));
    if (name == "GNOME" && has("gnome-control-center")) {
      return {"gnome-control-center", "datetime"};
    }
    if (name == "KDE") {
      if (has("kcmshell6")) return {"kcmshell6", "kcm_clock"};
      if (has("kcmshell5")) return {"kcmshell5", "clock"};
    }
    if ((name == "X-CINNAMON" || name == "CINNAMON") && has("cinnamon-settings")) {
      return {"cinnamon-settings", "calendar"};
    }
    at = end + 1;
  }
  return {};
}

}  // namespace device_clock
}  // namespace urnw
