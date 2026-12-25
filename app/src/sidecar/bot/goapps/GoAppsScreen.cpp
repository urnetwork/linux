// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppsScreen.hpp"

#include <utility>

#include "I18n.hpp"

namespace urnw::sidecar::bot {

using Controller = urnet::SidecarGoAppsViewController;

GoAppsScreen::GoAppsScreen(const ScreenContext& context, BotLinkPtr link)
    : GoAppHost(context, T_("go_apps_title", "Go apps"), std::move(link)),
      group_({[this](std::function<void(const Controller&)> act) { Act(std::move(act)); },
              [this](const std::string& key) { OpenOf(key); }},
             false),
      new_(*this, {[this](const std::string& name) {
                     Act([name](const Controller& c) { c.makeGoApp(name); });
                   },
                   [this] { Act([](const Controller& c) { c.dismissMake(); }); },
                   [this](const std::string& key) { OpenOf(key); }}) {
  column().AddBlock(group_);
  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openGoAppsViewController(api);
  });
  HoldGoApp();
  DrawParts();
}

void GoAppsScreen::Draw(const urnet::SidecarGoAppsSnapshot* snapshot) {
  group_.Show(snapshot, goApp().key());
  if (snapshot) new_.Show(snapshot->make);
  DrawParts();
}

void GoAppsScreen::DrawParts() {
  if (isGoAppOpen()) {
    DrawGoAppParts(parts_);
    return;
  }
  const bool makes = group_.shown() && group_.shown()->can_make;
  const std::string parts = makes ? "list, and a new one" : "list";
  if (std::exchange(parts_, parts) != parts) {
    SetBarAction(nullptr);
    SetMenu(makes ? std::vector<Action>{{T_("go_app_new", "New Go app"),
                                         [this] { new_.Open(); }}}
                  : std::vector<Action>{});
  }
  ShowFoot({});
}

void GoAppsScreen::OnInner() {
  group_.SetOpen(goApp().key());
  if (!isGoAppOpen()) DrawParts();
}

}  // namespace urnw::sidecar::bot
