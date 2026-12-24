// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ProviderParts.hpp"

#include <algorithm>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/BotScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarModelProvidersViewController;
using ProviderRow = urnet::SidecarModelProviderRow;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

}  // namespace

std::string ProviderStateWords(const std::string& state) {
  if (state == urnet::SidecarModelProviderPaused)
    return T_("overrun_paused",
              "Paused after two overruns before "
              "anyone answered");
  if (state == urnet::SidecarModelProviderKept) return T_("overrun_kept", "Kept after an overrun");
  if (state == urnet::SidecarModelProviderStopped) return T_("bot_run_stopped", "Stopped");
  return T_("overrun_active", "In use");
}

std::string ProviderAnswerWords(const std::string& answer) {
  if (answer == urnet::SidecarModelProviderStop) return T_("overrun_stop", "Stop using");
  if (answer == urnet::SidecarModelProviderResume) return T_("overrun_resume", "Use again");
  return T_("overrun_keep", "Keep using");
}

std::string ProviderErrorWords(const std::string& error) {
  if (error.empty()) return {};
  if (error == urnet::SidecarModelProviderErrorAnswered)
    return T_("overrun_answered", "Already answered");
  if (error == urnet::SidecarComputeErrorOffline)
    return T_("compute_pay_offline",
              "You’re offline. Connect, then try "
              "again.");
  return T_("overrun_changed",
            "The provider changed or the choice couldn’t be verified. Review it again.");
}

std::string ProviderTotalWords(const ProviderRow& row) {
  if (row.overrun_count == 0) return {};
  return Format(T_("overrun_total", "Last 30 days · {0} over budget · {1} total excess"),
                CountText(row.overrun_count), MoneyText(row.overrun_nano_usd, Money::Exact));
}

std::string BudgetWords(const urnet::SidecarModelOverrunRow& call, bool withPeriod) {
  if (call.budget.empty()) return T_("overrun_reservation", "Reservation");
  const std::string whose = call.budget.substr(0, call.budget.find('_'));
  std::string name = T_("overrun_policy", "Policy");
  if (whose == "agent") {
    name = call.agent_name.empty() ? std::string(T_("overrun_agent", "Agent"))
                                   : Shown(call.agent_name);
  } else if (whose == "device") {
    name = T_("device", "Device");
  } else if (whose == "tagged") {
    name = T_("overrun_tagged", "Tagged device");
  } else if (whose == "ceiling") {
    name = T_("overrun_ceiling", "Device ceiling");
  }
  if (!withPeriod) return name;
  const bool day = call.budget.size() > 4 && call.budget.rfind("_day") == call.budget.size() - 4;
  return JoinFacts(
      {name, day ? T_("overrun_daily", "Daily budget") : T_("overrun_monthly", "Monthly budget")});
}

// ---- the question ------------------------------------------------------------------------------

void ProviderQuestion::Show(const ProviderRow& row, std::function<void()> more) {
  const std::string name = InSentence(Shown(row.name));
  const Glib::ustring title =
      Format(row.state == urnet::SidecarModelProviderPaused
                 ? T_("overrun_pause_title", "{} is paused for your network")
                 : T_("overrun_title_admin", "{} charged past a budget"),
             name);
  std::string text;
  if (row.latest) {
    text = Format(T_("overrun_notice", "{0} for a call · {1} had {2} left."),
                  MoneyText(row.latest->amount_nano_usd, Money::Exact),
                  InSentence(BudgetWords(*row.latest, false)),
                  MoneyText(row.latest->left_nano_usd, Money::Exact));
  }
  if (row.stop_unknown)
    text += (text.empty() ? "" : "\n") + std::string(T_("overrun_stop_unknown",
                                                        "It can’t be "
                                                        "stopped from here "
                                                        "now: this device "
                                                        "can’t tell what a "
                                                        "stop would change."));
  std::vector<Action> actions;
  const auto answers = [&](bool can, const char* answer) {
    if (!can) return;
    Action action{ProviderAnswerWords(answer), [act = act_, key = row.key, answer] {
                    act([key, answer](const Controller& c) { c.ask(key, answer); });
                  }};
    action.enabled = !row.sending;
    actions.push_back(std::move(action));
  };
  answers(row.can_keep, urnet::SidecarModelProviderKeep);
  answers(row.can_stop, urnet::SidecarModelProviderStop);
  if (more) actions.push_back({T_("burner_details", "Details"), std::move(more)});
  // two answers of one weight: neither is pushed on the person
  AttentionCard::Show(title, text, "", std::move(actions), true);
}

