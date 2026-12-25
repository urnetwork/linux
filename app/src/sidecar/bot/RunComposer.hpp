// What the person writes to an agent: under a run (T1), and under a session joined
// from another device (T9). Enter sends and Shift+Enter breaks the line; Page Up and
// Page Down read the transcript over it. Whether a message can go is the controller's
// to say. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Kit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/compute/NoModel.hpp"

namespace urnet {
struct SidecarBotRunSnapshot;
struct SidecarThreadSnapshot;
}  // namespace urnet

namespace urnw::sidecar::bot {

class Composer : public Gtk::Box {
 public:
  struct State {
    Glib::ustring placeholder;
    // what Send does now, where that is more than to send: its tooltip and its name
    Glib::ustring sendName;
    bool canSend = false;
    bool sending = false;
  };

  Composer();

  std::function<void(const std::string& text)> onDraft;
  // the cursor went elsewhere in the same text
  std::function<void()> onCursor;
  std::function<void()> onSend;
  std::function<void(bool up)> onPage;

  void Show(const State& state);
  // In a menu beside Send. Each a run's: it waits for all of the work, or stops it.
  void SetMenu(const std::vector<Action>& actions);
  // Whether it takes a message now. Where not, its text can only be read.
  void SetTakes(bool takes);
  // The field's text, in place of what is typed.
  void SetText(const std::string& text);
  std::string text() const;
  // Where the cursor is, in UTF-16 units, as the sdk counts them.
  int64_t cursor();
  void SetCursor(int64_t units);
  void FocusField() { text_.grab_focus(); }

 private:
  bool Pressed(guint key, Gdk::ModifierType state);

  Gtk::Overlay field_;
  GrowingField scroller_;
  Gtk::TextView text_;
  Gtk::Label hint_;
  Gtk::Button* send_ = nullptr;
  Gtk::Spinner sending_;
  Gtk::Box menu_;
  std::string menuId_;
  Glib::RefPtr<Gtk::EventControllerKey> keys_;
  State state_;
  bool setting_ = false;
};

// Over the composer of a run: that it reconnects, what went wrong, why the chosen model
// can't be sent to, what waits to be taken, and the commands that what is typed can
// become. Each line only while there is something to say.
class RunFoot : public Gtk::Box {
 public:
  struct Actions {
    std::function<void()> dismissNotice;
    // the list of models, where a message waits for the person to pick one
    std::function<void()> models;
    // for a person who has none: a plan or key of their own, and the place a session runs
    std::function<void()> plans;
    std::function<void()> computers;
    // `words` are the button's own, which go to the agent as the person's message
    std::function<void(const std::string& words)> goOn;
    std::function<void(const std::string& model)> chooseLocalModel;
    std::function<void(const std::string& id)> command;
    std::function<void()> queue;
    std::function<void()> stop;
  };

  explicit RunFoot(Actions actions);
  ~RunFoot() override { menuDue_.disconnect(); }

  void Show(const urnet::SidecarBotRunSnapshot& snapshot);
  // The thread beside it, or null where there is no session.
  void ShowThread(const urnet::SidecarThreadSnapshot* thread);
  Composer& composer() { return composer_; }

 private:
  void ShowNotice(const urnet::SidecarBotRunSnapshot& snapshot);
  void ShowMenu();
  void ShowHold(const urnet::SidecarBotRunSnapshot& snapshot);
  void ShowCommands(const std::vector<std::string>& commands);

  const Actions actions_;
  Gtk::Label offline_;
  MessageCard cutOff_;  // the app closed while the agent was at work
  NoModelView* noModel_ = nullptr;
  Gtk::Button notice_;
  Gtk::Label noticeWords_;
  std::string noticeId_;
  Group pick_;
  // what the composer's menu has, for the run that shows
  std::string run_;
  std::string stopping_;  // the run whose end was asked for
  bool canQueue_ = false;
  bool canSend_ = false;
  bool canStop_ = false;
  sigc::connection menuDue_;
  Gtk::Label hold_;
  Group local_;
  Row* localRow_ = nullptr;
  std::string localModel_;
  Gtk::Box waiting_{Gtk::Orientation::VERTICAL, 2};
  std::vector<std::string> waits_;
  Group commands_;
  std::vector<std::string> commandIds_;
  Gtk::Label tooLong_;
  Gtk::Label charged_;  // what Stop doesn’t save
  Composer composer_;
};

}  // namespace urnw::sidecar::bot
