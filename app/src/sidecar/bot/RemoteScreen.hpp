// A session that an agent runs on another device of the person's, or in an enclave (T2,
// T9): its whole conversation, as T1 shows one here, under who has it in use, with what the
// sdk says that it takes from here: a message, the end of the turn, an answer. What can't
// be answered here says where it can be. The plan, the files and what was left open are
// where the session is, so nothing here leads to them. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/Page.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/RunActs.hpp"
#include "sidecar/bot/RunCards.hpp"
#include "sidecar/bot/RunComposer.hpp"
#include "sidecar/bot/RunSheets.hpp"
#include "sidecar/bot/SentDraft.hpp"
#include "sidecar/bot/Transcript.hpp"
#include "sidecar/settings/HiddenTexts.hpp"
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
  CardActions Answers();
  void Answer(const std::string& requestId, const std::string& responseJson);
  // One that the person can answer here, as T22 shows its own run's. Nothing for another.
  std::optional<urnet::SidecarRunRequest> Offered(const urnet::SidecarThreadRow& row) const;
  std::optional<Action> LinkAction(const std::string& errorId);
  void DrawHead(const urnet::SidecarThreadSnapshot& snapshot);
  void DrawFoot(const urnet::SidecarThreadSnapshot& snapshot);
  void DrawTelling(const urnet::SidecarThreadSnapshot& snapshot);
  void DrawComposer();
  void DrawWaiting(const urnet::SidecarThreadSnapshot& snapshot);
  void DrawOutput(const urnet::SidecarThreadSnapshot& snapshot);
  void ReadOutput(const std::string& key, int64_t offset);

  const RemoteSession session_;
  std::string digest_;  // of all but the rows
  urnet::SidecarThreadSnapshot rest_;
  urnet::SidecarThreadCan can_;
  urnet::SidecarThreadTold told_;
  Gtk::Box body_{Gtk::Orientation::VERTICAL, 0};
  SizeWatch watched_{body_};
  ThreadList* list_ = nullptr;
  Gtk::Box under_{Gtk::Orientation::VERTICAL, 8};
  MessageCard link_;  // why nothing follows it now
  QueuedMessages waits_{[this](const std::string& id) {
    Act([id](const auto& c) { c.takeBack(id); });
  }};
  int64_t returned_ = 0;
  std::vector<std::string> jobStops_;  // the jobs that are being stopped
  FailedLine unsent_;  // what the person said that failed, or may have
  Composer prompt_;
  SentDraft sent_;
  Gtk::Button* stop_ = nullptr;
  Gtk::Label work_;
  Gtk::Label files_;
  Gtk::ScrolledWindow waitingRoom_;
  RunCards cards_{Answers()};
  std::map<std::string, std::string> typed_;  // answers that are being typed, by request
  std::unique_ptr<OutputSheet> output_;
  settings::HiddenTextsReview review_;  // of a message that a removed device erased
  std::string outputKey_;
};

}  // namespace urnw::sidecar::bot
