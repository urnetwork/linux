// Unsaved work (T85), from Left open: the folders of sessions whose work isn't saved
// anywhere else. They stay on this computer until it is, or until the person deletes them
// here (D-UI-142). A push is looked at as an approval is, whole, before it is sent, and what
// a delete takes is named before it goes. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/ApprovalParts.hpp"
#include "sidecar/bot/BotScreen.hpp"

namespace urnw::sidecar::bot {

class KeptScreen final
    : public BotScreen<urnet::SidecarKeptViewController, urnet::SidecarKeptSnapshot> {
 public:
  KeptScreen(const ScreenContext& context, BotLinkPtr link);
  ~KeptScreen() override;

#ifdef UR_DEVELOPER_SHELL
  void ShowDelete(const std::string& folder);
#endif

 protected:
  void Draw(const urnet::SidecarKeptSnapshot* snapshot) override;

 private:
  using Snapshot = urnet::SidecarKeptSnapshot;
  using Folder = urnet::SidecarKeptFolder;
  using Repository = urnet::SidecarKeptRepository;

  class PushSheet;
  class DeleteSheet;
  struct FolderCard {
    std::string key;
    Gtk::Label* title = nullptr;
    KeyedGroup* rows = nullptr;
  };

  void DrawFolders(const Snapshot& snapshot);
  void DrawFolder(Row& row, const Folder& folder, const Snapshot& snapshot);
  void DrawRepository(Row& row, const Folder& folder, const Repository& repository,
                      const Snapshot& snapshot);
  void DrawSheets();
  void AskDelete(const std::string& folder);

  std::optional<Snapshot> now_;
  std::string deleting_;  // the folder that is asked about
  std::string heard_;     // the notice that was heard last

  MessageCard notice_;
  HeadRead read_;
  Column page_;
  MessageCard low_;
  Column folders_;
  std::vector<FolderCard> cards_;
  std::unique_ptr<DeleteSheet> delete_;
  std::unique_ptr<PushSheet> push_;
};

}  // namespace urnw::sidecar::bot
