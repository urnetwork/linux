// The model picker (T4): the models for a type of task, those that are recommended
// first, each with its tag; how the tags are made (T47); and one combination in full
// (T48), beside the list or over it. It picks for the person's own runs, for one program,
// or one model for the page that asked. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <string>

#include "sidecar/KitControls.hpp"
#include "sidecar/WindowedList.hpp"
#include "sidecar/bot/AttachedParts.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/ModelRows.hpp"
#include "sidecar/bot/compute/NoModel.hpp"
#include "sidecar/bot/compute/TiersPage.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// What the companies of a pick are told, before the pick is saved.
class PickSheet : public LiveSheet {
 public:
  PickSheet(Gtk::Widget& over, const urnet::SidecarModelReview& review,
            std::function<void(const std::string& revision)> confirm, std::function<void()> left);
  void Show(const urnet::SidecarModelReview& review, const std::string& task);

 private:
  const std::function<void(const std::string&)> confirm_;
  std::string revision_;
  std::string shown_;
  Column body_;
  MessageCard changed_;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* use_ = nullptr;
};

class PickerScreen final
    : public BotScreen<urnet::SidecarModelPickerViewController, urnet::SidecarModelPickerSnapshot> {
 public:
  // The route (BotLink.hpp): "" or a type of task for the person's own runs, "choice" for
  // one model that BotLink::takesModel gets, or a program's (ProgramModelRoute).
  PickerScreen(const ScreenContext& context, BotLinkPtr link);
#ifdef UR_DEVELOPER_SHELL
  // As a person left it who opened how the tags are made.
  void ShowMethod(const urnet::SidecarModelPickerSnapshot& sample);
#endif

 protected:
  void Draw(const urnet::SidecarModelPickerSnapshot* snapshot) override;
  void OnInner() override { rows_.RedrawRows(); }

 private:
  using Snapshot = urnet::SidecarModelPickerSnapshot;
  void MakeHead();
  void MakeTail();
  void MakeMethod();
  void MakeCombination();
  void DrawHead(const Snapshot& snapshot);
  void DrawTail(const Snapshot& snapshot);
  void DrawNoModel(const Snapshot* snapshot);
  void DrawDownload(Row& row, const urnet::SidecarNoModelWay& way);
  void DrawInner();
  void DrawMethod(const Snapshot& snapshot);
  void DrawCombination(const Snapshot& snapshot);
  void DrawSheets();
  // The pick is saved, or the caller's model chosen: this page has nothing left to ask.
  void Finish(const Snapshot& snapshot);
  void OpenTiers();
  void OpenFix(const std::string& fix, const std::string& provider = {});
  void OpenSession(const std::string& offer);

  std::string use_;
  bool done_ = false;
  std::string openFor_;  // the inner page that stands there
  bool method_ = false;
  ModelActs acts_;
  std::optional<Snapshot> page_;  // less its rows, which the list holds

  Column head_;
  Filters* tasks_ = nullptr;
  MessageCard unreadable_;
  MessageCard failed_;
  Gtk::Label* recommendedTitle_ = nullptr;
  ModelCards recommended_;
  Gtk::Label* baseline_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  std::string query_;
  MessageCard none_;
  HeadRead read_;
  WindowedList<urnet::SidecarModelRow> rows_;
  Column tail_;
  Gtk::Label* localNone_ = nullptr;
  KeyedGroup ownPlan_;
  KeyedGroup ownKey_;
  Gtk::Label* searchesTitle_ = nullptr;
  KeyedGroup searches_;
  Group options_;
  Row* showAll_ = nullptr;
  KeyedGroup tiersOff_;
  Row* methodRow_ = nullptr;

  // in the place of all of that, for a person without a model
  MessageCard noModelFailed_;
  NoModelView* noModel_ = nullptr;

  Column methodPage_;
  KeyedGroup examples_;
  Gtk::Label* sourcesTitle_ = nullptr;
  KeyedGroup sources_;

  Column combination_;
  KeyedGroup what_;
  Gtk::Button* usePick_ = nullptr;
  std::string pickKey_;
  std::string pickRevision_;
  KeyedGroup file_;
  KeyedGroup cells_;
  KeyedGroup figures_;
  Gtk::Label* source_ = nullptr;
  KeyedGroup seller_;
  Gtk::Label* alternatesTitle_ = nullptr;
  KeyedGroup alternates_;

  std::unique_ptr<PickSheet> pick_;
  std::unique_ptr<AttachedTask> session_;
  std::unique_ptr<TiersTask> tiers_;
};

}  // namespace urnw::sidecar::bot
