// A run in a session of another harness (T19 to T22), in the parts that the chat, the
// list of all and the picker share: a card for each prompt that waits for the person
// here, whole; a row for each other run; and the sheet with what a task needs before it
// goes to an open session: which one, and once the page of who can read it. No rule is made
// here: a control stands only where its field says so. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Area.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/InSight.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/compute/TiersPage.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

using AttachedRunsHolder =
    ControllerHolder<urnet::SidecarAttachedRunsViewController, urnet::SidecarAttachedRunsSnapshot>;
using AttachedAct =
    std::function<void(std::function<void(const urnet::SidecarAttachedRunsViewController&)>)>;

// Where a run is, in a word.
std::string AttachedStateWords(const urnet::SidecarAttachedRun& run);
// Why something wasn't taken, by its SidecarAttachedFailed* id.
std::string AttachedFailureWords(const std::string& reason);
void DrawAttachedRow(Row& row, const urnet::SidecarAttachedRun& run, std::function<void()> open);
// Whether its prompt waits for the person here.
bool AttachedAsks(const urnet::SidecarAttachedRun& run);

// T21: the prompt as its harness shows it, whole, for this once. Neither answer is what
// Enter presses by itself, and an answer names the prompt that was drawn.
class AttachedAsk : public AttentionCard {
 public:
  explicit AttachedAsk(AttachedAct act) : act_(std::move(act)) {}
  void Set(const urnet::SidecarAttachedRun& run);

 private:
  const AttachedAct act_;
};

// T20: which session, or why it couldn't be sent.
class AttachedSendSheet : public LiveSheet {
 public:
  AttachedSendSheet(Gtk::Widget& over, const urnet::SidecarAttachedSend& send, AttachedAct act);
  void Show(const urnet::SidecarAttachedSend& send);
  // One that is asked for: reading and sending are said where the task was typed.
  static bool Shows(const std::optional<urnet::SidecarAttachedSend>& send);
  // What it is called: another name is another sheet.
  static std::string Title(const urnet::SidecarAttachedSend& send);

 private:
  const AttachedAct act_;
  FailedLine failed_;
  Gtk::SearchEntry* search_ = nullptr;
  std::string query_;
  MessageCard none_;
  KeyedGroup sessions_;
  KeyedGroup harnesses_;
  Gtk::Label* task_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* go_ = nullptr;
  std::function<void()> onGo_;
};

// The chat's part of T19: each prompt that waits, then the last few of the other runs.
// Hidden while there is none.
class AttachedCards : public Gtk::Box {
 public:
  AttachedCards(Gtk::Widget& over, const ScreenContext& context);
  ~AttachedCards() override;
  CardStack& asks() { return asks_; }
  void ShowSample(const urnet::SidecarAttachedRunsSnapshot& sample);

 private:
  void Attach();
  void Draw();

  Gtk::Widget& over_;
  const ScreenContext context_;
  std::optional<urnet::SidecarAttachedRunsSnapshot> shown_;
  CardStack asks_;
  std::vector<std::pair<std::string, AttachedAsk*>> cards_;
  KeyedGroup runs_;
  std::unique_ptr<AttachedRunsHolder> holder_;
  std::vector<sigc::connection> connections_;
  std::unique_ptr<InSight> sight_;
};

// A task for the one open session that a list of models (T4) offers: an open harness
// takes a whole task, so its row chooses no model. The page that offers it holds this and
// lets it go when `done` is called: the session has the task, or the person left it.
class AttachedTask {
 public:
  AttachedTask(Gtk::Widget& over, const ScreenContext& context, std::string offer,
               std::function<void()> done);
  ~AttachedTask();
  void ShowSample(const urnet::SidecarAttachedSend& send);

 private:
  void Draw();
  void Finish();

  Gtk::Widget& over_;
  Host& host_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  const std::string offer_;
  const std::function<void()> done_;
  const AttachedAct act_;
  bool given_ = false;
  std::string typed_;
  std::optional<urnet::SidecarAttachedSend> send_;
  Gtk::Button* go_ = nullptr;
  Gtk::Button* cancel_ = nullptr;
  AnswerField* field_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  std::unique_ptr<LiveSheet> task_;
  std::unique_ptr<AttachedSendSheet> needs_;
  std::string needsTitle_;
  std::unique_ptr<TiersTask> tiers_;
  std::unique_ptr<AttachedRunsHolder> holder_;
};

}  // namespace urnw::sidecar::bot
