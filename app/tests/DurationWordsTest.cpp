// The device clock message's duration in full words in the UI language
// (DurationWords.hpp), against ICU itself: each nonzero unit, largest first,
// in the language's own unit names, plural forms and list pattern, as the
// other apps' platform formatters write it ("8 hours", "1 hour, 12 minutes").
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

std::string Words(int64_t skewMillis, const std::string& language) {
  return Format(dc::DurationFor(skewMillis), language);
}

}  // namespace

UR_TEST(DurationWords_EnglishInFullWords) {
  EXPECT_TEXT(std::string("8 hours"), Words(8 * kHour, "en"));
  EXPECT_TEXT(std::string("1 hour, 12 minutes"), Words(72 * kMinute, "en"));
  EXPECT_TEXT(std::string("5 minutes"), Words(-5 * kMinute, "en"));
  EXPECT_TEXT(std::string("1 minute"), Words(kMinute, "en"));
  EXPECT_TEXT(std::string("1 day"), Words(-24 * kHour, "en"));
  EXPECT_TEXT(std::string("2 days, 3 hours, 5 minutes"), Words(51 * kHour + 5 * kMinute, "en"));
  // rounded to the minute: zero units are left out
  EXPECT_TEXT(std::string("2 hours"), Words(2 * kHour + 20 * 1000, "en"));
}

// In the catalog's language, with its plural forms and its own list pattern.
UR_TEST(DurationWords_InTheUiLanguage) {
  EXPECT_TEXT(std::string("1 Stunde, 12 Minuten"), Words(72 * kMinute, "de"));
  EXPECT_TEXT(std::string("2 Tage, 3 Stunden und 5 Minuten"),
               Words(51 * kHour + 5 * kMinute, "de"));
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
}
