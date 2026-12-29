// One agent of the member's (T8), by its name: what it is and does, then a row for each
// thing it has, which opens on a page of its own: its summaries, its threads, the
// agents it started, its runs. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/bot/AgentAccess.hpp"
#include "sidecar/bot/AgentAddress.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/RunOpener.hpp"

namespace urnw::sidecar::bot {

class AgentScreen final
    : public BotScreen<urnet::SidecarAgentViewController, urnet::SidecarAgentSnapshot> {
 public:
  // The route's argument is the agent's name.
  AgentScreen(const ScreenContext& context, BotLinkPtr link);
  ~AgentScreen() override;

#ifdef UR_DEVELOPER_SHELL
  // `access`: what the team may do with it, null for nothing said of that.
  void ShowSample(const urnet::SidecarAgentSnapshot& sample, const std::string& part,
                  const urnet::SidecarTeamAgentsSnapshot* access = nullptr,
                  const urnet::SidecarAgentMailAddressSnapshot* address = nullptr);
#endif

 protected:
  void Draw(const urnet::SidecarAgentSnapshot* snapshot) override;
  void OnInner() override { DrawParts(); }

 private:
  using Snapshot = urnet::SidecarAgentSnapshot;

  void SetPart(Row& row, const char* part, int64_t count, const std::string& none);
  void ShowAccess(const AgentAccess::Snapshot* access);
  void ShowAddress(const AgentAddress::Snapshot* address);
  void DrawAddress();
  void DrawFacts();
  std::string NotEnded(const std::string& outcome) const;
  void DrawEnd();
  void AskEnd();
  void DrawParts();
  void DrawRuns(const std::string& unavailable);
  void OpenPart(const std::string& part);
  void DrawInner();
  std::string PartTitle(const std::string& part) const;
  void DrawThread();
  void AddSummary(const urnet::SidecarAgentSummary& summary);

  const std::string name_;
  std::optional<Snapshot> shown_;
  Column content_;
  ReadBox read_{content_, 4};
  FactsCard facts_;
  Row* library_ = nullptr;
  Row* started_ = nullptr;
  Row* summary_ = nullptr;
  Row* threads_ = nullptr;
  Row* children_ = nullptr;
  Row* runs_ = nullptr;
  Row* reviewer_ = nullptr;
  Row* amplifiers_ = nullptr;
  bool runsFailed_ = false;
  std::string libraryHeard_;  // why the skill library's switch went back
  Column shared_;  // what the team may do with it
  std::optional<AgentAccess> access_;
  ControllerHolder<AgentAccess::Controller, AgentAccess::Snapshot>* accessHolder_ = nullptr;
  Column mail_;  // its email address
  std::optional<AgentAddress> address_;
  ControllerHolder<AgentAddress::Controller, AgentAddress::Snapshot>* addressHolder_ = nullptr;
  std::optional<AgentAddress::Snapshot> addressShown_;
  KeyedGroup end_;

  std::string part_;  // the one whose page is open, "" for none
  Group summaries_;
  std::string summariesDigest_;
  KeyedGroup list_;

  std::unique_ptr<ThreadSheet> threadSheet_;
  RunOpener opener_;
  sigc::connection minute_;
};

}  // namespace urnw::sidecar::bot
