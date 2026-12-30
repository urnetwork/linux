// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ComputeScreen.hpp"

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "NetworkSpaceConfig.hpp"
#include "PaneKit.hpp"
#include "sidecar/bot/compute/ModelWords.hpp"
#include "sidecar/bot/compute/PlanWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarComputeViewController;
using Providers = urnet::SidecarModelProvidersViewController;

constexpr int64_t kWeek = 7;
constexpr int kChartHeight = 80;
constexpr size_t kServices = 5;
constexpr const char* kActivityKey = "activity";
constexpr const char* kCreditsKey = "credits";
constexpr const char* kPaygoKey = "paygo";
constexpr const char* kChangeKey = "change";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string StateWords(const std::string& state) {
  if (state == "low") return T_("compute_state_low", "The balance is low.");
  if (state == "grace")
    return T_("compute_state_grace",
              "The balance ran out: new model calls and searches are "
              "refused, and running enclaves wind down.");
  if (state == "suspended")
    return T_("compute_state_suspended",
              "Compute is suspended: remote models are refused and "
              "enclaves stopped until credit is added.");
  if (state == "closed")
    return T_("compute_state_closed", "This network’s compute account is closed.");
  return {};
}

std::string ServiceWords(const std::string& service) {
  if (service == urnet::SidecarComputeServiceInference)
    return T_("compute_service_inference", "Inference");
  if (service == urnet::SidecarComputeServiceEnclaves)
    return T_("compute_service_enclaves", "Enclaves");
  if (service == urnet::SidecarComputeServiceSearch)
    return T_("compute_service_web_search", "Web search");
  if (service == urnet::SidecarComputeServiceAdjustments) {
    return T_("compute_service_adjustments", "Adjustments");
  }
  return T_("compute_service_other", "Other");
}

std::string RedeemWords(const std::string& error) {
  if (error == urnet::SidecarComputeRedeemUnknown || error == urnet::SidecarComputeRedeemEmpty) {
    return T_("compute_redeem_code_unknown", "That code isn’t known.");
  }
  if (error == urnet::SidecarComputeRedeemEnded)
    return T_("compute_redeem_code_ended", "That code’s offer has ended.");
  if (error == urnet::SidecarComputeRedeemUsed)
    return T_("compute_redeem_code_redeemed", "That code was already redeemed.");
  if (error == urnet::SidecarComputeRedeemRecently) {
    return T_("compute_redeem_redeemed_recently",
              "This network redeemed a code recently. Try again later.");
  }
  if (error == urnet::SidecarComputeRedeemPaidNeeded) {
    return T_("compute_redeem_paid_lot_required",
              "This code needs a purchase on this network first.");
  }
  if (error == urnet::SidecarComputeErrorDailyLimit)
    return T_("compute_redeem_daily_limit",
              "Too many codes today. Try again "
              "tomorrow.");
  if (error == urnet::SidecarComputeErrorBalanceCap)
    return T_("compute_redeem_balance_cap",
              "The balance is at its limit, so "
              "no more credit can be added.");
  if (error == urnet::SidecarComputeErrorBusy)
    return T_("compute_redeem_rate_limited",
              "Too many tries. Wait a moment and try "
              "again.");
  return T_("compute_redeem_failed", "The code wasn’t redeemed. Try again.");
}

std::string Balance(int64_t nanoUsd) { return MoneyText(nanoUsd, Money::Balance); }

std::string CreditWords(const std::string& kind) {
  if (kind == urnet::SidecarComputeCreditPlan)
    return T_("compute_credit_plan", "Added by your plan");
  if (kind == urnet::SidecarComputeCreditPromotion)
    return T_("compute_credit_promotion", "Promotional credit");
  if (kind == urnet::SidecarComputeCreditAdjustment)
    return T_("compute_credit_adjustment", "Added by support");
  if (kind == urnet::SidecarComputeCreditPaygo) return T_("compute_tier_paygo", "Pay as you go");
  return T_("compute_credit_bought", "Bought");
}

// What became of it.
std::string CreditStateWords(const urnet::SidecarComputeCreditRow& credit) {
  const auto left = [&credit] {
    return Format(T_("compute_credit_left", "{} left"), Balance(credit.left_nano_usd));
  };
  if (credit.state == urnet::SidecarComputeCreditUsed) return T_("compute_credit_used", "Used up");
  if (credit.state == urnet::SidecarComputeCreditExpired) {
    return Format(T_("compute_credit_expired", "{} expired"), Balance(credit.expired_nano_usd));
  }
  if (credit.state == urnet::SidecarComputeCreditRefunded) {
    return JoinFacts(
        {Format(T_("compute_credit_refunded", "{} refunded"), Balance(credit.refunded_nano_usd)),
         credit.left_nano_usd > 0 ? left() : std::string()});
  }
  if (credit.state == urnet::SidecarComputeCreditReversed) {
    return T_("compute_credit_reversed", "Removed: the payment was returned");
  }
  return left();
}

void DrawCredit(Row& row, const urnet::SidecarComputeCreditRow& credit,
                std::function<void()> refund) {
  if (credit.kind == urnet::SidecarComputeCreditExtended) {
    // it added none: what there was stays valid longer. No amount, no state, nothing to press
    row.SetTitle(Format(TN_("compute_credit_extended",
                            "Extended by {} day while compute was unavailable",
                            "Extended by {} days while compute was unavailable",
                            static_cast<unsigned long>(credit.extended_days)),
                        CountText(credit.extended_days)));
    row.ShowWhole();
    row.SetNote("");
    row.SetValue("");
    row.OnPress({});
    return;
  }
  row.SetTitle(CreditWords(credit.kind));
  // everything else expires with the balance, whose day stands over it
  const bool expires = credit.kind == urnet::SidecarComputeCreditPromotion &&
                       credit.left_nano_usd > 0 && credit.expire_millis != 0;
  row.SetNote(JoinFacts({CreditStateWords(credit),
                         expires ? T_("expires", "Expires") + std::string(" ") +
                                       DayText(credit.expire_millis)
                                 : std::string(),
                         credit.refund_by == urnet::SidecarComputeRefundByCard
                             ? Format(T_("compute_refund_until", "Can be refunded until {}"),
                                      DayText(credit.refund_until_millis))
                             : std::string()}));
  row.SetNoteLines(-1);
  const std::string amount = "+" + Balance(credit.amount_nano_usd);
  if (refund) {
    row.SetGo(amount);
  } else {
    row.SetValue(amount);
  }
  row.OnPress(std::move(refund));
}

