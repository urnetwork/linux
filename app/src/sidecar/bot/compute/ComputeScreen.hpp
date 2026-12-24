// The compute balance (T7): what is left, what pays for more, what is set aside, what was
// spent on what, every charge, and the terms of the web search. Paying never waits for
// the balance's read, nor hides with it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/WindowedList.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/PlanSheet.hpp"
#include "sidecar/bot/compute/Plans.hpp"
#include "sidecar/bot/compute/ProviderParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// The recent days as bars, each with its day and amount for a screen reader and under the
// pointer.
class SpendChart : public Gtk::Box {
 public:
  SpendChart();
  void Show(const std::vector<urnet::SidecarComputeSpendDay>& days);

 private:
  struct Bar {
    Gtk::Box* place = nullptr;
    Gtk::DrawingArea* bar = nullptr;
    double share = 0;
    bool spent = false;
  };
  std::vector<std::shared_ptr<Bar>> bars_;
};

// A code that adds credit, typed and sent once.
class RedeemSheet : public LiveSheet {
 public:
  RedeemSheet(Gtk::Widget& over, std::function<void(const std::string& code)> redeem,
              std::function<void()> left);
  void Show(const urnet::SidecarComputeViewSnapshot& snapshot);

 private:
  void Send();

  const std::function<void(const std::string&)> redeem_;
  Gtk::Label* done_ = nullptr;
  Gtk::Box field_{Gtk::Orientation::VERTICAL, 4};
  Gtk::Entry code_;
  FailedLine failed_;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* send_ = nullptr;
  bool finished_ = false;
};

class ComputeScreen final
    : public BotScreen<urnet::SidecarComputeViewController, urnet::SidecarComputeViewSnapshot> {
 public:
  // A route with the plans' screen (PlansRoute) opens that sheet over the balance.
  ComputeScreen(const ScreenContext& context, BotLinkPtr link);
  ~ComputeScreen() override;
#ifdef UR_DEVELOPER_SHELL
  void ShowProviders(const urnet::SidecarModelProvidersSnapshot& sample) {
    providers_->Show(&sample);
  }
#endif

 protected:
  void Draw(const urnet::SidecarComputeViewSnapshot* snapshot) override;

 private:
  using Snapshot = urnet::SidecarComputeViewSnapshot;
  void MakeBalance();
  void MakeSpend();
  void MakeTerms();
  void DrawWarnings(const Snapshot* snapshot, bool content);
  void DrawBalance(const Snapshot* snapshot);
  void DrawPlan(const Snapshot* snapshot);
  void DrawReserves(const Snapshot* snapshot);
  void DrawSpend(const Snapshot* snapshot);
  void DrawLines(KeyedGroup& group, const std::vector<urnet::SidecarComputeSpendRow>& rows);
  void DrawTerms(const Snapshot* snapshot);
  void DrawActivity(const Snapshot* snapshot);
  void DrawRedeem(const Snapshot* snapshot);

  Plans* const plans_;  // the link's, null in a preview
  std::string payAct_;
  bool activityOpen_ = false;
  bool redeeming_ = false;

  ProviderCards* providers_ = nullptr;
  AttentionCard state_;
  AttentionCard storageWarning_;
  HeadRead read_;
  Group balance_;
  Gtk::Label amount_;
  Gtk::Label* amountNote_ = nullptr;
  Row* available_ = nullptr;
  Row* held_ = nullptr;
  Gtk::Box pay_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* redeem_ = nullptr;
  Gtk::Button* buy_ = nullptr;
  KeyedGroup plan_;
  OtherRenewals* renewals_ = nullptr;
  Gtk::Label* reservedTitle_ = nullptr;
  KeyedGroup reserves_;

  Gtk::Box windowPlace_{Gtk::Orientation::VERTICAL, 0};
  Choice* window_ = nullptr;
  int64_t windowDays_ = 0;
  HeadRead spendRead_;
  Group spend_;
  Row* spent_ = nullptr;
  SpendChart chart_;
  Row* saved_ = nullptr;
  std::vector<Row*> services_;
  Gtk::Label* agentsTitle_ = nullptr;
  KeyedGroup agents_;
  Gtk::Label* agentsNote_ = nullptr;
  Gtk::Label* modelsTitle_ = nullptr;
  KeyedGroup models_;
  Row* activity_ = nullptr;

  Gtk::Label* termsTitle_ = nullptr;
  Column terms_;
  std::string termsVersion_;
  Gtk::Label* termsText_ = nullptr;
  Gtk::Label* termsState_ = nullptr;
  FailedLine termsFailed_;
  Gtk::Button* accept_ = nullptr;

  HeadRead chargesRead_;
  Column chargesHead_;
  WindowedList<urnet::SidecarComputeChargeRow> charges_;

  std::unique_ptr<RedeemSheet> redeemSheet_;
  sigc::connection plansChanged_;
};

}  // namespace urnw::sidecar::bot
