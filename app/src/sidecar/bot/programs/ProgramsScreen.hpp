// Every program (T13): what works or waits on the person first, by name, by what it does
// and by where it runs in a long list. One opens beside the list, or over it (T14). A
// row's bar opens the plan, and what waits on the person its run. Under them stand the
// person's Go apps, a list and a controller of their own (T76). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/RunOpener.hpp"
#include "sidecar/bot/goapps/GoAppHost.hpp"
#include "sidecar/bot/goapps/GoAppNew.hpp"
#include "sidecar/bot/goapps/GoAppsGroup.hpp"
#include "sidecar/bot/programs/HeldRows.hpp"
#include "sidecar/bot/programs/ProgramPage.hpp"
#include "sidecar/bot/programs/ProgramRows.hpp"

namespace urnw::sidecar::bot {

class ProgramsScreen final
    : public GoAppHost<
          BotScreen<urnet::SidecarProgramsViewController, urnet::SidecarProgramsSnapshot>> {
 public:
  // The route of T14 names a program and that of T76 a Go app, which opens over the list.
  ProgramsScreen(const ScreenContext& context, BotLinkPtr link);

#ifdef UR_DEVELOPER_SHELL
  void ShowSample(const urnet::SidecarProgramsSnapshot& list,
                  const std::optional<urnet::SidecarProgramSnapshot>& program = {});
  // The Go apps under them, and one that is open with its log.
  void ShowGoApps(const urnet::SidecarGoAppsSnapshot& list,
                  const std::optional<urnet::SidecarGoAppSnapshot>& app = {},
                  const std::optional<urnet::SidecarGoAppLogSnapshot>& log = {});
  GoAppNew& newGoApp() { return newGoApp_; }
  GoAppSheets& goAppSheets() { return goApp().sheets(); }
#endif

 protected:
  void Draw(const urnet::SidecarProgramsSnapshot* snapshot) override;
  void OnInner() override;
  // The page's bar and foot where one is open, and else the list's.
  void DrawParts() override;

 private:
  using RowT = urnet::SidecarProgramRow;
  using ProgramHolder =
      ControllerHolder<urnet::SidecarProgramViewController, urnet::SidecarProgramSnapshot>;
  using MemoryHolder =
      ControllerHolder<urnet::SidecarMemoryViewController, urnet::SidecarMemorySnapshot>;
  struct Told;

  void OpenProgram(const std::string& program);
  void LeaveProgram();
  void OpenGoAppOf(const std::string& key);
  void AskGoApps(std::function<void(const urnet::SidecarGoAppsViewController&)> act);
  void DrawGoApps(const urnet::SidecarGoAppsSnapshot* snapshot);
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
  // under the rest, or in a list of pages the way to them over it
  GoAppsGroup goApps_;
  GoAppsLink goAppsLink_;
  GoAppNew newGoApp_;
  ControllerHolder<urnet::SidecarGoAppsViewController, urnet::SidecarGoAppsSnapshot>*
      goAppsHeld_ = nullptr;

  ProgramHolder* program_ = nullptr;
  MemoryHolder* memory_ = nullptr;
  ProgramPage page_;
  std::string parts_ = "none yet";
  RunOpener opener_;
};

}  // namespace urnw::sidecar::bot
