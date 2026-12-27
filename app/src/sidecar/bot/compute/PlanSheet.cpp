// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/PlanSheet.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include "CryptoPay.hpp"
#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "PaymentMethodRow.hpp"  // PaymentMethodName
#include "sidecar/bot/compute/ModelWords.hpp"
#include "sidecar/bot/compute/PlanWords.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr const char* kIndexer = "indexer";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

int64_t NowMillis() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

// A row that all of what a person decides by stands in, however long.
void ShowAll(Row& row) {
  row.ShowWhole();
  row.SetNoteLines(-1);
}

// Sets a line of the sheet, and hides it without words.
void Say(Gtk::Label& label, const std::string& words) {
  SetWords(label, words);
  label.set_visible(!words.empty());
}

const urnet::SidecarComputePurchase& PurchaseOf(
    const urnet::SidecarComputePlansSnapshot& snapshot) {
  static const urnet::SidecarComputePurchase none;
  return snapshot.purchase ? *snapshot.purchase : none;
}

const urnet::SidecarComputeButton& ButtonOf(const urnet::SidecarComputePlansSnapshot& snapshot) {
  static const urnet::SidecarComputeButton none;
  return snapshot.button ? *snapshot.button : none;
}

// Whether a payment took money, or may have, and did not go through: nothing is sold
// beside it.
bool Unsettled(const urnet::SidecarComputePlansSnapshot& snapshot) {
  return ButtonOf(snapshot).act == urnet::SidecarComputeActCheck &&
         PurchaseOf(snapshot).state == urnet::SidecarComputePurchaseFailed;
}

// Whether nothing is left to decide on the sheet.
bool Settled(const urnet::SidecarComputePlansSnapshot& snapshot) {
  const std::string& state = PurchaseOf(snapshot).state;
  return state == urnet::SidecarComputePurchaseDone ||
         state == urnet::SidecarComputePurchaseCrediting ||
         state == urnet::SidecarComputePurchaseStorePending ||
         snapshot.request_state == urnet::SidecarComputeRequestSent ||
         snapshot.sheet == urnet::SidecarComputeSheetStorage ||
         (snapshot.launch && snapshot.launch->state == urnet::SidecarComputeLaunchStarted);
}

std::string TitleOf(const urnet::SidecarComputePlansSnapshot& snapshot) {
  const std::string& sheet = snapshot.sheet;
  if (sheet == urnet::SidecarComputeSheetCredits) return T_("compute_add_credit", "Add credit");
  if (sheet == urnet::SidecarComputeSheetRequest) return T_("compute_tier_ask", "Ask your admin");
  if (sheet == urnet::SidecarComputeSheetStorage) return T_("account_storage", "Storage");
  const auto* plan =
      sheet == urnet::SidecarComputeSheetUpgrade   ? PlanOf(snapshot, snapshot.chosen_plan)
      : sheet == urnet::SidecarComputeSheetRenewal ? PlanOf(snapshot, snapshot.current_plan)
                                                   : nullptr;
  if (plan) return Shown(plan->name);
  if (snapshot.launch && sheet != urnet::SidecarComputeSheetPlans) {
    return snapshot.launch->role == kIndexer
               ? T_("cloud_kind_indexer_enclave", "The network’s indexer enclave")
               : T_("cloud_kind_agents_enclave", "An agents’ enclave for you");
  }
  return T_("compute_plans_title", "Compute plans");
}

std::string ButtonWords(const urnet::SidecarComputePlansSnapshot& snapshot) {
  const urnet::SidecarComputeButton& button = ButtonOf(snapshot);
  const std::string price = !button.store_price.empty() ? Shown(button.store_price)
                            : button.nano_usd == 0      ? std::string()
                                                        : MoneyText(button.nano_usd, Money::Exact);
  const std::string& act = button.act;
  if (act == urnet::SidecarComputeActStart) {
    return price.empty()
               ? std::string(T_("compute_launch_start", "Start"))
               : Format(T_("compute_launch_start_reserve", "Start and set aside {}"), price);
  }
  if (act == urnet::SidecarComputeActQuote)
    return T_("crypto_invoice_refresh_quote", "Refresh quote");
  if (act == urnet::SidecarComputeActRequest) return T_("compute_request_send", "Send request");
  if (act == urnet::SidecarComputeActSignIn) return T_("add_sign_in_method", "Add sign-in method");
  if (act == urnet::SidecarComputeActAccountSignIn) return T_("sign_in", "Sign in");
  if (act == urnet::SidecarComputeActPage)
    return T_("compute_pay_open_page", "Open the payment page");
  if (act == urnet::SidecarComputeActRetry) return T_("retry", "Retry");
  const bool plan = act == urnet::SidecarComputeActPlan;
  const std::string words = plan && snapshot.sheet == urnet::SidecarComputeSheetUpgrade
                                ? T_("upgrade_now", "Upgrade now")
                                : T_("continue_txt", "Continue");
  if (price.empty() || (!plan && act != urnet::SidecarComputeActCredits)) return words;
  return JoinFacts({words, plan ? Format(T_("compute_per_month", "{} a month"), price) : price});
}

template <typename KeyOf, typename Rows>
std::vector<std::string> KeysOf(const Rows& rows, KeyOf keyOf) {
  std::vector<std::string> keys;
  for (const auto& row : rows) keys.push_back(keyOf(row));
  return keys;
}

}  // namespace

