// What makes an agent better (T31): a stronger model beside its own (T28), memory (T30),
// and what always runs. Of the agent of an open session, or of all that have none of
// their own. A program's are on its own page (T14). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <string>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/programs/ReviewPanel.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class AmplifiersScreen final
    : public BotScreen<urnet::SidecarMentorViewController, urnet::SidecarMentorSnapshot> {
 public:
  // The route names the agent by its id, or none for the default.
  AmplifiersScreen(const ScreenContext& context, BotLinkPtr link);
#ifdef UR_DEVELOPER_SHELL
  void ShowSampleMemory(const urnet::SidecarMemorySnapshot& memory) { DrawMemory(&memory); }
#endif

 protected:
  void Draw(const urnet::SidecarMentorSnapshot* snapshot) override;

 private:
  void DrawMentor(const urnet::SidecarMentorSnapshot& snapshot);
  void DrawTerms(const urnet::SidecarMentorSnapshot& snapshot);
  void DrawMemory(const urnet::SidecarMemorySnapshot* snapshot);
  void PickMentor();
  void Choose(const std::string& model);

  HeadRead read_;
  KeyedGroup mentor_;
  MessageCard mentorProblem_;
  Row* remembers_ = nullptr;
  MessageCard memoryProblem_;
  ControllerHolder<urnet::SidecarMemoryViewController, urnet::SidecarMemorySnapshot>* held_ =
      nullptr;
  int64_t revision_ = 0;  // of what the choice is made on

  // what a mentor's provider would see, accepted before it is added
  std::unique_ptr<LiveSheet> terms_;
  KeyedGroup* termRows_ = nullptr;
  ReviewAsks* asks_ = nullptr;
  ReviewFoot* foot_ = nullptr;
  std::string asked_;  // the model that the terms are of
};

}  // namespace urnw::sidecar::bot
