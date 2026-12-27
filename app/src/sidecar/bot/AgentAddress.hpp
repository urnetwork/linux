// The email address of one agent, on its own page (T8): made and deleted by the person after
// a question, and copied. How it stands and what can be done is the sdk's
// (sidecar_agent_mail_address_view_controller.go). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>

#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class AgentAddress {
 public:
  using Controller = urnet::SidecarAgentMailAddressViewController;
  using Snapshot = urnet::SidecarAgentMailAddressSnapshot;
  using Act = std::function<void(std::function<void(const Controller&)>)>;
  // At the end of `into`; its questions stand over `over`.
  AgentAddress(Gtk::Widget& over, Column& into, Act act);

  // `ended`: of an agent that has ended only an address that it has is shown.
  void Show(const Snapshot* snapshot, bool ended);
  bool isShown() const { return title_->get_visible(); }

 private:
  void AskCreate();
  void AskDelete();

  Gtk::Widget& over_;
  const Act act_;
  std::string address_;
  Gtk::Label* title_ = nullptr;
  KeyedGroup rows_;
  Gtk::Label* line_ = nullptr;
  Gtk::Label* said_ = nullptr;
};

}  // namespace urnw::sidecar::bot
