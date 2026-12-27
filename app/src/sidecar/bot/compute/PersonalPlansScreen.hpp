// Plans of other companies that the person pays for (A6). A sign-in belongs to the device it
// was made on. Whatever is asked on the way of one is the controller's step, one at a time. A
// code and an address of a sign-in are never kept here longer than their step, nor written
// anywhere. Under the plans stand the person's own provider keys (A7),
// which have a controller of their own. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/ProviderKeysPart.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// A sign-in's step: a question, a disclosure whole, a code to type elsewhere, or that the
// plan is in use now.
class PlanStepSheet : public LiveSheet {
 public:
  using Act =
      std::function<void(std::function<void(const urnet::SidecarPersonalPlansViewController&)>)>;
  PlanStepSheet(Gtk::Widget& over, const urnet::SidecarPersonalPlanStep& step, Act act,
                std::function<void()> left);
  // The same step with other values.
  void Show(const urnet::SidecarPersonalPlanStep& step);
  // What makes it another sheet.
  static std::string KeyOf(const urnet::SidecarPersonalPlanStep& step);
  // Whether it needs one: while it only waits, the plan's row shows that.
  static bool Asks(const urnet::SidecarPersonalPlanStep& step);

 private:
  void MakeQuestion(const urnet::SidecarPersonalPlanStep& step);
  void MakeDisclosure(const urnet::SidecarPersonalPlanStep& step);
  void MakeCode(const urnet::SidecarPersonalPlanStep& step);
  void ShowFoot(const std::vector<FootButton>& buttons);
  void Say(const std::string& words);
  void Proceed();

  const Act act_;
  std::string revision_;
  Gtk::Label* changed_ = nullptr;
  Foot foot_;
  std::string said_;  // all of the text that is accepted
};

class PersonalPlansScreen final : public BotScreen<urnet::SidecarPersonalPlansViewController,
                                                   urnet::SidecarPersonalPlansSnapshot> {
 public:
  // The route may name the provider keys under the plans: it starts at them.
  PersonalPlansScreen(const ScreenContext& context, BotLinkPtr link);
#ifdef UR_DEVELOPER_SHELL
  // The keys of a preview, under the plans that ShowSample draws.
  void ShowKeysSample(const urnet::SidecarProviderKeysSnapshot& sample) { keys_->Show(&sample); }
#endif

 protected:
  void Draw(const urnet::SidecarPersonalPlansSnapshot* snapshot) override;

 private:
  using Snapshot = urnet::SidecarPersonalPlansSnapshot;
  using PlanRow = urnet::SidecarPersonalPlanRow;
  // One plan's card and what is said under it.
  struct PlanCard {
    std::string key;
    Column* column = nullptr;
    KeyedGroup rows;
    ActionLine* acts = nullptr;
    Gtk::Widget* appsTitle = nullptr;
    KeyedGroup apps;
    Gtk::Label* cant = nullptr;
    Gtk::Label* warning = nullptr;
    Gtk::Label* recorded = nullptr;
    MessageCard error;
  };

  void DrawPlans(const Snapshot* snapshot);
  void DrawPlan(PlanCard& card, const PlanRow& plan, const Snapshot& snapshot);
  void DrawActs(PlanCard& card, const PlanRow& plan, bool free);
  void DrawStep(const urnet::SidecarPersonalPlanStep* step);

  bool asked_ = false;  // for the keys that the route names

  HeadRead read_;
  Gtk::Label* none_ = nullptr;
  Column plans_;
  std::vector<std::unique_ptr<PlanCard>> cards_;
  ProviderKeysPart* keys_ = nullptr;
  ControllerHolder<urnet::SidecarProviderKeysViewController, urnet::SidecarProviderKeysSnapshot>*
      keysHolder_ = nullptr;

  std::string stepKey_;
  std::unique_ptr<PlanStepSheet> step_;
};

}  // namespace urnw::sidecar::bot