void Say(Gtk::Label& label, const std::string& words) {
  SetWords(label, words);
  label.set_visible(!words.empty());
}

void ShowAll(Row& row) {
  row.ShowWhole();
  row.SetNoteLines(-1);
}

Glib::ustring PayWords(const std::string& act) {
  if (act == urnet::SidecarComputePayCredits) return T_("compute_add_credit", "Add credit");
  if (act == urnet::SidecarComputePayRequest) return T_("compute_tier_ask", "Ask your admin");
  return T_("compute_tier_plans", "See plans");
}

const char* PaySheet(const std::string& act) {
  if (act == urnet::SidecarComputePayCredits) return urnet::SidecarComputeSheetCredits;
  if (act == urnet::SidecarComputePayChange || act == urnet::SidecarComputePayRequest) {
    return urnet::SidecarComputeSheetNone;  // the one that fits the plan in force
  }
  return urnet::SidecarComputeSheetPlans;
}

ReadView ViewOf(const std::optional<urnet::SidecarReadState>& read, const ReadWords& words) {
  return read ? ReadViewOf(*read, words)
              : UnavailableView(words);
}

}  // namespace

// ---- the chart
// -----------------------------------------------------------------------------------

SpendChart::SpendChart() : Gtk::Box(Gtk::Orientation::HORIZONTAL, 2) {
  add_css_class("ur-bot-chart");
  set_homogeneous(true);
  set_size_request(-1, kChartHeight);
  set_margin_start(16);
  set_margin_end(16);
  set_margin_top(8);
  set_margin_bottom(8);
}

void SpendChart::Show(const std::vector<urnet::SidecarComputeSpendDay>& days) {
  while (bars_.size() > days.size()) {
    remove(*bars_.back()->place);
    bars_.pop_back();
  }
  while (bars_.size() < days.size()) {
    auto bar = std::make_shared<Bar>();
    bar->place = Gtk::make_managed<Gtk::Box>();
    bar->bar = Gtk::make_managed<Gtk::DrawingArea>();
    bar->bar->set_hexpand(true);
    g_object_set(bar->bar->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_IMG, nullptr);
    bar->bar->set_draw_func([bar = bar.get(), area = bar->bar](
                                const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
      const Gdk::RGBA color = area->get_color();
      const double high = std::max(2.0, bar->share * height);
      cr->set_source_rgba(color.get_red(), color.get_green(), color.get_blue(), color.get_alpha());
      cr->rectangle(0, height - high, width, high);
      cr->fill();
    });
    bar->place->append(*bar->bar);
    append(*bar->place);
    bars_.push_back(std::move(bar));
  }
  int64_t most = 1;
  for (const auto& day : days) most = std::max(most, day.amount_nano_usd);
  for (size_t i = 0; i < days.size(); ++i) {
    Bar& bar = *bars_[i];
    const std::string words = Format(T_("compute_chart_day", "{0}: {1}"), DayOf(days[i].day),
                                     Balance(days[i].amount_nano_usd));
    bar.share = static_cast<double>(std::max<int64_t>(0, days[i].amount_nano_usd)) / most;
    if (days[i].amount_nano_usd > 0) {
      bar.bar->remove_css_class("none");
    } else {
      bar.bar->add_css_class("none");
    }
    bar.place->set_tooltip_text(words);
    kit::SetAccessibleLabel(*bar.bar, words);
    bar.bar->queue_draw();
  }
}

// ---- a code
// ----------------------------------------------------------------------------------------

RedeemSheet::RedeemSheet(Gtk::Widget& over, std::function<void(const std::string&)> redeem,
                         std::function<void()> left)
    : LiveSheet(over, T_("compute_redeem_code", "Redeem code"), std::move(left)),
      redeem_(std::move(redeem)) {
  done_ = MakeWords({});
  done_->set_visible(false);
  column().append(*done_);
  field_.append(*MakeWords(T_("compute_redeem_field", "Code"), "ur-sc-detail"));
  code_.add_css_class("ur-input");
  code_.add_css_class("ur-sc-input");
  kit::SetAccessibleLabel(code_, T_("compute_redeem_field", "Code"));
  code_.signal_activate().connect([this] { Send(); });
  code_.signal_changed().connect([this] { send_->set_sensitive(code_.get_text_length() > 0); });
  field_.append(code_);
  field_.append(failed_);
  column().append(field_);
  send_ = FootButtonOf(foot_, ButtonKind::Primary, T_("redeem", "Redeem"), [this] {
    if (finished_) {
      close();
    } else {
      Send();
    }
  });
  send_->set_sensitive(false);
  SetFoot(foot_);
}

void RedeemSheet::Send() {
  if (send_->get_sensitive()) redeem_(code_.get_text());
}

