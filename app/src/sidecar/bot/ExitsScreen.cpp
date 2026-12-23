// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/ExitsScreen.hpp"

#include <set>
#include <utility>
#include <vector>

#include "ConnectionRegionSheet.hpp"
#include "DisplayText.hpp"
#include "I18n.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarModelSettingsViewController;
using ExitRow = urnet::SidecarModelExitRow;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string WayWords(const std::string& kind, const std::string& target) {
  if (kind == urnet::SidecarModelExitDevice) return T_("models_exits_device", "This device");
  if (kind == urnet::SidecarModelExitAuto) {
    if (target.empty()) return T_("models_exits_auto", "URnetwork");
    const std::string country = CountryDisplayName(target);
    return Format(T_("models_exits_auto_country", "URnetwork in {}"), country.empty() ? Shown(target) : country);
  }
  if (kind == urnet::SidecarModelExitNamed) {
    return Format(T_("models_exits_exit", "{}, an exit of your network"), InSentence(Shown(target)));
  }
  if (kind == urnet::SidecarModelExitEnclave) {
    return Format(T_("models_exits_enclave", "{}, your enclave"), InSentence(Shown(target)));
  }
  return T_("models_exits_unknown", "A way this app can't show yet");
}

std::string SeesWords(const std::string& kind) {
  if (kind == urnet::SidecarModelExitDevice) return T_("models_exits_sees_device",
                                                       "The company sees this device's address, "
                                                       "through your VPN while it is on");
  if (kind == urnet::SidecarModelExitEnclave) return T_("models_exits_sees_enclave",
                                                        "The company sees your enclave's address");
  if (kind == urnet::SidecarModelExitAuto || kind == urnet::SidecarModelExitNamed) {
    return T_("models_exits_sees_exit", "The company sees an exit's address, not this device's");
  }
  return {};
}

// Why a way can't be chosen, in the app's words where it has them, else the core's own.
std::string RefusalWords(const ExitRow& row) {
  if (row.away) {
    return Format(T_("models_exits_away",
                     "{} is away. Calls never leave another way: choose one."), InSentence(WayWords(row.kind, row.target)));
  }
  if (row.can_choose || row.chosen) return {};
  if (row.refused_by == "page") return T_("models_exits_refused_page",
                                          "Not on ur.io: a page opens no connection of its own");
  if (row.refused_by == "egress_mode") return T_("models_exits_refused_egress_mode",
                                                 "Your network offers no automatic exit");
  if (row.refused_by == "policy" || row.refusal.empty()) {
    return T_("models_exits_refused_policy", "Your Team's policy doesn't allow this");
  }
  return Shown(row.refusal);
}

std::string ErrorWords(const std::string& error) {
  if (error.empty()) return {};
  if (error == urnet::SidecarModelErrorChanged) return T_("models_changed",
                                                          "This model changed. Check it and "
                                                          "choose again.");
  if (error == urnet::SidecarModelErrorRefused) return T_("models_not_allowed", "Not allowed");
  return T_("models_change_failed", "The change wasn't saved. Try again.");
}

}  // namespace

ExitsScreen::ExitsScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("models_exits_title", "Where calls leave from"), std::move(link)) {
  providers_ = Gtk::make_managed<Filters>(
      T_("models_exits_title", "Where calls leave from"), [this](const std::string& provider) {
        Act([provider](const Controller& c) { c.openExits(provider, ""); });
      });
  providers_->set_visible(false);
  column().AddBlock(*providers_);
  tee_ = column().AddNote(T_("models_exits_tee",
                             "The provider never sees your address: URnetwork's broker calls it"));
  tee_->set_visible(false);
  column().AddCard(failed_);
  column().AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  column().AddCard(rows_);
  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openModelSettingsViewController(api);
  });
}

void ExitsScreen::Draw(const urnet::SidecarModelSettingsSnapshot* snapshot) {
  if (snapshot && !opened_) {
    // once: the way that a call found away is marked, and nothing is chosen for the person
    opened_ = true;
    const std::string asked = route().argument;
    const size_t slash = asked.find('/');
    Act([provider = asked.substr(0, slash),
         away = slash == std::string::npos ? "" : asked.substr(slash + 1)](const Controller& c) {
      c.openExits(provider, away);
    });
  }
  const auto* page = snapshot && snapshot->exits_page ? &*snapshot->exits_page : nullptr;
  const bool own = page && page->now && page->now->own;

  std::vector<Option> providers;
  if (snapshot) {
    for (const auto& exit : ValuesOf(snapshot->exits)) {
      providers.push_back({exit.provider, exit.provider_name.empty()
                                              ? std::string(T_("models_exits_all", "All models"))
                                              : Shown(exit.provider_name)});
    }
  }
  providers_->set_visible(providers.size() > 1);
  if (providers.size() > 1) {
    providers_->Show(providers, {page && page->now ? page->now->provider : std::string()});
  }
  tee_->set_visible(page && page->now && page->now->tee);
  failed_.Show(snapshot ? ErrorWords(snapshot->error_id) : "",
               Action{T_("dismiss", "Dismiss"), [this] { Act([](const Controller& c) { c.clearError(); }); }});
  // chosen, or left: the controller closes the page, and there is nothing under it here
  if (snapshot && !page && shownOnce_) {
    shownOnce_ = false;
    Glib::signal_idle().connect_once([this, alive = alive()] {
      if (!alive.expired()) context().back();
    });
    return;
  }
  shownOnce_ = shownOnce_ || page;

  const ReadWords words{T_("models_exits_refused_policy",
                           "Your Team's policy doesn't allow this"), T_("models_unread",
                                                                        "The models couldn't be "
                                                                        "read.")};
  read_.Show(ReadViewFor(page, words));
  const std::vector<ExitRow> none;
  const auto& rows = page ? ValuesOf(page->rows) : none;
  std::vector<std::string> keys;
  for (const ExitRow& row : rows) keys.push_back(row.key);
  rows_.Show(keys, [&](Row& line, size_t index) {
    const ExitRow& row = rows[index];
    line.SetTitle(WayWords(row.kind, row.target));
    line.ShowWhole();
    line.SetNote(JoinFacts({SeesWords(row.kind),
                            row.chosen && !own ? T_("models_exits_not_chosen",
                                                    "The default, since you haven't chosen") : "",
                            RefusalWords(row)}));
    line.SetNoteLines(-1);
    line.SetChoice(row.chosen);
    line.OnPress([this, key = row.key] {
      Act([key](const Controller& c) { c.chooseExit(key); });
    });
    line.set_sensitive(row.can_choose || row.chosen);
  });
}

}  // namespace urnw::sidecar::bot
