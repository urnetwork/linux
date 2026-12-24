// The model providers on another page (T7, T35): one that charged past a budget and waits
// for an answer, and the question before a stop or a resume, which names every model that
// moves or stops. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

using ProviderAct =
    std::function<void(std::function<void(const urnet::SidecarModelProvidersViewController&)>)>;

std::string ProviderStateWords(const std::string& state);
std::string ProviderAnswerWords(const std::string& answer);
// Why an answer wasn't taken, "" for none.
std::string ProviderErrorWords(const std::string& error);
// What the providers of a page cost past their budgets in 30 days.
std::string ProviderTotalWords(const urnet::SidecarModelProviderRow& row);
// Whose budget a call passed: "Agent · Daily budget".
std::string BudgetWords(const urnet::SidecarModelOverrunRow& call, bool withPeriod);

// A provider that waits: what happened, and the answers. Keep using is taken at once, and
// a stop is asked about first.
class ProviderQuestion : public AttentionCard {
 public:
  explicit ProviderQuestion(ProviderAct act) : act_(std::move(act)) {}
  // `more` opens its page; none on that page itself.
  void Show(const urnet::SidecarModelProviderRow& row, std::function<void()> more = {});

 private:
  const ProviderAct act_;
};

// The question before a stop or a resume, by the revision that it shows.
class ProviderAsk : public LiveSheet {
 public:
  ProviderAsk(Gtk::Widget& over, const urnet::SidecarModelProviderReview& review, ProviderAct act);
  void Show(const urnet::SidecarModelProviderReview& review);

 private:
  std::string revision_;
  KeyedGroup moves_;
  MessageCard changed_;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* confirm_ = nullptr;
};
void KeepProviderAsk(std::unique_ptr<ProviderAsk>& sheet, Gtk::Widget& over,
                     const urnet::SidecarModelProvidersSnapshot* snapshot, const ProviderAct& act);

// What another page has of the providers: the questions this person can answer and, with
// `rows`, those that charged past a budget again and the way to all of them. Hidden
// without any.
class ProviderCards : public Gtk::Box {
 public:
  ProviderCards(ProviderAct act, bool rows, std::function<void(const std::string& provider)> open);
  void Show(const urnet::SidecarModelProvidersSnapshot* snapshot);

 private:
  const ProviderAct act_;
  const bool withRows_;
  const std::function<void(const std::string&)> open_;
  std::vector<std::pair<std::string, ProviderQuestion*>> questions_;
  KeyedGroup rows_;
  std::unique_ptr<ProviderAsk> ask_;
};

}  // namespace urnw::sidecar::bot