// ---- what renews elsewhere ---------------------------------------------------------------------

OtherRenewals::OtherRenewals(Act act) : act_(std::move(act)) {
  SetUnder(0);
  ends_ = AddNote({});
  AddCard(rows_);
  failed_ = AddNote(T_("compute_manage_failed", "That page didn’t open. Try again."));
}

void OtherRenewals::Show(const urnet::SidecarComputePlansSnapshot* snapshot, bool renewals) {
  const auto* current = snapshot ? PlanOf(*snapshot, snapshot->current_plan) : nullptr;
  const std::string plan = current ? InSentence(Shown(current->name)) : std::string();
  const auto* other =
      snapshot && renewals && snapshot->other_plan ? &*snapshot->other_plan : nullptr;
  const bool renews = other && other->renewal == urnet::SidecarComputeRenewalOn;
  Say(*ends_, other && !renews ? Format(T_("compute_other_off",
                                           "{0} won’t renew. Its paid days are added to {1}."),
                                        InSentence(Shown(other->name)), plan)
                               : std::string());
  static const std::vector<urnet::SidecarComputeProRenewal> none;
  const auto& pro = snapshot && renewals ? ValuesOf(snapshot->pro_renewals) : none;
  std::vector<std::string> keys;
  if (renews) keys.push_back("plan");
  for (const auto& renewal : pro) keys.push_back(renewal.market);
  rows_.Show(keys, [&](Row& row, size_t index) {
    ShowAll(row);
    row.SetGo();
    std::string market;
    if (renews && index == 0) {
      market = other->market;
      row.SetTitle(Format(T_("compute_other_renews", "{0} still renews on {1}"),
                          InSentence(Shown(other->name)), DayText(other->end_millis)));
      row.SetNote(PlanMarketWords(market));
    } else {
      const auto& renewal = pro[index - (renews ? 1 : 0)];
      market = renewal.market;
      row.SetTitle(ProRenewalWords(renewal));
      row.SetNote(plan.empty() ? std::string()
                               : Format(T_("compute_plan_includes_pro",
                                           "{} includes Pro, so you can cancel it there."),
                                        plan));
    }
    row.OnPress([this, market] {
      act_(
          [market](const urnet::SidecarComputePlansViewController& c) { c.manageRenewal(market); });
    });
  });
  const bool failed = snapshot && snapshot->manage_state == urnet::SidecarComputeActionFailed;
  failed_->set_visible(failed);
  set_visible(failed || !keys.empty() || (other && !renews));
}

// ---- a coin's invoice --------------------------------------------------------------------------

InvoicePart::InvoicePart() {
  SetUnder(0);
  warning_ = MakeWords({});
  AddBlock(*warning_);
  code_.set_halign(Gtk::Align::CENTER);
  code_.set_draw_func([this](const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    // dark on light in either theme, in whole pixels: a camera reads it
    const int side = std::min(width, height);
    cr->set_source_rgb(1, 1, 1);
    cr->rectangle(0, 0, side, side);
    cr->fill();
    const int unit = crypto_pay::QrModulePixels(side, modules_.count);
    if (unit < 1) return;
    const double origin =
        std::floor((side - unit * (modules_.count + 2 * crypto_pay::kQrQuietModules)) / 2.0);
    cr->set_source_rgb(0, 0, 0);
    for (int y = 0; y < modules_.count; ++y) {
      for (int x = 0; x < modules_.count; ++x) {
        if (!modules_.Dark(x, y)) continue;
        cr->rectangle(origin + (x + crypto_pay::kQrQuietModules) * unit,
                      origin + (y + crypto_pay::kQrQuietModules) * unit, unit, unit);
      }
    }
    cr->fill();
  });
  // the address and the amount are under it, in words
  kit::MarkDecorative(code_);
  AddBlock(code_);
  AddCard(parts_);
  left_ = AddNote({});
}

InvoicePart::~InvoicePart() { clock_.disconnect(); }

void InvoicePart::Show(const urnet::SidecarComputeInvoice& invoice) {
  Say(*warning_, Shown(invoice.network_warning));
  // an address that expired takes no more payments
  const std::string text = invoice.expired ? std::string() : invoice.qr_text;
  if (text != codeText_) {
    codeText_ = text;
    modules_ = crypto_pay::EncodePaymentQr(text);
    const int side = crypto_pay::QrCanvasSide(modules_.count);
    code_.set_content_width(side);
    code_.set_content_height(side);
    code_.queue_draw();
  }
  code_.set_visible(modules_.count > 0);

  struct Part {
    std::string name;
    std::string shown;
    std::string copied;
  };
  std::vector<Part> parts = {
      {T_("crypto_invoice_send_exactly", "Send exactly"),
       Shown(invoice.amount) + " " + Glib::ustring(Shown(invoice.asset)).uppercase().raw(),
       invoice.amount},
      {T_("crypto_invoice_to_address", "To this address"), Shown(invoice.address),
       invoice.address}};
  if (!invoice.memo.empty()) {
    parts.push_back({T_("crypto_invoice_memo", "Memo, if you send by hand"), Shown(invoice.memo),
                     invoice.memo});
  }
  std::vector<std::string> keys = KeysOf(parts, [](const Part& part) { return part.name; });
  const bool wallet = !invoice.wallet_uri.empty() && !invoice.expired;
  if (wallet) keys.push_back("wallet");
  parts_.Show(keys, [&](Row& row, size_t index) {
    ShowAll(row);
    if (index == parts.size()) {
      row.SetTitle(T_("crypto_invoice_open_wallet", "Open in wallet"));
      row.SetGo();
      row.OnPress([uri = invoice.wallet_uri] { ext_launch::OpenUri(uri); });
      return;
    }
    const Part& part = parts[index];
    row.SetTitle(part.name);
    row.SetNote(part.shown);
    if (invoice.expired) {
      row.SetValue("");
    } else {
      row.SetAction({T_("crypto_invoice_copy", "Copy"),
                     [this, copied = part.copied] { CopyText(*this, copied); }});
    }
  });
  expired_ = invoice.expired;
  expiresMillis_ = invoice.expires_millis;
  Tick();
  if (!expired_ && !clock_.connected()) {
    clock_ = Glib::signal_timeout().connect_seconds(
        [this] {
          Tick();
          return !expired_;
        },
        1);
  }
}

