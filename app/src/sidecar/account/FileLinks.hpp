// Sharing a file by link (BR1, owner decision 1433): the links under Bridge's devices, the
// sheet that makes one, and the sheet that opens one. The sdk has every rule; here the file is
// the person's own, by its path, and nothing is copied.
//
// A link is a secret: it is never drawn, and stands in no title, list, notice or log.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>

#include <gtkmm.h>

#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

class FileLinks {
 public:
  using Controller = urnet::SidecarFileLinksViewController;
  using Snapshot = urnet::SidecarFileLinksSnapshot;
  using Holder = ControllerHolder<Controller, Snapshot>;

  // Adds its group to `into`, whose page is `over`.
  FileLinks(Gtk::Widget& over, Host& host, Column& into);
  ~FileLinks();
  FileLinks(const FileLinks&) = delete;
  FileLinks& operator=(const FileLinks&) = delete;

  // The page's own, whose snapshots Show gets.
  void Take(Holder& holder) { holder_ = &holder; }
  // Null where there is no controller to be had: the group is not there.
  void Show(const Snapshot* snapshot);

#ifdef UR_DEVELOPER_SHELL
  // The sheets of a sample, whose steps say what they show.
  void ShowMakeSample(const Snapshot& sample);
  void ShowOpenSample(const Snapshot& sample);
#endif

 private:
  class MakeSheet;
  class OpenSheet;

  void Act(std::function<void(const Controller&)> act);
  void PickFile();
  void DrawLink(Row& row, const urnet::SidecarFileLink& link);
  void CopyMade();
  std::string WhileText() const;

  Gtk::Widget& over_;
  Host& host_;
  Holder* holder_ = nullptr;
  Snapshot shown_;
  Gtk::Label* title_ = nullptr;
  HeadRead read_;
  MessageCard failed_;
  std::string problem_;  // of the file that was picked
  KeyedGroup rows_;
  std::unique_ptr<MakeSheet> make_;
  std::unique_ptr<OpenSheet> open_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace urnw::sidecar::account
