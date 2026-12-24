// A program's schedule, new or as it is (T18): when it runs and where, what a run may use
// and reach, and what it may spend. Then all of what the approval would allow, on a page
// of its own, before it is asked for. A change of the form gives that page up. GTK main
// loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/ReviewPanel.hpp"
#include "sidecar/bot/programs/ScheduleParts.hpp"

namespace urnw::sidecar::bot {

// The names of one kind that a run may use or reach, each added and removed at once.
class ReachSheet : public LiveSheet {
 public:
  struct Acts {
    std::function<void(const std::string& name)> add;
    std::function<void(const std::string& name)> remove;
  };
  ReachSheet(Gtk::Widget& over, const Glib::ustring& title, Acts acts, std::function<void()> left);
  // `bad`: the last name wasn't one.
  void Show(const std::vector<std::string>& names, bool bad);

 private:
  void Add();

  const Acts acts_;
  FormField field_;
  Gtk::Button* add_ = nullptr;
  KeyedGroup names_;
  std::string asked_;  // the name on its way
};

// One branch that a run may finish, and how it goes out.
class FinishSheet : public LiveSheet {
 public:
  FinishSheet(Gtk::Widget& over, std::function<void(const urnet::SidecarProgramFinish&)> add,
              std::function<void()> left);
  void Show(bool bad);

 private:
  urnet::SidecarProgramFinish finish_;
  FailedLine bad_;
};

class ScheduleScreen final : public BotScreen<urnet::SidecarProgramScheduleViewController,
                                              urnet::SidecarProgramScheduleSnapshot> {
 public:
  ScheduleScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarProgramScheduleSnapshot* snapshot) override;

 private:
  void MakeForm();
  void DrawForm();
  void DrawReach();
  void DrawTerms();
  void OpenLengths(bool pause);
  void OpenReach(const char* kind, const char* title);
  const std::vector<std::string>& Names(const std::string& kind) const;

  std::optional<urnet::SidecarProgramScheduleSnapshot> shown_;

  Column form_;
  ReadBox read_{form_, 6};
  Gtk::Label* unread_ = nullptr;
  Choice* every_ = nullptr;
  WhenRows* when_ = nullptr;
  KeyedGroup more_;
  KeyedGroup runners_;
  KeyedGroup reach_;
  FormField* runBudget_ = nullptr;
  FormField* monthBudget_ = nullptr;
  Gtk::Label* needs_ = nullptr;
  std::unique_ptr<PickSheet> lengths_;
  std::unique_ptr<ReachSheet> reachSheet_;
  std::string reachKind_;
  std::unique_ptr<FinishSheet> finishSheet_;
  size_t finishes_ = 0;  // as that sheet opened

  Column first_;
  ReviewAsks asks_;
  Column terms_;
  std::string termsShown_;
  Choice* cheapest_ = nullptr;
  ReviewFoot foot_;
  Foot done_;
  Gtk::Box feet_{Gtk::Orientation::VERTICAL, 0};
};

}  // namespace urnw::sidecar::bot