ProviderAsk::ProviderAsk(Gtk::Widget& over, const urnet::SidecarModelProviderReview& review,
                         ProviderAct act)
    : LiveSheet(over,
                Format(review.answer == urnet::SidecarModelProviderStop
                           ? T_("overrun_stop_ask", "Stop using {}?")
                           : T_("overrun_resume_ask", "Use {} again?"),
                       InSentence(Shown(review.name))),
                [act] { act([](const Controller& c) { c.cancelAnswer(); }); }) {
  const bool stop = review.answer == urnet::SidecarModelProviderStop;
  column().append(*MakeWords(
      Format(stop ? T_("overrun_effects",
                       "Stopping {} moves your network’s calls to the other providers you set, or "
                       "stops them.")
                  : T_("overrun_keep_effect",
                       "Your network’s calls can go to {}. If one charges past a "
                       "budget again, you’re told."),
             InSentence(Shown(review.name)))));
  column().append(moves_);
  column().append(changed_);
  FootButtonOf(foot_, ButtonKind::Secondary, T_("cancel", "Cancel"), [this] { close(); });
  confirm_ = FootButtonOf(
      foot_, ButtonKind::Primary, ProviderAnswerWords(review.answer),
      [this, act] { act([revision = revision_](const Controller& c) { c.answer(revision); }); });
  SetFoot(foot_);
}

void ProviderAsk::Show(const urnet::SidecarModelProviderReview& review) {
  revision_ = review.revision;
  const auto& moves = ValuesOf(review.moves);
  std::vector<std::string> keys;
  for (const auto& move : moves) keys.push_back(move.model + " " + move.destination);
  moves_.Show(keys, [&](Row& row, size_t index) {
    const auto& move = moves[index];
    const std::string model = InSentence(Shown(move.model));
    row.ShowWhole();
    row.SetTitle(move.destination.empty() ? Format(T_("overrun_stops", "{} stops"), model)
                                          : Format(T_("overrun_moves", "{0} moves to {1}"), model,
                                                   InSentence(Shown(move.destination))));
  });
  changed_.Show(review.changed ? T_("overrun_changed",
                                    "The provider changed or the choice couldn’t be verified. "
                                    "Review it again.")
                               : "");
  SetButtonBusy(*confirm_, review.sending);
}

void KeepProviderAsk(std::unique_ptr<ProviderAsk>& sheet, Gtk::Widget& over,
                     const urnet::SidecarModelProvidersSnapshot* snapshot, const ProviderAct& act) {
  const auto* review = snapshot && snapshot->review ? &*snapshot->review : nullptr;
  Keep(
      sheet, review != nullptr, [&] { return std::make_unique<ProviderAsk>(over, *review, act); },
      [&](ProviderAsk& ask) { ask.Show(*review); });
}

// ---- on another page
// -----------------------------------------------------------------------------

ProviderCards::ProviderCards(ProviderAct act, bool rows,
                             std::function<void(const std::string&)> open)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 12),
      act_(std::move(act)),
      withRows_(rows),
      open_(std::move(open)) {
  append(rows_);
  rows_.set_visible(false);
  set_visible(false);
}

void ProviderCards::Show(const urnet::SidecarModelProvidersSnapshot* snapshot) {
  KeepProviderAsk(ask_, *this, snapshot, act_);
  static const std::vector<ProviderRow> none;
  const auto& all = snapshot ? ValuesOf(snapshot->rows) : none;
  const bool answers = snapshot && snapshot->can_answer;

  std::vector<std::pair<std::string, ProviderQuestion*>> questions;
  Gtk::Widget* before = nullptr;
  for (const ProviderRow& row : all) {
    if (!row.question || !answers) continue;
    ProviderQuestion* card = nullptr;
    for (auto& [key, held] : questions_) {
      if (held && key == row.key) std::swap(card, held);
    }
    if (!card) {
      card = Gtk::make_managed<ProviderQuestion>(act_);
      append(*card);
    }
    if (before) {
      reorder_child_after(*card, *before);
    } else {
      reorder_child_at_start(*card);
    }
    before = card;
    card->Show(row, [this, key = row.key] { open_(key); });
    questions.emplace_back(row.key, card);
  }
  for (const auto& [key, card] : questions_) {
    if (card) remove(*card);
  }
  questions_ = std::move(questions);

  std::vector<const ProviderRow*> told;
  std::vector<std::string> keys;
  if (withRows_) {
    for (const ProviderRow& row : all) {
      if ((!row.question || answers) && row.since_answer_count == 0) continue;
      told.push_back(&row);
      keys.push_back(row.key);
    }
    if (!all.empty()) keys.push_back("all");
  }
  rows_.Show(keys, [&](Row& line, size_t index) {
    line.SetGo();
    line.SetNoteLines(-1);
    if (index == told.size()) {
      line.SetTitle(T_("overrun_title", "Model providers"));
      line.SetNote("");
      line.OnPress([this] { open_(""); });
      return;
    }
    const ProviderRow& row = *told[index];
    line.SetTitle(Shown(row.name));
    line.SetNote(row.question
                     ? Format(T_("overrun_asked",
                                 "Your network’s admins were asked whether to keep "
                                 "using {}."),
                              InSentence(Shown(row.name)))
                     : Format(T_("overrun_since", "{0} · {1} over budget since your answer"),
                              T_("overrun_kept",
                                 "Kept "
                                 "after "
                                 "an "
                                 "overrun"),
                              CountText(row.since_answer_count)));
    line.OnPress([this, key = row.key] { open_(key); });
  });
  set_visible(!questions_.empty() || !keys.empty());
}

}  // namespace urnw::sidecar::bot
