// What a Go app printed: the last lines on its page (T76), and all of it on a page of its
// own, the newest line last. What the app itself said of it stands in quiet words and never
// as code, so that nothing a Go app prints looks like it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/CodeText.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/WindowedList.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/programs/HeldRows.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class GoAppLogLine : public Gtk::Box {
 public:
  GoAppLogLine();
  void Show(const urnet::SidecarGoAppLogRow& line);

 private:
  CodeText printed_;
  Gtk::Label* said_ = nullptr;
};

// Its last lines, or why there are none. The title and the way to all of them are over it.
class GoAppLogTail : public Column {
 public:
  explicit GoAppLogTail(std::function<void()> all);
  // `device` is the name of the one whose log it is, "" for this one. Null where it isn't
  // read, or there is no controller to be had.
  void Show(const urnet::SidecarGoAppLogSnapshot* snapshot, const std::string& device);
  void Clear();

 private:
  void Draw(const std::vector<urnet::SidecarGoAppLogRow>& lines);

  Gtk::Box line_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* all_ = nullptr;
  Gtk::Widget* loading_ = nullptr;
  Gtk::Label* none_ = nullptr;
  Gtk::Label* asOf_ = nullptr;
  Group card_;
  Gtk::Box lines_{Gtk::Orientation::VERTICAL, 4};
  HeldRows<urnet::SidecarGoAppLogRow> held_;
  std::string shown_;
};

class GoAppLogScreen final
    : public BotScreen<urnet::SidecarGoAppLogViewController, urnet::SidecarGoAppLogSnapshot> {
 public:
  // The route: GoAppLogRoute.
  GoAppLogScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarGoAppLogSnapshot* snapshot) override;

 private:
  const GoAppLogOf log_;
  Column head_;
  Gtk::SearchEntry* search_ = nullptr;
  HeadRead read_;
  Gtk::Label* asOf_ = nullptr;
  WindowedList<urnet::SidecarGoAppLogRow> list_;
  Gtk::Overlay over_;
  Gtk::Button* newest_ = nullptr;
};

}  // namespace urnw::sidecar::bot