void InvoicePart::Tick() {
  if (expired_) {
    SetWords(*left_, T_("crypto_invoice_quote_expired",
                        "This quote expired. Refresh it for a new amount."));
    return;
  }
  const int64_t seconds = std::max<int64_t>(0, (expiresMillis_ - NowMillis()) / 1000);
  char time[32];
  std::snprintf(time, sizeof time, "%lld:%02lld", static_cast<long long>(seconds / 60),
                static_cast<long long>(seconds % 60));
  SetWords(*left_,
           Format(T_("crypto_invoice_expires_in", "Quote expires in {}"), InOwnDigits(time)));
}

// ---- the sheet
// -----------------------------------------------------------------------------------

PlanSheet::PlanSheet(Gtk::Widget& over, Actions actions)
    : LiveSheet(over, T_("compute_plans_title", "Compute plans"),
                [act = actions.act] { act([](const Controller& c) { c.dismiss(); }); }),
      actions_(std::move(actions)),
      launch_({actions_.act, actions_.openCloud}),
      compare_(T_("compute_tier_compare", "Compare plans and see what credits buy"), compared_),
      renewals_(actions_.act) {
  EnsureBotCss();
  MakeBody();
  MakeFoot();
}

void PlanSheet::MakeBody() {
  body_.set_margin(0);
  body_.SetUnder(0);
  column().append(body_);
  body_.AddCard(storage_);
  storageNote_ = body_.AddNote(T_("compute_tier_retention",
                                  "Stored files can stay for up to 30 days after you delete "
                                  "them or your balance runs out. That cost is set aside now, "
                                  "and comes back as you store less."));
  body_.AddBlock(launch_);
  body_.AddCard(payment_);
  body_.AddCard(balance_);
  body_.AddBlock(read_);
  read_.OnRetry([this] { actions_.act([](const Controller& c) { c.refresh(); }); });

  pageLeft_ = MakeWords(
      T_("compute_pay_left_page",
         "Close the payment page in your browser, because paying there still counts."));
  pageLeft_->add_css_class("ur-sc-warned");
  body_.AddBlock(*pageLeft_);
  why_ = MakeWords({});
  body_.AddBlock(*why_);
  includes_ = body_.AddNote(
      T_("compute_plans_include", "Each includes Pro and your mail enclave all month."));
  body_.AddCard(plans_);
  beyond_ = body_.AddNote(StorageBeyondWords());
  prorated_ = body_.AddNote({});
  body_.AddCard(elsewhere_);

  amount_.add_css_class("ur-sc-figure");
  amount_.set_xalign(0);
  amountNote_.add_css_class("ur-sc-detail");
  amountNote_.set_xalign(0);
  auto* figure = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  figure->append(amount_);
  figure->append(amountNote_);
  figure->set_hexpand(true);
  amountLine_.append(*figure);
  const auto step = [this](const char* sign, int way) {
    auto* button =
        MakeButton(ButtonKind::Secondary,
                   {sign, [this, way] {
                      const int64_t credits = credits_ + way * step_;
                      actions_.act([credits](const Controller& c) { c.setCredits(credits); });
                    }});
    button->set_valign(Gtk::Align::CENTER);
    amountLine_.append(*button);
    return button;
  };
  less_ = step("−", -1);
  add_ = step("+", 1);
  body_.AddBlock(amountLine_);
  lowered_ = body_.AddNote({});
  methodsTitle_ = body_.AddTitle(T_("pay_method_label", "Pay with"));
  body_.AddCard(methods_);
  body_.AddBlock(invoice_);
  expiry_ = body_.AddNote(
      T_("compute_tier_expiry", "Credits last a year from the last time you add any."));

  compared_.SetUnder(0);
  compared_.AddCard(comparison_);
  shared_ = compared_.AddNote(T_("compute_tier_shared",
                                 "All plans include IP routing, TLS edge, custom domains, mail "
                                 "and connected harnesses."));
  compare_.SetOpen(false, true);
  own_ = body_.AddNote({});
  body_.AddBlock(compare_);
  body_.AddCard(more_);
  body_.AddBlock(renewals_);
  body_.AddCard(raise_);
}

