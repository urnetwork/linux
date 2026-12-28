// What the pages of a program share for entering something and for showing it whole: a
// named line to type in, one of a few, a day, a time of day, and lines put in and taken
// out (T15 to T18, T50, T51). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/DiffLines.hpp"
#include "sidecar/Screen.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/RunSheets.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// A name over a line to type in, and why what is typed can't be used under it. What is
// typed is the person's from its first letter on: what a controller makes of it never
// moves the cursor.
class FormField : public Gtk::Box {
 public:
  FormField(const Glib::ustring& name, std::function<void(const std::string&)> changed);
  // Heard only until the person types.
  void Set(const std::string& value);
  void SetWhy(const Glib::ustring& why) { why_.Show(why); }  // "" for nothing wrong
  std::string text() const { return entry_.get_text(); }
  // Empty again, for the next one.
  void Clear();
  // Enter in the line.
  std::function<void()> onEnter;

 private:
  Gtk::Entry entry_;
  FailedLine why_;
  bool typed_ = false;
  bool setting_ = false;
};

// One of a few, taken at the press.
class PickSheet : public LiveSheet {
 public:
  PickSheet(Gtk::Widget& over, const Glib::ustring& title, const std::vector<Option>& options,
            const std::string& chosen, std::function<void(const std::string& id)> picked);
};

// One of the person's own repositories, by its name, while its list is still read too.
class RepositorySheet : public LiveSheet {
 public:
  struct Acts {
    std::function<void(const std::string& key)> picked;
    std::function<void()> retry;
  };
  RepositorySheet(Gtk::Widget& over, Acts acts);
  void Show(const urnet::SidecarTemplateForm& form);

 private:
  const Acts acts_;
  KeyedGroup rows_;
  ReadBox read_{rows_, 3};
};

// A day of the calendar, "2026-12-31", in no zone.
class DaySheet : public LiveSheet {
 public:
  DaySheet(Gtk::Widget& over, const std::string& day,
           std::function<void(const std::string& day)> picked);

 private:
  Gtk::Calendar calendar_;
};

class TimeSheet : public LiveSheet {
 public:
  TimeSheet(Gtk::Widget& over, const Glib::ustring& title, int64_t hour, int64_t minute,
            std::function<void(int64_t hour, int64_t minute)> picked);

 private:
  TimeOfDay time_;
};

// A row that says one thing whole: a value stands at its end while both fit.
Row* AddRow(Group& card, const std::string& title, const std::string& note = {},
            const std::string& value = {});

// True the first time a keyed row is drawn. Its button is made then and not again, or the
// new one would take the focus away.
bool FirstDrawn(Row& row);

// One file of a change, whole, once its controller has read it.
class DiffSheet : public LiveSheet {
 public:
  DiffSheet(Gtk::Widget& over, const std::string& path, std::function<void()> left);
  void ShowLoading();
  // In place of its lines: why there are none.
  void ShowNote(const std::string& note);
  void ShowLines(int64_t added, int64_t removed, const std::vector<urnet::SidecarDiffLine>& lines);

 private:
  void Clear();

  Gtk::Box text_{Gtk::Orientation::VERTICAL, 8};
};

}  // namespace urnw::sidecar::bot
