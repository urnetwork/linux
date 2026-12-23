// Edit inbox (B9): what the person calls one of their inboxes, whether All inboxes takes
// its mail, and Delete address.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {

class EditInboxSheet : public Sheet {
 public:
  using Edit = urnet::SidecarMailInboxEditViewController;
  using EditSnapshot = urnet::SidecarMailInboxEditSnapshot;

  // `deleted` hears that the address is gone, and the sheet with it.
  EditInboxSheet(Gtk::Widget& over, const std::string& address, std::function<void()> deleted);
  // It has a controller of its own, for as long as it is open.
  void Connect(Host& host);
  void Show(const EditSnapshot* snapshot);

 private:
  void Act(std::function<void(const Edit&)> act);
  void AskDelete();

  const std::string address_;
  const std::function<void()> deleted_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::optional<int64_t> filled_;
  bool only_ = false;
  bool over_ = false;

  Gtk::Box* page_ = nullptr;
  ReadBox* read_ = nullptr;
  TextField* name_ = nullptr;
  Row* inAll_ = nullptr;
  Gtk::Label* said_ = nullptr;
  Gtk::Button* delete_ = nullptr;
  std::unique_ptr<ControllerHolder<Edit, EditSnapshot>> edit_;
};

}  // namespace urnw::sidecar::burner
