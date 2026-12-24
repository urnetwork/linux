// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ScheduleParts.hpp"

#include <algorithm>
#include <cstdio>
#include <set>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

// as the sdk names them, in the order shown
constexpr const char* kDays[] = {"mon", "tue", "wed", "thu", "fri", "sat", "sun"};

std::string Written(const Glib::DateTime& at, const char* form) { return at.format(form); }

// Its short name in the person's language. The first of January 2024 was a Monday.
std::string DayWord(int index) {
  return Written(Glib::DateTime::create_utc(2024, 1, 1 + index, 12, 0, 0), "%a");
}

std::vector<Option> Lengths(const std::vector<int64_t>& choices,
                            std::string (*words)(int64_t length)) {
  std::vector<Option> options;
  for (const int64_t choice : choices) options.push_back({std::to_string(choice), words(choice)});
  return options;
}

int64_t LengthOf(const std::string& id) { return std::strtoll(id.c_str(), nullptr, 10); }

}  // namespace

std::string DayTimeText(int64_t hour, int64_t minute) {
  return Written(Glib::DateTime::create_utc(2024, 1, 1, static_cast<int>(hour),
                                            static_cast<int>(minute), 0),
                 "%R");
}

std::string PlainDayText(const std::string& day) {
  int year = 0;
  int month = 0;
  int at = 0;
  if (std::sscanf(day.c_str(), "%4d-%2d-%2d", &year, &month, &at) != 3) return {};
  if (!g_date_valid_dmy(static_cast<GDateDay>(at), static_cast<GDateMonth>(month),
                        static_cast<GDateYear>(year)))
    return {};
  return LocalDate(Glib::DateTime::create_local(year, month, at, 12, 0, 0).to_unix());
}

std::string EveryHoursText(int64_t hours) {
  return Format(TN_("programs_every_hours", "Every hour", "Every {} hours",
                    static_cast<unsigned long>(hours)),
                CountText(hours));
}