void PlanSheet::MakeFoot() {
  money_ = MakeWords({});
  reason_ = MakeWords({});
  foot_.append(*money_);
  foot_.append(*reason_);
  // what stands between the payment's words and the button, in this order
  for (int i = 0; i < 6; ++i) {
    notes_.push_back(MakeNote({}));
    notes_.back()->set_margin_start(0);
    notes_.back()->set_margin_end(0);
    foot_.append(*notes_.back());
  }
  const auto proceed = [this] {
    actions_.act([offer = offer_](const Controller& c) { c.proceed(offer); });
  };
  lead_ = MakeButton(ButtonKind::Secondary, {T_("compute_add_credit", "Add credit"), [this] {
                                               const std::string sheet =
                                                   leadsToPlan_
                                                       ? urnet::SidecarComputeSheetPlans
                                                       : urnet::SidecarComputeSheetCredits;
                                               actions_.act([sheet](const Controller& c) {
                                                 c.open(sheet, "enclave");
                                               });
                                             }});
  next_ = MakeButton(ButtonKind::Primary, {T_("continue_txt", "Continue"), [this, proceed] {
                                             if (isRead()) proceed();
                                           }});
  finish_ = MakeButton(ButtonKind::Primary, {T_("done", "Done"), [this] { close(); }});
  check_ = MakeButton(ButtonKind::Text, {T_("compute_pay_check", "Check again"), proceed});
  copy_ = MakeButton(ButtonKind::Text,
                     {T_("vless_copy_link", "Copy link"), [this] { CopyText(*copy_, url_); }});
  leave_ = MakeButton(ButtonKind::Text, {T_("not_now", "Not now"), [this] { close(); }});
  for (Gtk::Button* button : {lead_, next_, finish_, check_, copy_, leave_}) {
    WrapButton(*button);
    foot_.append(*button);
  }
  for (Gtk::Button* button : {check_, copy_, leave_}) button->set_halign(Gtk::Align::CENTER);
  SetFoot(foot_);
}

void PlanSheet::Show(const Snapshot& snapshot) {
  kind_ = snapshot.sheet;
  SetHeading(TitleOf(snapshot));
  SetHeld(!snapshot.can_dismiss);
  const auto& purchase = PurchaseOf(snapshot);
  const bool launches = snapshot.launch.has_value();
  // while a payment is open or was made, nothing beside it can be chosen
  const bool pays = !launches && (snapshot.payment_only || Unsettled(snapshot));
  // credit came: the balance as it is now, in the place of the amount to buy
  const bool credited = !launches && !pays &&
                        purchase.state == urnet::SidecarComputePurchaseDone && purchase.has_balance;
  const bool reads = !launches && !pays && !credited;
  const bool content = reads && !ValuesOf(snapshot.plans).empty();

  DrawStorage(snapshot);
  launch_.set_visible(launches);
  if (launches) launch_.Show(snapshot);
  DrawPayment(snapshot, pays);
  balance_.Show(credited ? std::vector<std::string>{"balance"} : std::vector<std::string>{},
                [&](Row& row, size_t) {
                  row.SetTitle(T_("balance", "Balance"));
                  row.SetValue(MoneyText(purchase.balance_nano_usd, Money::Balance));
                });
  // once money moved, or may have, the payment is what is told and not a read
  const std::string unread = T_("compute_plans_failed", "The plans couldn’t be read.");
  const ReadView view = ReadViewFor(&snapshot, ReadWords{unread, unread, unread});
  const bool moved =
      !purchase.money_moved.empty() && purchase.money_moved != urnet::SidecarComputeMoneyNo;
  read_.set_visible(reads && !content &&
                    (view.body == ReadBody::Loading || (view.body == ReadBody::Message && !moved)));
  if (read_.get_visible()) read_.Show(view);

  pageLeft_->set_visible(content && snapshot.page_left);

  const std::string& sheet = snapshot.sheet;
  DrawChoice(snapshot, content && sheet == urnet::SidecarComputeSheetPlans);
  DrawUpgrade(snapshot, content && sheet == urnet::SidecarComputeSheetUpgrade);
  DrawInForce(snapshot, content && sheet == urnet::SidecarComputeSheetRenewal);
  DrawAsk(snapshot, content && sheet == urnet::SidecarComputeSheetRequest);
  if (!content || sheet == urnet::SidecarComputeSheetCredits) {
    plans_.Show({}, [](Row&, size_t) {});
    Say(*why_, "");
  }
  includes_->set_visible(content && sheet == urnet::SidecarComputeSheetPlans);
  // of the plans above it, and of Pro and Team in the comparison
  const auto& sold = ValuesOf(snapshot.plans);
  beyond_->set_visible(content &&
                       (sheet == urnet::SidecarComputeSheetPlans ||
                        sheet == urnet::SidecarComputeSheetUpgrade) &&
                       std::any_of(sold.begin(), sold.end(), [&](const PlanRow& plan) {
                         return !PlanStorageWords(plan).empty() &&
                                (sheet == urnet::SidecarComputeSheetPlans ||
                                 plan.plan == snapshot.current_plan ||
                                 plan.plan == snapshot.chosen_plan);
                       }));
  DrawCredits(snapshot, content && sheet == urnet::SidecarComputeSheetCredits);
  const bool invoiced =
      snapshot.invoice && (pays || (content && sheet == urnet::SidecarComputeSheetCredits));
  invoice_.set_visible(invoiced);
  if (invoiced) invoice_.Show(*snapshot.invoice);
  DrawComparison(snapshot, content && sheet == urnet::SidecarComputeSheetPlans);

  // the second choice beside a plan of another store: to change it there
  const bool sells = content && (sheet == urnet::SidecarComputeSheetPlans ||
                                 sheet == urnet::SidecarComputeSheetUpgrade);
  const std::string there =
      sells && snapshot.takes_over ? PlanMarketWords(snapshot.takes_over->market) : std::string();
  elsewhere_.Show(there.empty() ? std::vector<std::string>{} : std::vector<std::string>{"there"},
                  [&](Row& row, size_t) {
                    ShowAll(row);
                    row.SetTitle(Shown(snapshot.takes_over->name));
                    row.SetNote(there);
                    row.SetGo();
                    row.OnPress([this, market = snapshot.takes_over->market] {
                      actions_.act([market](const Controller& c) { c.manageRenewal(market); });
                    });
                  });
  renewals_.Show(&snapshot, purchase.state == urnet::SidecarComputePurchaseDone);
  raise_.Show(snapshot.raise_cap && snapshot.may_buy && !pays ? std::vector<std::string>{"raise"}
                                                              : std::vector<std::string>{},
              [this](Row& row, size_t) {
                ShowAll(row);
                row.SetTitle(T_("compute_paygo_raise", "Raise your monthly cap"));
                row.SetGo();
                row.OnPress([this] { actions_.act([](const Controller& c) { c.openPaygo(); }); });
              });
  DrawFoot(snapshot);
}