void RedeemSheet::Show(const urnet::SidecarComputeViewSnapshot& snapshot) {
  const bool sending = snapshot.redeem_state == urnet::SidecarComputeActionSending;
  finished_ = snapshot.redeem_state == urnet::SidecarComputeActionDone;
  const std::string words =
      finished_
          ? Format(T_("compute_redeemed", "{0} added. It lapses on {1}."),
                   Balance(snapshot.redeemed_nano_usd),
                   snapshot.redeemed_expire_millis == 0 ? std::string("—")
                                                        : DayText(snapshot.redeemed_expire_millis))
          : std::string();
  if (finished_ && !done_->get_visible()) Announce(*this, words);
  Say(*done_, words);
  field_.set_visible(!finished_);
  failed_.Show(snapshot.redeem_state == urnet::SidecarComputeActionFailed
                   ? RedeemWords(snapshot.redeem_error_id)
                   : "");
  code_.set_sensitive(!sending);
  send_->set_label(finished_ ? T_("done", "Done") : T_("redeem", "Redeem"));
  SetButtonBusy(*send_, sending);
  send_->set_sensitive(!sending && (finished_ || code_.get_text_length() > 0));
}

// ---- the page
// ----------------------------------------------------------------------------------------

ComputeScreen::ComputeScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("account_compute_balance", "Compute balance"), std::move(link)),
      plans_(&PlansFor(link_, context)),
      charges_(ListWindow::Newest::Top, T_("activity", "Activity")),
      credits_(ListWindow::Newest::Top, T_("compute_credits", "Credits")) {
  // what waits on the person first: a provider that charged past a budget
  Hold<urnet::SidecarStorageViewController, urnet::SidecarStorageSnapshot>(
      [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openStorageViewController(api);
      },
      [this](const urnet::SidecarStorageSnapshot* storage) {
        planEnd_.Show(storage ? storage->plan_end : std::nullopt);
        DrawFilesGo();
      });
  auto* providers = &Hold<Providers, urnet::SidecarModelProvidersSnapshot>(
      [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openModelProvidersViewController(api);
      },
      [this](const urnet::SidecarModelProvidersSnapshot* snapshot) {
        if (providers_) providers_->Show(snapshot);
      });
  providers_ = Gtk::make_managed<ProviderCards>(
      [providers](std::function<void(const Providers&)> act) { providers->Act(std::move(act)); },
      true,
      [this](const std::string& provider) { this->context().open(ProvidersRoute(provider)); });
  column().AddCard(*providers_);
  connections_.push_back(this->context().host.signal_sidecar().connect([this] {
    // the page stays without a sidecar, and what waited on the person there is not here
    if (!this->context().host.attached().sidecar) providers_->Show(nullptr);
  }));
  MakeBalance();
  MakeSpend();
  MakeTerms();

  chargesHead_.SetUnder(12);
  chargesHead_.AddBlock(chargesRead_);
  chargesRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  charges_.failed = T_("compute_activity_unread", "The charges couldn’t be read.");
  charges_.MakeCards(
      [](Row& row, const urnet::SidecarComputeChargeRow& charge) {
        const std::string name = !charge.model_name.empty()     ? Shown(charge.model_name)
                                 : !charge.enclave_name.empty() ? Shown(charge.enclave_name)
                                                                : ServiceWords(charge.service);
        row.SetTitle(name);
        row.SetNote(JoinFacts({ClockText(charge.start_millis), Shown(charge.agent_name),
                               Shown(charge.member_name), Shown(charge.provider_name),
                               charge.overrun_nano_usd == 0
                                   ? std::string()
                                   : Format(T_("compute_charge_overrun", "{} over the reservation"),
                                            MoneyText(charge.overrun_nano_usd, Money::Exact)),
                               charge.asked_model.empty()
                                   ? std::string()
                                   : Format(T_("compute_charge_asked", "{} was asked for"),
                                            InSentence(Shown(charge.asked_model)))}));
        row.SetNoteLines(-1);
        row.SetValue(MoneyText(charge.amount_nano_usd, Money::Price));
      },
      [](const urnet::SidecarComputeChargeRow& charge) {
        return Glib::ustring(DayOf(charge.day));
      });
  charges_.SetHead(chargesHead_);
  charges_.onOlder = [this] { Act([](const Controller& c) { c.loadOlder(); }); };
  charges_.onNewer = [this] { Act([](const Controller& c) { c.loadNewer(); }); };
  charges_.onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };

  creditsHead_.SetUnder(12);
  creditsHead_.AddBlock(creditsRead_);
  creditsRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  credits_.failed = T_("compute_credits_unread", "The credits couldn’t be read.");
  credits_.MakeCards(
      [this](Row& row, const urnet::SidecarComputeCreditRow& credit) {
        DrawCredit(row, credit, RefundOf(credit));
      },
      [](const urnet::SidecarComputeCreditRow& credit) {
        return Glib::ustring(DayOf(credit.day));
      });
  credits_.SetHead(creditsHead_);
  credits_.onOlder = [this] { Act([](const Controller& c) { c.loadOlderCredits(); }); };
  credits_.onNewer = [this] { Act([](const Controller& c) { c.loadNewerCredits(); }); };
  credits_.onAtNewest = [this](bool at) {
    Act([at](const Controller& c) { c.setCreditsAtNewest(at); });
  };

  paygo_ = Gtk::make_managed<PaygoPage>(
      PaygoWaysOf([this](std::function<void(const PaygoWays::Controller&)> act) {
        plans_->Act(std::move(act));
      }));
  inner().AddBlock(*paygo_);
  change_ = Gtk::make_managed<ChangePage>(
      ChangeWaysOf([this](std::function<void(const ChangeWays::Controller&)> act) {
        plans_->Act(std::move(act));
      }));
  inner().AddBlock(*change_);
  connections_.push_back(plans_->signal_changed().connect([this] {
    renewals_->Show(plans_->snapshot(), true);
    DrawPlan(lastSnapshot());
    DrawPaygo();
    DrawChange();
  }));
  renewals_->Show(plans_->snapshot(), true);
  const auto built = [](Controller compute) {
    if (compute) compute.setBuild(UrDistribution(), false);
    return compute;
  };
  OpenWithOrWithout(
      [built](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return built(sidecar.openComputeViewController(api));
      },
      [built](const urnet::Api& api) { return built(api.openSidecarComputeViewController()); });
  // the controller is another one as a sidecar comes or goes, and reads what is open
  connections_.push_back(
      this->context().host.signal_sidecar().connect([this] { ReadLists(); }));
  if (route().screen == PlansRoute("").screen) plans_->Open(route().argument);
}

