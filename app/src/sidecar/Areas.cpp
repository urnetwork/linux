// SPDX-License-Identifier: MPL-2.0
#include "sidecar/Areas.hpp"

#include "sidecar/AccountList.hpp"
#include "sidecar/bot/BotLink.hpp"

namespace urnw::sidecar {

Areas MakeAreas() {
  Areas areas;
  areas.bot = std::make_shared<bot::BotLink>();
  areas.AddScreen("A1", [](const ScreenContext& context) -> Screen* {
    return Gtk::make_managed<AccountList>(context);
  });
  AddBurner(areas);
  AddBot(areas);
  AddSupport(areas);
  AddAccount(areas);
  AddStorage(areas);
  AddSettings(areas);
#ifdef UR_DEVELOPER_SHELL
  AddShellPreviews(areas);
#endif
  return areas;
}

}  // namespace urnw::sidecar
