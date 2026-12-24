// The pages of models and of what pays for them (T4, T7, T31, T49, T60 to T68, T72, A6 to A9).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "sidecar/Areas.hpp"
#include "sidecar/bot/BotLink.hpp"

namespace urnw::sidecar::bot {

void AddCompute(Areas& areas, const BotLinkPtr& link);

}  // namespace urnw::sidecar::bot
