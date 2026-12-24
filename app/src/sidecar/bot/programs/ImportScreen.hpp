// A program from a file (T17), read whole before anything of it is added: what the file
// says of itself, what stays behind in it, and each agent with its model, its tools and
// what it may spend. A file that holds skills shows as the skill it would import (T56).
// The system's dialog picks the file as the page opens. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/ReviewPanel.hpp"
#include "sidecar/bot/programs/SkillGetPage.hpp"

namespace urnw::sidecar::bot {

class ImportScreen final : public BotScreen<urnet::SidecarProgramImportViewController,
                                            urnet::SidecarProgramImportSnapshot> {
 public:
  ImportScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarProgramImportSnapshot* snapshot) override;
  void OnRequestSeen() override;

 private:
  // the file the worker opens
  struct Told {
    std::mutex lock;
    std::string path;
    std::string pack;  // the digest of one that holds skills
  };

  void Pick();
  void Read(const std::string& path);
  void DrawFile(const urnet::SidecarProgramImport& file);
  void AddAgent(const urnet::SidecarProgramImportAgent& agent);
  void DrawProblem();
  void ChooseModel(const std::string& agent);
  void DrawPack();
  void DrawFoot();

  const std::shared_ptr<Told> told_ = std::make_shared<Told>();
  ControllerHolder<urnet::SidecarProgramImportViewController,
                   urnet::SidecarProgramImportSnapshot>* reader_ = nullptr;
  ControllerHolder<urnet::SidecarSkillGetViewController, urnet::SidecarSkillGetSnapshot>* pack_ =
      nullptr;
  SkillGetPage skill_;
  std::string packOf_;  // whose page is open
  std::optional<urnet::SidecarProgramImportSnapshot> shown_;
  bool asked_ = false;    // the dialog was opened by itself, once
  bool noPath_ = false;   // what was picked is no file this app can open

  Gtk::Label* notice_ = nullptr;
  Column file_;
  std::string fileShown_;
  std::vector<std::pair<std::string, Row*>> models_;
  Gtk::Widget* reading_ = nullptr;
  MessageCard problem_;
  std::unique_ptr<PickSheet> choosing_;

  ReviewFoot foot_;
  Foot done_;
  Gtk::Box feet_{Gtk::Orientation::VERTICAL, 8};
};

}  // namespace urnw::sidecar::bot
