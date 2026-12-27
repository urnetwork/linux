// Another plan for the network (C44): the plan now and what is to come, the plans to choose
// from, each with its ways to start, and the question before one is taken for the renewal.
// The sdk says all of it: no sum, no day and no reason is worked out here.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// What is asked of the plans' controller, each by its method of that name.
struct ChangeWays {
  using Controller = urnet::SidecarComputePlansViewController;

  std::function<void()> refresh;
  std::function<void()> closeChange;
  std::function<void(const std::string& plan)> askChange;
  std::function<void(const std::string& revision)> sendChange;
  std::function<void(const std::string& plan)> openPlan;
  std::function<void(const std::string& market)> manageRenewal;
};
ChangeWays ChangeWaysOf(std::function<void(std::function<void(const ChangeWays::Controller&)>)> act);

// The words of a question, and of what came of it.
std::string ChangeLineWords(const urnet::SidecarComputeChangeAsk& ask);
// The plan now and what is to come of it. "" for none.
std::string ChangeStateWords(const urnet::SidecarComputeChange& change);

class ChangeAskSheet : public LiveSheet {
 public:
  ChangeAskSheet(Gtk::Widget& over, const ChangeWays& ways, std::function<void()> left);
  void Show(const urnet::SidecarComputeChangeAsk& ask);

 private:
  const std::function<void(const std::string&)> send_;
  FailedLine failed_;
  Gtk::Label* line_ = nullptr;
  Gtk::Label* after_ = nullptr;  // under the line: why it isn't known
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* leave_ = nullptr;
  Gtk::Button* act_ = nullptr;
  std::string revision_;
  std::string state_;
};

class ChangePage : public Column {
 public:
  explicit ChangePage(ChangeWays ways);
  // Null while it isn't open: then nothing stands over it either.
  void Show(const urnet::SidecarComputePlansSnapshot* plans);
  // The person leaves the page: what was sent goes on.
  void Leave();

 private:
  void DrawRows(const urnet::SidecarComputeChange& change);
  void DrawAsk(const urnet::SidecarComputeChange& change);

  const ChangeWays ways_;
  HeadRead read_;
  Gtk::Label* state_ = nullptr;
  Gtk::Label* where_ = nullptr;
  Gtk::Button* manage_ = nullptr;
  std::string market_;
  Gtk::Label* signIn_ = nullptr;
  KeyedGroup rows_;
  std::unique_ptr<ChangeAskSheet> sheet_;
};

}  // namespace urnw::sidecar::bot
