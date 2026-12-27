// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ChangePage.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/compute/PlanWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Change = urnet::SidecarComputeChange;
using Ask = urnet::SidecarComputeChangeAsk;
using ChangePlan = urnet::SidecarComputeChangePlan;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string NameOf(const std::optional<ChangePlan>& plan) {
  return plan ? InSentence(Shown(plan->name)) : std::string();
}

// The store's own price where a store sells it.
std::string PriceOf(const std::optional<ChangePlan>& plan) {
  if (!plan) return {};
  return InSentence(plan->store_price.empty() ? MoneyText(plan->month_nano_usd, Money::Exact)
                                              : Shown(plan->store_price));
}

// Shows a line, or hides it for "", and reads it out as it comes.
void Say(Gtk::Label& label, const std::string& words) {
  const bool isNew = !words.empty() && (!label.get_visible() || label.get_text().raw() != words);
  if (!words.empty()) SetWords(label, words);
  label.set_visible(!words.empty());
  if (isNew) Announce(label, words);
}

std::string WhereWords(const std::string& whereId) {
  if (whereId == urnet::SidecarComputeChangeInAppStore)
    return T_("compute_change_in_app_store",
              "The App Store bills this plan. Choose another one in your Apple subscriptions.");
  if (whereId == urnet::SidecarComputeChangeInPlay)
    return T_("compute_change_in_google_play",
              "Google Play bills this plan. Change it in the URnetwork app from Google Play.");
  if (whereId == urnet::SidecarComputeChangeInPlayPage)
    return T_("compute_change_in_google_play_page",
              "This plan ends. To change it, renew it in Google Play first.");
  if (whereId == urnet::SidecarComputeChangeElsewhere)
    return T_("compute_plan_change_there",
              "Your plan is billed somewhere else, so change it there.");
  return {};
}

std::string AtRenewalWords(const std::string& id) {
  if (id == urnet::SidecarComputeChangeToOther)
    return T_("compute_change_at_renewal", "Start at the renewal");
  if (id == urnet::SidecarComputeChangeKeep)
    return T_("compute_change_keep_plan", "Keep this plan");
  if (id == urnet::SidecarComputeChangeRenew)
    return T_("compute_change_renew_plan", "Renew after all");
  return {};
}

}  // namespace

ChangeWays ChangeWaysOf(
    std::function<void(std::function<void(const ChangeWays::Controller&)>)> act) {
  using Controller = ChangeWays::Controller;
  ChangeWays ways;
  ways.refresh = [act] { act([](const Controller& c) { c.refresh(); }); };
  ways.closeChange = [act] { act([](const Controller& c) { c.closeChange(); }); };
  ways.askChange = [act](const std::string& plan) {
    act([plan](const Controller& c) { c.askChange(plan); });
  };
  ways.sendChange = [act](const std::string& revision) {
    act([revision](const Controller& c) { c.sendChange(revision); });
  };
  ways.openPlan = [act](const std::string& plan) {
    act([plan](const Controller& c) { c.openPlan(plan); });
  };
  ways.manageRenewal = [act](const std::string& market) {
    act([market](const Controller& c) { c.manageRenewal(market); });
  };
  return ways;
}

std::string ChangeLineWords(const Ask& ask) {
  const std::string& id = ask.line_id;
  const std::string from = NameOf(ask.from);
  const std::string to = NameOf(ask.to);
  const std::string leaves = NameOf(ask.leaves);
  const std::string day = DayText(ask.start_millis);
  if (id == urnet::SidecarComputeChangeLineChange)
    return Format(T_("compute_change_line_change",
                     "{0} stays until {1}. From then on it is {2} at {3} a month. Nothing is "
                     "charged now."), from, day, to, PriceOf(ask.to));
  if (id == urnet::SidecarComputeChangeLineChangeInstead)
    return Format(T_("compute_change_line_change_instead",
                     "{0} stays until {1}. From then on it is {2} at {3} a month, and not {4}. "
                     "Nothing is charged now."), from, day, to, PriceOf(ask.to), leaves);
  if (id == urnet::SidecarComputeChangeLineKeep)
    return Format(T_("compute_change_line_keep",
                     "{0} stays, at {1} a month, and renews on {2}. The change to {3} is taken "
                     "back. Nothing is charged now."), from, PriceOf(ask.from), day, leaves);
  if (id == urnet::SidecarComputeChangeLineRenew)
    return Format(T_("compute_change_line_renew",
                     "{0} doesn’t end. It renews on {1}, at {2} a month. Nothing is charged "
                     "now."), from, day, PriceOf(ask.from));
  if (id == urnet::SidecarComputeChangeLineChanged)
    return Format(T_("compute_change_line_changed",
                     "{0} starts on {1}. Nothing was charged."), to, day);
  if (id == urnet::SidecarComputeChangeLineChangedLater)
    return Format(T_("compute_change_line_changed_later",
                     "{0} starts on {1}. Nothing was charged. A renewal was already under way, "
                     "so this holds from the one after it."), to, day);
  if (id == urnet::SidecarComputeChangeLineKept)
    return Format(T_("compute_change_line_kept",
                     "{0} stays and renews on {1}. Nothing was charged."), to, day);
  if (id == urnet::SidecarComputeChangeLineKeptLater)
    return Format(T_("compute_change_line_kept_later",
                     "{0} stays and renews on {1}. Nothing was charged. A renewal was already "
                     "under way, so this holds from the one after it."), to, day);
  if (id == urnet::SidecarComputeChangeLineStoreHasIt)
    return T_("compute_change_line_store_has_it",
              "Google Play has your change. It shows here in a moment.");
  if (id == urnet::SidecarComputeChangeLineStoreAsksOthers)
    return T_("compute_change_line_store_asks_others",
              "Google Play waits for someone’s approval of this change.");
  return {};
}

