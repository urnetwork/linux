// One Go app (T76), in the pane beside the list it stands in or over it: what waits for the
// person, where it runs and how that goes, its addresses, its log's last lines, what it may
// do and spend, its source, and what it did. The controller holds one Go app; this draws it
// on a column of the screen it is on, and says what stands in that screen's bar and foot.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Page.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/goapps/GoAppAsks.hpp"
#include "sidecar/bot/goapps/GoAppLog.hpp"
#include "sidecar/bot/goapps/GoAppParts.hpp"
#include "sidecar/bot/goapps/GoAppSheets.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class GoAppPage {
 public:
  using Controller = urnet::SidecarGoAppViewController;
  using Snapshot = urnet::SidecarGoAppSnapshot;
  struct Screen {
    Gtk::Widget& over;
    ScreenContext context;
    GoAppAct act;
    // whose log is read, "" for this device's
    std::function<void(const std::string& device)> logOf;
    std::function<void()> changed;  // the title, the menu or the foot
  };

  GoAppPage(Column& into, Screen screen);
  ~GoAppPage();

  // Another Go app, by its key and the name it is known by until it is read.
  void Enter(const std::string& key, const std::string& name);
  // None: the sheets over it go.
  void Leave();
  // Each snapshot once, or null where there is no controller to be had.
  void Draw(const Snapshot* snapshot);
  void DrawLog(const urnet::SidecarGoAppLogSnapshot* snapshot);

  const std::string& key() const { return key_; }
  std::string title() const;
  // What the menu offers, and a word for that: it is made anew only as this changes.
  std::vector<Action> menu();
  std::string menuKey() const;
  std::vector<FootButton> foot() const;
  GoAppSheets& sheets() { return sheets_; }

 private:
  bool isRead() const;
  void Redraw();
  void DrawNow();
  void DrawAddresses();
  void DrawPermissions();
  void DrawSource();
  void DrawActs();
  void AskWithdraw(const urnet::SidecarGoAppPermission& permission);

  const Screen screen_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::string key_;
  std::string name_;
  std::optional<Snapshot> shown_;  // without its errors
  int64_t faultCount_ = 0;
  std::string logDevice_;
  std::string logDeviceName_;

  Column content_;
  ReadBox read_{content_, 6};
  FailedLine problem_;
  GoAppAsks asks_;
  KeyedGroup now_;
  Gtk::Box buildBox_{Gtk::Orientation::VERTICAL, 0};
  GoAppBuildLine build_{screen_.act};
  Gtk::Label* slow_ = nullptr;
  KeyedGroup runOn_;
  Gtk::Label* agent_ = nullptr;
  Gtk::Label* goesOn_ = nullptr;
  Gtk::Label* data_ = nullptr;
  Gtk::Label* cannotBuild_ = nullptr;
  KeyedGroup addresses_;
  Gtk::Label* strangers_ = nullptr;
  GoAppHole hole_;
  GoAppLogTail log_;
  Gtk::Label* nothing_ = nullptr;
  KeyedGroup permissions_;
  KeyedGroup budget_;
  KeyedGroup source_;
  Gtk::Label* didTitle_ = nullptr;
  KeyedGroup acts_;

  GoAppSheets sheets_;
  sigc::connection minute_;
};

}  // namespace urnw::sidecar::bot
