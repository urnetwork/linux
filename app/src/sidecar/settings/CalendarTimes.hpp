// When an event of a calendar is, in words: on the Calendars page, and on the card of one
// that an agent proposed. The sdk gives its days in the person's own zone, or as days alone
// where it goes for whole days, which no zone moves.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>

#include <glib.h>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/Page.hpp"

namespace urnw::sidecar::settings {

// "2026-12-26" at noon here, so that no change of the clocks makes it another day.
inline int64_t DayMillis(const std::string& day) {
  std::tm parts{};
  if (std::sscanf(day.c_str(), "%d-%d-%d", &parts.tm_year, &parts.tm_mon, &parts.tm_mday) != 3)
    return 0;
  parts.tm_year -= 1900;
  parts.tm_mon -= 1;
  parts.tm_hour = 12;
  parts.tm_isdst = -1;
  const std::time_t at = std::mktime(&parts);
  return at < 0 ? 0 : static_cast<int64_t>(at) * 1000;
}

inline std::string LocalText(int64_t millis, const char* format) {
  GDateTime* time = g_date_time_new_from_unix_local(millis / 1000);
  if (!time) return {};
  char* text = g_date_time_format(time, format);
  const std::string shown = InOwnDigits(text ? text : "");
  g_free(text);
  g_date_time_unref(time);
  return shown;
}

// The day over its events.
inline std::string DayHeadingText(const std::string& day) {
  const int64_t at = DayMillis(day);
  if (at == 0) return day;
  if (LocalText(at, "%F") == LocalText(g_get_real_time() / 1000, "%F"))
    return T_("burner_today", "Today");
  // in some languages a date begins with its weekday
  const std::string weekday = LocalText(at, "%A");
  const std::string date = DayText(at);
  return date.find(weekday) == std::string::npos ? JoinFacts({weekday, date}) : date;
}

// Its time of the day; with its days where it goes on for more than one.
template <typename Event>
std::string EventTimeText(const Event& event, bool whole) {
  const bool oneDay = event.last_day.empty() || event.last_day == event.day;
  if (event.all_day) {
    const std::string allDay = T_("settings_calendar_all_day", "All day");
    if (oneDay) return whole ? JoinFacts({DayText(DayMillis(event.day)), allDay}) : allDay;
    return JoinFacts(
        {DayText(DayMillis(event.day)) + " – " + DayText(DayMillis(event.last_day)), allDay});
  }
  if (!oneDay) {
    return InOwnDigits(LocalDateTime(event.start_millis / 1000)) + " – " +
           InOwnDigits(LocalDateTime(event.end_millis / 1000));
  }
  const std::string from = LocalText(event.start_millis, "%R");
  const std::string hours =
      event.end_millis > event.start_millis ? from + "–" + LocalText(event.end_millis, "%R") : from;
  return whole ? JoinFacts({DayText(event.start_millis), hours}) : hours;
}

}  // namespace urnw::sidecar::settings
