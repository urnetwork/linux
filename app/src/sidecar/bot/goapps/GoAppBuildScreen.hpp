// T73: the source of a Go app, what its build does or found, and the file that was built
// last. An error opens its line in the editor (T44), beside the errors where the window has
// room for both, so the list stays where it is. The route's argument is the Go app's key,
// its folder or a file in that. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/files/FileScreen.hpp"
#include "sidecar/bot/goapps/GoAppParts.hpp"
#include "sidecar/bot/goapps/GoAppSheets.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/HeldRows.hpp"
#include "sidecar/bot/programs/ProgramRows.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class GoAppBuildScreen final
    : public BotScreen<urnet::SidecarGoAppViewController, urnet::SidecarGoAppSnapshot> {
 public:
  GoAppBuildScreen(const ScreenContext& context, BotLinkPtr link);

#ifdef UR_DEVELOPER_SHELL
  FileScreen* editor() const { return editor_; }
#endif

 protected:
  void Draw(const urnet::SidecarGoAppSnapshot* snapshot) override;
  void OnInner() override;

 private:
  using Fault = urnet::SidecarGoAppFault;

  void DrawBuild();
  void DrawFaults();
  void DrawFault(Row& row, const Fault& fault);
  void DrawFile();
  void DrawSources();
  void DrawParts();
  void AskModules();
  // A file of the source, by its address, at a line from 1, or 0 for none.
  void Edit(const std::string& address, int64_t line);
  void OpenEditor(const std::string& address, int64_t line);
  void MarkOpen(const std::string& address, int64_t line);
  // The editor is done with its file.
  void OnEdited();

  std::optional<urnet::SidecarGoAppSnapshot> shown_;  // without the rows of its errors
  HeldRows<Fault> held_;
  GoAppAct act_;

  Column content_;
  ReadBox read_{content_, 6};
  FailedLine problem_;
  Gtk::Label* cannotBuild_ = nullptr;
  Group building_;
  GoAppBuildLine build_{act_};
  Gtk::Label* toolsFirst_ = nullptr;
  Gtk::Label* ended_ = nullptr;
  Gtk::Label* endedWhy_ = nullptr;
  KeyedGroup modules_;
  Gtk::Label* faultsTitle_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  Filters* files_ = nullptr;
  Gtk::Label* noneFound_ = nullptr;
  KeyedGroup faults_;
  RowSections sections_;
  KeyedGroup more_;
  Gtk::Label* fileKept_ = nullptr;
  Gtk::Label* fileTitle_ = nullptr;
  FactsCard file_;
  Gtk::Label* moved_ = nullptr;
  Gtk::Label* olderGo_ = nullptr;
  GoAppHole hole_;
  Gtk::Label* folder_ = nullptr;
  MessageCard noSource_;
  KeyedGroup sources_;
  Gtk::Label* moreFiles_ = nullptr;

  GoAppSheets sheets_;
  std::string menu_ = "none yet";

  // the file that is open, and where to go once it is closed
  FileScreen* editor_ = nullptr;
  std::string edited_;  // its address
  std::string opened_;  // the row it was opened from
  struct Place {
    std::string address;
    int64_t line = 0;
  };
  std::optional<Place> next_;
};

}  // namespace urnw::sidecar::bot
