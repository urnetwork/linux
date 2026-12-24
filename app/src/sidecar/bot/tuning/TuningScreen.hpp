// Tuning (B9), from the models' page: finds, for a model the person has, the settings that
// solve more for less. The models by what pays for them, and one model's page beside the
// list or over it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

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
  void OpenModel(const std::string& key, const std::string& name);
  void CloseModel();

  Gtk::Label* line_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  MessageCard none_;
  ModelTuningScreen* model_ = nullptr;
};

}  // namespace urnw::sidecar::bot
