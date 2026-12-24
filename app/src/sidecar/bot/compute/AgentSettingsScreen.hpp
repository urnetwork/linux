// Agent settings (T72): what a run takes where nothing else says, and what is read for work
// that is left open. A choice from a list saves at once, with Undo for a while; what spends
// more, removes or revokes is asked first. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class AgentSettingsScreen final : public BotScreen<urnet::SidecarAgentSettingsViewController,
                                                   urnet::SidecarAgentSettingsSnapshot> {
 public:
  AgentSettingsScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarAgentSettingsSnapshot* snapshot) override;

 private:
  using Snapshot = urnet::SidecarAgentSettingsSnapshot;
  void MakeDefaults();
  void MakeLeftOpen();
  void DrawDefaults(const Snapshot& snapshot);
  void DrawDigest(const Snapshot* snapshot);
  void DrawFolders(const Snapshot* snapshot);
  void DrawApprovals(const Snapshot* snapshot);
  void DrawReview(const urnet::SidecarAgentSettingsReview* review);
  void ChooseMinutes(bool longest);
  void ChooseDay();
  void ChooseTime();
  void AddFolder();

  Snapshot shown_;

  MessageCard notice_;
  HeadRead read_;
  Column defaults_;
  Row* instructions_ = nullptr;
  Choice* hedge_ = nullptr;
  Gtk::Label* hedgeUpdate_ = nullptr;
  Choice* busy_ = nullptr;
  Gtk::Label* busyUpdate_ = nullptr;
  Group deadlines_;
  Row* standard_ = nullptr;
  Row* longest_ = nullptr;
  Row* tell_ = nullptr;
  Gtk::Label* deadlineHelp_ = nullptr;

  HeadRead digestRead_;
  Group digest_;
  Row* digestOn_ = nullptr;
  Row* day_ = nullptr;
  Row* time_ = nullptr;

  HeadRead foldersRead_;
  KeyedGroup folders_;
  Group add_;
  Gtk::Label* standingTitle_ = nullptr;
  KeyedGroup approvals_;

  // the one that is asked about now, and its question
  std::string review_;
  std::unique_ptr<LiveSheet> question_;
  std::unique_ptr<Sheet> choosing_;
};

}  // namespace urnw::sidecar::bot
