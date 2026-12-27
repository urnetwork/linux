// The files of a message to support that waits for the person's word. Each one is read whole
// as it is opened, and the sdk is told once it stands drawn before the person: the message
// can't be approved before that, and never where a file can't be drawn. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <set>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {
class Host;
}

namespace urnw::sidecar::settings {

class ApprovalFiles : public Gtk::Box {
 public:
  ApprovalFiles(Gtk::Widget& over, Host& host);
  ~ApprovalFiles() override;

  // Hidden for a request that has none.
  void Show(const std::string& approval, const std::optional<urnet::SidecarApprovalFiles>& files);

 private:
  void Draw();
  void Open(const urnet::SidecarApprovalFileCard& file);
  void OpenRead(int64_t index, const std::optional<urnet::SidecarApprovalFile>& file);
  void SayShown(const std::string& approval, int64_t index);

  Gtk::Widget& over_;
  Host& host_;
  std::string approval_;
  urnet::SidecarApprovalFiles files_;
  std::set<int64_t> opened_;
  std::set<int64_t> failed_;
  int64_t reading_ = -1;
  Gtk::Label* withheld_ = nullptr;
  KeyedGroup rows_;
  std::unique_ptr<LiveSheet> sheet_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace urnw::sidecar::settings