ComputeScreen::~ComputeScreen() {
  LeavePaygo();
  LeaveChange();
  for (sigc::connection& connection : connections_) connection.disconnect();
}

void ComputeScreen::MakeBalance() {
  column().AddCard(state_);
  column().AddCard(planEnd_);
  column().AddCard(filesGo_);
  column().AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });

  // the bar that led here, from the same source, and what is used first
  bar_.set_margin(16);
  bar_.set_margin_bottom(8);
  g_object_set(bar_.gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_IMG, nullptr);
  balance_.AddBlock(bar_);
  storage_ = Gtk::make_managed<Row>(T_("compute_storage_included", "Included storage"));
  storage_->SetNote(T_("compute_storage_first",
                       "This is used first. Your balance pays only for what’s stored above it."));
  ShowAll(*storage_);
  storage_->OnPress([this] { this->context().open(Route{"ST3"}); });
  balance_.Add(*storage_);
  ComputeBarSource* source = this->context().host.computeBar();
  if (source) {
    connections_.push_back(
        source->signal_changed().connect([this, source] { DrawBar(source->view()); }));
  }
  DrawBar(source ? source->view() : ComputeBarView{});

  auto* figure = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  figure->set_margin(16);
  amount_.add_css_class("ur-sc-figure");
  amount_.set_xalign(0);
  figure->append(amount_);
  amountNote_ = MakeWords({}, "ur-sc-detail");
  figure->append(*amountNote_);
  balance_.AddBlock(*figure);
  available_ = Gtk::make_managed<Row>(T_("available", "Available"));
  held_ = Gtk::make_managed<Row>(T_("compute_held", "Held for work under way"));
  balance_.Add(*available_);
  balance_.Add(*held_);
  column().AddCard(balance_);

  redeem_ =
      FootButtonOf(pay_, ButtonKind::Secondary, T_("compute_redeem_code", "Redeem code"), [this] {
        // what the last one came to isn't said of the next
        Act([](const Controller& c) { c.clearNotices(); });
        redeeming_ = true;
        redeemSheet_ = std::make_unique<RedeemSheet>(
            *this,
            [this](const std::string& code) {
              Act([code](const Controller& c) { c.redeem(code); });
            },
            [this] { redeeming_ = false; });
        redeemSheet_->present();
      });
  buy_ = FootButtonOf(pay_, ButtonKind::Primary, PayWords(""),
                      [this] { plans_->Open(PaySheet(payAct_)); });
  column().AddBlock(pay_);
  column().AddCard(plan_);
  renewals_ = Gtk::make_managed<OtherRenewals>(
      [this](std::function<void(const urnet::SidecarComputePlansViewController&)> act) {
        plans_->Act(std::move(act));
      });
  column().AddBlock(*renewals_);
  reservedTitle_ = column().AddTitle(T_("compute_reserved", "Set aside"));
  column().AddCard(reserves_);
}

void ComputeScreen::MakeSpend() {
  column().AddBlock(windowPlace_);
  column().AddBlock(spendRead_);
  spendRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  spent_ = Gtk::make_managed<Row>();
  spent_->SetNoteLines(-1);
  spend_.Add(*spent_);
  spend_.AddBlock(chart_);
  saved_ =
      Gtk::make_managed<Row>(T_("compute_local_wait_saving", "Saved by waiting on this device"));
  spend_.Add(*saved_);
  for (size_t i = 0; i < kServices; ++i) {
    services_.push_back(Gtk::make_managed<Row>());
    services_.back()->SetNoteLines(-1);
    spend_.Add(*services_.back());
  }
  column().AddCard(spend_);
  agentsTitle_ = column().AddTitle(T_("compute_by_agent", "By agent"));
  column().AddCard(agents_);
  agentsNote_ = column().AddNote({});
  modelsTitle_ = column().AddTitle(T_("compute_by_model", "By model"));
  column().AddCard(models_);
  auto* activity = column().AddGroup();
  activity_ = Gtk::make_managed<Row>(T_("activity", "Activity"));
  activity_->SetGo();
  activity_->OnPress([this] { OpenList(false); });
  activity->Add(*activity_);
  creditsRow_ = Gtk::make_managed<Row>(T_("compute_credits", "Credits"));
  creditsRow_->SetGo();
  creditsRow_->OnPress([this] { OpenList(true); });
  activity->Add(*creditsRow_);
}

void ComputeScreen::OpenList(bool credits) {
  LeavePaygo();
  LeaveChange();
  OpenInner(
      credits ? kCreditsKey : kActivityKey,
      credits ? T_("compute_credits", "Credits") : T_("activity", "Activity"),
      [this] {
        CloseInner();
        ReadLists();
      },
      credits ? static_cast<Gtk::Widget*>(&credits_) : &charges_);
  ReadLists();
}

// Each is read while it is open, and not before.
void ComputeScreen::ReadLists() {
  Act([activity = openKey() == kActivityKey, credits = openKey() == kCreditsKey](
          const Controller& c) {
    c.setActivityShown(activity);
    c.setCreditsShown(credits);
  });
}

void ComputeScreen::OnInner() {
  activity_->SetSelected(openKey() == kActivityKey);
  creditsRow_->SetSelected(openKey() == kCreditsKey);
  if (paygoRow_) paygoRow_->SetSelected(openKey() == kPaygoKey);
  if (changeRow_) changeRow_->SetSelected(openKey() == kChangeKey);
}

// ---- another plan ----------------------------------------------------------------------

