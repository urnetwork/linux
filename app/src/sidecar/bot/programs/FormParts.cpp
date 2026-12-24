// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/FormParts.hpp"

#include <cstdio>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {

FormField::FormField(const Glib::ustring& name, std::function<void(const std::string&)> changed)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 4) {
  append(*MakeWords(name, "ur-sc-detail"));
  entry_.add_css_class("ur-input");
  kit::SetAccessibleLabel(entry_, name);
  entry_.signal_changed().connect([this, changed = std::move(changed)] {
    if (setting_) return;
    typed_ = true;
    if (changed) changed(entry_.get_text());
  });
  entry_.signal_activate().connect([this] {
    if (onEnter) onEnter();
  });
  append(entry_);
  append(why_);
}

void FormField::Set(const std::string& value) {
  if (typed_ || value == entry_.get_text().raw()) return;
  setting_ = true;
  entry_.set_text(value);
  setting_ = false;
}

void FormField::Clear() {
  setting_ = true;
  entry_.set_text("");
  setting_ = false;
  typed_ = false;
}

// ---- one of a few ----------------------------------------------------------------------

PickSheet::PickSheet(Gtk::Widget& over, const Glib::ustring& title,
                     const std::vector<Option>& options, const std::string& chosen,
                     std::function<void(const std::string&)> picked)
    : LiveSheet(over, title, [] {}) {
  auto* card = Gtk::make_managed<Group>();
  for (const Option& option : options) {
    auto* row = Gtk::make_managed<Row>(option.label);
    row->ShowWhole();
    row->SetChoice(option.id == chosen);
    row->OnPress([this, picked, id = option.id] {
      Finish();
      picked(id);
    });
    card->Add(*row);
  }
  column().append(*card);
}

DaySheet::DaySheet(Gtk::Widget& over, const std::string& day,
                   std::function<void(const std::string&)> picked)
    : LiveSheet(over, T_("programs_date", "Date"), [] {}) {
  int year = 0;
  int month = 0;
  int at = 0;
  if (std::sscanf(day.c_str(), "%4d-%2d-%2d", &year, &month, &at) == 3 &&
      g_date_valid_dmy(static_cast<GDateDay>(at), static_cast<GDateMonth>(month),
                       static_cast<GDateYear>(year))) {
    calendar_.select_day(Glib::DateTime::create_local(year, month, at, 12, 0, 0));
  }
  kit::SetAccessibleLabel(calendar_, T_("programs_date", "Date"));
  calendar_.add_css_class("ur-bot-day");
  column().append(calendar_);
  SetFoot({T_("done", "Done"), [this, picked = std::move(picked)] {
             const auto chosen = calendar_.get_date();
             char text[16];
             std::snprintf(text, sizeof text, "%04d-%02d-%02d", chosen.get_year(),
                           chosen.get_month(), chosen.get_day_of_month());
             Finish();
             picked(text);
           }});
}

TimeSheet::TimeSheet(Gtk::Widget& over, const Glib::ustring& title, int64_t hour, int64_t minute,
                     std::function<void(int64_t, int64_t)> picked)
    : LiveSheet(over, title, [] {}), time_(title) {
  time_.Set(static_cast<int>(hour), static_cast<int>(minute));
  column().append(time_);
  SetFoot({T_("done", "Done"), [this, picked = std::move(picked)] {
             Finish();
             picked(time_.hour(), time_.minute());
           }});
}

// ---- shown whole -------------------------------------------------------------------------

Row* AddRow(Group& card, const std::string& title, const std::string& note,
            const std::string& value) {
  auto* row = Gtk::make_managed<Row>(title);
  row->ShowWhole();
  row->SetNoteLines(-1);
  row->SetNote(note);
  if (!value.empty()) row->SetValue(value);
  card.Add(*row);
  return row;
}

bool FirstDrawn(Row& row) {
  constexpr const char* kDrawn = "ur-bot-drawn";
  if (row.has_css_class(kDrawn)) return false;
  row.add_css_class(kDrawn);
  return true;
}

Gtk::Widget* MakeDiff(const std::vector<urnet::SidecarDiffLine>& lines, const std::string& added,
                      const std::string& removed) {
  const std::string in = added.empty() ? std::string(T_("programs_diff_added", "Added")) : added;
  const std::string out =
      removed.empty() ? std::string(T_("programs_diff_removed", "Removed")) : removed;
  auto* all = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  // lines of code read from the left in every language
  all->set_direction(Gtk::TextDirection::LTR);
  for (const auto& line : lines) {
    const bool isIn = line.kind == urnet::SidecarDiffAdded;
    const bool isOut = line.kind == urnet::SidecarDiffRemoved;
    if (line.kind == urnet::SidecarDiffFold) {
      auto* same = MakeWords(Format(TN_("programs_diff_same", "{} line the same",
                                        "{} lines the same", static_cast<unsigned long>(line.count)),
                                    CountText(line.count)),
                             "ur-sc-code");
      same->add_css_class("ur-bot-muted");
      all->append(*same);
      continue;
    }
    auto* shown = MakeOutside((isIn ? "+ " : isOut ? "\u2212 " : "  ") + line.text, "ur-sc-code");
    if (isIn || isOut) {
      shown->add_css_class(isIn ? "ur-bot-added" : "ur-bot-removed");
      kit::SetAccessibleLabel(*shown, (isIn ? in : out) + ": " + Shown(line.text));
    }
    all->append(*shown);
  }
  return all;
}

// ---- a file of a change ---------------------------------------------------------------

DiffSheet::DiffSheet(Gtk::Widget& over, const std::string& path, std::function<void()> left)
    : LiveSheet(over, Shown(path), std::move(left)) {
  column().append(text_);
}

void DiffSheet::Clear() {
  while (auto* child = text_.get_first_child()) text_.remove(*child);
}

void DiffSheet::ShowLoading() {
  Clear();
  text_.append(*MakeSkeletonRows(4));
}

void DiffSheet::ShowNote(const std::string& note) {
  Clear();
  text_.append(*MakeNote(note));
}

void DiffSheet::ShowLines(int64_t added, int64_t removed,
                          const std::vector<urnet::SidecarDiffLine>& lines) {
  Clear();
  text_.append(*MakeNote("+" + CountText(added) + " \u2212" + CountText(removed)));
  text_.append(*MakeDiff(lines));
}

}  // namespace urnw::sidecar::bot
