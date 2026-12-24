// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/ExitsScreen.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/compute/ModelWords.hpp"

namespace urnw::sidecar::bot {

using Controller = urnet::SidecarModelSettingsViewController;

ExitsScreen::ExitsScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("models_exits_title", "Where calls leave from"), std::move(link)),
      ways_([this](std::function<void(const Controller&)> act) { Act(std::move(act)); }) {
  column().AddCard(failed_);
  ways_.SetUnder(0);
  column().AddBlock(ways_);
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
  failed_.Show(snapshot ? ModelErrorWords(snapshot->error_act, snapshot->error_id) : std::string(),
               Action{T_("dismiss", "Dismiss"),
                      [this] { Act([](const Controller& c) { c.clearError(); }); }});
  const bool page = snapshot && snapshot->exits_page;
  // chosen, or left: the controller closes the page, and there is nothing under it here
  if (snapshot && !page && shownOnce_) {
    shownOnce_ = false;
    Glib::signal_idle().connect_once([this, alive = alive()] {
      if (!alive.expired()) context().back();
    });
    return;
  }
  shownOnce_ = shownOnce_ || page;
  ways_.Show(snapshot);
}

}  // namespace urnw::sidecar::bot