const urnet::SidecarComputePlansSnapshot* ComputeScreen::changes() const {
#ifdef UR_DEVELOPER_SHELL
  if (changeSample_) return &*changeSample_;
#endif
  const auto* plans = plans_ ? plans_->snapshot() : nullptr;
  return plans && plans->change ? plans : nullptr;
}

void ComputeScreen::OpenChange() {
  changeAsked_ = true;
  plans_->Act([](const ChangeWays::Controller& c) { c.openChange(); });
}

void ComputeScreen::DrawChange() {
  const auto* now = changes();
  const bool open = changeAsked_ && now && now->change->open;
  if (open && openKey() != kChangeKey) {
    OpenInner(kChangeKey, T_("compute_change_title", "Change plan"), [this] {
      LeaveChange();
      CloseInner();
    });
    ReadLists();
  } else if (!open && openKey() == kChangeKey) {
    changeAsked_ = false;
    CloseInner();
  }
  change_->Show(open ? now : nullptr);
}

void ComputeScreen::LeaveChange() {
  if (std::exchange(changeAsked_, false)) change_->Leave();
}

#ifdef UR_DEVELOPER_SHELL
void ComputeScreen::ShowChange(const urnet::SidecarComputePlansSnapshot& sample,
                               const Snapshot& balance) {
  changeSample_ = sample;
  changeAsked_ = sample.change && sample.change->open;
  DrawPlan(&balance);
  DrawChange();
}
#endif

// ---- pay as you go
// -------------------------------------------------------------------------------

const urnet::SidecarComputePaygo* ComputeScreen::paygo() const {
#ifdef UR_DEVELOPER_SHELL
  if (paygoSample_) return &*paygoSample_;
#endif
  const auto* plans = plans_->snapshot();
  return plans && plans->paygo ? &*plans->paygo : nullptr;
}

void ComputeScreen::OpenPaygo() {
  paygoAsked_ = true;
  plans_->Act([](const PaygoWays::Controller& c) { c.openPaygo(); });
}

// Its page over the balance or beside it, while the sdk has it open.
void ComputeScreen::DrawPaygo() {
  const auto* now = paygo();
  const bool open = paygoAsked_ && now && now->open;
  if (open && openKey() != kPaygoKey) {
    OpenInner(kPaygoKey, T_("compute_tier_paygo", "Pay as you go"), [this] {
      LeavePaygo();
      CloseInner();
    });
    ReadLists();
  } else if (!open && openKey() == kPaygoKey) {
    paygoAsked_ = false;
    CloseInner();
  }
  paygo_->Show(open ? now : nullptr);
}

void ComputeScreen::LeavePaygo() {
  if (std::exchange(paygoAsked_, false)) paygo_->Leave();
}

#ifdef UR_DEVELOPER_SHELL
void ComputeScreen::ShowPaygo(const urnet::SidecarComputePaygo& sample, const Snapshot& balance) {
  paygoSample_ = sample;
  paygoAsked_ = sample.open;
  DrawPlan(&balance);
  DrawPaygo();
}
#endif

// The web search clause, whole, and Accept while it isn't accepted.
void ComputeScreen::MakeTerms() {
  termsTitle_ = column().AddTitle(T_("compute_search_title", "Web search terms"));
  terms_.SetUnder(0);
  termsText_ = MakeWords({}, "ur-sc-body", true);
  terms_.AddBlock(*termsText_);
  termsState_ = terms_.AddNote({});
  terms_.AddBlock(termsFailed_);
  accept_ =
      MakeButton(ButtonKind::Secondary,
                 {T_("compute_search_accept", "Accept the terms"), [this] {
                    // the text that is on the page, and no other
                    Act([version = termsVersion_](const Controller& c) { c.acceptTerms(version); });
                  }});
  accept_->set_halign(Gtk::Align::START);
  WrapButton(*accept_);
  terms_.AddBlock(*accept_);
  column().AddBlock(terms_);
}

void ComputeScreen::Draw(const Snapshot* snapshot) {
  const std::string unread = T_("compute_balance_unread", "The balance couldn’t be read.");
  const ReadView view = ReadViewFor(snapshot, ReadWords{unread, unread, unread});
  read_.Show(view);
  const bool content = view.body == ReadBody::Content;
  DrawWarnings(snapshot, content);
  DrawBalance(content ? snapshot : nullptr);
  // paying never waits for the balance's read, nor hides with it
  pay_.set_visible(snapshot != nullptr);
  payAct_ = snapshot ? snapshot->pay_act : std::string();
  buy_->set_label(PayWords(payAct_));
  WrapButton(*buy_);
  DrawPlan(snapshot);
  DrawReserves(content ? snapshot : nullptr);
  DrawSpend(snapshot);
  DrawTerms(snapshot);
  DrawLists(snapshot);
  DrawRedeem(snapshot);
  DrawRefund(snapshot);
}

// What waits on the person: credit that ran low, and hosted files that will go.
void ComputeScreen::DrawWarnings(const Snapshot* snapshot, bool content) {
  const std::string state = content ? StateWords(snapshot->state) : std::string();
  state_.set_visible(!state.empty());
  if (!state.empty()) {
    state_.Show(state,
                snapshot->at_risk_enclave_count == 0
                    ? std::string()
                    : Format(TN_("compute_at_risk_enclaves",
                                 "{} enclave would stop if the balance runs out",
                                 "{} enclaves would stop if the balance runs out",
                                 static_cast<unsigned long>(snapshot->at_risk_enclave_count)),
                             CountText(snapshot->at_risk_enclave_count)),
                "", {});
  }
  filesGoDays_ = content ? snapshot->storage_days_left : 0;
  filesGoAt_ = content ? snapshot->storage_delete_millis : 0;
  DrawFilesGo();
}

