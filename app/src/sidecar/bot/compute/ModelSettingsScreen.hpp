// Settings › Models (T49): what each type of task runs on, who may read the work, where
// models may run (T62), how their calls leave (T24), which may run at all, and Reset. A
// rule that the team set shows locked. The pages it opens stand beside it or over it.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/WindowedList.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/TiersPage.hpp"
#include "sidecar/bot/compute/WaysView.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// What Reset picks for each type of task, read before the one press that does it.
class ModelResetSheet : public LiveSheet {
 public:
  ModelResetSheet(Gtk::Widget& over, ModelSettingsAct act, std::function<void()> left);
  void Show(const urnet::SidecarModelResetReview& review);

 private:
  const ModelSettingsAct act_;
  std::string revision_;
  KeyedGroup rows_;
  HeadRead read_;
  MessageCard changed_;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* reset_ = nullptr;
};

class ModelSettingsScreen final : public BotScreen<urnet::SidecarModelSettingsViewController,
                                                   urnet::SidecarModelSettingsSnapshot> {
 public:
  ModelSettingsScreen(const ScreenContext& context, BotLinkPtr link);
#ifdef UR_DEVELOPER_SHELL
  // With the page of the places open.
  void ShowPlaces(const urnet::SidecarModelSettingsSnapshot& sample);
#endif

 protected:
  void Draw(const urnet::SidecarModelSettingsSnapshot* snapshot) override;

 private:
  using Snapshot = urnet::SidecarModelSettingsSnapshot;
  // A country or the bloc, as a rule names it.
  struct Place {
    std::string key;
    std::string name;
    bool on = false;
  };

  void MakeList();
  void MakePlaces();
  void MakeAllowed();
  void DrawList(const Snapshot* snapshot);
  void DrawDefault(const Snapshot& snapshot);
  void DrawRules(const Snapshot& snapshot);
  void DrawCache(const Snapshot& snapshot);
  void DrawSearch(const Snapshot& snapshot);
  void DrawInner(const Snapshot* snapshot);
  void DrawPlaces(const Snapshot& snapshot);
  void DrawPlaceRows();
  void DrawAllowed(const urnet::SidecarModelAllowPage& page);
  void TogglePlace(const std::string& place);

  std::optional<Snapshot> page_;

  MessageCard unreadable_;
  MessageCard failed_;
  HeadRead read_;
  Column content_;
  KeyedGroup picks_;
  Group default_;
  Row* model_ = nullptr;
  Row* effort_ = nullptr;
  std::string effortDigest_;
  Group rules_;
  Row* privacy_ = nullptr;
  Row* ways_ = nullptr;
  Row* where_ = nullptr;
  Row* allow_ = nullptr;
  Gtk::Label* cacheTitle_ = nullptr;
  Gtk::Label* cacheNote_ = nullptr;
  KeyedGroup shares_;
  Choice* cache_ = nullptr;
  Gtk::Label* searchTitle_ = nullptr;
  KeyedGroup search_;
  Row* reset_ = nullptr;

  WaysView exits_;

  bool placesOpen_ = false;
  Column placesHead_;
  Gtk::Label* teamTitle_ = nullptr;
  KeyedGroup team_;
  KeyedGroup placeRules_;
  Gtk::Label* noHolder_ = nullptr;
  Gtk::Label* noTee_ = nullptr;
  Gtk::Button* savePlaces_ = nullptr;
  Filters* near_ = nullptr;
  Gtk::SearchEntry* searchPlaces_ = nullptr;
  std::string placesDigest_;
  std::vector<std::pair<std::string, std::string>> places_;  // the code and the name, sorted
  std::vector<std::string> placeCodes_;
  WindowedList<Place> placeRows_;

  Column allowedHead_;
  MessageCard tooMany_;
  Gtk::Box allowedButtons_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* allowEvery_ = nullptr;
  Gtk::Button* saveAllowed_ = nullptr;
  Gtk::SearchEntry* searchAllowed_ = nullptr;
  std::string allowedQuery_;
  MessageCard noneAllowed_;
  bool savingAllowed_ = false;
  WindowedList<urnet::SidecarModelAllowRow> allowed_;

  std::unique_ptr<ModelResetSheet> resetSheet_;
  std::unique_ptr<TiersTask> tiers_;
};

}  // namespace urnw::sidecar::bot