// What keeping a file costs, before it is kept.
void PlanSheet::DrawStorage(const Snapshot& snapshot) {
  const bool shows = snapshot.storage_byte_count != 0 && !snapshot.payment_only;
  storage_.Show(
      !shows ? FactsCard::Facts{}
             : FactsCard::Facts{
                   {T_("account_storage", "Storage"), StoredSize(snapshot.storage_byte_count)},
                   {T_("compute_plan_month", "Cost each month"),
                    MoneyText(snapshot.storage_month_nano_usd, Money::Balance)},
                   {T_("compute_plan_kept", "Set aside to keep it"),
                    MoneyText(snapshot.storage_retention_nano_usd, Money::Balance)}});
  storageNote_->set_visible(shows);
}

// What an open payment or one that was made is for, the way back to another choice, who can
// help where money moved, and paying a second time, which only the person asks for.
void PlanSheet::DrawPayment(const Snapshot& snapshot, bool shows) {
  const auto& purchase = PurchaseOf(snapshot);
  const PlanRow* plan = PlanOf(snapshot, purchase.plan);
  std::vector<std::string> keys;
  if (shows) {
    if (plan || purchase.credits > 0) keys.push_back("what");
    if (purchase.has_balance) keys.push_back("balance");
    if (Unsettled(snapshot) && purchase.money_moved == urnet::SidecarComputeMoneyYes)
      keys.push_back("support");
    if (!purchase.choose_another.empty()) keys.push_back("other");
    if (purchase.can_pay_again) keys.push_back("again");
  }
  payment_.Show(keys, [&](Row& row, size_t index) {
    const std::string& key = keys[index];
    ShowAll(row);
    if (key == "what" && plan) {
      row.SetTitle(Shown(plan->name));
      row.SetNote(PlanCreditsWords(plan->compute_credits));
    } else if (key == "what") {
      row.SetTitle(T_("compute_add_credit", "Add credit"));
      row.SetValue(DollarsText(purchase.credits));
    } else if (key == "balance") {
      row.SetTitle(T_("balance", "Balance"));
      row.SetValue(MoneyText(purchase.balance_nano_usd, Money::Balance));
    } else if (key == "support") {
      row.SetTitle(T_("support", "Support"));
      row.SetGo();
      row.OnPress([this] {
        close();
        actions_.openSupport();
      });
    } else if (key == "other") {
      // whether it was paid is read first
      const bool busy = purchase.choose_another == urnet::SidecarComputeButtonBusy;
      row.SetTitle(purchase.credits > 0
                       ? T_("compute_pay_other_credit", "Choose another amount or way to pay")
                       : T_("compute_pay_other_plan", "Choose another plan"));
      row.SetGo();
      row.SetBusy(busy);
      row.set_sensitive(!busy);
      row.OnPress([this, id = purchase.purchase_id] {
        actions_.act([id](const Controller& c) { c.chooseAnother(id); });
      });
    } else {
      // it buys nothing: the sheet then sells again, with its price and its button
      row.SetTitle(T_("compute_pay_again", "Pay again"));
      row.SetNote(
          T_("compute_pay_again_note", "This is a second payment. It doesn’t undo the first one."));
      row.SetGo();
      row.OnPress([this, id = purchase.purchase_id] {
        actions_.act([id](const Controller& c) { c.payAgain(id); });
      });
    }
  });
}

