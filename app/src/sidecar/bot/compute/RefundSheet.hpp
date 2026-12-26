// Giving what is left of a credit back (T7, Credits): the question before it goes back to
// its card, with what came of it, and where to ask for one that a store sold.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// Its close is the person's at any time: a refund that was sent goes on.
class RefundSheet : public LiveSheet {
 public:
  // `send` gets the revision of the amount that is on the screen.
  RefundSheet(Gtk::Widget& over, std::function<void(const std::string& revision)> send,
              std::function<void()> left);
  void Show(const urnet::SidecarComputeRefund& refund);

 private:
  const std::function<void(const std::string&)> send_;
  std::string revision_;
  std::string state_;
  FailedLine failed_;
  Gtk::Label* said_ = nullptr;
  Gtk::Label* card_ = nullptr;
  Gtk::Label* stays_ = nullptr;
  Gtk::Label* after_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* leave_ = nullptr;
  Gtk::Button* act_ = nullptr;
};

// A store alone gives back what it sold, on a page of its own.
class StoreRefundSheet : public LiveSheet {
 public:
  StoreRefundSheet(Gtk::Widget& over, const std::string& refundBy,
                   std::function<void(const std::string& address)> open);

 private:
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
};

}  // namespace urnw::sidecar::bot
