// Change to yearly: the sheet that shows what a monthly card plan pays today
// for a year, and the button that pays it (owner, 2026-12-22). The sdk's
// PlanChangeViewController decides everything; PlanChange.hpp is what the sheet
// has for its state. One controller per opening, closed with the sheet: a
// payment that was sent is not taken back then, so the window reads the balance
// again once it closed.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include <gtkmm.h>

#include "PlanChange.hpp"
#include "SdkHost.hpp"

namespace urnw {

class PlanChangeSheet : public Gtk::Window {
 public:
  PlanChangeSheet(Gtk::Window& parent, SdkHost& host);
  ~PlanChangeSheet() override;

  // Reads what the change costs and presents the sheet.
  void Open();

  // The sheet closed: by itself, with why, or by the user (Leave::Stay).
  std::function<void(plan_change::Leave)> on_closed;

 private:
  // The sdk's controller for this opening; without one the sheet says that
  // nothing was started.
  void StartController();
  void StopController();
  void Apply(plan_change::PlanChangeView view);
  void Render();
  void RunCommand();
  void OpenConfirmation();

  SdkHost& host_;
  // the listener goes before its controller
  std::optional<urnet::PlanChangeViewController> controller_;
  std::optional<urnet::Sub> controllerSub_;
  // moves on with each controller: a post of the one before lands nowhere
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);
  plan_change::PlanChangeView view_;
  plan_change::Leave left_ = plan_change::Leave::Stay;

  Gtk::Box* lines_ = nullptr;
  Gtk::Spinner* ring_ = nullptr;
  Gtk::Label* message_ = nullptr;
  Gtk::Button* command_ = nullptr;
};

}  // namespace urnw
