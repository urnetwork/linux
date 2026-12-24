// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/git/GitArea.hpp"

#include "sidecar/Area.hpp"
#include "sidecar/bot/git/GitScreen.hpp"

namespace urnw::sidecar::bot {

void AddGit(Areas& areas, const BotLinkPtr& link) {
  areas.AddScreen("T78", [link](const ScreenContext& context) -> Screen* {
    return Gtk::make_managed<GitScreen>(context, link);
  });
}

}  // namespace urnw::sidecar::bot
