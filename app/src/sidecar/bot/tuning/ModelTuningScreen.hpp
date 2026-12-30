// One model's tuning (B9): how it stands and the one thing to do next, what it found, and the
// settings in use with the way back. Nothing starts before the form has said what it takes,
// who pays and the most that it may use. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/bot/tuning/TuningRules.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class ModelTuningScreen final
    : public ControllerScreen<urnet::SidecarModelTuningViewController,
                              urnet::SidecarModelTuningSnapshot> {
 public:
  // Of the model that the route's argument names, by what the list calls it, on the other
  // computer with the key `device`, or on this one.
  explicit ModelTuningScreen(const ScreenContext& context, const std::string& name = {},
                             const std::string& device = {});
  ~ModelTuningScreen() override;

 protected:
  void Draw(const urnet::SidecarModelTuningSnapshot* snapshot) override;

 private:
  using Snapshot = urnet::SidecarModelTuningSnapshot;

  class StartSheet;
  class SendSheet;

  void MakePage();
  void DrawState(const Snapshot& now);
  void DrawTerms(const Snapshot& now);
  void DrawResult(const Snapshot& now);
  void DrawInUse(const Snapshot& now);
  void DrawFoot(const Snapshot* now);
  FootButton ButtonOf(const std::string& act, bool first, const Snapshot& now);
  void DrawSheets();
  void ReadNotice();
  void AskForget(const std::string& tuning);

  std::optional<Snapshot> now_;
  std::string limitOf_;  // the suggestion that the field was filled with

  Gtk::Label* fullName_ = nullptr;
  Gtk::Label* away_ = nullptr;
  MessageCard failed_;
  HeadRead read_;
  Column page_;
  Group progressCard_;
  Progress progress_;
  Gtk::Label* verdict_ = nullptr;
  Gtk::Label* line_ = nullptr;
  Gtk::Label* pays_ = nullptr;
  Gtk::Label* keepOpen_ = nullptr;
  Gtk::Label* busy_ = nullptr;
  FactsCard terms_;  // where it runs, and what going on costs
  Gtk::Box limitBox_{Gtk::Orientation::VERTICAL, 4};
  account::LineField* limit_ = nullptr;
  FactsCard facts_;
  KeyedGroup found_;
  Gtk::Label* carefulLost_ = nullptr;
  Gtk::Label* carefulRough_ = nullptr;
  Gtk::Label* covers_ = nullptr;
  Gtk::Label* unfinished_ = nullptr;
  Gtk::Label* updated_ = nullptr;
  Group sendCard_;
  Row* send_ = nullptr;
  Gtk::Label* sent_ = nullptr;
  KeyedGroup inUse_;
  Group forgetCard_;
  Row* forget_ = nullptr;

  std::unique_ptr<StartSheet> startSheet_;
  std::unique_ptr<SendSheet> sendSheet_;
  bool isReading_ = false;  // the sheet stepped aside for the notice
};

}  // namespace urnw::sidecar::bot