std::string ChangeStateWords(const Change& change) {
  const std::string plan = NameOf(change.plan);
  if (change.state == urnet::SidecarComputeChangeRenews)
    return Format(T_("compute_change_renews",
                     "{0} renews on {1}, at {2} a month."), plan, DayText(change.end_millis),
                  PriceOf(change.plan));
  if (change.state == urnet::SidecarComputeChangeWaits)
    return Format(T_("compute_change_waits",
                     "{0} stays until {1}. From then on it is {2} at {3} a month."), plan, DayText(change.next_millis),
                  NameOf(change.next), PriceOf(change.next));
  if (change.state == urnet::SidecarComputeChangeEnds)
    return Format(T_("compute_change_ends", "{0} ends on {1}."), plan, DayText(change.end_millis));
  return {};
}

// ---- the question ------------------------------------------------------------------------

ChangeAskSheet::ChangeAskSheet(Gtk::Widget& over, const ChangeWays& ways,
                               std::function<void()> left)
    : LiveSheet(over, T_("compute_change_title",
                         "Change plan"), std::move(left)), send_(ways.sendChange) {
  column().append(failed_);
  line_ = MakeWords({});
  column().append(*line_);
  after_ = MakeWords({}, "ur-sc-detail");
  column().append(*after_);
  leave_ = FootButtonOf(foot_, ButtonKind::Secondary, T_("cancel", "Cancel"), [this] { close(); });
  act_ = FootButtonOf(foot_, ButtonKind::Primary, {}, [this] {
    if (!revision_.empty()) send_(revision_);
  });
  SetFoot(foot_);
  // so that Return alone changes nothing
  set_focus(*leave_);
}

void ChangeAskSheet::Show(const Ask& ask) {
  const bool sending = ask.state == urnet::SidecarComputeActionSending;
  const bool unknown = ask.state == urnet::SidecarComputeActionUnknown;
  const bool over = unknown || ask.state == urnet::SidecarComputeActionDone;
  const std::string why =
      ask.error_id.empty()
          ? std::string()
          : PlanErrorWords(ask.error_id,
                           T_("connected_apps_unconfirmed", "Couldn’t confirm the change"));
  revision_ = ask.revision;
  failed_.Show(unknown ? std::string() : why);
  Say(*line_, ChangeLineWords(ask));
  Say(*after_, unknown ? why : std::string());
  leave_->set_label(over ? T_("close", "Close") : T_("cancel", "Cancel"));
  act_->set_label(AtRenewalWords(ask.kind));
  WrapButton(*act_);
  act_->set_visible(!over);
  SetHeld(sending);
  set_modal(!sending);
  leave_->set_sensitive(!sending);
  SetButtonBusy(*act_, sending);
  if (!sending) act_->set_sensitive(!revision_.empty());
  if (state_ != ask.state) {
    state_ = ask.state;
    leave_->grab_focus();
  }
}

// ---- the page ----------------------------------------------------------------------------

ChangePage::ChangePage(ChangeWays ways) : ways_(std::move(ways)) {
  SetUnder(0);
  AddBlock(read_);
  read_.OnRetry([this] { ways_.refresh(); });
  state_ = MakeWords({});
  AddBlock(*state_);
  where_ = MakeWords({}, "ur-sc-detail");
  AddBlock(*where_);
  manage_ = MakeButton(ButtonKind::Secondary, {T_("compute_change_title", "Change plan"), [this] {
                                                 if (!market_.empty())
                                                   ways_.manageRenewal(market_);
                                               }});
  manage_->set_halign(Gtk::Align::START);
  AddBlock(*manage_);
  signIn_ = MakeWords(T_("compute_paygo_sign_in",
                         "To change this, sign in to your account again. No agent on this "
                         "device can change it for you."));
  AddBlock(*signIn_);
  AddCard(rows_);
  Show(nullptr);
}

