// The sheets over the pages of one Go app: what a file may do before it runs (T74), who may
// open an address and for how long (T75), where else to keep it running (T77), and what it
// may spend in a day. What says yes waits until all that it is said to was on the screen
// (owner decision 1155); what refuses or closes never waits. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/goapps/GoAppParts.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// A sheet with why its act was not done over its buttons.
class GoAppSheet : public LiveSheet {
 protected:
  GoAppSheet(Gtk::Widget& over, const Glib::ustring& title, GoAppAct act,
             std::function<void()> left);
  // `act` is what the sheet does: SidecarGoAppDo*.
  void ShowProblem(const urnet::SidecarGoAppSnapshot& snapshot, const std::string& act);
  // `yes`, the last of them, waits for the end of `text`, and asks again as it is pressed.
  void ShowButtons(std::vector<FootButton> buttons, const std::string& text);

  const GoAppAct act_;

 private:
  Gtk::Box footBox_{Gtk::Orientation::VERTICAL, 8};
  FailedLine problem_;
  Foot foot_;
};

// T74: all that the file is able to use, and after a rebuild what changed in the source and
// what of the permissions before it may stay. In the card before a run, and in the one that
// runs a file on another device for the first time.
class GoAppReviewWords : public Column {
 public:
  explicit GoAppReviewWords(GoAppAct act);
  // `held`: the yes to it is under way, so nothing in it changes.
  void Show(const urnet::SidecarGoAppReview& review, bool held);

 private:
  void ShowChanges(const std::vector<urnet::SidecarGoAppChange>& changes);

  const GoAppAct act_;
  Gtk::Label* agent_ = nullptr;
  Group areas_;
  std::string areasShown_ = "none yet";
  Gtk::Label* budget_ = nullptr;
  Gtk::Label* changesTitle_ = nullptr;
  Gtk::Box changes_{Gtk::Orientation::VERTICAL, 8};
  // a file of the change: its row, and its lines under it while it is open
  struct Change {
    std::string path;
    Row* row = nullptr;
    Gtk::Box* lines = nullptr;
    std::string shown;
  };
  std::vector<Change> held_;
  Gtk::Label* beforeTitle_ = nullptr;
  Gtk::Label* before_ = nullptr;
  KeyedGroup permissions_;
};

class GoAppReviewSheet : public GoAppSheet {
 public:
  GoAppReviewSheet(Gtk::Widget& over, const std::string& name, GoAppAct act,
                   std::function<void()> left);
  void Show(const urnet::SidecarGoAppSnapshot& snapshot);

 private:
  GoAppReviewWords words_;
};

// T75: who may open the address and for how long, and what follows from it over the button
// that says yes.
class GoAppPublishSheet : public GoAppSheet {
 public:
  struct Acts {
    GoAppAct act;
    std::function<void()> runOn;  // the way to T77
  };
  GoAppPublishSheet(Gtk::Widget& over, const std::string& host, Acts acts,
                    std::function<void()> left);
  void Show(const urnet::SidecarGoAppSnapshot& snapshot,
            const urnet::SidecarGoAppQuestion& question);

 private:
  const Acts acts_;
  Column words_;
  Gtk::Label* device_ = nullptr;
  KeyedGroup who_;
  KeyedGroup howLong_;
  Gtk::Label* ends_ = nullptr;
  KeyedGroup runOn_;
  Gtk::Label* strangers_ = nullptr;
};

// T77: the person's computers that run ur, and their enclaves. One yes covers the run there,
// its addresses and, for a file that never ran, what it may do.
class GoAppPlacesSheet : public GoAppSheet {
 public:
  // `runsHere`: it goes on there. Else it runs there and nowhere before.
  GoAppPlacesSheet(Gtk::Widget& over, bool runsHere, GoAppAct act,
                   std::function<void()> moveStorage, std::function<void()> left);
  void Show(const urnet::SidecarGoAppSnapshot& snapshot);

 private:
  Column words_;
  HeadRead read_;
  KeyedGroup places_;
  GoAppReviewWords review_;
  Gtk::Label* hosts_ = nullptr;
  Gtk::Label* data_ = nullptr;
  Gtk::Button* move_ = nullptr;
};

// What it may spend in a day. An empty field is nothing.
class GoAppBudgetSheet : public GoAppSheet {
 public:
  GoAppBudgetSheet(Gtk::Widget& over, const urnet::SidecarGoAppSnapshot& snapshot, GoAppAct act,
                   std::function<void()> left);
  // False once the amount is the core's: the sheet is done.
  bool Show(const urnet::SidecarGoAppSnapshot& snapshot);

 private:
  FormField* usd_ = nullptr;
  bool isSent_ = false;
  std::string sentAt_;  // what stood then
};

// All four, for a page of one Go app: the first and the third stand as long as the
// controller's snapshot holds them, the others as long as the person looks at them.
class GoAppSheets {
 public:
  struct Acts {
    GoAppAct act;
    std::function<void()> moveStorage;
  };
  GoAppSheets(Gtk::Widget& over, Acts acts) : over_(over), acts_(std::move(acts)) {}

  void Show(const urnet::SidecarGoAppSnapshot& snapshot);
  void OpenPublish(const std::string& question);
  void OpenBudget();
  void Clear();

  LiveSheet* open() const;

 private:
  Gtk::Widget& over_;
  const Acts acts_;
  std::optional<urnet::SidecarGoAppSnapshot> shown_;
  std::string publishing_;  // the question, by its key
  bool isBudgeting_ = false;
  std::unique_ptr<GoAppReviewSheet> review_;
  std::unique_ptr<GoAppPublishSheet> publish_;
  std::unique_ptr<GoAppPlacesSheet> places_;
  std::unique_ptr<GoAppBudgetSheet> budget_;
};

}  // namespace urnw::sidecar::bot