// The card of a plan's end says it where the storage can be asked.
void ComputeScreen::DrawFilesGo() {
  const bool goes = filesGoDays_ > 0 && !planEnd_.get_visible();
  filesGo_.set_visible(goes);
  if (goes) {
    filesGo_.Show(Format(TN_("compute_storage_delete_days", "Hosted files will be deleted in {} day.",
                             "Hosted files will be deleted in {} days.",
                             static_cast<unsigned long>(filesGoDays_)),
                         CountText(filesGoDays_)),
                  ClockText(filesGoAt_), "", {});
  }
}

void ComputeScreen::DrawBar(const ComputeBarView& view) {
  bar_.get_parent()->get_parent()->set_visible(view.shown);  // its line of the group
  bar_.Show(view);
  kit::SetAccessibleLabel(bar_, ComputeBarWords(view));
  storage_->set_visible(view.storageShown);
  if (view.storageShown) storage_->SetGo(IncludedStorageWords(view));
}

void ComputeScreen::DrawBalance(const Snapshot* snapshot) {
  balance_.set_visible(snapshot != nullptr);
  if (!snapshot) return;
  amount_.set_text(Balance(snapshot->balance_nano_usd));
  std::string note =
      snapshot->credit_expire_millis == 0
          ? std::string()
          : JoinFacts({T_("expires", "Expires"), DayText(snapshot->credit_expire_millis)});
  if (snapshot->promo_nano_usd != 0) {
    // a part of the balance above, never an amount beside it
    note +=
        (note.empty() ? "" : "\n") +
        Format(T_("compute_promo_part", "Includes {} of promotional credit, not for web search."),
               Balance(snapshot->promo_nano_usd));
  }
  Say(*amountNote_, note);
  available_->SetValue(Balance(snapshot->available_nano_usd));
  held_->set_visible(snapshot->held_nano_usd != 0);
  held_->SetValue(Balance(snapshot->held_nano_usd));
}

void ComputeScreen::DrawPlan(const Snapshot* snapshot) {
  std::vector<std::string> keys;
  const std::string market = snapshot ? PlanMarketWords(snapshot->plan_market) : std::string();
  if (snapshot && !snapshot->plan_name.empty()) {
    keys.push_back("plan");
    if (!market.empty()) keys.push_back("market");
  }
  const PaygoState paygoState =
      snapshot ? PaygoRowOf(snapshot->paygo_state, paygo() && paygo()->shows_off)
               : PaygoState::None;
  if (snapshot && changes() && changes()->change->shows) keys.push_back("change");
  if (paygoState != PaygoState::None) keys.push_back("paygo");
  paygoRow_ = nullptr;
  changeRow_ = nullptr;
  plan_.Show(keys, [&](Row& row, size_t index) {
    ShowAll(row);
    if (keys[index] == "plan") {
      row.SetTitle(Shown(snapshot->plan_name));
      const std::string day = InSentence(DayText(snapshot->plan_renew_millis));
      row.SetNote(JoinFacts(
          {snapshot->plan_credits == 0 ? std::string() : PlanCreditsWords(snapshot->plan_credits),
           snapshot->plan_renew_millis == 0 ? std::string()
           : snapshot->plan_ending          ? Format(T_("site_sub_ends_on", "Ends on {}"), day)
                                   : Format(T_("compute_tier_renews", "Renews {}"), day)}));
      row.SetGo();
      row.OnPress([this, sheet = snapshot->plan_credits == 0
                                     ? urnet::SidecarComputeSheetPlans
                                     : urnet::SidecarComputeSheetNone] { plans_->Open(sheet); });
    } else if (keys[index] == "market") {
      row.SetTitle(market);
      row.SetGo();
      row.OnPress([this, id = snapshot->plan_market] {
        plans_->Act(
            [id](const urnet::SidecarComputePlansViewController& c) { c.manageRenewal(id); });
      });
    } else if (keys[index] == "change") {
      changeRow_ = &row;
      row.SetTitle(T_("compute_change_title", "Change plan"));
      row.SetNote("");
      row.SetGo();
      row.SetSelected(openKey() == kChangeKey);
      row.OnPress([this] { OpenChange(); });
    } else {
      paygoRow_ = &row;
      row.SetTitle(T_("compute_tier_paygo", "Pay as you go"));
      row.SetNote(PaygoStateWords(paygoState, snapshot->paygo_block_nano_usd,
                                  snapshot->paygo_added_nano_usd, snapshot->paygo_cap_nano_usd));
      if (paygoState == PaygoState::Suspended) {
        row.add_css_class("ur-bot-failed");
      } else {
        row.remove_css_class("ur-bot-failed");
      }
      row.SetGo();
      row.SetSelected(openKey() == kPaygoKey);
      row.OnPress([this] { OpenPaygo(); });
    }
  });
}

