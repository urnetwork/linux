// The pages of git and the other sign-ins (T78 to T84).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "sidecar/Area.hpp"
#include "sidecar/bot/BotLink.hpp"

namespace urnw::sidecar::bot {

void AddGit(Areas& areas, const BotLinkPtr& link);
#ifdef UR_DEVELOPER_SHELL
void AddGitPreviews(Areas& areas);
#endif

}  // namespace urnw::sidecar::bot
