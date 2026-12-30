// SPDX-License-Identifier: MPL-2.0
#ifdef UR_DEVELOPER_SHELL

#include "sidecar/bot/compute/ComputePreviews.hpp"

#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "sidecar/ComputeBarSamples.hpp"
#include "sidecar/bot/BotSamples.hpp"
#include "sidecar/bot/compute/ComputeScreen.hpp"
#include "sidecar/bot/compute/PlanSheet.hpp"

namespace urnw::sidecar::bot {
namespace {

using Read = urnet::SidecarReadState;
constexpr int64_t kDay = 86'400'000;

Read ReadOf(const std::string& state = "content") { return SampleRead<Read>(state); }

urnet::SidecarComputeViewSnapshot BalanceOf(const std::string& state = "active") {
  urnet::SidecarComputeViewSnapshot sample;
  sample.version = 1;
  sample.read = ReadOf();
  sample.state = state;
  sample.balance_nano_usd = 1284 * kCent;
  sample.available_nano_usd = 850 * kCent;
  sample.held_nano_usd = 34 * kCent;
  sample.promo_nano_usd = 2 * kDollar;
  sample.credit_expire_millis = Now() + 300 * kDay;
  urnet::SidecarComputeReserveRow reserve;
  reserve.enclave_id = "e1";
  reserve.revision = "1";
  reserve.name = "mail-indexer";
  reserve.end_millis = Now() + 21 * kDay;
  reserve.amount_nano_usd = 6 * kDollar;
  reserve.left_nano_usd = 432 * kCent;
  reserve.renew = reserve.can_change = true;
  sample.reserves = urnet::SidecarComputeReserveRowList{reserve};
  sample.storage_kept_nano_usd = 493 * kCent;
  sample.storage_funded = true;
  sample.plan_read = ReadOf();
  sample.plan = "compute_pro";
  sample.plan_name = "Compute Pro";
  sample.plan_credits = 15;
  sample.plan_market = "google";
  sample.plan_renew_millis = Now() + 21 * kDay;
  sample.pay_act = urnet::SidecarComputePayCredits;
  sample.window = urnet::SidecarComputeWindowRecent;
  sample.spend_read = ReadOf();
  sample.spend_day_count = 30;
  sample.spend_nano_usd = 1172 * kCent;
  sample.saved_nano_usd = 61 * kCent;
  auto& days = sample.days.emplace();
  for (int day = 29; day >= 0; --day) {
    gint64 at = g_get_real_time() / G_USEC_PER_SEC - static_cast<gint64>(day) * 86'400;
    GDateTime* date = g_date_time_new_from_unix_utc(at);
    gchar* text = g_date_time_format(date, "%Y-%m-%d");
    days.push_back({text, day % 7 == 5 ? 0 : (17 * ((day * 13) % 9) + 6) * kCent / 3});
    g_free(text);
    g_date_time_unref(date);
  }
  const auto service = [](const char* id, int64_t cents, int64_t models, int64_t searches) {
    urnet::SidecarComputeServiceRow row;
    row.service = id;
    row.amount_nano_usd = cents * kCent;
    row.model_count = models;
    row.search_count = searches;
    return row;
  };
  sample.services =
      urnet::SidecarComputeServiceRowList{service(urnet::SidecarComputeServiceEnclaves, 480, 0, 0),
                                          service(urnet::SidecarComputeServiceInference, 657, 4, 0),
                                          service(urnet::SidecarComputeServiceSearch, 35, 0, 71)};
  const auto line = [](const char* key, const char* name, int64_t cents, int64_t cached) {
    urnet::SidecarComputeSpendRow row;
    row.key = key;
    row.name = name;
    row.amount_nano_usd = cents * kCent;
    row.cached_basis_points = cached;
    row.cache_write_tokens = 1'240'000;
    return row;
  };
  sample.agent_read = ReadOf();
  sample.agents = urnet::SidecarComputeSpendRowList{line("a1", "build-helper", 512, -1),
                                                    line("a2", "mail-indexer", 480, -1)};
  sample.models = urnet::SidecarComputeSpendRowList{line("m1", "claude-opus-4.8", 402, 8240),
                                                    line("m2", "deepseek-v4.1-flash", 255, 3100)};
  sample.activity_read = ReadOf();
  sample.search_current = sample.search_accepted = sample.terms_may_accept = true;
  sample.terms_version = "3";
  sample.terms_text =
      "Web search sends the words of a search, and nothing else of the run, to the search "
      "provider. The provider keeps them for up to 30 days.";
  sample.terms_accepted_millis = Now() - 40 * kDay;
  return sample;
}

urnet::SidecarComputePlansSnapshot PlansOf(const std::string& sheet) {
  urnet::SidecarComputePlansSnapshot sample;
  sample.version = 1;
  sample.read = ReadOf();
  sample.sheet = sheet;
  sample.action = "enclave";
  sample.can_dismiss = sample.may_buy = sample.sales_open = true;
  const auto plan = [](const char* name, const char* id, int64_t dollars, int64_t credits) {
    urnet::SidecarComputePlanRow row;
    row.plan = id;
    row.name = name;
    row.compute = credits > 0;
    row.price_state = urnet::SidecarComputePriceMonth;
    row.month_nano_usd = dollars * kDollar - kCent;
    row.compute_credits = credits;
    return row;
  };
  auto small = plan("Compute Pro", "compute_pro", 20, 15);
  auto large = plan("Compute Max", "compute_max", 100, 90);
  small.storage_byte_count = large.storage_byte_count = 10'000'000'000;
  large.chosen = true;
  sample.chosen_plan = large.plan;
  sample.choices = urnet::SidecarComputePlanRowList{small, large};
  constexpr int64_t kGigabyte = 1'000'000'000;
  auto pro = plan("Pro", "network_pro", 10, 0);
  auto team = plan("Team", "team", 50, 0);
  pro.storage_byte_count = team.storage_byte_count = 10 * kGigabyte;
  sample.plans = urnet::SidecarComputePlanRowList{pro, small, large, team};
  sample.enclave_month_nano_usd = 6 * kDollar;
  sample.storage_gb_month_nano_usd = 3 * kCent;
  sample.search_nano_usd = kCent / 2;
  sample.credits = 25;
  sample.credits_min = 5;
  sample.credits_max = 500;
  sample.credits_step = 5;
  sample.credits_method = "card";
  sample.methods = urnet::StringList{
      urnet::PaymentMethodCard, urnet::CryptoAssetUsdcSolana, urnet::CryptoAssetBtc,
      urnet::CryptoAssetTao};
  auto& button = sample.button.emplace();
  button.act = sheet == urnet::SidecarComputeSheetCredits ? urnet::SidecarComputeActCredits
                                                          : urnet::SidecarComputeActPlan;
  button.state = urnet::SidecarComputeButtonReady;
  button.offer_id = "offer";
  button.nano_usd =
      sheet == urnet::SidecarComputeSheetCredits ? 25 * kDollar : large.month_nano_usd;
  if (sheet == urnet::SidecarComputeSheetUpgrade) {
    sample.current_plan = small.plan;
    sample.plans->at(1).current = true;
    sample.change_nano_usd = 6129 * kCent;
    button.charges_now = true;
  }
  return sample;
}

urnet::SidecarComputePlansSnapshot InvoiceOf() {
  auto sample = PlansOf(urnet::SidecarComputeSheetCredits);
  sample.credits_method = "btc";
  auto& invoice = sample.invoice.emplace();
  invoice.credits = 25;
  invoice.asset = "btc";
  invoice.network = "bitcoin";
  invoice.network_warning = "Send only Bitcoin on the Bitcoin network. Anything else is lost.";
  invoice.amount = "0.00041237";
  invoice.address = "bc1qexampleexampleexampleexampleexampleexam";
  invoice.qr_text = "bitcoin:" + invoice.address + "?amount=" + invoice.amount;
  invoice.wallet_uri = invoice.qr_text;
  invoice.expires_millis = Now() + 14 * kMinuteMillis;
  auto& purchase = sample.purchase.emplace();
  purchase.purchase_id = 1;
  purchase.state = urnet::SidecarComputePurchaseInvoice;
  purchase.credits = 25;
  purchase.method = "btc";
  purchase.choose_another = urnet::SidecarComputeButtonReady;
  sample.payment_only = true;
  sample.button->act = urnet::SidecarComputeActCheck;
  return sample;
}

// Money that was taken, and no answer that it came: nothing is sold beside it.
urnet::SidecarComputePlansSnapshot UnsettledOf() {
  auto sample = PlansOf(urnet::SidecarComputeSheetCredits);
  auto& purchase = sample.purchase.emplace();
  purchase.purchase_id = 1;
  purchase.state = urnet::SidecarComputePurchaseFailed;
  purchase.money_moved = urnet::SidecarComputeMoneyYes;
  purchase.credits = 25;
  purchase.method = "card";
  purchase.can_pay_again = purchase.has_balance = true;
  purchase.balance_nano_usd = 1284 * kCent;
  sample.button->act = urnet::SidecarComputeActCheck;
  return sample;
}

// The account's own sign-in comes before the purchase: said beside the price, and then asked.
urnet::SidecarComputePlansSnapshot SignInFirstOf(bool asked) {
  auto sample = PlansOf(urnet::SidecarComputeSheetPlans);
  sample.button->account_sign_in_first = true;
  if (!asked) return sample;
  auto& purchase = sample.purchase.emplace();
  purchase.purchase_id = 1;
  purchase.state = urnet::SidecarComputePurchaseAccountSignIn;
  purchase.error_id = urnet::SidecarComputeErrorSignInAgain;
  sample.button->act = urnet::SidecarComputeActAccountSignIn;
  sample.button->nano_usd = 0;
  return sample;
}

urnet::SidecarComputePlansSnapshot PaidOf() {
  auto sample = PlansOf(urnet::SidecarComputeSheetPlans);
  auto& purchase = sample.purchase.emplace();
  purchase.purchase_id = 1;
  purchase.state = urnet::SidecarComputePurchaseDone;
  purchase.money_moved = urnet::SidecarComputeMoneyYes;
  purchase.plan = "compute_max";
  purchase.page_open = true;
  sample.current_plan = "compute_max";
  sample.sheet = urnet::SidecarComputeSheetRenewal;
  sample.paid_market = "stripe";
  sample.paid_end_millis = Now() + 30 * kDay;
  sample.plans->at(2).current = true;
  sample.pro_renewals = urnet::SidecarComputeProRenewalList{{"google", Now() + 12 * kDay}};
  sample.button.reset();
  return sample;
}

urnet::SidecarComputePlansSnapshot RequestOf() {
  auto sample = PlansOf(urnet::SidecarComputeSheetRequest);
  sample.may_buy = false;
  sample.request_name = "mail-indexer";
  sample.button->act = urnet::SidecarComputeActRequest;
  sample.button->nano_usd = 0;
  return sample;
}

// The network's settings and files are at home, so no plan can start.
urnet::SidecarComputePlansSnapshot OwnStorageOf() {
  auto sample = PlansOf(urnet::SidecarComputeSheetPlans);
  sample.button->state = urnet::SidecarComputeButtonOff;
  sample.button->reason = urnet::SidecarComputeReasonOwnStorage;
  return sample;
}

// A sheet of the plans over the balance.
void AddSheet(Areas& areas, const char* name,
              std::function<urnet::SidecarComputePlansSnapshot()> sample) {
  areas.AddPreview(
      name, {Section::Account, {}, [sample](const ScreenContext& context) -> Screen* {
               auto* screen =
                   Gtk::make_managed<ComputeScreen>(context, std::make_shared<BotLink>());
               screen->ShowSample(BalanceOf());
               const auto sheet = std::make_shared<std::unique_ptr<PlanSheet>>();
               screen->signal_map().connect([screen, sheet, sample] {
                 Glib::signal_idle().connect_once([screen, sheet, sample] {
                   *sheet = std::make_unique<PlanSheet>(
                       *screen,
                       PlanSheet::Actions{[](std::function<void(const PlanSheet::Controller&)>) {},
                                          [] {}, [] {}});
                   (*sheet)->Show(sample());
                   (*sheet)->present();
                 });
               });
               return screen;
             }});
}

// With no sidecar set up.
urnet::SidecarComputeViewSnapshot AccountOf() {
  auto sample = BalanceOf();
  sample.agent_read = ReadOf(urnet::SidecarReadUnavailable);
  sample.agents.reset();
  sample.models.reset();
  return sample;
}

urnet::SidecarComputeViewSnapshot CreditsOf() {
  auto sample = AccountOf();
  sample.credit_read = ReadOf();
  std::decay_t<decltype(*sample.credit_rows)> rows;
  const auto add = [&rows](const char* day, const char* kind, const char* state, int64_t cents) {
    urnet::SidecarComputeCreditRow row;
    row.key = "c" + std::to_string(rows.size());
    row.version = 1;
    row.day = day;
    row.kind = kind;
    row.state = state;
    row.amount_nano_usd = cents * kCent;
    rows.push_back(std::move(row));
    return std::prev(rows.end());
  };
  auto card =
      add("2026-12-20", urnet::SidecarComputeCreditBought, urnet::SidecarComputeCreditOpen, 2500);
  card->left_nano_usd = 2500 * kCent;
  card->refund_by = urnet::SidecarComputeRefundByCard;
  card->refundable_nano_usd = 2066 * kCent;
  card->refund_until_millis = Now() + 24 * kDay;
  auto store =
      add("2026-12-18", urnet::SidecarComputeCreditBought, urnet::SidecarComputeCreditOpen, 500);
  store->left_nano_usd = 500 * kCent;
  store->refund_by = urnet::SidecarComputeRefundByAppStore;
  add("2026-12-14", urnet::SidecarComputeCreditPlan, urnet::SidecarComputeCreditOpen, 1500)
      ->left_nano_usd = 1240 * kCent;
  auto promotion =
      add("2026-12-14", urnet::SidecarComputeCreditPromotion, urnet::SidecarComputeCreditOpen, 500);
  promotion->left_nano_usd = 200 * kCent;
  promotion->expire_millis = Now() + 30 * kDay;
  add("2026-12-02", urnet::SidecarComputeCreditPaygo, urnet::SidecarComputeCreditUsed, 1000);
  add("2026-11-28", urnet::SidecarComputeCreditBought, urnet::SidecarComputeCreditReversed, 2500);
  auto refunded =
      add("2026-11-28", urnet::SidecarComputeCreditBought, urnet::SidecarComputeCreditRefunded, 2000);
  refunded->refunded_nano_usd = 1500 * kCent;
  refunded->left_nano_usd = 500 * kCent;
  add("2026-11-20", urnet::SidecarComputeCreditExtended, "", 0)->extended_days = 3;
  add("2026-11-14", urnet::SidecarComputeCreditAdjustment, urnet::SidecarComputeCreditUsed, 300);
  add("2025-11-02", urnet::SidecarComputeCreditPromotion, urnet::SidecarComputeCreditExpired, 1000)
      ->expired_nano_usd = 412 * kCent;
  SampleRows(sample.credit_list, sample.credit_rows, std::move(rows));
  return sample;
}

// The question over the credits, as the page draws a snapshot that has one.
void AddRefund(Areas& areas, const char* name, const char* state) {
  areas.AddPreview(
      name, {Section::Account, {}, [state](const ScreenContext& context) -> Screen* {
               auto* screen =
                   Gtk::make_managed<ComputeScreen>(context, std::make_shared<BotLink>());
               screen->ShowSample(CreditsOf());
               screen->ShowCredits();
               screen->signal_map().connect([screen, state] {
                 Glib::signal_idle().connect_once([screen, state] {
                   auto sample = CreditsOf();
                   sample.refund = RefundSample(state);
                   screen->ShowSample(sample);
                 });
               });
               return screen;
             }});
}

urnet::SidecarComputeViewSnapshot PaygoBalanceOf(const urnet::SidecarComputePaygo& paygo) {
  auto sample = BalanceOf();
  sample.paygo_state = paygo.state;
  sample.paygo_block_nano_usd = paygo.block_nano_usd;
  sample.paygo_added_nano_usd = paygo.added_nano_usd;
  sample.paygo_cap_nano_usd = paygo.cap_nano_usd;
  return sample;
}

// Its page beside or over the balance, and what stands over it once it is on the screen.
void AddPaygo(Areas& areas, const char* name, const urnet::SidecarComputePaygo& paygo,
              const std::optional<urnet::SidecarComputePaygoAsk>& ask = {}) {
  areas.AddPreview(
      name, {Section::Account, {}, [paygo, ask](const ScreenContext& context) -> Screen* {
               auto* screen =
                   Gtk::make_managed<ComputeScreen>(context, std::make_shared<BotLink>());
               const auto balance = PaygoBalanceOf(paygo);
               screen->ShowSample(balance);
               screen->ShowPaygo(paygo, balance);
               if (!ask) return screen;
               screen->signal_map().connect([screen, balance, paygo, ask] {
                 Glib::signal_idle().connect_once([screen, balance, asked = paygo, ask]() mutable {
                   asked.ask = ask;
                   screen->ShowPaygo(asked, balance);
                 });
               });
               return screen;
             }});
}

void AddPaygoPreviews(Areas& areas) {
  constexpr const char* kOn = urnet::SidecarComputePaygoOn;
  constexpr const char* kOff = urnet::SidecarComputePaygoOff;
  const auto on = PaygoSample(kOn);
  AddPaygo(areas, "compute-paygo", on);
  AddPaygo(areas, "compute-paygo-off", PaygoSample(kOff));
  auto signIn = on;
  signIn.account_sign_in_first = true;
  AddPaygo(areas, "compute-paygo-sign-in", signIn);
  AddPaygo(areas, "compute-paygo-suspended", PaygoSample(urnet::SidecarComputePaygoSuspended));
  // set on ur.io's page alone
  auto web = on;
  web.can_turn_on = web.can_turn_off = false;
  web.web_id = urnet::SidecarComputeWebCompute;
  AddPaygo(areas, "compute-paygo-web", web);
  // a role that may not change it
  auto role = on;
  role.can_turn_on = role.can_turn_off = role.can_open_billing = false;
  role.reason_id = urnet::SidecarComputeErrorMayNotBuy;
  AddPaygo(areas, "compute-paygo-role", role);

  AddPaygo(areas, "compute-paygo-limits", on,
           PaygoAskSample(kOn, urnet::SidecarComputeActionNone));
  auto wrong = PaygoAskSample(kOn, urnet::SidecarComputeActionNone);
  wrong.revision.clear();
  wrong.limit_id = urnet::SidecarComputePaygoCap;
  wrong.limit_reason_id = urnet::SidecarComputePaygoLimitAdded;
  wrong.limit_nano_usd = on.added_nano_usd;
  AddPaygo(areas, "compute-paygo-limits-wrong", on, wrong);
  AddPaygo(areas, "compute-paygo-limits-opened", on,
           PaygoAskSample(kOn, urnet::SidecarComputeActionOpened));
  AddPaygo(areas, "compute-paygo-stop", on,
           PaygoAskSample(kOff, urnet::SidecarComputeActionNone));
  AddPaygo(areas, "compute-paygo-stop-unknown", on,
           PaygoAskSample(kOff, urnet::SidecarComputeActionUnknown));
}

urnet::SidecarComputePlansSnapshot ChangeSample() {
  const urnet::SidecarComputeChangePlan pro{"pro", "Pro", 20 * kDollar, "", 2000};
  const urnet::SidecarComputeChangePlan ultra{"ultra", "Ultra", 100 * kDollar, "", 12000};
  const urnet::SidecarComputeChangePlan mini{"mini", "Mini", 10 * kDollar, "", 900};
  urnet::SidecarComputePlansSnapshot plans;
  plans.read = ReadOf();
  auto& change = plans.change.emplace();
  change.shows = change.open = true;
  change.state = urnet::SidecarComputeChangeRenews;
  change.where_id = urnet::SidecarComputeChangeHere;
  change.plan = pro;
  change.end_millis = Now() + 12 * kDay;
  auto& rows = change.rows.emplace();
  auto& smaller = rows.emplace_back();
  smaller.plan = mini;
  smaller.at_renewal_id = urnet::SidecarComputeChangeToOther;
  auto& now = rows.emplace_back();
  now.plan = pro;
  now.current = true;
  now.reason_id = urnet::SidecarComputeReasonCurrentPlan;
  auto& larger = rows.emplace_back();
  larger.plan = ultra;
  larger.can_now = true;
  larger.now_nano_usd = 34 * kDollar;
  larger.at_renewal_id = urnet::SidecarComputeChangeToOther;
  return plans;
}

// The page beside or over the balance, and what it asks once it is on the screen.
void AddChange(Areas& areas, const char* name, const urnet::SidecarComputePlansSnapshot& plans,
               const std::optional<urnet::SidecarComputeChangeAsk>& ask = {}) {
  areas.AddPreview(
      name, {Section::Account, {}, [plans, ask](const ScreenContext& context) -> Screen* {
               auto* screen =
                   Gtk::make_managed<ComputeScreen>(context, std::make_shared<BotLink>());
               const auto balance = BalanceOf();
               screen->ShowSample(balance);
               screen->ShowChange(plans, balance);
               if (!ask) return screen;
               screen->signal_map().connect([screen, balance, plans, ask] {
                 Glib::signal_idle().connect_once([screen, balance, asked = plans, ask]() mutable {
                   asked.change->ask = ask;
                   screen->ShowChange(asked, balance);
                 });
               });
               return screen;
             }});
}

void AddChangePreviews(Areas& areas) {
  const auto plans = ChangeSample();
  AddChange(areas, "compute-change", plans);
  auto waits = plans;
  waits.change->state = urnet::SidecarComputeChangeWaits;
  waits.change->next = waits.change->rows->front().plan;
  waits.change->next_millis = waits.change->end_millis;
  waits.change->rows->front().next = true;
  waits.change->rows->front().at_renewal_id.clear();
  (*waits.change->rows)[1].at_renewal_id = urnet::SidecarComputeChangeKeep;
  AddChange(areas, "compute-change-waits", waits);
  auto store = plans;
  store.change->where_id = urnet::SidecarComputeChangeInAppStore;
  store.change->manage_market = "app_store";
  for (auto& row : *store.change->rows) {
    row.can_now = false;
    row.at_renewal_id.clear();
  }
  AddChange(areas, "compute-change-store", store);

  urnet::SidecarComputeChangeAsk ask;
  ask.kind = urnet::SidecarComputeChangeToOther;
  ask.revision = "1";
  ask.line_id = urnet::SidecarComputeChangeLineChange;
  ask.from = plans.change->plan;
  ask.to = plans.change->rows->front().plan;
  ask.start_millis = plans.change->end_millis;
  AddChange(areas, "compute-change-ask", plans, ask);
  ask.state = urnet::SidecarComputeActionFailed;
  ask.error_id = urnet::SidecarComputeErrorPlanPayer;
  AddChange(areas, "compute-change-ask-failed", plans, ask);
  ask.state = urnet::SidecarComputeActionDone;
  ask.error_id.clear();
  ask.line_id = urnet::SidecarComputeChangeLineChanged;
  AddChange(areas, "compute-change-done", plans, ask);
}

urnet::SidecarComputeViewSnapshot NoCreditsOf(const std::string& state) {
  auto sample = AccountOf();
  sample.credit_read = SampleRead<Read>(state, "none", state == "failed");
  sample.credit_list.emplace().reset = true;
  sample.credit_rows.emplace();
  return sample;
}

}  // namespace

urnet::SidecarComputeRefund RefundSample(const std::string& state) {
  urnet::SidecarComputeRefund refund;
  refund.open = true;
  refund.key = "c0";
  refund.amount_nano_usd = 2066 * kCent;
  refund.state = state;
  if (state == urnet::SidecarComputeActionDone) return refund;
  refund.revision = "r1";
  refund.stays_nano_usd = 434 * kCent;
  refund.until_millis = Now() + 24 * kDay;
  refund.after_nano_usd = 0;
  refund.after_known = true;
  if (state == urnet::SidecarComputeActionFailed) {
    refund.error_id = urnet::SidecarComputeErrorOfferChanged;
  } else if (state == urnet::SidecarComputeActionUnknown) {
    refund.error_id = urnet::SidecarComputeErrorUnanswered;
  }
  return refund;
}

urnet::SidecarComputePaygo PaygoSample(const std::string& state) {
  urnet::SidecarComputePaygo paygo;
  paygo.shows_off = paygo.open = true;
  paygo.read = ReadOf();
  paygo.state = state;
  paygo.block_nano_usd = 10 * kDollar;
  paygo.threshold_nano_usd = 5 * kDollar;
  paygo.bill_at_nano_usd = 50 * kDollar;
  paygo.cap_nano_usd = 100 * kDollar;
  if (state != urnet::SidecarComputePaygoOff) paygo.added_nano_usd = 20 * kDollar;
  // while an invoice is unpaid nothing can be set up, only turned off
  paygo.can_turn_on = state != urnet::SidecarComputePaygoSuspended;
  paygo.can_turn_off = state != urnet::SidecarComputePaygoOff;
  paygo.can_open_billing = true;
  paygo.ask.emplace();
  return paygo;
}

urnet::SidecarComputePaygoAsk PaygoAskSample(const std::string& kind, const std::string& state) {
  urnet::SidecarComputePaygoAsk ask;
  ask.kind = kind;
  ask.state = state;
  if (kind == urnet::SidecarComputePaygoOn) {
    ask.threshold_text = "5";
    ask.bill_at_text = "50";
    ask.cap_text = "100";
  }
  if (state != urnet::SidecarComputeActionDone) ask.revision = "p1";
  if (state == urnet::SidecarComputeActionUnknown) {
    ask.error_id = urnet::SidecarComputeErrorUnanswered;
  } else if (state == urnet::SidecarComputeActionFailed) {
    ask.error_id = urnet::SidecarComputeErrorOfferChanged;
  }
  return ask;
}

void AddComputePreviews(Areas& areas) {
  using Balance = urnet::SidecarComputeViewSnapshot;
  AddPage<ComputeScreen, Balance>(
      areas, "compute-balance", Section::Account, [] { return BalanceOf(); },
      [](ComputeScreen& screen, const Balance&) { screen.ShowBar(ComputeBarSample("content")); });
  AddPage<ComputeScreen, Balance>(
      areas, "compute-balance-low", Section::Account,
      [] {
        auto sample = BalanceOf("low");
        sample.at_risk_enclave_count = 2;
        sample.storage_days_left = 12;
        sample.storage_delete_millis = 1'767'000'000'000;
        sample.reserves->front().need_nano_usd = 6 * kDollar;
        sample.reserves->front().renew = false;
        sample.search_current = sample.search_accepted = false;
        return sample;
      },
      [](ComputeScreen& screen, const Balance&) { screen.ShowProviders(ProvidersOf(false)); });
  AddPage<ComputeScreen, Balance>(areas, "compute-balance-unread", Section::Account, [] {
    Balance sample;
    sample.version = 1;
    sample.read = SampleRead<Read>("failed", "none", true);
    sample.spend_read = sample.activity_read = sample.read;
    sample.pay_act = urnet::SidecarComputePayPlans;
    return sample;
  });
  // the account's alone: no agents and no models, which a device knows
  AddPage<ComputeScreen, Balance>(
      areas, "compute-balance-account", Section::Account, AccountOf,
      [](ComputeScreen& screen, const Balance&) { screen.ShowBar(ComputeBarSample("storage")); });
  AddPage<ComputeScreen, Balance>(
      areas, "compute-balance-credits", Section::Account, [] { return CreditsOf(); },
      [](ComputeScreen& screen, const Balance&) { screen.ShowCredits(); });
  AddPage<ComputeScreen, Balance>(
      areas, "compute-balance-no-credits", Section::Account, [] { return NoCreditsOf("empty"); },
      [](ComputeScreen& screen, const Balance&) { screen.ShowCredits(); });
  AddPage<ComputeScreen, Balance>(
      areas, "compute-balance-credits-unread", Section::Account,
      [] { return NoCreditsOf("failed"); },
      [](ComputeScreen& screen, const Balance&) { screen.ShowCredits(); });
  AddPage<ComputeScreen, Balance>(
      areas, "compute-balance-credits-role", Section::Account,
      [] { return NoCreditsOf("not_allowed"); },
      [](ComputeScreen& screen, const Balance&) { screen.ShowCredits(); });
  AddRefund(areas, "compute-refund", urnet::SidecarComputeActionNone);
  AddRefund(areas, "compute-refund-sending", urnet::SidecarComputeActionSending);
  AddRefund(areas, "compute-refund-done", urnet::SidecarComputeActionDone);
  AddRefund(areas, "compute-refund-unknown", urnet::SidecarComputeActionUnknown);
  AddRefund(areas, "compute-refund-changed", urnet::SidecarComputeActionFailed);
  AddPaygoPreviews(areas);
  AddChangePreviews(areas);
  AddSheet(areas, "compute-plans", [] { return PlansOf(urnet::SidecarComputeSheetPlans); });
  AddSheet(areas, "compute-upgrade", [] { return PlansOf(urnet::SidecarComputeSheetUpgrade); });
  AddSheet(areas, "compute-credits", [] { return PlansOf(urnet::SidecarComputeSheetCredits); });
  AddSheet(areas, "compute-invoice", InvoiceOf);
  AddSheet(areas, "compute-unsettled", UnsettledOf);
  AddSheet(areas, "compute-page-left", [] {
    auto sample = PlansOf(urnet::SidecarComputeSheetPlans);
    sample.page_left = true;
    return sample;
  });
  AddSheet(areas, "compute-paid", PaidOf);
  AddSheet(areas, "compute-sign-in-first", [] { return SignInFirstOf(false); });
  AddSheet(areas, "compute-sign-in-asked", [] { return SignInFirstOf(true); });
  AddSheet(areas, "compute-request", RequestOf);
  AddSheet(areas, "compute-own-storage", OwnStorageOf);
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
