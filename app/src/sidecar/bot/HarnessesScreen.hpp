// Where the member's agents can run (T2): this device, their other devices and their
// enclaves, one line each with how many agents it has and how it stands; the agents of
// one in a sheet; this device's key; and a new one in the cloud (T3). GTK main loop
// only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/PlanSheet.hpp"
#include "sidecar/bot/compute/Plans.hpp"

namespace urnw::sidecar::bot {

class HarnessesScreen final
    : public BotScreen<urnet::SidecarHarnessesViewController, urnet::SidecarHarnessesSnapshot> {
 public:
  HarnessesScreen(const ScreenContext& context, BotLinkPtr link);
  ~HarnessesScreen() override;

#ifdef UR_DEVELOPER_SHELL
  // The page of a preview, with the agents of a harness or the sheet that creates one.
  struct Sample {
    std::optional<urnet::SidecarHarnessesSnapshot> page;
    std::optional<urnet::SidecarComputePlansSnapshot> plans;
    std::string open;  // a harness's key
  };
  void ShowSample(const Sample& sample);
#endif

 protected:
  void Draw(const urnet::SidecarHarnessesSnapshot* snapshot) override;

 private:
  using RowT = urnet::SidecarHarnessRow;

  void DrawRow(Row& row, const RowT& value);
  void DrawHere(const urnet::SidecarHarnessesSnapshot* snapshot);
  void DrawKey();
  void DrawAgents();
  void DrawAgentsLater();
  void ShowCreate(bool can);

  Plans* const plans_;  // the link's; a new harness in the cloud (T3) is their sheet
  sigc::connection plansChanged_;

  WindowedList<RowT> rows_;
  Column head_;
  Row* here_ = nullptr;
  Row* key_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  Filters* counts_ = nullptr;
  std::string filter_;
  std::string query_;
  MessageCard denied_;  // why none of the person's devices can be opened
  MessageCard none_;
  Gtk::Label* hint_ = nullptr;
  HeadRead read_;

  // the harness whose agents are open, "" for none
  std::string open_;
  std::string asked_;  // the harness that the page was opened at
  std::unique_ptr<LiveSheet> agentsSheet_;
  KeyedGroup* agents_ = nullptr;

  urnet::SidecarHarnessKey ssh_;
  std::unique_ptr<LiveSheet> keySheet_;

#ifdef UR_DEVELOPER_SHELL
  std::unique_ptr<PlanSheet> sampleSheet_;
#endif
};

}  // namespace urnw::sidecar::bot
