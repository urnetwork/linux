// What the pages of tuning (B9) decide by themselves. Free of GTK and of the sdk's header, so
// the unit tests reach it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace urnw::sidecar::bot {

// From how many models on a search helps.
inline constexpr int64_t kTuningSearchFrom = 13;
inline bool TuningHasSearch(int64_t models, const std::string& query) {
  return models >= kTuningSearchFrom || !query.empty();
}

// How many lines of the file show before the person asks for the rest: it has a line for
// every run.
inline constexpr size_t kTuningFileLines = 24;
// The file's first lines, the whole of it where it has no more.
inline std::string TuningFileStart(const std::string& text) {
  size_t end = 0;
  for (size_t line = 0; line < kTuningFileLines; ++line) {
    end = text.find('\n', end);
    if (end == std::string::npos) return text;
    ++end;
  }
  return end >= text.size() ? text : text.substr(0, end - 1);
}

// The message as it goes: the core's own where the person wrote none.
inline const std::string& TuningMessage(const std::string& text, const std::string& message) {
  return text.find_first_not_of(" \t\r\n") == std::string::npos ? message : text;
}

// A year, a month and a day of "2026-12-24"; none where it isn't one.
struct TuningDate {
  int year = 0;
  int month = 0;
  int day = 0;
  bool isDay() const { return year > 0; }
};
inline TuningDate TuningDateOf(std::string_view day) {
  if (day.size() != 10 || day[4] != '-' || day[7] != '-') return {};
  const auto number = [&](size_t from, size_t count) {
    int value = 0;
    for (const char c : day.substr(from, count)) {
      if (c < '0' || c > '9') return -1;
      value = value * 10 + (c - '0');
    }
    return value;
  };
  const TuningDate date{number(0, 4), number(5, 2), number(8, 2)};
  if (date.year < 1 || date.month < 1 || date.month > 12 || date.day < 1 || date.day > 31)
    return {};
  return date;
}

// The one act that a model's page has at its foot, and what may stand before it.
enum class TuningAct { None, Stop, GoOn, Use, Start };
struct TuningFoot {
  TuningAct second = TuningAct::None;
  TuningAct first = TuningAct::None;  // the filled one, but for Stop
};
inline TuningFoot TuningFootOf(const std::string& state, bool canGoOn, bool goesOn, bool isUsed,
                               bool canStart) {
  const TuningAct start = canStart ? TuningAct::Start : TuningAct::None;
  if (state == "running") return {TuningAct::None, TuningAct::Stop};
  // a person may start anew instead
  if (state == "paused" && (canGoOn || goesOn)) return {start, TuningAct::GoOn};
  // what it found stands above another try
  if (state == "better" && !isUsed) return {start, TuningAct::Use};
  return {TuningAct::None, start};
}

}  // namespace urnw::sidecar::bot
