// A machine in a cloud account of the person's own, a step at a time (CL1 to CL9): the
// cloud, its account, what to make, where and how big with the price over the button that
// agrees to it, and the making, which goes on when the page is left. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/CloudParts.hpp"
#include "sidecar/bot/compute/CloudWords.hpp"
#include "sidecar/bot/compute/TiersPage.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class CloudSetupScreen final
    : public BotScreen<urnet::SidecarCloudSetupViewController, urnet::SidecarCloudSetupSnapshot> {
 public:
  // The route's argument is what the machine is for, a SidecarCloudFor*, with the key of a
  // machine to go on with after a "/" (CloudSetupRoute).
  CloudSetupScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarCloudSetupSnapshot* snapshot) override;

 private:
  using Snapshot = urnet::SidecarCloudSetupSnapshot;

  void DrawClouds(const Snapshot& snapshot, bool shows);
  void DrawProjects(const Snapshot& snapshot, bool shows);
  void DrawKinds(const Snapshot& snapshot, bool shows);
  void DrawPlace(const Snapshot& snapshot, bool shows);
  void DrawMaking(const Snapshot& snapshot, bool shows);
  void DrawPick();
  void DrawFoot(const Snapshot* snapshot);

  Snapshot shown_;
  std::string step_;
  std::string purpose_;

  MessageCard notice_;
  CloudPartsCard left_;
  MessageCard testVersion_;
  HeadRead read_;

  struct Cloud {
    KeyedGroup* row = nullptr;
    Gtk::Label* about = nullptr;
  };
  std::vector<Cloud> clouds_;
  Column cloudList_;

  KeyedGroup account_;
  Gtk::Label* asks_ = nullptr;
  Gtk::Label* keeps_ = nullptr;
  MessageCard browser_;
  Gtk::SearchEntry* search_ = nullptr;
  std::string searched_;
  Gtk::Label* noProjects_ = nullptr;
  KeyedGroup projects_;
  Gtk::Label* moreProjects_ = nullptr;

  KeyedGroup kinds_;
  KeyedGroup store_;

  KeyedGroup place_;
  FactsCard prices_;
  std::string picking_;  // "region", "size", "disk", or "" for none
  std::unique_ptr<CloudPick> pick_;
  Gtk::Label* compareNote_ = nullptr;
  Gtk::Button* compare_ = nullptr;

  MessageCard waits_;
  AttentionCard console_;
  CloudLink linkPart_{[this](const std::string& link) {
    Act([link](const urnet::SidecarCloudSetupViewController& c) { c.setConsoleLink(link); });
  }};
  AttentionCard approval_;
  MessageCard failed_;
  KeyedGroup makes_;
  FactsCard machine_;
  KeyedGroup manage_;

  Gtk::Label* notes_[3] = {};
  Gtk::Box priced_{Gtk::Orientation::VERTICAL, 8};
  Gtk::Label* price_ = nullptr;
  Foot buttons_;
  bool footShown_ = false;
  std::unique_ptr<TiersTask> tiers_;
};

}  // namespace urnw::sidecar::bot
