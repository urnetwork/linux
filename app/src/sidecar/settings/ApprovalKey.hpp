// Settings, Privacy: the approval key of this computer, a security key with a fingerprint
// reader that the core asks itself, and the person's keys on their other devices
// (DESIGN.md §16.6). A Flatpak reaches no security key, so there it isn't shown. GTK main
// loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/Page.hpp"
#include "sidecar/Screen.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {

// What the controller gives, in the shape that ControllerHolder reads: its whole page at
// once.
class ApprovalKeyController {
 public:
  ApprovalKeyController() = default;
  explicit ApprovalKeyController(urnet::SidecarPresenceKeyViewController controller)
      : controller_(std::move(controller)) {}
  explicit operator bool() const { return static_cast<bool>(controller_); }
  auto addListener(std::function<void()> heard) const {
    return controller_.addListener(std::move(heard));
  }
  std::optional<urnet::SidecarPresenceKeySnapshot> getSnapshotSince(int64_t version) const {
    std::optional<urnet::SidecarPresenceKeySnapshot> now = controller_.getSnapshot();
    if (!now || now->version <= version) return std::nullopt;
    return now;
  }
  void start() const { controller_.start(); }
  void stop() const { controller_.stop(); }
  void close() const { controller_.close(); }
  void refresh() const { controller_.refresh(); }
  void add() const { controller_.add(); }
  void remove(const std::string& key) const { controller_.remove(key); }

 private:
  urnet::SidecarPresenceKeyViewController controller_;
};

class ApprovalKeyPart : public Gtk::Box {
 public:
  using Snapshot = urnet::SidecarPresenceKeySnapshot;
  using Holder = ControllerHolder<ApprovalKeyController, Snapshot>;

  // Whether this computer can have a key at all.
  static bool CanBeHere();

  ApprovalKeyPart();
  // The page's own holder of the controller, which it makes with Hold.
  void SetHolder(Holder& holder) { holder_ = &holder; }
  void Show(const Snapshot* snapshot);

 private:
  void ShowOwn(const Snapshot& now);
  void ShowOthers(const Snapshot& now);
  void AskToAdd();
  void AskToRemove(const std::string& key, const std::string& device);
  void Act(std::function<void(const ApprovalKeyController&)> act);

  Holder* holder_ = nullptr;
  Column column_;
  MessageCard outcome_;
  MessageCard message_;
  KeyedGroup own_;
  Gtk::Label* note_ = nullptr;
  Gtk::Label* othersTitle_ = nullptr;
  KeyedGroup others_;
};

}  // namespace urnw::sidecar::settings
