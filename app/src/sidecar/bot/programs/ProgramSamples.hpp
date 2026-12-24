// Values for the previews of programs (ProgramPreviews.cpp). Nothing in them is anyone's:
// the names, folders and addresses are made up. Compiled into a developer's build alone.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#ifdef UR_DEVELOPER_SHELL

#include <cstdint>
#include <string>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// ---- the list, one program, its plan (T13, T14, T25) ----

urnet::SidecarProgramsSnapshot ProgramsOf();
// `count` of them, in groups by what they do.
urnet::SidecarProgramsSnapshot ManyProgramsOf(int count);
// The first of ProgramsOf, with `agents` agents: 2, or a lead over many.
urnet::SidecarProgramSnapshot ProgramOf(int agents = 2);
// ProgramOf with a sheet over it, a SidecarProgramSheet* value.
urnet::SidecarProgramSnapshot ProgramSheetOf(const std::string& sheet);
urnet::SidecarPlanSnapshot PlanOf();
urnet::SidecarPlanSnapshot PlanItemsOf();

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