// T63: the plans that renew credit each month to choose from, and what each includes, said
// once.
void PlanSheet::DrawChoice(const Snapshot& snapshot, bool shows) {
  const bool sold = shows && snapshot.credits_max > 0 && !ValuesOf(snapshot.methods).empty();
  more_.Show(sold ? std::vector<std::string>{"credits"} : std::vector<std::string>{},
             [&](Row& row, size_t) {
               row.SetTitle(T_("compute_add_credit", "Add credit"));
               row.SetGo();
               row.OnPress([this, action = snapshot.action] {
                 actions_.act([action](const Controller& c) {
                   c.open(urnet::SidecarComputeSheetCredits, action);
                 });
               });
             });
  if (!shows) return;
  Say(*why_, T_("compute_tier_why", "Remote models and your mail enclave need compute."));
  const auto& choices = ValuesOf(snapshot.choices);
  plans_.Show(
      KeysOf(choices, [](const PlanRow& row) { return row.plan; }), [&](Row& row, size_t index) {
        const PlanRow& plan = choices[index];
        ShowAll(row);
        row.SetTitle(Shown(plan.name));
        row.SetNote(JoinFacts({PlanPriceWords(plan), PlanCreditsWords(plan.compute_credits),
                               PlanStorageWords(plan)}));
        if (plan.current) {
          row.SetValue(T_("compute_plan_yours", "Your plan"));
          row.OnPress({});
          return;
        }
        row.SetChoice(plan.chosen);
        row.OnPress(
            [this, id = plan.plan] { actions_.act([id](const Controller& c) { c.choose(id); }); });
      });
}

void PlanSheet::DrawComparison(const Snapshot& snapshot, bool shows) {
  // the network's own plan, where it is none of those above
  const PlanRow* own = shows ? PlanOf(snapshot, snapshot.current_plan) : nullptr;
  Say(*own_, own && !own->compute
                 ? JoinFacts({Shown(own->name), T_("compute_plan_yours", "Your plan")})
                 : std::string());
  compare_.set_visible(shows);
  if (!shows) return;
  std::string names;
  for (const PlanRow& plan : ValuesOf(snapshot.choices)) {
    names += (names.empty() ? "" : " · ") + Shown(plan.name);
  }
  FactsCard::Facts facts = {
      {T_("compute_tier_community_pro", "Community · Pro"),
       T_("compute_tier_local",
          "Self-service cloud or credits for mail · Local models and storage islands · Pay per web "
          "search")},
      {names, T_("compute_tier_includes", "Includes Pro and your mail enclave all month")}};
  const PlanRow* pro = PlanOf(snapshot, "network_pro");
  if (pro && !PlanStorageWords(*pro).empty())
    facts.emplace_back(Shown(pro->name), PlanStorageWords(*pro));
  if (const PlanRow* team = PlanOf(snapshot, "team")) {
    const std::string storage = PlanStorageWords(*team);
    facts.emplace_back(Shown(team->name),
                       std::string(T_("compute_tier_team",
                                      "Team shares a balance for mail, search and storage beyond "
                                      "what’s included, and pays by usage.")) +
                           (storage.empty() ? "" : "\n" + storage));
  }
  // a price that is known
  const auto price = [&](const char* name, int64_t nanoUsd, const std::string& words) {
    if (nanoUsd != 0) facts.emplace_back(name, words);
  };
  const auto month = [](const std::string& amount) {
    return Format(T_("compute_per_month", "{} a month"), amount);
  };
  price(T_("compute_service_enclaves", "Enclaves"), snapshot.enclave_month_nano_usd,
        month(MoneyText(snapshot.enclave_month_nano_usd, Money::Exact)));
  price(T_("compute_service_web_search", "Web search"), snapshot.search_nano_usd,
        MoneyText(snapshot.search_nano_usd, Money::Exact));
  price(T_("account_storage", "Storage"), snapshot.storage_gb_month_nano_usd,
        month(Format(T_("compute_tier_per_gigabyte", "{}/GB"),
                     MoneyText(snapshot.storage_gb_month_nano_usd, Money::Exact))));
  comparison_.Show(facts);
}

// T64: the plan in force and the next one. Once it is paid for, it is the network's own and
// stands there once.
void PlanSheet::DrawUpgrade(const Snapshot& snapshot, bool shows) {
  Say(*prorated_, shows && snapshot.change_nano_usd > 0
                      ? Format(T_("compute_tier_prorated", "{} more per month, prorated"),
                               MoneyText(snapshot.change_nano_usd, Money::Exact))
                      : std::string());
  if (!shows) return;
  const PlanRow* now = PlanOf(snapshot, snapshot.current_plan);
  const PlanRow* next = PlanOf(snapshot, snapshot.chosen_plan);
  Say(*why_, now && next && now->compute && now != next
                 ? Format(T_("compute_next_spent",
                             "You’ve used this month’s {0} compute credits. {1} has {2} each "
                             "month."),
                          CountText(now->compute_credits), InSentence(Shown(next->name)),
                          CountText(next->compute_credits))
                 : std::string());
  std::vector<const PlanRow*> rows;
  if (now) rows.push_back(now);
  if (next && next != now) rows.push_back(next);
  plans_.Show(KeysOf(rows, [](const PlanRow* row) { return row->plan; }),
              [&](Row& row, size_t index) {
                const PlanRow& plan = *rows[index];
                const bool priced = plan.price_state != urnet::SidecarComputePriceMissing;
                ShowAll(row);
                row.SetTitle(Shown(plan.name));
                row.SetNote(JoinFacts({plan.current ? T_("compute_plan_yours", "Your plan") : "",
                                       plan.compute ? PlanCreditsWords(plan.compute_credits) : "",
                                       PlanStorageWords(plan),
                                       priced ? std::string() : PlanPriceWords(plan)}));
                row.SetValue(priced ? PlanPriceWords(plan) : std::string());
                row.OnPress({});
                row.SetSelected(&plan == next && !plan.current);
              });
}

