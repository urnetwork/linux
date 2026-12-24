// The start of an enclave of the person's own (T3, T67): a saved one or a new one, its
// machine, who runs it and whether its month is set aside, and then the terms that this
// device was answered, with what has to be read first. In a sheet of its own (T3) and in
// the plans' (T67). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnet {
class SidecarComputePlansViewController;
struct SidecarComputeLaunch;
struct SidecarComputePlansSnapshot;
}  // namespace urnet

namespace urnw::sidecar::bot {

class LaunchBody : public Column {
 public:
  using Controller = urnet::SidecarComputePlansViewController;
  struct Actions {
    std::function<void(std::function<void(const Controller&)>)> act;
    std::function<void()> openCloud;  // a cloud account of the person's own
  };
  explicit LaunchBody(Actions actions);
  // A snapshot whose `launch` is there.
  void Show(const urnet::SidecarComputePlansSnapshot& snapshot);
  // All that the person accepts there, "" while nothing asks. The page says once its end
  // was on the screen, and only then can it be accepted.
  const std::string& request() const { return request_; }
  void TellSeen();

 private:
  void MakeChoice();
  void DrawEnclaves(const urnet::SidecarComputePlansSnapshot& snapshot, bool shows);
  void DrawChoice(const urnet::SidecarComputePlansSnapshot& snapshot, bool shows);
  void DrawTerms(const urnet::SidecarComputeLaunch& launch);

  const Actions actions_;
  Gtk::Widget* loading_ = nullptr;
  MessageCard failed_;
  Gtk::Label* runningTitle_ = nullptr;
  KeyedGroup running_;
  Gtk::Label* stoppedTitle_ = nullptr;
  KeyedGroup stopped_;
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
  std::string request_;
  std::optional<urnet::SidecarComputeDisclosure> asks_;
  std::string told_;  // the disclosure that the controller was told was seen
};

}  // namespace urnw::sidecar::bot
