// The Bot's screens with values written here, to look at without an account
// (URNETWORK_PREVIEW_UI=sidecar.bot-run and the rest; bin/linux-check --screens).
// Compiled into a developer's build alone (the developer_shell option).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "sidecar/Area.hpp"

namespace urnw::sidecar::bot {

#ifdef UR_DEVELOPER_SHELL
void AddBotPreviews(Areas& areas);
#endif

}  // namespace urnw::sidecar::bot
