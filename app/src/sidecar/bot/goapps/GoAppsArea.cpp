// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppsArea.hpp"

#include "sidecar/bot/goapps/GoAppBuildScreen.hpp"
#include "sidecar/bot/goapps/GoAppLog.hpp"
#include "sidecar/bot/goapps/GoAppsScreen.hpp"
#include "sidecar/bot/programs/ProgramsScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

template <typename Made>
Areas::Factory Linked(const BotLinkPtr& link) {
  return [link](const ScreenContext& context) -> Screen* {
    return Gtk::make_managed<Made>(context, link);
  };
}

}  // namespace

void AddGoApps(Areas& areas, const BotLinkPtr& link) {
  // one of them stands over the list it is in
  areas.AddScreen("T76", Linked<ProgramsScreen>(link));
  areas.AddScreen("go_apps", Linked<GoAppsScreen>(link));
  areas.AddScreen("T73", Linked<GoAppBuildScreen>(link));
  areas.AddScreen("go_app_log", Linked<GoAppLogScreen>(link));
#ifdef UR_DEVELOPER_SHELL
  AddGoAppPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::bot