// What is set aside, apart from what can be spent.
void ComputeScreen::DrawReserves(const Snapshot* snapshot) {
  static const std::vector<urnet::SidecarComputeReserveRow> none;
  const auto& reserves = snapshot ? ValuesOf(snapshot->reserves) : none;
  std::vector<std::string> keys;
  for (const auto& reserve : reserves) keys.push_back("enclave:" + reserve.enclave_id);
  if (snapshot && snapshot->storage_kept_nano_usd > 0) keys.push_back("storage");
  if (snapshot && !snapshot->storage_funded) keys.push_back("paused");
  reservedTitle_->set_visible(!keys.empty());
  reserves_.Show(keys, [&](Row& row, size_t index) {
    ShowAll(row);
    if (keys[index] == "storage") {
      row.SetTitle(T_("compute_storage_reserve", "Reserved for storage retention"));
      row.SetNote(T_("compute_tier_retention",
                     "Stored files can stay for up to 30 days after you delete them or your "
                     "balance runs out. That cost is set aside now, and comes back as you store "
                     "less."));
      row.SetValue(Balance(snapshot->storage_kept_nano_usd));
      return;
    }
    if (keys[index] == "paused") {
      row.SetTitle(T_("compute_tier_paused",
                      "New uploads are paused until you add compute. After a plan ends, you can "
                      "still read what you’ve stored for 90 days, or for 30 if you ended the "
                      "plan yourself. Then we delete it."));
      row.SetGo();
      row.OnPress([this] { plans_->Open(urnet::SidecarComputeSheetNone, "storage"); });
      return;
    }
    const auto& reserve = reserves[index];
    row.SetTitle(reserve.name.empty() ? std::string(T_("compute_service_enclaves", "Enclaves"))
                                      : Shown(reserve.name));
    row.SetNote(
        reserve.need_nano_usd > 0
            ? Format(T_("compute_reserve_needs", "{} more is needed for the next 30 days."),
                     MoneyText(reserve.need_nano_usd, Money::Exact))
        : reserve.state == urnet::SidecarComputeActionFailed
            ? std::string(T_("compute_reserve_failed", "The change wasn’t saved. Try again."))
            : Format(T_("compute_tier_reserved", "Reserved until {0} · {1}"),
                     DayText(reserve.end_millis), MoneyText(reserve.left_nano_usd, Money::Exact)));
    row.SetSwitch(
        reserve.renew, [this, id = reserve.enclave_id, revision = reserve.revision](bool on) {
          Act([id, revision, on](const Controller& c) { c.setReserve(id, revision, on); });
        });
    row.SetBusy(reserve.state == urnet::SidecarComputeActionSending);
    row.set_sensitive(reserve.can_change);
  });
}

void ComputeScreen::DrawSpend(const Snapshot* snapshot) {
  const std::string unread = T_("compute_spend_unread", "The spending couldn’t be read.");
  const ReadWords words{unread, unread, unread};
  const ReadView view = ViewOf(snapshot ? snapshot->spend_read : std::nullopt, words);
  // one reading for the page: where nothing can be read, it is said once, over the balance
  const bool read =
      snapshot && snapshot->read && snapshot->read->state != urnet::SidecarReadUnavailable;
  const bool content = read && view.body == ReadBody::Content;
  windowPlace_.set_visible(read);
  spendRead_.set_visible(read && !content);
  if (read && !content) spendRead_.Show(view);
  if (read && (!window_ || windowDays_ != snapshot->spend_day_count)) {
    if (window_) windowPlace_.remove(*window_);
    windowDays_ = snapshot->spend_day_count;
    // the sdk asks for 30 days, and an older server can still answer with seven
    window_ = Gtk::make_managed<Choice>(
        T_("compute_window_month", "Last 30 days"),
        std::vector<Option>{{urnet::SidecarComputeWindowRecent,
                             windowDays_ == kWeek ? T_("compute_window_week", "Last 7 days")
                                                  : T_("compute_window_month", "Last 30 days")},
                            {urnet::SidecarComputeWindowAll, T_("compute_window_all", "All time")}},
        [this](const std::string& window) {
          Act([window](const Controller& c) { c.setWindow(window); });
        });
    windowPlace_.append(*window_);
  }
  if (window_ && snapshot) window_->Set(snapshot->window);

  spend_.set_visible(content);
  activity_->get_parent()->set_visible(read);
  static const std::vector<urnet::SidecarComputeSpendRow> none;
  const auto& agents = content ? ValuesOf(snapshot->agents) : none;
  const auto& models = content ? ValuesOf(snapshot->models) : none;
  agentsTitle_->set_visible(!agents.empty());
  modelsTitle_->set_visible(!models.empty());
  DrawLines(agents_, agents);
  DrawLines(models_, models);
  Say(*agentsNote_,
      agents.empty() || !snapshot->agents_recent_only ? std::string()
      : snapshot->spend_day_count == kWeek
          ? std::string(T_("compute_by_agent_week", "Agents show their last 7 days only."))
          : std::string(T_("compute_by_agent_month", "Agents show their last 30 days only.")));
  if (!content) return;

  const bool recent = snapshot->window != urnet::SidecarComputeWindowAll;
  const auto& days = ValuesOf(snapshot->days);
  const bool charted = recent && !days.empty();
  spent_->SetTitle(Format(T_("compute_spent", "{} spent"), Balance(snapshot->spend_nano_usd)));
  spent_->SetNote(JoinFacts(
      {snapshot->spend_refunded_nano_usd == 0 ? std::string()
                                              : Format(T_("compute_refunded", "after {} refunded"),
                                                       Balance(snapshot->spend_refunded_nano_usd)),
       charted  ? Format(T_("compute_window_days", "{0} – {1}, UTC days"), DayOf(days.front().day),
                         DayOf(days.back().day))
       : recent ? std::string()
       : snapshot->first_charge_day.empty()
           ? std::string(T_("compute_no_charges", "Nothing spent yet."))
           : Format(T_("compute_since", "Since {}"), DayOf(snapshot->first_charge_day))}));
  chart_.get_parent()->set_visible(charted);
  if (charted) chart_.Show(days);
  saved_->set_visible(recent && snapshot->saved_nano_usd != 0);
  saved_->SetValue(Balance(snapshot->saved_nano_usd));

  const auto& services = ValuesOf(snapshot->services);
  for (size_t i = 0; i < services_.size(); ++i) {
    services_[i]->set_visible(i < services.size());
    if (i >= services.size()) continue;
    const auto& service = services[i];
    services_[i]->SetTitle(ServiceWords(service.service));
    services_[i]->SetNote(JoinFacts(
        {service.service == urnet::SidecarComputeServiceInference
             ? Format(TN_("compute_inference_models", "Local models free · {} remote model",
                          "Local models free · {} remote models",
                          static_cast<unsigned long>(service.model_count)),
                      CountText(service.model_count))
         : service.service == urnet::SidecarComputeServiceSearch
             ? Format(TN_("compute_searches", "{} search", "{} searches",
                          static_cast<unsigned long>(service.search_count)),
                      CountText(service.search_count))
             : std::string(),
         service.refunded_nano_usd == 0 ? std::string()
                                        : Format(T_("compute_refunded", "after {} refunded"),
                                                 Balance(service.refunded_nano_usd))}));
    services_[i]->SetValue(Balance(service.amount_nano_usd));
  }
}

