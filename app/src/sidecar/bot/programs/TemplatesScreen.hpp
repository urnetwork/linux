// The release's templates and all that installing one does (T50, T51): the choices, then
// the whole of the plan on a page of its own before it is agreed to, then what was made.
// The update and the drafts of a program that was made from one begin at their choices.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/ReviewPanel.hpp"
#include "sidecar/bot/programs/ScheduleParts.hpp"

namespace urnw::sidecar::bot {

// The person's own repositories, by name: the sdk knows each by its key, which nobody reads.
class OwnRepositorySheet : public LiveSheet {
 public:
  OwnRepositorySheet(Gtk::Widget& over, std::function<void(const std::string& key)> picked,
                     std::function<void()> retry);
  void Show(const urnet::SidecarTemplateForm& form);

 private:
  const std::function<void(const std::string& key)> picked_;
  KeyedGroup rows_;
  ReadBox read_{rows_};
};

class TemplatesScreen final : public BotScreen<urnet::SidecarTemplatesViewController,
                                               urnet::SidecarTemplatesSnapshot> {
 public:
  TemplatesScreen(const ScreenContext& context, BotLinkPtr link);
  void PickRepository();

 protected:
  void Draw(const urnet::SidecarTemplatesSnapshot* snapshot) override;

 private:
  // What was chosen on another page for the plan of a version: handed over once this
  // page is in sight again.
  struct Chosen {
    int64_t version = 0;
    bool reviewer = false;
    std::string model;
    std::string quote;
  };

  void MakeForm();
  void DrawList();
  void DrawForm();
  void DrawRepositoryWhy();
  void DrawPlan();
  void MakeWhat(const urnet::SidecarTemplatePlan& plan);
  void MakeTeach(const urnet::SidecarTemplatePlan& plan);
  void MakeWork(const urnet::SidecarTemplatePlan& plan);
  void MakeRuns(const urnet::SidecarTemplatePlan& plan);
  void AddFiles(const std::vector<urnet::SidecarTemplateFile>& files);
  void DrawReceipt();
  void DrawFile();
  void PickDraftModel();
  void PickReviewer(const std::string& model);
  void HandOver();
  int64_t version() const;
  std::string ActWords() const;
  std::string FormTitle() const;

  const bool installs_;  // from the list, and not the change of an installed one
  std::optional<urnet::SidecarTemplatesSnapshot> shown_;
  std::optional<Chosen> chosen_;

  Column list_;
  KeyedGroup templates_;
  Column form_;
  ReadBox read_;

  Gtk::Label* summary_ = nullptr;
  KeyedGroup needs_;
  // the eval suite alone: measure what is there, or teach the agents a library
  Choice* teaches_ = nullptr;
  Gtk::Label* teachLine_ = nullptr;
  FormField* repository_ = nullptr;
  // one of the person's own in its place, or the way to pick one
  KeyedGroup own_;
  // why the repository gets no plan, and the way out of it
  Gtk::Box repositoryWhy_{Gtk::Orientation::VERTICAL, 8};
  FailedLine repositoryProblem_;
  Gtk::Box repositoryWay_{Gtk::Orientation::VERTICAL, 0};
  std::string wayShown_;
  FormField* library_ = nullptr;
  KeyedGroup fixed_;
  Gtk::Widget* whenTitle_ = nullptr;
  Choice* every_ = nullptr;
  WhenRows* when_ = nullptr;
  KeyedGroup zone_;
  Group* drafting_ = nullptr;
  Row* drafts_ = nullptr;
  Gtk::Label* draftsOnly_ = nullptr;
  std::string formOf_;  // the template whose choices are in the fields

  Column plan_;       // what stops it, and what it is for
  ReviewAsks asks_;
  Column planRest_;
  std::string planShown_;
  std::vector<Row*> changes_;  // rows that make the plan anew
  Column receipt_;
  std::string receiptShown_;

  std::unique_ptr<LiveSheet> sheet_;  // a check, or the instructions
  std::unique_ptr<OwnRepositorySheet> repositories_;
  std::unique_ptr<DiffSheet> file_;
  std::string fileShown_;

  ReviewFoot foot_;
  Foot open_;
  Gtk::Box feet_{Gtk::Orientation::VERTICAL, 8};
};

}  // namespace urnw::sidecar::bot
