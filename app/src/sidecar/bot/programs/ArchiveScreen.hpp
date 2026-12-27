// A program's file (T15) or its link (T16): the whole of it, or a smaller one that a
// model makes for a goal and the person reads, changes and accepts. What leaves stands
// under the choices from the start and changes with them, until it is sent. A smaller
// program takes a step at a time, where Back goes to the one before. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/programs/ArchiveStep.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/ProgramFile.hpp"
#include "sidecar/bot/programs/ReviewPanel.hpp"

namespace urnw::sidecar::bot {

// One agent's instructions, changed whole. The proposal then comes back as another.
class InstructionsSheet : public LiveSheet {
 public:
  InstructionsSheet(Gtk::Widget& over, const std::string& agent, const std::string& text,
                    std::function<void(const std::string&)> save);

 private:
  std::string typed_;
};

class ArchiveScreen final : public BotScreen<urnet::SidecarProgramArchiveViewController,
                                             urnet::SidecarProgramArchiveSnapshot> {
 public:
  ArchiveScreen(const ScreenContext& context, BotLinkPtr link, bool shares);

 protected:
  void Draw(const urnet::SidecarProgramArchiveSnapshot* snapshot) override;
  void OnRequestSeen() override;

 private:
  // What leaves, whole. Drawn under the choices, and as a step of its own.
  struct Contents {
    Column body;
    KeyedGroup files;  // those no scan can read, each let along by itself
    std::string shown;
  };

  // Whom a link is for, where the network leaves a choice.
  struct Audience {
    Column body;
    Choice* choice = nullptr;
    Gtk::Label* note = nullptr;
    std::vector<std::string> audiences;
  };

  void MakeChoices();
  void DrawAudience(Audience& into, const urnet::SidecarProgramArchiveSnapshot& shown, bool here);
  void DrawChoices(const urnet::SidecarProgramArchiveSnapshot& shown, ArchiveStep step);
  void DrawEditor(const urnet::SidecarProgramArchiveSnapshot& shown);
  void DrawProposal(const urnet::SidecarProgramArchiveSnapshot& shown);
  void DrawContents(Contents& into, const urnet::SidecarProgramArchiveSnapshot& shown,
                    const ArchiveState& state);
  void DrawStep(const urnet::SidecarProgramArchiveSnapshot& shown, const ArchiveState& state);
  void DrawFoot(const urnet::SidecarProgramArchiveSnapshot& shown, const ArchiveState& state);
  void EditInstructions(const std::string& agent);
  void AskDiscard();
  void PickPlace(int64_t version);
  void PlaceFile();
  std::string ActWords() const;

  const bool shares_;
  std::optional<urnet::SidecarProgramArchiveSnapshot> shown_;

  Column choices_;
  Row* whole_ = nullptr;
  Row* smaller_ = nullptr;
  AnswerField* description_ = nullptr;
  FailedLine descriptionLong_;
  FormField* goal_ = nullptr;
  Audience audience_;  // of the whole program
  Row* history_ = nullptr;
  Gtk::Widget* reading_ = nullptr;
  ReviewAsks underAsks_;
  Contents under_;

  Column editor_;
  std::string editorShown_;
  ReviewAsks editorAsks_;
  Column proposal_;
  std::string proposalShown_;
  // the switches of the proposal shown, by the agent and by the citation
  std::vector<std::pair<std::string, Row*>> plans_;
  std::vector<std::pair<std::string, Row*>> citations_;
  Audience contentAudience_;  // of a smaller one, once what leaves is read
  ReviewAsks contentAsks_;
  Contents content_;

  ReviewFoot editorFoot_;
  ReviewFoot foot_;
  FailedLine problem_;
  Gtk::Label* saved_ = nullptr;
  Foot other_;  // of a proposal, and once it is done
  Gtk::Box feet_{Gtk::Orientation::VERTICAL, 8};
  std::unique_ptr<InstructionsSheet> instructions_;

  // the file, and where it goes once it is written
  enum class Placing { None, Going, Arrived, Failed };
  std::vector<Gtk::Label*> linkNotes_;  // on each of the two pages, of a link alone
  std::unique_ptr<StagedFile> file_;
  Glib::RefPtr<Gio::File> place_;
  Placing placing_ = Placing::None;
};

}  // namespace urnw::sidecar::bot
