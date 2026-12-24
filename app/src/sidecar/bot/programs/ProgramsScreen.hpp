// Every program (T13): what works or waits on the person first, by name, by what it does
// and by where it runs in a long list. One opens beside the list, or over it (T14). A
// row's bar opens the plan, and what waits on the person its run. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/RunOpener.hpp"
#include "sidecar/bot/programs/HeldRows.hpp"
#include "sidecar/bot/programs/ProgramPage.hpp"
#include "sidecar/bot/programs/ProgramRows.hpp"

namespace urnw::sidecar::bot {

class ProgramsScreen final
    : public BotScreen<urnet::SidecarProgramsViewController, urnet::SidecarProgramsSnapshot> {
 public:
  // The route of T14 names a program, which opens over the list.
  ProgramsScreen(const ScreenContext& context, BotLinkPtr link);

#ifdef UR_DEVELOPER_SHELL
  void ShowSample(const urnet::SidecarProgramsSnapshot& list,
                  const std::optional<urnet::SidecarProgramSnapshot>& program = {});
#endif

 protected:
  void Draw(const urnet::SidecarProgramsSnapshot* snapshot) override;
  void OnInner() override;

 private:
  using RowT = urnet::SidecarProgramRow;
  using ProgramHolder =
      ControllerHolder<urnet::SidecarProgramViewController, urnet::SidecarProgramSnapshot>;
  using MemoryHolder =
      ControllerHolder<urnet::SidecarMemoryViewController, urnet::SidecarMemorySnapshot>;
  struct Told;

  void OpenProgram(const std::string& program);
  void CloseProgram();
  // The page's bar and foot where one is open, and else the list's.
  void DrawParts();
  void DrawHead();
  void DrawFilters();
  void DrawRows();
  void DrawExternal();
  void AskStop(const std::string& program, const std::string& name);
  std::string OpenedKey() const { return openKey().empty() ? std::string() : page_.program(); }

  const std::shared_ptr<ProgramRowActs> acts_ = std::make_shared<ProgramRowActs>();
  const std::shared_ptr<Told> told_;
  std::optional<urnet::SidecarProgramsSnapshot> shown_;  // without its rows
  HeldRows<RowT> held_;
  // a list that grew past a page of rows is drawn as it is scrolled to, from then on
  bool large_ = false;

  Column head_;
  Gtk::SearchEntry* search_ = nullptr;
  Filters* filters_ = nullptr;
  HeadRead read_;
  Gtk::Label* partial_ = nullptr;
  MessageCard none_;
  RowSections sections_;
  WindowedList<RowT> rows_;
  Gtk::Label* externalTitle_ = nullptr;
  KeyedGroup external_;

  ProgramHolder* program_ = nullptr;
  MemoryHolder* memory_ = nullptr;
  ProgramPage page_;
  std::string parts_ = "none yet";
  RunOpener opener_;
};

}  // namespace urnw::sidecar::bot
