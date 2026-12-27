// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/PaygoPage.hpp"

#include <utility>

#include "I18n.hpp"

namespace urnw::sidecar::bot {
namespace {

using Paygo = urnet::SidecarComputePaygo;
using PaygoAsk = urnet::SidecarComputePaygoAsk;
using Said = PaygoAskView::Said;
using Limit = PaygoAskView::Limit;

std::string Balance(int64_t nanoUsd) { return MoneyText(nanoUsd, Money::Balance); }

std::string ThresholdWords() {
  return T_("site_compute_paygo_threshold", "Add credit below (USD)");
}
std::string BillAtWords() { return T_("site_compute_paygo_bill", "Billing threshold (USD)"); }
std::string CapWords() { return T_("site_compute_paygo_cap", "Monthly cap (USD)"); }
std::string SetUpWords() { return T_("site_compute_paygo_setup", "Set up in Stripe"); }
std::string StopWords() { return T_("site_compute_paygo_stop", "Turn off automatic credit"); }
std::string RoleWords() {
  return T_("site_compute_paygo_role",
            "Only the owner or a billing admin can change these settings.");
}
std::string ClosedWords() {
  return T_("site_compute_paygo_closed", "New automatic credits are unavailable.");
}
std::string UnpaidWords() {
  return T_("site_compute_paygo_failed", "An unpaid invoice has paused automatic credit.");
}
std::string PageFailedWords() {
  return T_("compute_manage_failed", "That page didn’t open. Try again.");
}
std::string BlocksWords(int64_t blockNanoUsd) {
  return Format(T_("site_compute_paygo_blocks",
                   "Set the threshold for billing and the monthly cap in multiples of {}."),
                Balance(blockNanoUsd));
}

std::string RefusedWords(PaygoRefused refused) {
  switch (refused) {
    case PaygoRefused::Card:
      return T_("site_compute_paygo_refused_card",
                "Your last setup in Stripe isn’t used, because its card can’t be billed. Set it up "
                "again with another card.");
    case PaygoRefused::Changed:
      return T_("site_compute_paygo_refused_changed",
                "Your last setup in Stripe isn’t used, because the settings or your plan changed "
                "after you opened its page. Set it up again.");
    case PaygoRefused::None:
      break;
  }
  return {};
}

// Why it failed, "" for what is no failure.
std::string FailedWords(Said said) {
  switch (said) {
    case Said::Changed:
      return T_("compute_paygo_changed",
                "This changed since you opened it. Check it, then continue.");
    case Said::Role:
      return RoleWords();
    case Said::Closed:
      return ClosedWords();
    case Said::Unpaid:
      return UnpaidWords();
    case Said::Guest:
      return T_("compute_pay_guest", "Add a sign-in so you can get back to what you buy.");
    case Said::SignInAgain:
      return T_("api_error_sign_in_again", "Sign in again, then try once more.");
    case Said::Offline:
      return T_("compute_pay_offline", "You’re offline. Connect, then try again.");
    case Said::Busy:
      return T_("compute_redeem_rate_limited", "Too many tries. Wait a moment and try again.");
    case Said::NoBrowser:
      return PageFailedWords();
    case Said::SetupChanged:
      return RefusedWords(PaygoRefused::Changed);
    case Said::SetupCard:
      return RefusedWords(PaygoRefused::Card);
    case Said::PageFailed:
      return T_("compute_paygo_page_failed", "Stripe’s page didn’t open. Nothing was changed.");
    case Said::OffFailed:
      return T_("compute_paygo_off_failed", "It wasn’t turned off. Try again.");
    case Said::Nothing:
    case Said::PageOpened:
    case Said::Unknown:
      break;
  }
  return {};
}

std::string LimitWords(Limit limit, int64_t nanoUsd) {
  switch (limit) {
    case Limit::Amount:
      return T_("compute_paygo_limit_amount", "Enter an amount above $0, such as 5 or 2.50.");
    case Limit::Max:
      return Format(T_("compute_paygo_limit_max", "This can be at most {}."), Balance(nanoUsd));
    case Limit::Step:
      return BlocksWords(nanoUsd);
    case Limit::Added:
      return Format(T_("compute_paygo_limit_added",
                       "{} was already added this month, so the cap can’t be lower."),
                    Balance(nanoUsd));
    case Limit::First:
      return Format(T_("site_compute_paygo_first",
                       "Until the first invoice is paid, the billing threshold cannot exceed {}."),
                    Balance(nanoUsd));
    case Limit::None:
    case Limit::Other:
      break;
  }
  return {};
}

// Shows a line, or hides it for "", and reads it out as it comes.
void Say(Gtk::Label& label, const std::string& words) {
  const bool isNew = !words.empty() && (!label.get_visible() || label.get_text().raw() != words);
  if (!words.empty()) SetWords(label, words);
  label.set_visible(!words.empty());
  if (isNew) Announce(label, words);
}

// Nothing is taken back while it sends. The page under it can be left then all the same.
void Hold(LiveSheet& sheet, bool sending) {
  sheet.SetHeld(sending);
  sheet.set_modal(!sending);
}

}  // namespace

PaygoWays PaygoWaysOf(std::function<void(std::function<void(const PaygoWays::Controller&)>)> act) {
  using Controller = PaygoWays::Controller;
  PaygoWays ways;
  ways.refresh = [act] { act([](const Controller& c) { c.refresh(); }); };
  ways.closePaygo = [act] { act([](const Controller& c) { c.closePaygo(); }); };
  ways.askPaygo = [act](const std::string& kind) {
    act([kind](const Controller& c) { c.askPaygo(kind); });
  };
  ways.setPaygoLimit = [act](const std::string& limitId, const std::string& text) {
    act([limitId, text](const Controller& c) { c.setPaygoLimit(limitId, text); });
  };
  ways.sendPaygo = [act](const std::string& revision) {
    act([revision](const Controller& c) { c.sendPaygo(revision); });
  };
  ways.openPaygoWeb = [act] { act([](const Controller& c) { c.openPaygoWeb(); }); };
  ways.openBilling = [act] { act([](const Controller& c) { c.openBilling(); }); };
  return ways;
}

std::string PaygoStateWords(PaygoState state, int64_t blockNanoUsd, int64_t addedNanoUsd,
                            int64_t capNanoUsd) {
  switch (state) {
    case PaygoState::On:
      return Format(T_("compute_paygo_state", "Adding {0} as you use it · {1} of {2} this month"),
                    Balance(blockNanoUsd), Balance(addedNanoUsd), Balance(capNanoUsd));
    case PaygoState::Suspended:
      return UnpaidWords();
    case PaygoState::Off:
      return T_("off", "Off");
    case PaygoState::None:
      break;
  }
  return {};
}

// ---- the form ----------------------------------------------------------------------------

PaygoLimitsSheet::PaygoLimitsSheet(Gtk::Widget& over, const PaygoWays& ways,
                                   std::function<void()> left)
    : LiveSheet(over, T_("compute_tier_paygo", "Pay as you go"), std::move(left)),
      send_(ways.sendPaygo) {
  column().append(failed_);
  opened_ = MakeWords({});
  opened_->set_visible(false);
  column().append(*opened_);
  const auto add = [&](const std::string& name, const char* limitId,
                       std::string PaygoAsk::* text) {
    auto* line = Gtk::make_managed<account::LineField>(name, account::LineField::Kind::Amount);
    line->onEdit = [set = ways.setPaygoLimit, limitId](const std::string& typed) {
      set(limitId, typed);
    };
    column().append(*line);
    fields_.push_back({limitId, text, line});
  };
  add(ThresholdWords(), urnet::SidecarComputePaygoThreshold, &PaygoAsk::threshold_text);
  add(BillAtWords(), urnet::SidecarComputePaygoBillAt, &PaygoAsk::bill_at_text);
  add(CapWords(), urnet::SidecarComputePaygoCap, &PaygoAsk::cap_text);
  blocks_ = MakeWords({}, "ur-sc-detail");
  column().append(*blocks_);
  act_ = FootButtonOf(foot_, ButtonKind::Primary, SetUpWords(), [this] {
    if (!revision_.empty()) send_(revision_);
  });
  SetFoot(foot_);
}

void PaygoLimitsSheet::Show(const Paygo& paygo, const PaygoAsk& ask) {
  const PaygoAskView view = PaygoAskViewOf(ask);
  // as the form opens, and then the text is the person's: the sdk follows it. Once it is
  // sent, the fields have what was sent, not what was typed too late to go with it
  if (!filled_ || view.sending) {
    for (const Field& field : fields_) field.line->Fill(ask.*field.text);
    filled_ = true;
  }
  revision_ = ask.revision;
  failed_.Show(FailedWords(view.said));
  Say(*opened_, view.said == Said::PageOpened
                    ? std::string(T_("compute_paygo_opened",
                                     "Finish on Stripe’s page. This updates when you come back."))
                    : std::string());
  for (const Field& field : fields_) {
    const bool wrong = view.limit != Limit::None && ask.limit_id == field.limitId;
    field.line->SetWrong(wrong, wrong ? LimitWords(view.limit, ask.limit_nano_usd) : std::string());
    field.line->set_sensitive(!view.sending);
  }
  SetWords(*blocks_, BlocksWords(paygo.block_nano_usd));
  Hold(*this, view.sending);
  SetButtonBusy(*act_, view.sending);
  if (!view.sending) act_->set_sensitive(view.sends);
  // the focus went with the fields and the button as it was sent
  const bool answered = state_ == urnet::SidecarComputeActionSending && !view.sending;
  state_ = ask.state;
  if (answered && view.sends) act_->grab_focus();
}

// ---- the question ------------------------------------------------------------------------

PaygoOffSheet::PaygoOffSheet(Gtk::Widget& over, const PaygoWays& ways, std::function<void()> left)
    : LiveSheet(over, StopWords(), std::move(left)), send_(ways.sendPaygo) {
  column().append(failed_);
  unknown_ = MakeWords({});
  unknown_->set_visible(false);
  column().append(*unknown_);
  column().append(
      *MakeWords(T_("site_compute_paygo_owed",
                    "Turning this off stops new credits. You still pay for credits already "
                    "added.")));
  leave_ = FootButtonOf(foot_, ButtonKind::Secondary, T_("cancel", "Cancel"), [this] { close(); });
  act_ = FootButtonOf(foot_, ButtonKind::Primary, T_("turn_off", "Turn off"), [this] {
    if (!revision_.empty()) send_(revision_);
  });
  SetFoot(foot_);
  // so that Return alone changes nothing
  set_focus(*leave_);
}

void PaygoOffSheet::Show(const PaygoAsk& ask) {
  const PaygoAskView view = PaygoAskViewOf(ask);
  revision_ = ask.revision;
  failed_.Show(FailedWords(view.said));
  Say(*unknown_, view.said == Said::Unknown
                     ? std::string(T_("compute_paygo_off_unknown",
                                      "We don’t know yet if it was turned off. Trying again is "
                                      "safe."))
                     : std::string());
  act_->set_label(view.again ? T_("try_again", "Try again") : T_("turn_off", "Turn off"));
  WrapButton(*act_);
  Hold(*this, view.sending);
  leave_->set_sensitive(!view.sending);
  SetButtonBusy(*act_, view.sending);
  if (!view.sending) act_->set_sensitive(view.sends);
  if (state_ != ask.state) {
    state_ = ask.state;
    leave_->grab_focus();
  }
}

// ---- the page ----------------------------------------------------------------------------

PaygoPage::PaygoPage(PaygoWays ways) : ways_(std::move(ways)) {
  SetUnder(0);
  AddBlock(read_);
  read_.OnRetry([this] { ways_.refresh(); });
  state_ = MakeWords({});
  AddBlock(*state_);
  AddBlock(refused_);
  pay_ = MakeButton(ButtonKind::Primary, {T_("compute_paygo_pay", "Pay the invoice"),
                                          [this] { ways_.openBilling(); }});
  rule_ = MakeWords({}, "ur-sc-detail");
  threshold_ = Gtk::make_managed<Row>(ThresholdWords());
  billAt_ = Gtk::make_managed<Row>(BillAtWords());
  cap_ = Gtk::make_managed<Row>(CapWords());
  setUp_ = MakeButton(ButtonKind::Primary,
                      {SetUpWords(), [this] { Ask(urnet::SidecarComputePaygoOn); }});
  for (Gtk::Button* button : {pay_, setUp_}) {
    button->set_halign(Gtk::Align::START);
    WrapButton(*button);
  }
  signIn_ = MakeWords(T_("compute_paygo_sign_in",
                         "To change this, sign in to your account again. No agent on this device "
                         "can change it for you."));
  signIn_->set_visible(false);
  AddBlock(*signIn_);
  AddBlock(*pay_);
  AddBlock(*rule_);
  for (Row* row : {threshold_, billAt_, cap_}) {
    row->ShowWhole();
    limits_.Add(*row);
  }
  AddCard(limits_);
  AddBlock(*setUp_);
  AddCard(acts_);
  why_ = AddNote({});
  billingRow_ = Gtk::make_managed<Row>(T_("compute_billing_open", "Invoices, card and plans"));
  billingRow_->ShowWhole();
  billingRow_->SetGo();
  billingRow_->OnPress([this] { ways_.openBilling(); });
  billing_.Add(*billingRow_);
  AddCard(billing_);
  AddBlock(notOpened_);
  Show(nullptr);
}

PaygoPage::~PaygoPage() { active_.disconnect(); }

void PaygoPage::Show(const Paygo* paygo) {
  if (!paygo) {
    active_.disconnect();
    left_ = false;
    limitsSheet_.reset();
    offSheet_.reset();
    // the next one says its state anew
    state_->set_text({});
    return;
  }
  if (!active_.connected()) {
    if (auto* window = dynamic_cast<Gtk::Window*>(get_root())) {
      active_ = window->property_is_active().signal_changed().connect([this, window] {
        if (window->property_is_active()) ways_.refresh();
      });
    }
  }
  DrawPage(*paygo);
  DrawAsk(*paygo);
}

void PaygoPage::Leave() {
  Show(nullptr);
  ways_.closePaygo();
}

void PaygoPage::DrawPage(const Paygo& paygo) {
  const std::string unread = T_("compute_balance_unread", "The balance couldn’t be read.");
  const ReadView read = ReadViewFor(&paygo, ReadWords{unread, unread, unread});
  read_.Show(read);
  const bool content = read.body == ReadBody::Content && !paygo.state.empty();
  const PaygoPageView view = content ? PaygoPageViewOf(paygo) : PaygoPageView{};

  const std::string words =
      PaygoStateWords(view.state, paygo.block_nano_usd, paygo.added_nano_usd, paygo.cap_nano_usd);
  // that it is on now, or off, is what the person waits for
  const std::string before = state_->get_text();
  SetWords(*state_, words);
  state_->set_visible(!words.empty());
  if (view.state == PaygoState::Suspended) {
    state_->add_css_class("danger");
  } else {
    state_->remove_css_class("danger");
  }
  if (!before.empty() && !words.empty() && before != words) Announce(*this, words);

  refused_.Show(RefusedWords(view.refused));
  signIn_->set_visible(view.signInFirst);
  pay_->set_visible(view.pay);
  SetButtonBusy(*pay_, view.opening);
  rule_->set_visible(content);
  limits_.set_visible(content);
  if (content) {
    SetWords(*rule_,
             Format(T_("site_compute_paygo_rule",
                       "When the balance falls below your limit, we add {} in compute credit. "
                       "Stripe bills for these credits at the billing threshold or at month end."),
                    Balance(paygo.block_nano_usd)));
    threshold_->SetValue(Balance(paygo.threshold_nano_usd));
    billAt_->SetValue(Balance(paygo.bill_at_nano_usd));
    cap_->SetValue(Balance(paygo.cap_nano_usd));
  }
  setUp_->set_visible(view.setUp);

  std::vector<std::string> keys;
  if (view.stop) keys.push_back("stop");
  if (view.web) keys.push_back("web");
  acts_.Show(keys, [&](Row& row, size_t index) {
    row.ShowWhole();
    row.SetGo();
    if (keys[index] == "stop") {
      row.SetTitle(StopWords());
      row.OnPress([this] { Ask(urnet::SidecarComputePaygoOff); });
    } else {
      row.SetTitle(T_("compute_paygo_on_web", "Change this on ur.io"));
      row.OnPress([this] { ways_.openPaygoWeb(); });
    }
  });
  why_->set_text(view.why == PaygoPageView::Why::Role     ? RoleWords()
                 : view.why == PaygoPageView::Why::Closed ? ClosedWords()
                                                          : std::string());
  why_->set_visible(view.why != PaygoPageView::Why::None);
  billing_.set_visible(view.billing);
  billingRow_->SetBusy(view.opening);
  notOpened_.Show(view.notOpened == PaygoPageView::NotOpened::NoCustomer
                      ? std::string(T_("compute_billing_none",
                                       "No card has paid for anything yet, so there are no "
                                       "invoices."))
                  : view.notOpened == PaygoPageView::NotOpened::Failed ? PageFailedWords()
                                                                       : std::string());
}

void PaygoPage::DrawAsk(const Paygo& paygo) {
  static const PaygoAsk none;
  const PaygoAsk& ask = paygo.ask ? *paygo.ask : none;
  if (ask.kind.empty()) {
    left_ = false;
    limitsSheet_.reset();
    offSheet_.reset();
    return;
  }
  if (PaygoAskViewOf(ask).isOver) {
    // the page says that it is on, or off
    limitsSheet_.reset();
    offSheet_.reset();
    ways_.askPaygo("");
    return;
  }
  if (left_ && ask.state != urnet::SidecarComputeActionSending) return;
  // closed as it was sent just before: it wasn't taken back, and comes again as it was
  left_ = false;
  const auto left = [this] {
    left_ = true;
    ways_.askPaygo("");
  };
  if (ask.kind == urnet::SidecarComputePaygoOn) {
    offSheet_.reset();
    if (!limitsSheet_) {
      limitsSheet_ = std::make_unique<PaygoLimitsSheet>(*this, ways_, left);
      Follow(*limitsSheet_);
    }
    limitsSheet_->Show(paygo, ask);
    if (!limitsSheet_->get_visible()) limitsSheet_->present();
  } else {
    limitsSheet_.reset();
    if (!offSheet_) {
      offSheet_ = std::make_unique<PaygoOffSheet>(*this, ways_, left);
      Follow(*offSheet_);
    }
    offSheet_->Show(ask);
    if (!offSheet_->get_visible()) offSheet_->present();
  }
}

void PaygoPage::Ask(const char* kind) {
  left_ = false;
  limitsSheet_.reset();
  offSheet_.reset();
  ways_.askPaygo(kind);
}

void PaygoPage::Follow(Gtk::Window& sheet) {
  // the first time is its own opening
  sheet.property_is_active().signal_changed().connect([this, &sheet, isFirst = true]() mutable {
    if (sheet.property_is_active() && !std::exchange(isFirst, false)) ways_.refresh();
  });
}

}  // namespace urnw::sidecar::bot