std::string MinutesText(int64_t minutes) { return WaitText(minutes * 60'000); }

std::string ScheduleWords(const urnet::SidecarProgramScheduleForm& when) {
  const std::string at = DayTimeText(when.hour, when.minute);
  std::string first;
  if (when.every == urnet::SidecarScheduleDaily) {
    first = Format(T_("programs_daily_at", "Daily at {}"), at);
  } else if (when.every == urnet::SidecarScheduleWeekly) {
    const auto& chosen = ValuesOf(when.days);
    std::vector<std::string> days;
    for (int i = 0; i < 7; ++i) {
      if (std::find(chosen.begin(), chosen.end(), kDays[i]) != chosen.end())
        days.push_back(DayWord(i));
    }
    first = Format(T_("programs_weekly_at", "{0} at {1}"), NamesText(days), at);
  } else if (when.every == urnet::SidecarScheduleHourly) {
    first = EveryHoursText(when.hours);
  } else if (when.every == urnet::SidecarScheduleOnce) {
    const std::string day = PlainDayText(when.date);
    first = Format(T_("programs_once_at", "Once, {0} at {1}"),
                   day.empty() ? Within(when.date) : day, at);
  } else {
    first = T_("programs_time_other", "Another time, set elsewhere. Pick one above to replace it.");
  }
  std::string due;
  if (when.has_due && when.every == urnet::SidecarScheduleHourly) {
    due = Format(T_("programs_due_after", "Due {} after it starts"), MinutesText(when.due_minutes));
  } else if (when.has_due) {
    due = Format(T_("bot_deadline_due", "Due {}"), DayTimeText(when.due_hour, when.due_minute));
  }
  return JoinFacts({first, due});
}

// ---- the rows ----------------------------------------------------------------------------

WhenRows::WhenRows(Gtk::Widget& over, Acts acts)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), over_(over), acts_(std::move(acts)) {
  weekdays_ = Gtk::make_managed<Filters>(T_("programs_day", "Day"), [this](const std::string& day) {
    acts_.day(day, std::find(days_.begin(), days_.end(), day) == days_.end());
  });
  append(*weekdays_);
  append(rows_);
}

void WhenRows::Show(const urnet::SidecarProgramScheduleForm& form) {
  every_ = form.every;
  day_ = form.date;
  days_ = ValuesOf(form.days);
  hourChoices_ = ValuesOf(form.hour_choices);
  dueChoices_ = ValuesOf(form.due_choices);
  hour_ = form.hour;
  minute_ = form.minute;
  dueHour_ = form.due_hour;
  dueMinute_ = form.due_minute;
  hours_ = form.hours;
  dueMinutes_ = form.due_minutes;

  const bool weekly = every_ == urnet::SidecarScheduleWeekly;
  const bool hourly = every_ == urnet::SidecarScheduleHourly;
  weekdays_->set_visible(weekly);
  if (weekly) {
    std::vector<Option> options;
    for (int i = 0; i < 7; ++i) options.push_back({kDays[i], DayWord(i)});
    weekdays_->Show(options, std::set<std::string>(days_.begin(), days_.end()));
  }
  std::vector<std::string> keys;
  if (every_.empty()) {
    keys.push_back("other");
  } else if (hourly) {
    keys.push_back("hours");
  } else {
    if (every_ == urnet::SidecarScheduleOnce) keys.push_back("date");
    keys.push_back("time");
  }
  if (acts_.hasDue && !every_.empty()) {
    keys.push_back("due");
    if (form.has_due) keys.push_back(hourly ? "within" : "by");
  }
  rows_.Show(keys, [&](Row& row, size_t index) {
    const std::string& key = keys[index];
    if (key == "other") {
      // a time that these can't show: one of the four above replaces it
      row.ShowWhole();
      row.SetTitle(
          T_("programs_time_other", "Another time, set elsewhere. Pick one above to replace it."));
    } else if (key == "hours") {
      row.SetTitle(T_("programs_hourly", "Hourly"));
      row.SetGo(EveryHoursText(hours_));
      row.OnPress([this] { OpenHours(); });
    } else if (key == "date") {
      const std::string day = PlainDayText(day_);
      row.SetTitle(T_("programs_date", "Date"));
      row.SetGo(day.empty() ? std::string(T_("none", "None")) : day);
      row.OnPress([this] { OpenDate(); });
    } else if (key == "time") {
      row.SetTitle(T_("programs_time", "Time"));
      row.SetGo(DayTimeText(hour_, minute_));
      row.OnPress([this] { OpenTime(false); });
    } else if (key == "due") {
      row.SetTitle(T_("programs_due", "Has a time it is due"));
      row.SetSwitch(form.has_due, [this](bool on) { acts_.hasDue(on); });
    } else if (key == "within") {
      row.SetTitle(T_("programs_due_within", "Due after it starts"));
      row.SetGo(MinutesText(dueMinutes_));
      row.OnPress([this] { OpenDueMinutes(); });
    } else {
      row.SetTitle(T_("programs_due_by", "Due by"));
      row.SetGo(DayTimeText(dueHour_, dueMinute_));
      row.OnPress([this] { OpenTime(true); });
    }
  });
}

void WhenRows::OpenTime(bool due) {
  sheet_ = std::make_unique<TimeSheet>(
      over_, due ? T_("programs_due_by", "Due by") : T_("programs_time", "Time"),
      due ? dueHour_ : hour_, due ? dueMinute_ : minute_, due ? acts_.dueTime : acts_.time);
  sheet_->present();
}

void WhenRows::OpenDate() {
  sheet_ = std::make_unique<DaySheet>(over_, day_, acts_.date);
  sheet_->present();
}

void WhenRows::OpenHours() {
  sheet_ = std::make_unique<PickSheet>(
      over_, T_("programs_hourly", "Hourly"), Lengths(hourChoices_, EveryHoursText),
      std::to_string(hours_), [this](const std::string& id) { acts_.hours(LengthOf(id)); });
  sheet_->present();
}

void WhenRows::OpenDueMinutes() {
  sheet_ = std::make_unique<PickSheet>(
      over_, T_("programs_due_within", "Due after it starts"), Lengths(dueChoices_, MinutesText),
      std::to_string(dueMinutes_),
      [this](const std::string& id) { acts_.dueMinutes(LengthOf(id)); });
  sheet_->present();
}

}  // namespace urnw::sidecar::bot
