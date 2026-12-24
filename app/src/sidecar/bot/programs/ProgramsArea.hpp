// The Bot's programs, templates and skills (T13 to T18, T25, T50 to T57): their screens
// join the Bot's area. The sources are listed in this directory's meson.build, and their
// words in a block of po/POTFILES.in.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "sidecar/Area.hpp"
#include "sidecar/bot/BotLink.hpp"

namespace urnw::sidecar::bot {

void AddPrograms(Areas& areas, const BotLinkPtr& link);

#ifdef UR_DEVELOPER_SHELL
// Every one of them with values written there (URNETWORK_PREVIEW_UI=sidecar.bot-programs
// and the rest).
void AddProgramPreviews(Areas& areas);
#endif

}  // namespace urnw::sidecar::bot
