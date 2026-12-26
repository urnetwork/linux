// The agents' feed (T5): what waits for the person's approval, the agents that are there,
// what they did and said, newest first, and the message to them with its mentions (T6).
// It is a page, and in a wide window the pane beside the run. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/RunComposer.hpp"
#include "sidecar/bot/WaitCards.hpp"
#include "sidecar/settings/ToConfirm.hpp"

namespace urnw::sidecar::bot {

// The agents, those that need someone first, in one line that scrolls sideways. The
// controller keeps the window of them, and is asked for more towards either end.
class AgentStrip : public Gtk::Box {
 public:
  AgentStrip();

  std::function<void(const std::string& name)> onAgent;
  std::function<void()> onMore;
  std::function<void()> onPrevious;
  std::function<void(bool atStart)> onAtStart;

  void Show(const urnet::SidecarAgentsFeedSnapshot& snapshot);

 private:
  struct Card {
    std::string key;
    Gtk::Button* button = nullptr;
    Gtk::Box* mark = nullptr;
    Gtk::Label* name = nullptr;
    Gtk::Label* state = nullptr;
    std::string shown;
  };
  Card MakeCard(const std::string& key);
  void Place();
  void Scrolled();

  std::vector<urnet::SidecarFeedAgent> agents_;
  std::vector<Card> cards_;
  Gtk::ScrolledWindow scroller_;
  Gtk::Box line_{Gtk::Orientation::HORIZONTAL, 8};
  bool more_ = false;
  bool previous_ = false;
  bool atStart_ = true;
};

class FeedScreen final
    : public BotScreen<urnet::SidecarAgentsFeedViewController, urnet::SidecarAgentsFeedSnapshot> {
 public:
  // The route's argument names an agent to write to, "" for none.
  FeedScreen(const ScreenContext& context, BotLinkPtr link);
  ~FeedScreen() override;

  // Writes to one agent, as the page does whose route names one.
  void WriteTo(const std::string& agent);

#ifdef UR_DEVELOPER_SHELL
  struct Sample {
    urnet::SidecarAgentsFeedSnapshot feed;
    std::optional<urnet::SidecarAgentApprovalsSnapshot> approvals;
    std::optional<urnet::SidecarDeliveriesSnapshot> deliveries;
  };
  void ShowSample(const Sample& sample);
#endif

 protected:
  void Draw(const urnet::SidecarAgentsFeedSnapshot* snapshot) override;

 private:
  using RowT = urnet::SidecarFeedRow;

  void MakeHead();
  void MakeFoot();
  void DrawAgents();
  void DrawHead();
  void DrawRow(Row& row, const RowT& value);
  void DrawFoot();
  void DrawMentions();
  void DrawThread();
  void Typed();

  std::optional<urnet::SidecarAgentsFeedSnapshot> shown_;  // without its rows
  std::string query_;
  std::string writeTo_;
  int64_t draftVersion_ = 0;
  std::pair<std::string, int64_t> told_;  // the draft and its cursor

  WindowedList<RowT> rows_;
  Column head_;
  settings::ToConfirmRow toConfirm_;
  WaitCards waits_;
  Gtk::Box agentsHead_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Label active_;
  Filters* showAll_ = nullptr;
  AgentStrip strip_;
  MessageCard agentsUnread_;
  Gtk::Label live_;
  Gtk::SearchEntry* search_ = nullptr;
  Filters* hosts_ = nullptr;
  MessageCard none_;
  HeadRead read_;

  Gtk::Box foot_{Gtk::Orientation::VERTICAL, 8};
  Gtk::ScrolledWindow mentionsRoom_;
  KeyedGroup mentions_;
  Gtk::Label outcome_;
  Gtk::Label recipients_;
  Composer composer_;
  bool footShown_ = false;

  std::unique_ptr<ThreadSheet> threadSheet_;
  sigc::connection minute_;
};

}  // namespace urnw::sidecar::bot
