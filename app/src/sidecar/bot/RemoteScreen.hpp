// A session that an agent runs on another device of the person's, or in an enclave (T2,
// T9): its whole conversation, as T1 shows one here, under who has it in use. What waits
// on the person there says where it can be answered. The plan, the files and what was left
// open are where the session is, so nothing here leads to them. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/Page.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/RunCards.hpp"
#include "sidecar/bot/RunSheets.hpp"
#include "sidecar/bot/Transcript.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class RemoteScreen final
    : public BotScreen<urnet::SidecarSessionThreadViewController, urnet::SidecarThreadSnapshot> {
 public:
  // The route: RemoteRoute.
  RemoteScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarThreadSnapshot* snapshot) override;

 private:
  std::optional<Action> LinkAction(const std::string& errorId);
  void DrawHead(const urnet::SidecarThreadSnapshot& snapshot);
  void DrawFoot(const urnet::SidecarThreadSnapshot& snapshot);
  void DrawWaiting(const urnet::SidecarThreadSnapshot& snapshot);
  void DrawOutput(const urnet::SidecarThreadSnapshot& snapshot);
  void ReadOutput(const std::string& key, int64_t offset);

  const RemoteSession session_;
  std::string digest_;  // of all but the rows
  Gtk::Box body_{Gtk::Orientation::VERTICAL, 0};
  SizeWatch watched_{body_};
  ThreadList* list_ = nullptr;
  Gtk::Box under_{Gtk::Orientation::VERTICAL, 8};
  MessageCard link_;  // why nothing follows it now
  Gtk::Label waits_;  // what the person sent and the agent hasn't taken yet
  Gtk::ScrolledWindow waitingRoom_;
  RunCards cards_{{}};
  std::unique_ptr<OutputSheet> output_;
  std::string outputKey_;
};

}  // namespace urnw::sidecar::bot
