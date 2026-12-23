// A new harness in the cloud (T3): an enclave of the person's own, on the machine and
// the seller they choose, in three steps on one sheet: the choice, the terms that this
// device was answered with whatever has to be read before them, and the start. The
// button starts the terms on the sheet and nothing else. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>

#include <gtkmm.h>

#include "sidecar/Host.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnet {
class SidecarComputePlansViewController;
struct SidecarComputeLaunch;
struct SidecarComputePlansSnapshot;
}  // namespace urnet

namespace urnw::sidecar::bot {

// The controller of the plans, told what this build is and who is signed in: a
// disclosure is accepted by a member. On the worker.
urnet::SidecarComputePlansViewController OpenPlans(
    const urnet::Sidecar& sidecar, const urnet::Api& api,
    const std::function<std::optional<Host::Member>()>& member);

class CreateHarnessSheet : public LiveSheet {
 public:
  using Controller = urnet::SidecarComputePlansViewController;
  struct Actions {
    std::function<void(std::function<void(const Controller&)>)> act;
    std::function<void()> openCloud;  // a cloud account of the person's own
  };
  CreateHarnessSheet(Gtk::Widget& over, Actions actions, std::function<void()> left);
  // A snapshot whose `launch` is there.
  void Show(const urnet::SidecarComputePlansSnapshot& snapshot);

 private:
  void MakeChoice();
  void DrawChoice(const urnet::SidecarComputePlansSnapshot& snapshot, bool shows);
  void DrawTerms(const urnet::SidecarComputeLaunch& launch);
  void DrawFoot(const urnet::SidecarComputePlansSnapshot& snapshot);

  const Actions actions_;
  Column body_;
  Gtk::Widget* loading_ = nullptr;
  MessageCard failed_;
  KeyedGroup enclaves_;
  Gtk::Box naming_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Entry name_;
  bool named_ = false;
  Gtk::Label* machines_ = nullptr;
  KeyedGroup shapes_;
  Gtk::Label* shapeMore_ = nullptr;
  Gtk::Label* sellersTitle_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  KeyedGroup sellers_;
  MessageCard noSellers_;
  Gtk::Button* more_ = nullptr;
  Group cloud_;
  Group reserves_;
  Row* reserve_ = nullptr;
  Gtk::Label* reserveNote_ = nullptr;

  Column terms_;
  std::string termsDigest_;
  std::string told_;  // the disclosure that is known to have been shown

  Gtk::Box foot_{Gtk::Orientation::VERTICAL, 8};
  Gtk::Label* state_ = nullptr;
  FailedLine why_;
  Gtk::Label* reason_ = nullptr;
  Gtk::Button* next_ = nullptr;
  Gtk::Button* leave_ = nullptr;
  std::string offer_;
};

}  // namespace urnw::sidecar::bot
