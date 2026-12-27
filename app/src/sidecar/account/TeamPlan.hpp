// The Team's plan and its seats, for the page that sells them (TeamPlanScreen.cpp) and for
// the Team's own page, which says how the plan stands.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>

#include "sidecar/Area.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// Opens the plan's controller as this build and the person's account are. It needs the
// sign-in alone: a network has no sidecar before its first device.
std::function<urnet::SidecarTeamPlanViewController(const urnet::Api&)> OpensPlan(
    const ScreenContext& context);

// Whether the account has no sign-in method of its own yet, a SidecarComputeGuest* value.
std::string PlanGuest(const ScreenContext& context);

}  // namespace urnw::sidecar::account