void ChangePage::Show(const urnet::SidecarComputePlansSnapshot* plans) {
  static const Change kNone;
  const Change& change = plans && plans->change ? *plans->change : kNone;
  if (!change.open) {
    sheet_.reset();
    // the next one says its state anew
    state_->set_text({});
    return;
  }
  const std::string unread = T_("compute_plans_failed", "The plans couldn’t be read.");
  const ReadView read = ReadViewFor(plans, ReadWords{unread, unread, unread});
  read_.Show(read);
  const bool content = read.body == ReadBody::Content;
  Say(*state_, content ? ChangeStateWords(change) : std::string());
  const std::string where = content ? WhereWords(change.where_id) : std::string();
  Say(*where_, where);
  market_ = content ? change.manage_market : std::string();
  manage_->set_visible(!market_.empty());
  manage_->set_label(PlanMarketWords(market_));
  WrapButton(*manage_);
  signIn_->set_visible(content && change.account_sign_in_first);
  rows_.set_visible(content);
  if (content) DrawRows(change);
  DrawAsk(change);
}

void ChangePage::Leave() {
  sheet_.reset();
  ways_.closeChange();
}

// Each plan, and under it the ways to start it.
void ChangePage::DrawRows(const Change& change) {
  const auto& plans = ValuesOf(change.rows);
  struct Way {
    size_t at;
    char kind;
  };
  std::vector<std::string> keys;
  std::vector<Way> ways;
  for (size_t at = 0; at < plans.size(); ++at) {
    const auto& row = plans[at];
    if (!row.plan) continue;
    const auto add = [&](char kind) {
      keys.push_back(row.plan->plan + "\n" + kind);
      ways.push_back({at, kind});
    };
    add('p');
    if (row.can_now) add('n');
    if (!AtRenewalWords(row.at_renewal_id).empty()) add('r');
  }
  rows_.Show(keys, [&](Row& row, size_t index) {
    const auto& [at, kind] = ways[index];
    const auto& each = plans[at];
    row.ShowWhole();
    row.SetNoteLines(-1);
    if (kind == 'p') {
      row.SetTitle(Shown(each.plan->name));
      const bool says = !each.reason_id.empty() &&
                        each.reason_id != urnet::SidecarComputeReasonCurrentPlan &&
                        each.reason_id != urnet::SidecarComputeReasonNotSoldHere;
      const std::string facts = JoinFacts({Format(T_("compute_per_month", "{} a month"),
                                                  PriceOf(each.plan)),
                                           PlanCreditsWords(each.plan->compute_credits)});
      const std::string why = says ? PlanReasonWords(each.reason_id) : std::string();
      row.SetNote(why.empty() ? facts : facts + "\n" + why);
      if (each.current) {
        row.SetPill(Pill{T_("compute_plan_yours", "Your plan"), PillTone::Good});
      } else if (each.next) {
        row.SetPill(Pill{T_("compute_change_next", "Starts at the renewal"), PillTone::Plain});
      } else {
        row.SetPill({});
      }
      return;
    }
    row.SetGo();
    const std::string plan = each.plan->plan;
    if (kind == 'n') {
      row.SetTitle(T_("compute_change_now", "Start today"));
      row.SetNote(Format(T_("compute_change_now_price", "At most {} for the rest of this month."),
                         InSentence(MoneyText(each.now_nano_usd, Money::Exact))));
      row.OnPress([this, plan] { ways_.openPlan(plan); });
    } else {
      row.SetTitle(AtRenewalWords(each.at_renewal_id));
      row.OnPress([this, plan] { ways_.askChange(plan); });
    }
  });
}

void ChangePage::DrawAsk(const Change& change) {
  if (!change.ask || change.ask->kind.empty()) {
    sheet_.reset();
    return;
  }
  // one that the person closed: the sdk takes it back in a moment
  if (sheet_ && !sheet_->get_visible() &&
      change.ask->state != urnet::SidecarComputeActionSending)
    return;
  if (!sheet_)
    sheet_ = std::make_unique<ChangeAskSheet>(*this, ways_, [this] { ways_.askChange(""); });
  sheet_->Show(*change.ask);
  if (!sheet_->get_visible()) sheet_->present();
}

}  // namespace urnw::sidecar::bot
