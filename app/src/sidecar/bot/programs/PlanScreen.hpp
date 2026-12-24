// The plan of a run (T25): its goal, every step it reported with its state, and the goals
// it had before. A step that counts things opens them beside the plan or over it (T27),
// by state, by name, and by where in the list they are. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/RunOpener.hpp"
#include "sidecar/bot/programs/ProgramRows.hpp"

namespace urnw::sidecar::bot {

// A whole list as a strip of cells, each a run of its items in the colour of the one that
// needs a look first. A press shows a cell's items alone, and another press all of them.
class PlanCells : public SizeWatch {
 public:
  // `count` is told how many fit, each wide enough to press.
  PlanCells(std::function<void(int count)> count, std::function<void(int64_t cell)> chosen);
  void Show(const std::vector<urnet::SidecarPlanCell>& cells, int64_t open);
  // Another list: it is told again how many fit.
  void Forget() { fits_ = 0; }
  void Look();

 private:
  const std::function<void(int)> count_;
  const std::function<void(int64_t)> chosen_;
  Gtk::Box& line_;  // GTK's own, so it goes with this
  std::vector<Gtk::ToggleButton*> cells_;
  std::vector<std::string> shown_;
  int64_t open_ = -1;
  int fits_ = 0;
  bool setting_ = false;
};

class PlanScreen final
    : public BotScreen<urnet::SidecarPlanViewController, urnet::SidecarPlanSnapshot> {
 public:
  // The route is PlanRoute's or ProgramPlanRoute's.
  PlanScreen(const ScreenContext& context, BotLinkPtr link);

#ifdef UR_DEVELOPER_SHELL
  using BotScreen::ShowSample;
#endif

 protected:
  void Draw(const urnet::SidecarPlanSnapshot* snapshot) override;
  void OnInner() override { DrawSteps(); }

 private:
  using ItemT = urnet::SidecarPlanItem;

  void MakeItems();
  void DrawNow();
  void DrawSteps();
  void DrawStep(Row& row, const urnet::SidecarPlanStep& step);
  void DrawEarlier();
  void DrawItems();
  void OpenRun();

  const std::string program_;  // "" for a run of this device's own agent
  std::string agent_;
  std::string run_;
  std::optional<urnet::SidecarPlanSnapshot> shown_;  // without its items' rows

  Column content_;
  ReadBox read_{content_, 6};
  Group now_;
  Gtk::Box nowBox_{Gtk::Orientation::VERTICAL, 4};
  Gtk::Label* goal_ = nullptr;
  Gtk::Label* reported_ = nullptr;
  Progress progress_;
  Gtk::Label* words_ = nullptr;
  Gtk::Box activity_{Gtk::Orientation::VERTICAL, 0};
  std::string activityShown_;
  Gtk::Label* waits_ = nullptr;
  NeedsYou* needs_ = nullptr;
  Gtk::Label* noGoal_ = nullptr;
  RowSections steps_;
  Gtk::Label* omitted_ = nullptr;
  Gtk::Label* earlierTitle_ = nullptr;
  KeyedGroup earlier_;

  WindowedList<ItemT> items_;
  Column itemsHead_;
  PlanCells cells_;
  Gtk::Box strip_{Gtk::Orientation::VERTICAL, 0};
  std::string stripShown_;
  Filters* states_ = nullptr;
  Gtk::Label* elsewhere_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  HeadRead itemsRead_;
  std::string step_;  // whose items show

  RunOpener opener_;
};

}  // namespace urnw::sidecar::bot
