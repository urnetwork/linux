// When a program runs, in words and as rows to change it: the days, the time, the hours
// and what it is due by (T18), and a template's schedule, which has no more than those
// (T51). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/programs/FormParts.hpp"

namespace urnet {
struct SidecarProgramScheduleForm;
}

namespace urnw::sidecar::bot {

// A time of day, and a day given as "2026-12-31": "" where that is none.
std::string DayTimeText(int64_t hour, int64_t minute);
std::string PlainDayText(const std::string& day);
// "Every 6 hours", and how long some minutes are.
std::string EveryHoursText(int64_t hours);
std::string MinutesText(int64_t minutes);
// "Mon, Wed at 23:55 · Due 00:20", in its own zone, which stands beside it.
std::string ScheduleWords(const urnet::SidecarProgramScheduleForm& when);

// The rows of when it runs, on one card, each opening a sheet over `over`.
class WhenRows : public Gtk::Box {
 public:
  struct Acts {
    std::function<void(const std::string& day, bool on)> day;
    std::function<void(int64_t hour, int64_t minute)> time;
    std::function<void(int64_t hours)> hours;
    // nothing for a template's, which has neither
    std::function<void(const std::string& day)> date;
    std::function<void(bool on)> hasDue;
    std::function<void(int64_t hour, int64_t minute)> dueTime;
    std::function<void(int64_t minutes)> dueMinutes;
  };
  WhenRows(Gtk::Widget& over, Acts acts);
  void Show(const urnet::SidecarProgramScheduleForm& form);

 private:
  void OpenTime(bool due);
  void OpenDate();
  void OpenHours();
  void OpenDueMinutes();

  Gtk::Widget& over_;
  const Acts acts_;
  std::string every_;
  std::string day_;
  std::vector<std::string> days_;
  std::vector<int64_t> hourChoices_;
  std::vector<int64_t> dueChoices_;
  int64_t hour_ = 0;
  int64_t minute_ = 0;
  int64_t dueHour_ = 0;
  int64_t dueMinute_ = 0;
  int64_t hours_ = 0;
  int64_t dueMinutes_ = 0;
  Filters* weekdays_ = nullptr;
  KeyedGroup rows_;
  std::unique_ptr<LiveSheet> sheet_;
};

}  // namespace urnw::sidecar::bot
