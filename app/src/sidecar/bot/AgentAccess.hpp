// Who may use one session of the person's, on its own page (T8): whether the Team sees it and
// can ask, who has access, which the person ends here, and the answers that wait for the
// person's word before a teammate gets them. Only the device that the session is on can do any
// of it; another one says where. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <map>
#include <string>

#include "sidecar/Page.hpp"
#include "sidecar/account/StepSheet.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class AgentAccess {
 public:
  using Controller = urnet::SidecarTeamAgentsViewController;
  using Snapshot = urnet::SidecarTeamAgentsSnapshot;
  using Act = std::function<void(std::function<void(const Controller&)>)>;
  // At the end of `into`; its question stands over `over`. `name`: the session's, as its page
  // was opened with it.
  AgentAccess(Gtk::Widget& over, Column& into, std::string name, Act act);

  void Show(const Snapshot* snapshot);
  bool isShown() const {
    return notice_.get_visible() || answers_.get_visible() || title_->get_visible() ||
           who_->get_visible();
  }

 private:
  using Page = urnet::SidecarTeamAgentPage;
  using Access = urnet::SidecarTeamAgentAccess;
  using Waiting = urnet::SidecarTeamAgentWaitingAnswer;
  struct AnswerCard {
    Group* group = nullptr;
    Gtk::Label* until = nullptr;
    Gtk::Label* why = nullptr;
    Gtk::Button* keep = nullptr;
    Gtk::Button* send = nullptr;
  };

  void ShowAnswers(const std::vector<Waiting>& answers);
  AnswerCard MakeAnswer(const Waiting& answer);
  void ShowShown(const Page* page);
  void ShowWays(const Page* page);
  void DrawAccess(Row& row, const Access& access);
  void ShowEnd(const urnet::SidecarTeamAgentEnd* end);

  const std::string name_;
  const Act act_;
  MessageCard notice_;
  Gtk::Box answers_{Gtk::Orientation::VERTICAL, 12};
  std::map<std::string, AnswerCard> cards_;  // by the answer's id, which is of its very text
  Gtk::Label* title_ = nullptr;
  HeadRead read_;
  // of a session of another maker's harness: how a teammate's tasks are worked on, and what
  // limits them, which the switch under it agrees to
  Gtk::Label* waysTitle_ = nullptr;
  MessageCard changed_;
  KeyedGroup ways_;
  Gtk::Label* bound_ = nullptr;
  KeyedGroup shown_;
  Gtk::Label* said_ = nullptr;
  Gtk::Label* who_ = nullptr;
  Gtk::Label* nobody_ = nullptr;
  KeyedGroup people_;
  account::StepSheet end_;
  int64_t endId_ = 0;
};

}  // namespace urnw::sidecar::bot
