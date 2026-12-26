// Who may use one repository, under its name and address in Storage: whether the Team sees it
// and can ask, and who has access, which the person ends here. Only the device that
// administers it can; any other says which one that is. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>

#include "sidecar/Page.hpp"
#include "sidecar/account/StepSheet.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {

class RepositoryAccess {
 public:
  using Controller = urnet::SidecarTeamProjectsViewController;
  using Snapshot = urnet::SidecarTeamProjectsSnapshot;
  using Act = std::function<void(std::function<void(const Controller&)>)>;
  // At the end of `into`; its question stands over `over`.
  RepositoryAccess(Gtk::Widget& over, Column& into, Act act);

  // The repository whose page is open, by its id and the name that the page has for it, which
  // is what the Team will read. "" for none: nothing shows then.
  void Open(const std::string& key, const std::string& name);
  void Show(const Snapshot* snapshot);

 private:
  using Page = urnet::SidecarTeamProjectPage;
  using Access = urnet::SidecarTeamProjectAccess;

  void DrawAccess(Row& row, const Access& access);
  void ShowEnd(const Page* page);

  const Act act_;
  std::string key_;
  std::string name_;
  MessageCard notice_;
  Gtk::Label* title_ = nullptr;
  HeadRead read_;
  KeyedGroup shown_;
  Gtk::Label* elsewhere_ = nullptr;
  Gtk::Label* who_ = nullptr;
  Gtk::Label* nobody_ = nullptr;
  KeyedGroup people_;
  account::StepSheet end_;
  int64_t endId_ = 0;
};

}  // namespace urnw::sidecar::storage
