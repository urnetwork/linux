// The Bot's sessions (T9): every one by when it last ran, a search over what was said
// in them, going on with one on this device (T10), and one that another device runs,
// joined and written to beside the list. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/RunComposer.hpp"
#include "sidecar/bot/SentDraft.hpp"
#include "sidecar/bot/SwitchSheet.hpp"
#include "sidecar/bot/Transcript.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
class HiddenTextsDoor;
}

namespace urnw::sidecar::bot {

class SessionsScreen final : public ControllerScreen<urnet::SidecarSessionsViewController,
                                                     urnet::SidecarSessionsSnapshot> {
 public:
  // The route's argument is what /open looks for, "" for all of them.
  SessionsScreen(const ScreenContext& context, BotLinkPtr link);
  ~SessionsScreen() override;

 protected:
  void Draw(const urnet::SidecarSessionsSnapshot* snapshot) override;
  void OnInner() override { rows_.RedrawRows(); }

 private:
  using RowT = urnet::SidecarSessionRow;
  struct Told;

  void DrawRow(Gtk::Widget& card, const RowT& row);
  void DrawFilters(const urnet::SidecarSessionsSnapshot& snapshot);
  void DrawSearch(const urnet::SidecarSessionsSnapshot& snapshot);
  void DrawJoined(const urnet::SidecarSessionsSnapshot* snapshot);
  void DrawPrompt();
  void DrawFoot();
  void DrawSwitch(const urnet::SidecarSessionsSnapshot* snapshot);
  void OpenRun(std::function<void(BotLink::Run&)> ask);
  void TellDays();
  Glib::ustring GroupName(const std::string& period) const;

  const BotLinkPtr link_;
  const std::shared_ptr<Told> told_;

  WindowedList<RowT> rows_;
  SizeWatch watched_{rows_};
  Column head_;
  Gtk::SearchEntry* search_ = nullptr;
  Filters* devices_ = nullptr;
  std::string device_;
  MessageCard denied_;  // why none on another device can be joined
  std::string joinDeniedBy_;
  MessageCard line_;  // what the search came to
  settings::HiddenTextsDoor* hidden_ = nullptr;
  HeadRead read_;
  std::map<std::string, int64_t> groups_;
  std::string groupsShown_;
  bool ready_ = false;
  bool low_ = false;

  std::string footId_;  // what stands at the foot, or in the bar

  Gtk::Box joinedPage_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Label holder_;
  Gtk::Label work_;   // where T26 stands in a run of this device
  Gtk::Label files_;  // where its files can be opened
  JoinedList joined_;
  Composer prompt_;
  std::optional<urnet::SidecarSessionJoin> join_;
  SentDraft sent_;

  std::unique_ptr<SwitchSheet> switchSheet_;
  std::vector<sigc::connection> connections_;
};

}  // namespace urnw::sidecar::bot
