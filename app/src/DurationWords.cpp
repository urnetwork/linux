// SPDX-License-Identifier: MPL-2.0
#include "DurationWords.hpp"

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#ifdef UR_HAVE_ICU
#include <unicode/ulistformatter.h>
#include <unicode/umachine.h>
#include <unicode/unumberformatter.h>
#include <unicode/ureldatefmt.h>
#include <unicode/ustring.h>
#include <unicode/utypes.h>
#endif

namespace urnw {
namespace duration_words {

#ifdef UR_HAVE_ICU
namespace {

// UTF-16 to UTF-8; "" on failure.
std::string ToUtf8(const UChar* text, int32_t length) {
  UErrorCode status = U_ZERO_ERROR;
  int32_t needed = 0;
  u_strToUTF8(nullptr, 0, &needed, text, length, &status);
  if (status != U_BUFFER_OVERFLOW_ERROR && U_FAILURE(status)) return std::string();
  std::string out(static_cast<size_t>(needed), '\0');
  status = U_ZERO_ERROR;
  u_strToUTF8(out.data(), needed, nullptr, text, length, &status);
  if (U_FAILURE(status)) return std::string();
  return out;
}

struct FormatterClose {
  void operator()(UNumberFormatter* formatter) const { unumf_close(formatter); }
};
struct ResultClose {
  void operator()(UFormattedNumber* result) const { unumf_closeResult(result); }
};
struct RelativeClose {
  void operator()(URelativeDateTimeFormatter* formatter) const { ureldatefmt_close(formatter); }
};
struct ListClose {
  void operator()(UListFormatter* formatter) const { ulistfmt_close(formatter); }
};

// `count` of `unit` (a CLDR duration unit: "year", "month", "day", "hour",
// "minute") in full words, UTF-16; empty on failure.
std::u16string UnitWords(const char* unit, int64_t count, const std::string& language) {
  std::u16string skeleton = u"measure-unit/duration-";
  for (const char* c = unit; *c != '\0'; ++c) skeleton.push_back(static_cast<char16_t>(*c));
  skeleton += u" unit-width-full-name";
  UErrorCode status = U_ZERO_ERROR;
  std::unique_ptr<UNumberFormatter, FormatterClose> formatter(unumf_openForSkeletonAndLocale(
      reinterpret_cast<const UChar*>(skeleton.c_str()), static_cast<int32_t>(skeleton.size()),
      language.c_str(), &status));
  if (U_FAILURE(status) || !formatter) return std::u16string();
  std::unique_ptr<UFormattedNumber, ResultClose> result(unumf_openResult(&status));
  if (U_FAILURE(status) || !result) return std::u16string();
  unumf_formatInt(formatter.get(), count, result.get(), &status);
  if (U_FAILURE(status)) return std::u16string();
  int32_t needed = unumf_resultToString(result.get(), nullptr, 0, &status);
  if (status != U_BUFFER_OVERFLOW_ERROR && U_FAILURE(status)) return std::u16string();
  std::u16string words(static_cast<size_t>(needed), u'\0');
  status = U_ZERO_ERROR;
  unumf_resultToString(result.get(), reinterpret_cast<UChar*>(words.data()), needed, &status);
  if (U_FAILURE(status)) return std::u16string();
  return words;
}

}  // namespace
#endif

std::string Format(const device_clock::Duration& duration, const std::string& language) {
#ifdef UR_HAVE_ICU
  if (duration.Empty() || language.empty()) return std::string();
  std::vector<std::u16string> parts;
  const std::pair<const char*, int64_t> units[] = {{"year", duration.years},
                                                    {"month", duration.months},
                                                    {"day", duration.days},
                                                    {"hour", duration.hours},
                                                    {"minute", duration.minutes}};
  for (const auto& [unit, count] : units) {
    if (count == 0) continue;
    std::u16string words = UnitWords(unit, count, language);
    if (words.empty()) return std::string();
    parts.push_back(std::move(words));
  }
  if (parts.size() == 1) {
    return ToUtf8(reinterpret_cast<const UChar*>(parts[0].data()),
                  static_cast<int32_t>(parts[0].size()));
  }
  UErrorCode status = U_ZERO_ERROR;
  std::unique_ptr<UListFormatter, ListClose> list(
      ulistfmt_openForType(language.c_str(), ULISTFMT_TYPE_UNITS, ULISTFMT_WIDTH_WIDE, &status));
  if (U_FAILURE(status) || !list) return std::string();
  std::vector<const UChar*> strings;
  std::vector<int32_t> lengths;
  for (const std::u16string& part : parts) {
    strings.push_back(reinterpret_cast<const UChar*>(part.data()));
    lengths.push_back(static_cast<int32_t>(part.size()));
  }
  const int32_t count = static_cast<int32_t>(parts.size());
  int32_t needed = ulistfmt_format(list.get(), strings.data(), lengths.data(), count, nullptr, 0,
                                   &status);
  if (status != U_BUFFER_OVERFLOW_ERROR && U_FAILURE(status)) return std::string();
  std::u16string joined(static_cast<size_t>(needed), u'\0');
  status = U_ZERO_ERROR;
  ulistfmt_format(list.get(), strings.data(), lengths.data(), count,
                  reinterpret_cast<UChar*>(joined.data()), needed, &status);
  if (U_FAILURE(status)) return std::string();
  return ToUtf8(reinterpret_cast<const UChar*>(joined.data()), static_cast<int32_t>(joined.size()));
#else
  (void)duration;
  (void)language;
  return std::string();
#endif
}

std::string InDays(int64_t days, const std::string& language) {
#ifdef UR_HAVE_ICU
  if (days <= 0 || language.empty()) return std::string();
  UErrorCode status = U_ZERO_ERROR;
  std::unique_ptr<URelativeDateTimeFormatter, RelativeClose> formatter(
      ureldatefmt_open(language.c_str(), nullptr, UDAT_STYLE_LONG,
                       UDISPCTX_CAPITALIZATION_FOR_MIDDLE_OF_SENTENCE, &status));
  if (U_FAILURE(status) || !formatter) return std::string();
  const int32_t needed =
      ureldatefmt_formatNumeric(formatter.get(), static_cast<double>(days), UDAT_REL_UNIT_DAY,
                                nullptr, 0, &status);
  if (status != U_BUFFER_OVERFLOW_ERROR && U_FAILURE(status)) return std::string();
  std::u16string words(static_cast<size_t>(needed), u'\0');
  status = U_ZERO_ERROR;
  ureldatefmt_formatNumeric(formatter.get(), static_cast<double>(days), UDAT_REL_UNIT_DAY,
                            reinterpret_cast<UChar*>(words.data()), needed, &status);
  if (U_FAILURE(status)) return std::string();
  return ToUtf8(reinterpret_cast<const UChar*>(words.data()), needed);
#else
  (void)days;
  (void)language;
  return std::string();
#endif
}

}  // namespace duration_words
}  // namespace urnw
