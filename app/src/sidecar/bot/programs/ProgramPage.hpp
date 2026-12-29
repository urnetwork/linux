// One program (T14), in the pane beside the list of all or over it: what it does now and
// what it waits for, its agents, its runs, how it runs, and what it is made of. The
// controller holds one program; this draws it on a column of the screen it is on, and
// says what stands in that screen's bar and foot. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Page.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/RunOpener.hpp"
#include "sidecar/bot/compute/TiersPage.hpp"
#include "sidecar/bot/programs/HeldRows.hpp"
#include "sidecar/bot/programs/ProgramGraph.hpp"
#include "sidecar/bot/programs/ProgramRows.hpp"
#include "sidecar/bot/programs/ProgramSheets.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class ProgramPage {
 public:
  using Controller = urnet::SidecarProgramViewController;
  using Snapshot = urnet::SidecarProgramSnapshot;
  struct Screen {
    Gtk::Widget& over;
    ScreenContext context;
    BotLinkPtr link;
    std::function<void(std::function<void(const Controller&)>)> act;
    // Memory, for every agent of the person's: the switch among the amplifiers
    std::function<void(bool on)> remember;
    std::function<void()> changed;  // the title, the menu or the foot
  };

  ProgramPage(Column& into, Screen screen);
  ~ProgramPage();

  // Another program, by its id and the name it is known by until it is read.
  void Enter(const std::string& program, const std::string& name);
  // None: the sheets over it go.
  void Leave();
  // Each snapshot once, or null where there is no controller to be had.
  void Draw(const Snapshot* snapshot);
  void DrawMemory(const urnet::SidecarMemorySnapshot* snapshot);

  const std::string& program() const { return program_; }
  std::string title() const;
  // What the menu offers, and a word for that: it is made anew only as this changes.
  std::vector<Action> menu();
  std::string menuKey() const;
  std::vector<FootButton> foot();

 private:
  const urnet::SidecarProgramPage* page() const;
  std::string name() const;
  void Redraw();
  void DrawOff();
  void AskKeep(const urnet::SidecarProgramText& text);
  void DrawNow();
  void DrawAgents();
  void DrawRuns();
  void DrawHow();
  void DrawAmplifiers();
  void DrawAbout();
  void DrawSheets();
  void DrawRunRow(Row& row, const urnet::SidecarProgramRun& run);
  void OpenGraph();
  void OpenRun(const std::string& run, const std::string& name);
  void AskStop();
  void LeaveRun(const urnet::SidecarProgramRunRefusal& refusal);
  void BackToRun();
  void DrawTiers();
  void AskAttempts(bool on);
  // Its model, mentor and fallback, which are picked together.
  void OpenModels();
  void AskUnschedule();
  void AskRevoke(const urnet::SidecarProgramLink& link);
  void AskNarrow(const urnet::SidecarProgramLink& link);
  void PickRefineModel();

  const Screen screen_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::string program_;
  std::string name_;
  std::optional<Snapshot> shown_;  // without its runs
  // what is remembered, without its rows
  std::optional<urnet::SidecarMemorySnapshot> memory_;
  HeldRows<urnet::SidecarProgramRun> runs_;
  bool allRuns_ = false;
  std::string opened_;       // the run that was started here and opened
  std::string refineModel_;  // picked on another page, reviewed on the way back
  bool refineOn_ = true;     // whether the change to it that was asked for turns it on

  Column content_;
  ReadBox read_{content_, 6};
  Gtk::Label* failed_ = nullptr;
  Gtk::Label* partial_ = nullptr;

  // a program whose newest text nobody checked: why, and the texts it can go on with
  Column off_;
  Gtk::Label* offBody_ = nullptr;
  KeyedGroup texts_;
  Gtk::Label* offNote_ = nullptr;

  Group now_;
  Gtk::Box nowBox_{Gtk::Orientation::VERTICAL, 4};
  Gtk::Label* goal_ = nullptr;
  WorkLine* work_ = nullptr;
  Gtk::Label* waits_ = nullptr;
  NeedsYou* needs_ = nullptr;
  Row* state_ = nullptr;
  Row* deadline_ = nullptr;

  Gtk::Box agentsLine_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* showGraph_ = nullptr;
  Gtk::Box agents_{Gtk::Orientation::VERTICAL, 0};
  SizeWatch agentsWatch_{agents_};
  bool wide_ = false;
  KeyedGroup nodes_;
  ProgramGraph graph_;
  Gtk::Widget* graphLoading_ = nullptr;
  std::unique_ptr<LiveSheet> graphSheet_;
  ProgramGraph* sheetGraph_ = nullptr;

  Gtk::Label* runsTitle_ = nullptr;
  KeyedGroup runRows_;
  Gtk::Label* howTitle_ = nullptr;
  KeyedGroup how_;
  KeyedGroup amplifiers_;
  Gtk::Label* aboutTitle_ = nullptr;
  KeyedGroup about_;

  std::unique_ptr<ProgramRunSheet> runSheet_;
  Gtk::Label* apart_ = nullptr;
  bool tiersWanted_ = false;  // the person asked for the page of the tiers
  std::unique_ptr<TiersTask> tiers_;
  bool runLeft_ = false;  // the person went to another page out of it, and comes back to it
  std::unique_ptr<ProgramTrustSheet> trustSheet_;
  std::unique_ptr<ProgramRefineSheet> refineSheet_;
  RunOpener opener_;
  sigc::connection back_;
  sigc::connection minute_;
};

}  // namespace urnw::sidecar::bot