// T65: how much credit, and the way to pay, or the invoice of a coin in its place.
void PlanSheet::DrawCredits(const Snapshot& snapshot, bool shows) {
  const auto& methods = ValuesOf(snapshot.methods);
  const bool buys = shows && !snapshot.invoice;
  const bool sold = buys && snapshot.credits_max > 0 && !methods.empty();
  amountLine_.set_visible(sold);
  const bool changed = credits_ != 0 && credits_ != snapshot.credits;
  credits_ = snapshot.credits;
  step_ = snapshot.credits_step;
  amount_.set_text(DollarsText(credits_));
  amountNote_.set_text(Format(T_("compute_tier_credits", "{} credits"), CountText(credits_)));
  if (sold && changed) Announce(amount_, amount_.get_text());
  less_->set_sensitive(snapshot.credits_min <= credits_ - step_);
  add_->set_sensitive(credits_ + step_ <= snapshot.credits_max);
  Say(*lowered_,
      sold && snapshot.credits_lowered
          ? Format(T_("compute_credits_lowered", "This coin pays for at most {} at a time."),
                   DollarsText(snapshot.credits_max))
          : std::string());
  const bool chooses = buys && methods.size() > 1;
  methodsTitle_->set_visible(chooses);
  methods_.Show(chooses ? methods : std::vector<std::string>{}, [&](Row& row, size_t index) {
    row.SetTitle(PaymentMethodName(methods[index]));
    row.SetChoice(methods[index] == snapshot.credits_method);
    row.OnPress([this, method = methods[index]] {
      actions_.act([method](const Controller& c) { c.setMethod(method); });
    });
  });
  expiry_->set_visible(buys);
}

// Where the largest plan has nothing after it: when its month starts again, and where the
// plan is changed.
void PlanSheet::DrawInForce(const Snapshot& snapshot, bool shows) {
  if (!shows) return;
  Say(*why_, "");
  const PlanRow* now = PlanOf(snapshot, snapshot.current_plan);
  const std::string market = PlanMarketWords(snapshot.paid_market);
  std::vector<std::string> keys;
  if (now) keys.push_back("month");
  if (now && !market.empty()) keys.push_back("market");
  plans_.Show(keys, [&](Row& row, size_t index) {
    ShowAll(row);
    if (index == 0) {
      row.SetTitle(PlanCreditsWords(now->compute_credits));
      const std::string day = DayText(snapshot.paid_end_millis);
      row.SetNote(snapshot.paid_end_millis == 0 ? std::string()
                  : snapshot.paid_ending
                      ? Format(T_("compute_change_ends", "{0} ends on {1}."),
                               InSentence(Shown(now->name)), day)
                      : Format(T_("compute_tier_renews", "Renews {}"), day));
      row.SetValue("");
      row.OnPress({});
      return;
    }
    row.SetTitle(market);
    // the store's own page is on the device that it was bought on
    row.SetNote(snapshot.paid_device_name.empty()
                    ? std::string()
                    : Format(T_("compute_monthly_device", "You change it on {}."),
                             InSentence(Shown(snapshot.paid_device_name))));
    row.SetGo();
    row.OnPress([this, id = snapshot.paid_market] {
      actions_.act([id](const Controller& c) { c.manageRenewal(id); });
    });
  });
}

// T66: no price and no purchase, only what is asked and of whom.
void PlanSheet::DrawAsk(const Snapshot& snapshot, bool shows) {
  if (!shows) return;
  Say(*why_, T_("compute_request_body",
                "Your network’s Owners and Billing admins decide on compute. They see your "
                "name, what needs it and the plan."));
  const PlanRow* plan = PlanOf(snapshot, snapshot.chosen_plan);
  plans_.Show({"ask"}, [&](Row& row, size_t) {
    ShowAll(row);
    row.SetTitle(plan ? Shown(plan->name) : std::string(T_("compute_add_credit", "Add credit")));
    row.SetNote(snapshot.request_name.empty() ? PlanForWords(snapshot.action)
                                              : Format(T_("compute_for_named", "For {}"),
                                                       InSentence(Shown(snapshot.request_name))));
    row.SetValue("");
    row.OnPress({});
  });
}

