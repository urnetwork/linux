// The sheets of Support: its notice (S3), what to add to a message (S2), the support
// bundle whole, what the person's agents may do, and the erasure of the person's own
// record of an item they deleted. Each draws the snapshot it is given.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/settings/DisclosureView.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::support {

using Snapshot = urnet::SidecarSupportSnapshot;
using Controller = urnet::SidecarSupportViewController;
// Asks something of the controller, on its worker.
using Asks = std::function<void(std::function<void(const Controller&)>)>;

// The notice whole: who reads what is sent, what could be exposed and what stays
// private, in the policy's own words and their language. Until the person has said
// they understand it, it asks; later it only shows.
class NoticeSheet : public LiveSheet {
 public:
  NoticeSheet(Gtk::Widget& over, Asks ask, bool asksFirst, std::function<void()> left);
  void Show(const Snapshot& snapshot);

 private:
  const Asks ask_;
  Gtk::Label error_;
  DisclosureView text_;
  Foot foot_;
  std::string opened_;
};

// Pictures the person picks, the support bundle and this computer's logs. Each can be seen first, and
// nothing goes unless it is switched on.
class AttachSheet : public LiveSheet {
 public:
  AttachSheet(Gtk::Widget& over, Asks ask, std::function<void()> pick, std::function<void()> left);
  // `picking` while pictures are being copied in, `failed` where one couldn't be.
  void Show(const Snapshot& snapshot, bool picking, bool failed);

 private:
  void ShowPictures(const std::vector<urnet::SidecarSupportFile>& files, bool canAdd);
  void OpenPicture(const urnet::SidecarSupportFile& file);
  void ShowLogs(const Snapshot& snapshot);

  const Asks ask_;
  const std::function<void()> pick_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  KeyedGroup screenshot_;
  Gtk::FlowBox pictures_;
  std::vector<std::string> pictureKeys_;
  Gtk::Button* more_ = nullptr;
  Gtk::Label* refused_ = nullptr;
  KeyedGroup bundle_;
  KeyedGroup logs_;
  Foot foot_;
};

// This computer's logs whole, as they would go: masked by the sdk, and added only from here.
class DeviceLogsSheet : public LiveSheet {
 public:
  using Main = std::function<void(std::function<void()>)>;
  DeviceLogsSheet(Gtk::Widget& over, Asks ask, Main main, std::function<void()> left);
  void Show(const urnet::SidecarSupportDeviceLogs& logs);

 private:
  void Read(int64_t parts);

  const Asks ask_;
  const Main main_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  Gtk::TextView lines_;
  Gtk::Label* full_ = nullptr;
  Foot foot_;
  std::string read_;  // the text that was asked for, by its size
  bool there_ = false;
};

// Every event of the support bundle, as support would read it.
class BundleSheet : public LiveSheet {
 public:
  BundleSheet(Gtk::Widget& over, Asks ask, std::function<void()> left);
  void Show(const urnet::SidecarSupportBundle& bundle);

 private:
  Gtk::Box content_{Gtk::Orientation::VERTICAL, 8};
  Gtk::Label* count_ = nullptr;
  Gtk::Label* omitted_ = nullptr;
  Gtk::TextView lines_;
  ReadBox read_{content_, 4};
  Foot foot_;
};

// What the person's agents may do here (COMPUTE 28.6).
class AgentsSheet : public LiveSheet {
 public:
  using Automatic = urnet::SidecarSupportAutomaticSnapshot;
  AgentsSheet(Gtk::Widget& over, Asks ask, std::function<void(bool on)> setAutomatic,
              std::function<void()> left);
  // `automatic`: the reports that go by themselves, where the switch shows here.
  void Show(const Snapshot& snapshot, const std::optional<Automatic>& automatic);

 private:
  const Asks ask_;
  const std::function<void(bool on)> setAutomatic_;
  Gtk::Label error_;
  KeyedGroup may_;
  KeyedGroup reports_;
  Foot foot_;
};

class ErasureSheet : public LiveSheet {
 public:
  ErasureSheet(Gtk::Widget& over, Asks ask, std::function<void()> left);
  void Show(const urnet::SidecarSupportErasure& erasure);

 private:
  const Asks ask_;
  Gtk::Label* words_ = nullptr;
  Gtk::Label* team_ = nullptr;
  Foot foot_;
};

}  // namespace urnw::sidecar::support
