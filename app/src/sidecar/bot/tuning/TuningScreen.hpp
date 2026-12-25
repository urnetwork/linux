// Tuning (B9), from the models' page: finds, for a model the person has, the settings that
// solve more for less, on this device or on another computer of theirs. The models by what pays for them, and one model's page beside the
// list or over it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class ModelTuningScreen;

class TuningScreen final
    : public ListScreen<urnet::SidecarTuningViewController, urnet::SidecarTuningSnapshot,
                        urnet::SidecarTuningRow> {
 public:
  explicit TuningScreen(const ScreenContext& context);

 protected:
  void Draw(const urnet::SidecarTuningSnapshot* snapshot) override;

 private:
  using RowT = urnet::SidecarTuningRow;

  void DrawModel(Row& row, const RowT& model);
  void ShowDevice(const urnet::SidecarTuningSnapshot* snapshot);
  void ChooseDevice();
  void OpenModel(const std::string& key, const std::string& name);
  void CloseModel();

  std::vector<Option> devices_;  // this one first
  std::string device_;           // whose tunings are shown, "" for this one's
  std::string deviceName_;       // the other one's, as it is shown

  Gtk::Label* line_ = nullptr;
  Group deviceCard_;
  Row* runsOn_ = nullptr;
  Gtk::Label* away_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  MessageCard none_;
  ModelTuningScreen* model_ = nullptr;
  std::unique_ptr<LiveSheet> choosing_;
};

}  // namespace urnw::sidecar::bot