// First what became of the money, then why.
void PlanSheet::DrawStatus(const Snapshot& snapshot) {
  const auto& purchase = PurchaseOf(snapshot);
  std::string money;
  std::string why;
  if (snapshot.launch) {
    const auto& launch = *snapshot.launch;
    if (launch.state == urnet::SidecarComputeLaunchStarted) {
      money =
          Format(T_("compute_launch_started", "{} is starting."), InSentence(Shown(launch.name)));
    }
    // nothing was made or paid for: the form stays, and the button beside it leads there
    why = launch.error_id == urnet::SidecarComputeErrorDeviceLimit && launch.device_limit > 0
              ? Format(T_("compute_launch_device_limit",
                          "A cloud computer counts as a device. Your plan allows {} at once, and "
                          "all are in use. Disconnect one, or change your plan."),
                       CountText(launch.device_limit))
              : PlanErrorWords(launch.error_id, T_("compute_launch_failed",
                                                   "That didn’t go through. Check your enclaves, "
                                                   "then try again."));
  } else if (snapshot.request_state == urnet::SidecarComputeRequestSent) {
    money = T_("compute_request_sent", "Sent to your network’s Owners and Billing admins.");
  } else if (snapshot.request_state == urnet::SidecarComputeRequestFailed) {
    const std::string failed = T_("compute_request_failed", "The request wasn’t sent. Try again.");
    why = snapshot.request_error_id.empty() ? failed
                                            : PlanErrorWords(snapshot.request_error_id, failed);
  } else if (purchase.state == urnet::SidecarComputePurchaseDone) {
    const PlanRow* plan = PlanOf(snapshot, purchase.plan);
    // only the balance shows that credit came, and another member may have bought it
    money = plan ? Format(T_("compute_pay_on", "{} is on."), InSentence(Shown(plan->name)))
            : purchase.credits > 0
                ? std::string(T_("compute_pay_credit_came", "Credit was added to the balance."))
                : std::string(T_("payment_received_title", "Payment received"));
    if (purchase.page_open)
      why = T_("compute_pay_close_page",
               "If a payment page is still open in your browser, close it. Paying there is a "
               "separate charge.");
  } else {
    const PlanSays says = PlanSaysOf(purchase);
    money = says.money;
    why = purchase.limit_credits > 0
              ? Format(T_("compute_limit_up_to",
                          "That’s over this network’s limit. You can add up to {} now."),
                       DollarsText(purchase.limit_credits))
          : purchase.limit_millis > 0
              ? Format(T_("compute_limit_from", "You can add more credit from {}."),
                       ClockText(purchase.limit_millis))
          : purchase.again_millis > 0
              ? Format(T_("compute_pay_again_from", "You can pay again from {}."),
                       ClockText(purchase.again_millis))
              : says.why;
  }
  Say(*money_, money);
  Say(*reason_, why);
  const std::string said = money + (money.empty() || why.empty() ? "" : " ") + why;
  if (said == said_) return;
  said_ = said;
  Announce(*money_->get_parent(), said);
}

// What is said of the payment, why the button is off, and the one button.
void PlanSheet::DrawFoot(const Snapshot& snapshot) {
  DrawStatus(snapshot);
  const auto& purchase = PurchaseOf(snapshot);
  const auto& button = ButtonOf(snapshot);
  const bool ready = button.state == urnet::SidecarComputeButtonReady;
  const bool busy = button.state == urnet::SidecarComputeButtonBusy;
  const bool checks = button.act == urnet::SidecarComputeActCheck;
  std::vector<std::string> notes(notes_.size());
  if (!button.act.empty() && !ready && !busy) notes[0] = PlanReasonWords(button.reason);
  if (button.act == urnet::SidecarComputeActPlan && snapshot.takes_over) {
    notes[1] = TakesOverWords(*snapshot.takes_over);
  }
  if (button.charges_now)
    notes[2] =
        T_("compute_tier_charge_now", "Continuing may charge a prorated amount immediately.");
  // why a guest is asked for a sign-in, before the press that asks
  if (button.sign_in_first)
    notes[3] = T_("compute_pay_guest", "Add a sign-in so you can get back to what you buy.");
  // before the press that asks for it, and while it is asked for
  if (button.account_sign_in_first ||
      purchase.state == urnet::SidecarComputePurchaseAccountSignIn)
    notes[3] = T_("compute_buy_sign_in",
                  "To buy, sign in to your account again. No agent on this device can buy for you.");
  if (checks) {
    if (purchase.money_moved == urnet::SidecarComputeMoneyYes) {
      notes[4] = T_("compute_pay_no_second_charge", "You won’t be charged again.");
    }
  }
  if (checks || !purchase.choose_another.empty()) {
    notes[5] = PlanErrorWords(purchase.check_error_id, T_("compute_pay_check_failed",
                                                          "That couldn’t be checked just now. "
                                                          "Try again in a moment."));
  }
  for (size_t i = 0; i < notes_.size(); ++i) Say(*notes_[i], notes[i]);

  const std::string error = snapshot.launch ? snapshot.launch->error_id : std::string();
  leadsToPlan_ = error == urnet::SidecarComputeErrorDeviceLimit;
  lead_->set_visible(leadsToPlan_ || error == urnet::SidecarComputeErrorCreditFirst);
  lead_->set_label(leadsToPlan_ ? T_("compute_tier_plans", "See plans")
                                : T_("compute_add_credit", "Add credit"));
  WrapButton(*lead_);
  offer_ = button.offer_id;
  // a payment that isn't confirmed yet: nothing is left to do here, so Done leads, and
  // looking again only reads
  finish_->set_visible(checks);
  check_->set_visible(checks);
  SetButtonBusy(*check_, busy);
  check_->set_sensitive(ready);
  next_->set_visible(!checks && !button.act.empty());
  next_->set_label(ButtonWords(snapshot));
  WrapButton(*next_);
  SetButtonBusy(*next_, busy || button.reason == urnet::SidecarComputeReasonLoading);
  // terms that let others read mail are read to their end before they are taken
  SetAccept(*next_, snapshot.launch ? launch_.toRead() : std::string(), ready);
  url_ = purchase.url;
  copy_->set_visible(!checks && !url_.empty());
  leave_->set_visible(!checks);
  leave_->set_label(Settled(snapshot) ? T_("done", "Done") : T_("not_now", "Not now"));
  leave_->set_sensitive(snapshot.can_dismiss);
}

}  // namespace urnw::sidecar::bot
