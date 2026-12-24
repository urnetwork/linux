// What the checks of a program from a template found (T52), and what the evaluation of its
// rule measured (T53). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/ProgramRows.hpp"

namespace urnw::sidecar::bot {

class TemplateResultsScreen final : public BotScreen<urnet::SidecarTemplateResultsViewController,
                                                     urnet::SidecarTemplateResultsSnapshot> {
 public:
  TemplateResultsScreen(const ScreenContext& context, BotLinkPtr link, bool reports);

 protected:
  void Draw(const urnet::SidecarTemplateResultsSnapshot* snapshot) override;

 private:
  void DrawChecks();
  void DrawFindings();
  void DrawCheck(Row& row, const urnet::SidecarTemplateCheckRow& check);
  void DrawFinding(Row& row, const urnet::SidecarTemplateFinding& finding);
  void DrawFast();
  void DrawReport();
  void AddPull(Group& card, const urnet::SidecarTemplatePull& pull, const std::string& note);
  void AddDraft(const urnet::SidecarTemplateDraft& draft);

  const bool reports_;
  std::optional<urnet::SidecarTemplateResultsSnapshot> shown_;

  Column body_;
  ReadBox read_{body_, 5};
  FailedLine problem_;
  Column pulls_;
  std::string pullsShown_;
  KeyedGroup checks_;
  RowSections findings_;
  Column fast_;
  std::string fastShown_;
  Column report_;
  std::string reportShown_;
  std::unique_ptr<LiveSheet> sheet_;
};

}  // namespace urnw::sidecar::bot