void ComputeScreen::DrawLines(KeyedGroup& group,
                              const std::vector<urnet::SidecarComputeSpendRow>& rows) {
  std::vector<std::string> keys;
  for (const auto& row : rows) keys.push_back(row.key);
  group.Show(keys, [&](Row& line, size_t index) {
    const auto& row = rows[index];
    line.SetTitle(row.name.empty() ? std::string(T_("unknown", "unknown")) : Shown(row.name));
    line.SetNote(row.cached_basis_points < 0
                     ? std::string()
                     : Format(T_("compute_tier_cache", "Cached {0} · {1} tokens written to cache"),
                              PercentText(row.cached_basis_points / 100),
                              CountText(row.cache_write_tokens)));
    line.SetNoteLines(-1);
    line.SetValue(Balance(row.amount_nano_usd));
  });
}

void ComputeScreen::DrawTerms(const Snapshot* snapshot) {
  const bool shows = snapshot && !snapshot->terms_version.empty() && snapshot->terms_may_accept;
  termsTitle_->set_visible(shows);
  terms_.set_visible(shows);
  if (!shows) return;
  termsVersion_ = snapshot->terms_version;
  SetWords(*termsText_, Shown(snapshot->terms_text));
  const bool current = snapshot->search_current;
  Say(*termsState_, !current && snapshot->search_accepted ? std::string(T_("compute_search_changed",
                                                                           "The terms changed. "
                                                                           "Web search runs "
                                                                           "under the version "
                                                                           "accepted until you "
                                                                           "accept this one."))
                    : !current ? std::string(T_("compute_search_not_accepted",
                                                "Web search is off until an Owner or an Admin "
                                                "accepts these terms."))
                    : snapshot->terms_accepted_millis == 0
                        ? std::string()
                        : Format(T_("compute_search_accepted", "Accepted on {}."),
                                 DayText(snapshot->terms_accepted_millis)));
  termsFailed_.Show(
      snapshot->accept_state != urnet::SidecarComputeActionFailed ? ""
      : snapshot->accept_error_id == urnet::SidecarComputeErrorTermsChanged
          ? T_("compute_search_terms_changed",
               "The terms changed while you read them. Read the new text before you accept.")
          : T_("compute_search_accept_failed", "The terms weren’t accepted. Try again."));
  accept_->set_visible(!current);
  SetButtonBusy(*accept_, snapshot->accept_state == urnet::SidecarComputeActionSending);
}

// Every charge and every credit, the newest first, by its day.
void ComputeScreen::DrawLists(const Snapshot* snapshot) {
  if (!snapshot) {
    // pay as you go is another controller's
    if (openKey() != kPaygoKey) CloseInner();
    return;
  }
  // a role that may not see the network's credits has no way to them
  const auto& credits = snapshot->credit_read;
  creditsRow_->set_visible(!credits || (credits->state != urnet::SidecarReadNotAllowed &&
                                        credits->state != urnet::SidecarReadUnavailable));
  if (credits) {
    ReadWords words{T_("compute_credits_none", "No credits yet."),
                    T_("compute_credits_unread", "The credits couldn’t be read.")};
    words.notAllowed =
        T_("compute_credits_not_allowed", "Your role can’t see this team’s credits.");
    creditsRead_.Show(ReadViewOf(*credits, words));
  }
  if (snapshot->credit_list) credits_.ShowRows(*snapshot->credit_list, snapshot->credit_rows);
  chargesRead_.Show(ViewOf(snapshot->activity_read, {T_("compute_no_charges", "Nothing spent yet."),
                                                     T_("compute_activity_unread",
                                                        "The charges "
                                                        "couldn’t be "
                                                        "read.")}));
  if (snapshot->charge_list) charges_.ShowRows(*snapshot->charge_list, snapshot->charge_rows);
}

void ComputeScreen::DrawRedeem(const Snapshot* snapshot) {
  if (!redeeming_ || !snapshot) {
    redeemSheet_.reset();
    return;
  }
  if (redeemSheet_) redeemSheet_->Show(*snapshot);
}

std::function<void()> ComputeScreen::RefundOf(const urnet::SidecarComputeCreditRow& credit) {
  if (credit.refund_by == urnet::SidecarComputeRefundByCard) {
    return [this, key = credit.key] {
      refundLeft_ = false;
      refundSheet_.reset();
      Act([key](const Controller& c) { c.openRefund(key); });
    };
  }
  if (credit.refund_by == urnet::SidecarComputeRefundByAppStore ||
      credit.refund_by == urnet::SidecarComputeRefundByGooglePlay) {
    return [this, store = credit.refund_by] {
      storeSheet_ = std::make_unique<StoreRefundSheet>(
          *this, store, [](const std::string& address) { ext_launch::OpenUri(address); });
      storeSheet_->present();
    };
  }
  return {};
}

// The question is there while the sdk has one open.
void ComputeScreen::DrawRefund(const Snapshot* snapshot) {
  if (!snapshot || !snapshot->refund || !snapshot->refund->open) {
    refundLeft_ = false;
    refundSheet_.reset();
    return;
  }
  if (refundLeft_) return;
  const bool isNew = !refundSheet_;
  if (isNew) {
    refundSheet_ = std::make_unique<RefundSheet>(
        *this,
        [this](const std::string& revision) {
          Act([revision](const Controller& c) { c.sendRefund(revision); });
        },
        [this] {
          refundLeft_ = true;
          Act([](const Controller& c) { c.closeRefund(); });
        });
  }
  refundSheet_->Show(*snapshot->refund);
  if (isNew) refundSheet_->present();
}

}  // namespace urnw::sidecar::bot
