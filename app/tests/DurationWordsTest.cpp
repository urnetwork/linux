// The device clock message's duration in full words in the UI language
// (DurationWords.hpp), against ICU itself: the two largest units that are not
// zero (DeviceClock.hpp MessageDuration; owner 2026-12-19), largest first, in
// the language's own unit names, plural forms and list pattern, as the other
// apps' platform formatters write it ("8 hours", "1 hour, 12 minutes", "55
// years, 11 months").
//
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <string>

#include "DeviceClock.hpp"
#include "DurationWords.hpp"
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

namespace dc = urnw::device_clock;
using urnw::duration_words::Format;

namespace {

constexpr int64_t kMinute = 60 * 1000;
constexpr int64_t kHour = 60 * kMinute;
// 2026-12-21T12:00Z, as the computer's own clock reads it
constexpr int64_t kNow = 1797854400000;

std::string Words(int64_t skewMillis, const std::string& language) {
  return Format(dc::MessageDuration(skewMillis, kNow), language);
}

dc::Duration DurationOf(int64_t years, int64_t months, int64_t days, int64_t hours,
                        int64_t minutes) {
  dc::Duration d;
  d.years = years;
  d.months = months;
  d.days = days;
  d.hours = hours;
  d.minutes = minutes;
  return d;
}

}  // namespace

UR_TEST(DurationWords_EnglishInFullWords) {
  EXPECT_TEXT(std::string("8 hours"), Words(8 * kHour, "en"));
  EXPECT_TEXT(std::string("1 hour, 12 minutes"), Words(72 * kMinute, "en"));
  EXPECT_TEXT(std::string("5 minutes"), Words(-5 * kMinute, "en"));
  EXPECT_TEXT(std::string("1 minute"), Words(kMinute, "en"));
  EXPECT_TEXT(std::string("1 day"), Words(-24 * kHour, "en"));
  // at most the two largest units: the minutes go
  EXPECT_TEXT(std::string("2 days, 3 hours"), Words(51 * kHour + 5 * kMinute, "en"));
  // rounded to the minute: zero units are left out
  EXPECT_TEXT(std::string("2 hours"), Words(2 * kHour + 20 * 1000, "en"));
  // years and months, as the calendar counts them: a clock reset to the epoch
  EXPECT_TEXT(std::string("56 years, 11 months"), Format(dc::MessageDuration(-kNow, 0), "en"));
  EXPECT_TEXT(std::string("55 years, 11 months"), Format(DurationOf(55, 11, 0, 0, 0), "en"));
  // the units left out are dropped, never rounded up into the ones named: the
  // epoch on URnetwork's 2025-12-31 23:59 is 55 years, 11 months and 30 days
  // and more, and 1 day, 23 hours and 45 minutes keeps its 23 hours
  EXPECT_TEXT(std::string("55 years, 11 months"),
              Format(dc::MessageDuration(-1767225540000, 0), "en"));
  EXPECT_TEXT(std::string("1 day, 23 hours"), Words(47 * kHour + 45 * kMinute, "en"));
  EXPECT_TEXT(std::string("1 year"), Format(DurationOf(1, 0, 0, 0, 0), "en"));
  EXPECT_TEXT(std::string("1 month, 3 days"), Format(DurationOf(0, 1, 3, 0, 0), "en"));
}

// In the catalog's language, with its plural forms and its own list pattern.
UR_TEST(DurationWords_InTheUiLanguage) {
  EXPECT_TEXT(std::string("1 Stunde, 12 Minuten"), Words(72 * kMinute, "de"));
  EXPECT_TEXT(std::string("2 Tage, 3 Stunden"), Words(51 * kHour + 5 * kMinute, "de"));
  // every unit the formatter is given, in the list pattern for three
  EXPECT_TEXT(std::string("2 Tage, 3 Stunden und 5 Minuten"),
              Format(DurationOf(0, 0, 2, 3, 5), "de"));
  EXPECT_TEXT(std::string("55 Jahre, 11 Monate"), Format(DurationOf(55, 11, 0, 0, 0), "de"));
  EXPECT_TEXT(std::string("8 часов"), Words(8 * kHour, "ru"));
  EXPECT_TEXT(std::string("1 час 12 минут"), Words(72 * kMinute, "ru"));
  EXPECT_TEXT(std::string("1 hora e 12 minutos"), Words(72 * kMinute, "pt_BR"));
  EXPECT_TEXT(std::string("1 hora y 12 minutos"), Words(72 * kMinute, "es_419"));
  EXPECT_TEXT(std::string("8 godzin"), Words(8 * kHour, "pl"));
  // every catalog's language says something, never the English
  for (const char* language :
       {"ar", "cs", "de", "el", "es", "es_419", "es_MX", "fa", "fr", "he", "hi", "id", "it", "ja",
        "ko", "nl", "pl", "pt", "pt_BR", "pt_PT", "ru", "sv", "sw", "th", "tr", "uk", "vi", "zh_CN",
        "zh_HK"}) {
    const std::string words = Words(72 * kMinute, language);
    UR_EXPECT_TRUE_MSG(language, !words.empty());
    UR_EXPECT_TRUE_MSG(language, words != "1 hour, 12 minutes");
  }
}

// Nothing to say: no words, and the caller keeps its compact form.
UR_TEST(DurationWords_EmptyForNothing) {
  EXPECT_TEXT(std::string(), Words(0, "en"));
  EXPECT_TEXT(std::string(), Words(10 * 1000, "en"));
  EXPECT_TEXT(std::string(), Words(8 * kHour, ""));
  EXPECT_TEXT(std::string(), Format(dc::Duration{}, "en"));
}

// A time to come, for what ends by itself.
UR_TEST(DurationWords_InSoManyDays) {
  using urnw::duration_words::InDays;
  EXPECT_TEXT(std::string("in 3 days"), InDays(3, "en"));
  EXPECT_TEXT(std::string("in 1 day"), InDays(1, "en"));
  EXPECT_TEXT(std::string("in 3 Tagen"), InDays(3, "de"));
  EXPECT_TEXT(std::string(), InDays(0, "en"));
  EXPECT_TEXT(std::string(), InDays(3, ""));
}
