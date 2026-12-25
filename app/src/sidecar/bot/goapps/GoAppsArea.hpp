// The Bot's Go apps (T73 to T77): the pages of one, its source and its log, and the list on
// a page alone. The Programs page has the list otherwise, and T76 over it. The sources are
// listed in this directory's meson.build, and their words in a block of po/POTFILES.in.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "sidecar/Area.hpp"
#include "sidecar/bot/BotLink.hpp"

namespace urnw::sidecar::bot {

void AddGoApps(Areas& areas, const BotLinkPtr& link);

#ifdef UR_DEVELOPER_SHELL
// Every one of them with values written there (URNETWORK_PREVIEW_UI=sidecar.bot-go-apps and
// the rest).
void AddGoAppPreviews(Areas& areas);
#endif

}  // namespace urnw::sidecar::bot
