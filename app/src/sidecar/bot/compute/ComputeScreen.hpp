// The compute balance (T7): what is left, what pays for more, what is set aside, what was
// spent on what, every charge, every credit, and the terms of the web search. It is the
// account's, so it is all there without a sidecar too, less what only a device knows: what
// each agent and model spent. Paying never waits for the balance's read, nor hides with it.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/ComputeBar.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/WindowedList.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/ChangePage.hpp"
#include "sidecar/bot/compute/PaygoPage.hpp"
#include "sidecar/bot/compute/PlanSheet.hpp"
#include "sidecar/bot/compute/Plans.hpp"
#include "sidecar/bot/compute/ProviderParts.hpp"
#include "sidecar/bot/compute/RefundSheet.hpp"
#include "sidecar/storage/StorageLines.hpp"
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
  void ShowCredits() { OpenList(true); }
  void ShowBar(const ComputeBarView& sample) { DrawBar(sample); }
  // Pay as you go as the plans' controller would say it, over a balance that is drawn.
  void ShowPaygo(const urnet::SidecarComputePaygo& sample,
                 const urnet::SidecarComputeViewSnapshot& balance);
  // Another plan, over a balance that is drawn.
  void ShowChange(const urnet::SidecarComputePlansSnapshot& sample,
                  const urnet::SidecarComputeViewSnapshot& balance);
#endif

 protected:
  void Draw(const urnet::SidecarComputeViewSnapshot* snapshot) override;
  void OnInner() override;

 private:
  using Snapshot = urnet::SidecarComputeViewSnapshot;
  void MakeBalance();
  void MakeSpend();
  void MakeTerms();
  void DrawWarnings(const Snapshot* snapshot, bool content);
  void DrawFilesGo();
  void DrawBar(const ComputeBarView& view);
  void DrawBalance(const Snapshot* snapshot);
  void DrawPlan(const Snapshot* snapshot);
  void DrawReserves(const Snapshot* snapshot);
  void DrawSpend(const Snapshot* snapshot);
  void DrawLines(KeyedGroup& group, const std::vector<urnet::SidecarComputeSpendRow>& rows);
  void DrawTerms(const Snapshot* snapshot);
  // Every charge, or every credit: a list over the balance or beside it.
  void OpenList(bool credits);
  void ReadLists();
  void DrawLists(const Snapshot* snapshot);
  void DrawRedeem(const Snapshot* snapshot);
  // What a press on a credit does: the way to its refund, or nothing.
  std::function<void()> RefundOf(const urnet::SidecarComputeCreditRow& credit);
  void DrawRefund(const Snapshot* snapshot);
  // Pay as you go is the plans' controller's: null before it said anything.
  const urnet::SidecarComputePaygo* paygo() const;
  void OpenPaygo();
  void DrawPaygo();
  void LeavePaygo();
  // Another plan, the plans' controller's too: null before it said anything.
  const urnet::SidecarComputePlansSnapshot* changes() const;
  void OpenChange();
  void DrawChange();
  void LeaveChange();

  Plans* const plans_;  // the link's, null in a preview
  std::string payAct_;
  bool redeeming_ = false;
  bool refundLeft_ = false;  // the person closed the question, and the sdk hasn't yet
  bool changeAsked_ = false;  // as paygoAsked_ below
  bool paygoAsked_ = false;  // from the press on its row until the person leaves its page
#ifdef UR_DEVELOPER_SHELL
  std::optional<urnet::SidecarComputePaygo> paygoSample_;
  std::optional<urnet::SidecarComputePlansSnapshot> changeSample_;
#endif

  ProviderCards* providers_ = nullptr;
  AttentionCard state_;
  // what our servers still hold of a plan that ended
  storage::PlanEndCard planEnd_{
      [this](const Route& route) { storage::OpenAction(this->context(), route); }};
  AttentionCard filesGo_;
  int64_t filesGoDays_ = 0;
  int64_t filesGoAt_ = 0;
  HeadRead read_;
  Group balance_;
  ComputeBarDrawing bar_;
  Row* storage_ = nullptr;
  Gtk::Label amount_;
  Gtk::Label* amountNote_ = nullptr;
  Row* available_ = nullptr;
  Row* held_ = nullptr;
  Gtk::Box pay_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* redeem_ = nullptr;
  Gtk::Button* buy_ = nullptr;
  KeyedGroup plan_;
  Row* paygoRow_ = nullptr;
  PaygoPage* paygo_ = nullptr;
  Row* changeRow_ = nullptr;
  ChangePage* change_ = nullptr;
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
  Row* creditsRow_ = nullptr;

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
  HeadRead creditsRead_;
  Column creditsHead_;
  WindowedList<urnet::SidecarComputeCreditRow> credits_;

  std::unique_ptr<RedeemSheet> redeemSheet_;
  std::unique_ptr<RefundSheet> refundSheet_;
  std::unique_ptr<StoreRefundSheet> storeSheet_;
  std::vector<sigc::connection> connections_;
};

}  // namespace urnw::sidecar::bot
